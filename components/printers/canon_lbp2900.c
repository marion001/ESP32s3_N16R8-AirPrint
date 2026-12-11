// SPDX-License-Identifier: GPL-3.0-or-later
// LBP2900 raster adapter. Experimental until verified on a physical printer.
#include "printer_driver.h"
#include "mono_raster.h"
#include "capt_transport.h"
#include "printer.h"
#include "paper.h"
#include "capt-status.h"
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

extern const struct printer_ops_s *capt_lbp2900_ops(void);
extern const struct printer_ops_s *capt_lbp3010_ops(void);
extern const struct printer_ops_s *capt_lbp6000_ops(void);

typedef struct {
    const struct printer_ops_s *(*ops)(void);
} capt_model_t;

static const capt_model_t capt_model_lbp2900 = { .ops = capt_lbp2900_ops };
static const capt_model_t capt_model_lbp3010 = { .ops = capt_lbp3010_ops };
static const capt_model_t capt_model_lbp6000 = { .ops = capt_lbp6000_ops };
#define BAND_LINES 70
#define PAGE_CACHE_BANDS 160
#define CAPT_BAND_QUEUE 16
#ifdef ESP_PLATFORM
#define CAPT_SENDER_STACK (6 * 1024)
#define CAPT_ASYNC_MIN_INTERNAL (36 * 1024)
#define CAPT_ASYNC_MIN_LARGEST (14 * 1024)
#endif

typedef struct { uint8_t *payload; size_t size; } capt_cached_band_t;

enum {
    CAPT_OP_PAGE_BEGIN = 1,
    CAPT_OP_BAND = 2,
    CAPT_OP_PAGE_END = 3,
};

typedef struct {
    int op;
    uint8_t *payload;
    size_t size;
} capt_qitem_t;

typedef struct {
    capt_transport_t link;
    struct printer_state_s state;
    struct page_dims_s dims;
    const printer_driver_t *driver;
    int scale, paper, width, height, bpp, next_y, row, output_rows;
    int left, top;
    unsigned rows_in_band;
    bool started, page_open, failed;
    uint8_t *raw, *compressed;
    // Four dither phases; avoids re-packing identical input lines.
    uint8_t *row_cache;
    unsigned row_cache_valid;
    size_t raw_size, compressed_size;
    uint64_t compress_us, send_us;
    unsigned bands;
    capt_cached_band_t *cached_page;
    unsigned cached_count;
    bool cache_usable;
    // Optional dual-core compress/send pipeline: producer compresses Hi-SCoA
    // bands into PSRAM while sender thread owns all USB CAPT protocol I/O.
    bool async;
    pthread_t sender;
    pthread_mutex_t qlock;
    pthread_cond_t qcond;
    capt_qitem_t queue[CAPT_BAND_QUEUE];
    unsigned qhead, qcount;
    bool qstop, qabort, qfailed;
    int qresult;
} job_t;

// All upstream operations run inside a guard: a malformed reply, disconnect,
// cancel or printer error aborts this job, never exit()s the firmware process.
#define GUARD(j) do { capt_bind(&(j)->link); if (setjmp((j)->link.guard)) { \
    (j)->failed = true; capt_log( "ERROR: CAPT: %s\n", (j)->link.error); return -1; \
    } capt_deadline(&(j)->link, 120000); } while (0)

static void clear_cached_page(job_t *j)
{
    if (j->cached_page) {
        for (unsigned i = 0; i < j->cached_count; i++)
            free(j->cached_page[i].payload);
        free(j->cached_page);
    }
    j->cached_page = NULL;
    j->cached_count = 0;
    j->cache_usable = false;
}

static void *cache_malloc(size_t n)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(n);
#endif
}

static void *bulk_malloc(size_t n)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT);
#else
    return malloc(n);
#endif
}

static void *bulk_calloc(size_t n)
{
    void *p = bulk_malloc(n);
    if (p)
        memset(p, 0, n);
    return p;
}

static uint64_t micros(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void drain_queue_locked(job_t *j)
{
    while (j->qcount) {
        free(j->queue[j->qhead].payload);
        j->queue[j->qhead].payload = NULL;
        j->qhead = (j->qhead + 1) % CAPT_BAND_QUEUE;
        j->qcount--;
    }
}

static void dispose(job_t *j)
{
    clear_cached_page(j);
    free(j->raw); free(j->compressed); free(j->row_cache);
    free(j->link.buffer); free(j);
}

static int abort_session(job_t *j, bool had_failure)
{
    if (!j->state.reserved)
        return j->started && had_failure ? -1 : 0;
    j->link.cleaning_up = true;
    if (setjmp(j->link.guard)) {
        capt_restart_required(true);
        return -1;
    }
    capt_deadline(&j->link, 6000);
    j->state.ops->cancel_cleanup(&j->state);
    capt_restart_required(false);
    return 0;
}

static void run_page_begin(job_t *j)
{
    clear_cached_page(j);
    j->cached_page = cache_malloc(sizeof(capt_cached_band_t) * PAGE_CACHE_BANDS);
    if (j->cached_page) {
        memset(j->cached_page, 0, sizeof(capt_cached_band_t) * PAGE_CACHE_BANDS);
        j->cache_usable = true;
    }
    j->state.ipage++;
    j->state.iband = j->state.isend = 0;
    if (!j->started) {
        capt_init_status();
        j->started = true;
        j->state.ops->job_prologue(&j->state);
    }
    if (!j->state.ops->page_prologue(&j->state, &j->dims))
        capt_fail("CAPT cannot start page");
}

static void run_page_end(job_t *j)
{
    // On out-of-paper, upstream CAPT recovery resets the printer page
    // counters and requests a replay. Re-send only the current page's cached
    // compressed bands; never replay pages already acknowledged by the engine.
    // Keep a bounded retry count to prevent a repeating paper-out loop.
    for (int retry = 0; ; retry++) {
        if (j->state.ops->page_epilogue(&j->state, &j->dims))
            break;
        if (!j->state.oop_retry_pending)
            capt_fail("CAPT page did not complete");
        j->state.oop_retry_pending = false;
        if (!j->cache_usable || j->cached_count == 0 || retry >= 3)
            capt_fail("CAPT paper-out replay unavailable or limit reached");
        capt_log("INFO: CAPT: replaying interrupted page %u after paper refill (attempt %d, bands=%u)\n",
                 j->state.ipage, retry + 1, j->cached_count);
        j->state.iband = j->state.isend = 0;
        if (!j->state.ops->page_prologue(&j->state, &j->dims))
            capt_fail("CAPT cannot restart page after paper refill");
        for (unsigned i = 0; i < j->cached_count; i++) {
            j->state.ops->send_band(&j->state, j->cached_page[i].payload, j->cached_page[i].size);
            j->state.iband++;
        }
    }
    clear_cached_page(j);
}

static void *capt_sender_thread(void *arg)
{
    job_t *j = arg;
    capt_bind(&j->link);
    for (;;) {
        pthread_mutex_lock(&j->qlock);
        while (!j->qcount && !j->qstop)
            pthread_cond_wait(&j->qcond, &j->qlock);
        if (j->qabort || (!j->qcount && j->qstop)) {
            if (j->qabort)
                drain_queue_locked(j);
            pthread_mutex_unlock(&j->qlock);
            break;
        }
        capt_qitem_t item = j->queue[j->qhead];
        j->queue[j->qhead].payload = NULL;
        j->qhead = (j->qhead + 1) % CAPT_BAND_QUEUE;
        j->qcount--;
        pthread_cond_signal(&j->qcond);
        pthread_mutex_unlock(&j->qlock);

        uint8_t *volatile owned = item.payload;
        if (setjmp(j->link.guard)) {
            free(owned);
            capt_log("ERROR: CAPT: %s\n", j->link.error);
            pthread_mutex_lock(&j->qlock);
            j->qfailed = true;
            drain_queue_locked(j);
            pthread_cond_signal(&j->qcond);
            pthread_mutex_unlock(&j->qlock);
            break;
        }
        capt_deadline(&j->link, 120000);
        if (item.op == CAPT_OP_PAGE_BEGIN) {
            run_page_begin(j);
        } else if (item.op == CAPT_OP_BAND) {
            const uint8_t *payload = owned;
            if (j->cache_usable) {
                if (j->cached_count >= PAGE_CACHE_BANDS) {
                    j->cache_usable = false;
                    capt_log("WARNING: CAPT page replay cache unavailable; paper-out will abort safely\n");
                } else {
                    j->cached_page[j->cached_count++] = (capt_cached_band_t){owned, item.size};
                    owned = NULL; // ownership transferred to cached_page
                }
            }
            uint64_t start = micros();
            j->state.ops->send_band(&j->state, payload, item.size);
            uint64_t elapsed = micros() - start;
            free(owned);
            owned = NULL;
            pthread_mutex_lock(&j->qlock);
            j->send_us += elapsed;
            pthread_mutex_unlock(&j->qlock);
            j->state.iband++;
        } else if (item.op == CAPT_OP_PAGE_END) {
            run_page_end(j);
        }
    }

    pthread_mutex_lock(&j->qlock);
    bool aborting = j->qabort;
    bool failed = j->qfailed;
    pthread_mutex_unlock(&j->qlock);

    if (aborting) {
        j->qresult = abort_session(j, failed);
    } else if (failed) {
        j->qresult = abort_session(j, true) == 0 ? 1 : -1;
    } else if (j->started) {
        if (setjmp(j->link.guard)) {
            j->qresult = abort_session(j, true) == 0 ? 1 : -1;
        } else {
            capt_deadline(&j->link, 120000);
            j->state.ops->job_epilogue(&j->state);
            j->qresult = 0;
        }
    } else {
        j->qresult = 0;
    }
    capt_bind(NULL);
    return NULL;
}

static int queue_push(job_t *j, int op, uint8_t *payload, size_t size)
{
    pthread_mutex_lock(&j->qlock);
    while (j->qcount == CAPT_BAND_QUEUE && !j->qfailed && !j->qabort)
        pthread_cond_wait(&j->qcond, &j->qlock);
    if (j->qfailed || j->qabort) {
        pthread_mutex_unlock(&j->qlock);
        free(payload);
        j->failed = true;
        return -1;
    }
    unsigned tail = (j->qhead + j->qcount) % CAPT_BAND_QUEUE;
    j->queue[tail] = (capt_qitem_t){.op = op, .payload = payload, .size = size};
    j->qcount++;
    pthread_cond_signal(&j->qcond);
    pthread_mutex_unlock(&j->qlock);
    return 0;
}

static void start_async_sender(job_t *j)
{
#ifdef ESP_PLATFORM
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < CAPT_ASYNC_MIN_INTERNAL ||
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < CAPT_ASYNC_MIN_LARGEST)
        return;
    if (pthread_mutex_init(&j->qlock, NULL) != 0)
        return;
    if (pthread_cond_init(&j->qcond, NULL) != 0) {
        pthread_mutex_destroy(&j->qlock);
        return;
    }
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        pthread_cond_destroy(&j->qcond);
        pthread_mutex_destroy(&j->qlock);
        return;
    }
    int err = pthread_attr_setstacksize(&attr, CAPT_SENDER_STACK);
    if (!err)
        err = pthread_create(&j->sender, &attr, capt_sender_thread, j);
    pthread_attr_destroy(&attr);
    if (!err) {
        j->async = true;
        return;
    }
    pthread_cond_destroy(&j->qcond);
    pthread_mutex_destroy(&j->qlock);
#else
    (void)j;
#endif
}

static void *begin(const printer_driver_t *d, const printer_io_t *io, int dpi, int paper)
{
    if ((dpi != 300 && dpi != 600) || paper < 0 || paper >= d->npapers || !io || !io->write || !io->read || !io->flush)
        return NULL;
    job_t *j = bulk_calloc(sizeof(*j));
    if (!j) return NULL;
    j->scale = 600 / dpi; j->driver = d; j->paper = paper; j->link.io = *io;
    const capt_model_t *cm = (const capt_model_t *)d->model;
    j->state.ops = (cm && cm->ops) ? cm->ops() : capt_lbp2900_ops();
    const printer_paper_t *p = &d->papers[paper];
    struct page_dims_s *m = &j->dims;
    m->paper_width = p->width * 600 / 2540;
    m->paper_height = p->height * 600 / 2540;
    m->margin_width = d->margin_left * 600 / 2540;
    m->margin_height = d->margin_top * 600 / 2540;
    unsigned pixels = (p->width - d->margin_left - d->margin_right) * 600 / 2540;
    m->line_size = (pixels + 7) / 8;
    m->num_lines = (p->height - d->margin_top - d->margin_bottom) * 600 / 2540;
    m->band_size = BAND_LINES; m->media_adapt = 0x11;
    m->media_type = strncmp(p->name, "Env", 3) == 0 ? 0x05 : 0x80;
    m->ink_k = 7;
    // Standard CAPT paper codes live in prn_lbp2900.c; A6 uses the upstream
    // fallback paper id with explicit custom dimensions. Physical feed
    // validation is required for newly added sizes on a real LBP2900.
    snprintf(m->media_size, sizeof(m->media_size), "%s", p->name);
    j->left = m->margin_width; j->top = m->margin_height;
    j->raw_size = m->line_size * BAND_LINES;
    j->compressed_size = j->raw_size * 2 + 64;
    j->raw = bulk_calloc(j->raw_size);
    j->compressed = bulk_malloc(j->compressed_size);
    j->row_cache = malloc(m->line_size * 4);
    j->link.buffer = bulk_malloc(65536);
    if (!j->raw || !j->compressed || !j->row_cache || !j->link.buffer) { dispose(j); return NULL; }
    start_async_sender(j);
    return j;
}

static int flush_band(job_t *j)
{
    bool last = (unsigned)j->output_rows == j->dims.num_lines;
    uint64_t start = micros();
    size_t n = j->state.ops->compress_band(&j->state, j->compressed, j->compressed_size,
        j->raw, j->dims.line_size, j->rows_in_band, last);
    j->compress_us += micros() - start;
    j->bands++;
    j->rows_in_band = 0;
    memset(j->raw, 0, j->raw_size);

    if (j->async) {
        if (!n || n >= j->compressed_size) {
            j->failed = true;
            capt_log("ERROR: CAPT: CAPT compression overflow\n");
            return -1;
        }
        uint8_t *copy = cache_malloc(n);
        if (!copy) {
            j->failed = true;
            capt_log("ERROR: CAPT: out of PSRAM for compressed band\n");
            return -1;
        }
        memcpy(copy, j->compressed, n);
        return queue_push(j, CAPT_OP_BAND, copy, n);
    }

    GUARD(j);   // compression overflow and USB writes can raise a CAPT error
    if (!n || n >= j->compressed_size) capt_fail("CAPT compression overflow");
    // Keep compressed CAPT bands for the current page in PSRAM, so paper-out
    // recovery can replay just the interrupted page after printer counters reset.
    if (j->cache_usable) {
        if (j->cached_count >= PAGE_CACHE_BANDS) {
            j->cache_usable = false;
        } else {
            uint8_t *copy = cache_malloc(n);
            if (!copy) {
                j->cache_usable = false;
            } else {
                memcpy(copy, j->compressed, n);
                j->cached_page[j->cached_count++] = (capt_cached_band_t){copy, n};
            }
        }
        if (!j->cache_usable)
            capt_log("WARNING: CAPT page replay cache unavailable; paper-out will abort safely\n");
    }
    start = micros();
    j->state.ops->send_band(&j->state, j->compressed, n);
    j->send_us += micros() - start;
    j->state.iband++;
    return 0;
}

static int page_begin(void *ctx, int width, int height, int bpp)
{
    job_t *j = ctx;
    if (j->failed || j->page_open || width <= 0 || width > 10000 || height <= 0 ||
        height > 10000 || (bpp != 1 && bpp != 3)) return -1;
    j->width = width; j->height = height; j->bpp = bpp;
    j->next_y = j->output_rows = j->rows_in_band = 0;
    j->row_cache_valid = 0;
    memset(j->raw, 0, j->raw_size);
    if (j->async) {
        if (queue_push(j, CAPT_OP_PAGE_BEGIN, NULL, 0) < 0)
            return -1;
        j->page_open = true;
        return 0;
    }
    GUARD(j);
    run_page_begin(j);
    j->page_open = true;
    return 0;
}

// Cached bitmap rows survive flush_band(): that routine clears j->raw.
// Phase-aware caching preserves the original 600 dpi ordered-dither pattern
// across PWG/URF repeat counts. For 300 dpi, two output rows intentionally
// share one 1-bit bitmap (nearest-neighbour 2x row replication).
static int append_row(job_t *j, const uint8_t *px, int output_y, bool reusable)
{
    uint8_t *out = j->raw + j->rows_in_band * j->dims.line_size;
    if (px) {
        int dither_y = j->scale == 2 ? (output_y & ~1) : output_y;
        unsigned phase = (unsigned)dither_y & 3u;
        uint8_t *cache = j->row_cache + phase * j->dims.line_size;
        if (reusable && (j->row_cache_valid & (1u << phase))) {
            memcpy(out, cache, j->dims.line_size);
        } else {
            int max = (j->driver->papers[j->paper].width
                       - j->driver->margin_left - j->driver->margin_right) * 600 / 2540;
            mono_pack(out, max, px, j->width, j->bpp, j->left,
                      j->scale == 2, dither_y);
            memcpy(cache, out, j->dims.line_size);
            j->row_cache_valid |= (1u << phase);
        }
    }
    j->rows_in_band++;
    j->output_rows++;
    if (j->rows_in_band == BAND_LINES ||
        (unsigned)j->output_rows == j->dims.num_lines)
        return flush_band(j);
    return 0;
}

static int page_line_repeat(void *ctx, int y, const uint8_t *px, bool is_repeat)
{
    job_t *j = ctx;
    if (j->failed || !j->page_open || y != j->next_y || y >= j->height)
        return -1;
    j->next_y++;
    if (!is_repeat)
        j->row_cache_valid = 0;
    for (int repeat = 0; repeat < j->scale; repeat++) {
        int output_y = y * j->scale + repeat;
        if (output_y >= j->top && output_y < j->top + (int)j->dims.num_lines &&
            append_row(j, px, output_y, is_repeat || repeat != 0))
            return -1;
    }
    return 0;
}

static int page_line(void *ctx, int y, const uint8_t *px)
{
    return page_line_repeat(ctx, y, px, false);
}

static int page_end(void *ctx)
{
    job_t *j = ctx;
    if (j->failed || !j->page_open || j->next_y != j->height) return -1;
    while ((unsigned)j->output_rows < j->dims.num_lines) {
        if (append_row(j, NULL, j->output_rows + j->top, false))
            return -1;
    }
    if (j->async) {
        if (queue_push(j, CAPT_OP_PAGE_END, NULL, 0) < 0)
            return -1;
        j->page_open = false;
        return 0;
    }
    GUARD(j);
    run_page_end(j);
    j->page_open = false;
    return 0;
}

static int finish(job_t *j, bool aborting)
{
    if (j->async) {
        pthread_mutex_lock(&j->qlock);
        if (aborting) {
            j->qabort = true;
            drain_queue_locked(j);
        }
        j->qstop = true;
        pthread_cond_signal(&j->qcond);
        pthread_mutex_unlock(&j->qlock);
        pthread_join(j->sender, NULL);
        int result = j->qresult;
        pthread_cond_destroy(&j->qcond);
        pthread_mutex_destroy(&j->qlock);
        dispose(j);
        return result;
    }
    volatile int result = 0;
    capt_bind(&j->link);
    if (aborting) {
        result = abort_session(j, j->failed);
    } else if (setjmp(j->link.guard)) {
        result = abort_session(j, true) == 0 ? 1 : -1;
    } else if (j->started) {
        capt_deadline(&j->link, 120000);
        j->state.ops->job_epilogue(&j->state);
    }
    dispose(j);
    capt_bind(NULL);
    return result;
}

static int end(void *ctx)
{
    job_t *j = ctx;
    if (j->failed || j->page_open) {
        finish(j, true);
        return -1;
    }
    return finish(j, false);
}

static int abort_job(void *ctx)
{
    return finish(ctx, true);
}

static int test_page(const printer_driver_t *d, const printer_io_t *io, int dpi, const char *label)
{
    (void)label;
    job_t *j = begin(d, io, dpi, 0);
    if (!j) return -1;
    int w = d->papers[0].width * dpi / 2540, h = d->papers[0].height * dpi / 2540;
    uint8_t *line = bulk_malloc(w);
    if (!line) { end(j); return -1; }
    int rc = page_begin(j, w, h, 1);
    for (int y = 0; !rc && y < h; y++) {
        memset(line, 255, w);
        // A visible rectangular frame and four grayscale calibration blocks.
        if (y >= 400 && y < 1100) for (int x = 400; x < w - 400; x++) {
            if (y < 410 || y >= 1090 || x < 410 || x >= w - 410) line[x] = 0;
            else if (y >= 500 && y < 1000) line[x] = ((x - 410) * 4 / (w - 820)) * 64;
        }
        rc = page_line(j, y, line);
        if (io->progress && y % 64 == 0) io->progress(io->ctx, y, h);
    }
    if (!rc) rc = page_end(j);
    free(line);
    int final = end(j);
    return rc ? rc : final;
}

static void stats(void *ctx, char *buf, size_t n)
{
    job_t *j = ctx;
    uint64_t send_us = j->send_us;
    if (j->async) {
        pthread_mutex_lock(&j->qlock);
        send_us = j->send_us;
        pthread_mutex_unlock(&j->qlock);
    }
    snprintf(buf, n, "CAPT input=%d dpi bands=%u async=%d compression=%.3f s band-transfer-and-status=%.3f s",
             600/j->scale, j->bands, (int)j->async, j->compress_us/1e6, send_us/1e6);
}

static const printer_paper_t papers[] = {
    {"A4", "iso_a4_210x297mm", 21000, 29700},
    {"Letter", "na_letter_8.5x11in", 21590, 27940},
    {"Legal", "na_legal_8.5x14in", 21590, 35560},
    {"B5", "jis_b5_182x257mm", 18200, 25700},
    {"Executive", "na_executive_7.25x10.5in", 18415, 26670},
    {"A5", "iso_a5_148x210mm", 14800, 21000},
    {"A6", "iso_a6_105x148mm", 10500, 14800},
    {"PRC16K", "prc_16k_146x215mm", 14600, 21500},
    {"EnvDL", "iso_dl_110x220mm", 11000, 22000},
    {"EnvC5", "iso_c5_162x229mm", 16200, 22900},
    {"Env10", "na_number-10_4.125x9.5in", 10478, 24130},
    {"EnvMonarch", "na_monarch_3.875x7.5in", 9843, 19050},
    {"3x5", "na_index-3x5_3x5in", 7620, 12700}
};
#define CANON_CAPT_DRIVER(var, id_, name_, mdl_, pid_, model_ptr_) \
    const printer_driver_t var = { \
        .id = id_, .make_model = name_, \
        .usb_mfg = "Canon", .usb_mdl = mdl_, .usb_vid = 0x04a9, .usb_pid = pid_, \
        .color = false, .scanner = false, .resolutions = {300}, .nresolutions = 1, \
        .papers = papers, .npapers = (int)(sizeof(papers) / sizeof(papers[0])), \
        .margin_left = 500, .margin_right = 450, .margin_top = 400, .margin_bottom = 400, \
        .model = model_ptr_, \
        .job_begin = begin, .page_begin = page_begin, .page_line = page_line, \
        .page_line_repeat = page_line_repeat, .page_end = page_end, .job_end = end, \
        .job_abort = abort_job, .job_stats = stats, .test_page = test_page \
    }

CANON_CAPT_DRIVER(canon_lbp2900_driver, "canon-lbp2900", "Canon LBP2900 (CAPT)", "LBP2900", 0x2676, &capt_model_lbp2900);
// Additional Canon CAPT laser models using upstream captdriver ops tables.
// Experimental until validated on physical printers.
CANON_CAPT_DRIVER(canon_lbp3000_driver, "canon-lbp3000", "Canon LBP3000 (CAPT)", "LBP3000", 0x266a, &capt_model_lbp2900);
CANON_CAPT_DRIVER(canon_lbp3300_driver, "canon-lbp3300", "Canon LBP3300 (CAPT)", "LBP3300", 0x267e, &capt_model_lbp2900);
CANON_CAPT_DRIVER(canon_lbp3010_driver, "canon-lbp3010", "Canon LBP3010 / 3018 / 3050 (CAPT)", "LBP3010/LBP3018/LBP3050", 0x26da, &capt_model_lbp3010);
CANON_CAPT_DRIVER(canon_lbp3100_driver, "canon-lbp3100", "Canon LBP3100 / 3108 / 3150 (CAPT)", "LBP3100/LBP3108/LBP3150", 0x26db, &capt_model_lbp3010);
CANON_CAPT_DRIVER(canon_lbp3310_driver, "canon-lbp3310", "Canon LBP3310 (CAPT)", "LBP3310", 0x26b9, &capt_model_lbp3010);
CANON_CAPT_DRIVER(canon_lbp6000_driver, "canon-lbp6000", "Canon LBP6000 / 6018 (CAPT)", "LBP6000/LBP6018", 0x271a, &capt_model_lbp6000);
CANON_CAPT_DRIVER(canon_lbp6020_driver, "canon-lbp6020", "Canon LBP6020 (CAPT)", "LBP6020", 0x2771, &capt_model_lbp6000);
