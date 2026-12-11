// SPDX-License-Identifier: GPL-3.0-or-later
// Portable USB thermal label and thermal receipt printer drivers:
//   - TSPL / TSPL2 (Xprinter, Gprinter, HPRT, TSC, Rongta, Birch, Gainscha)
//   - Zebra ZPL II (^GFA ASCII-hex graphic field, streaming row-by-row)
//   - Zebra / Eltron EPL2 (GW direct binary graphic, 0 = black, 1 = white)
//   - CPCL (EG expanded hex graphic — Zebra mobile, Bixolon, HPRT, Rongta)
//   - Godex EZPL (Q direct binary graphic, 1 = black, 0 = white)
//   - Brother QL Raster (300 dpi, 90-byte/720-dot head, ESC i a/z/M/d + g/Z + 0x1A)
//   - ESC/POS 80mm (576 dots, GS v 0 + auto-cut) & 58mm (384 dots, GS v 0)
// Experimental until validated on physical printers.
#include "printer_driver.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define THERMAL_DPI_203 203
#define THERMAL_DPI_300 300
#define THERMAL_BAND_ROWS 32
#define BROTHER_QL_BYTES 90 // 720 dots @ 300 dpi

typedef enum {
    THERMAL_TSPL = 1,
    THERMAL_ESCPOS_80 = 2,
    THERMAL_ESCPOS_58 = 3,
    THERMAL_ZPL = 4,
    THERMAL_EPL2 = 5,
    THERMAL_CPCL = 6,
    THERMAL_EZPL = 7,
    THERMAL_BROTHER_QL = 8,
} thermal_kind_t;

typedef struct {
    printer_io_t io;
    thermal_kind_t kind;
    const printer_paper_t *paper;
    int in_dpi;
    int native_dpi;
    int out_w, out_h, stride;
    int src_w, src_h, bpp;
    int next_src_y;
    int out_y;
    int band_y;
    int band_rows;
    int pages;
    bool open, failed;
    uint8_t *band;
    char *hex;
    int pending_blank_bands;
} thermal_job_t;

static const printer_paper_t label_papers[] = {
    {"100x150", "oe_4x6_4x6in", 10000, 15000},     // Shopee / TikTok / A6 shipping label
    {"100x100", "om_100x100_100x100mm", 10000, 10000},
    {"75x100", "om_75x100_75x100mm", 7500, 10000},
    {"80x80", "om_80x80_80x80mm", 8000, 8000},
    {"50x30", "om_50x30_50x30mm", 5000, 3000},
};

static const printer_paper_t brother_ql_papers[] = {
    {"62x100", "om_62x100_62x100mm", 6200, 10000}, // DK-22205 62mm continuous roll (100mm cut)
    {"62x150", "om_62x150_62x150mm", 6200, 15000}, // DK-22205 62mm continuous roll (150mm cut)
    {"62x29", "om_62x29_62x29mm", 6200, 2900},     // DK-11209 / address label
    {"38x90", "om_38x90_38x90mm", 3800, 9000},     // DK-11208 large address label
};

static const printer_paper_t escpos80_papers[] = {
    {"80x200", "om_80x200_80x200mm", 7200, 20000}, // 72 mm printable (576 dots @ 203 dpi)
    {"80x100", "om_80x100_80x100mm", 7200, 10000},
    {"A4", "iso_a4_210x297mm", 21000, 29700},      // auto-scaled to 576 dots width
};

static const printer_paper_t escpos58_papers[] = {
    {"58x200", "om_58x200_58x200mm", 4800, 20000}, // 48 mm printable (384 dots @ 203 dpi)
    {"58x100", "om_58x100_58x100mm", 4800, 10000},
    {"A4", "iso_a4_210x297mm", 21000, 29700},      // auto-scaled to 384 dots width
};

static const thermal_kind_t k_tspl = THERMAL_TSPL;
static const thermal_kind_t k_zpl = THERMAL_ZPL;
static const thermal_kind_t k_epl2 = THERMAL_EPL2;
static const thermal_kind_t k_cpcl = THERMAL_CPCL;
static const thermal_kind_t k_ezpl = THERMAL_EZPL;
static const thermal_kind_t k_brother_ql = THERMAL_BROTHER_QL;
static const thermal_kind_t k_escpos80 = THERMAL_ESCPOS_80;
static const thermal_kind_t k_escpos58 = THERMAL_ESCPOS_58;

static bool is_zero_black(thermal_kind_t k)
{
    // TSPL BITMAP and EPL2 GW both use 0 = black dot, 1 = white.
    return k == THERMAL_TSPL || k == THERMAL_EPL2;
}

static bool uses_band_buffer(thermal_kind_t k)
{
    return k == THERMAL_TSPL || k == THERMAL_ESCPOS_80 || k == THERMAL_ESCPOS_58;
}

static int put(thermal_job_t *j, const void *data, size_t len)
{
    if (j->failed)
        return -1;
    if (j->io.write(j->io.ctx, data, len) < 0)
        j->failed = true;
    return j->failed ? -1 : 0;
}

static int emit(thermal_job_t *j, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof(buf)) {
        j->failed = true;
        return -1;
    }
    return put(j, buf, (size_t)n);
}

static void bytes_to_hex(char *out, const uint8_t *in, int n)
{
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < n; i++) {
        out[i * 2] = hex[in[i] >> 4];
        out[i * 2 + 1] = hex[in[i] & 0x0F];
    }
}

static bool is_all_byte(const uint8_t *p, size_t n, uint8_t val)
{
    for (size_t i = 0; i < n; i++)
        if (p[i] != val)
            return false;
    return true;
}

static int flush_band(thermal_job_t *j)
{
    if (!uses_band_buffer(j->kind) || j->band_rows <= 0 || j->failed)
        return j->failed ? -1 : 0;

    size_t total = (size_t)j->stride * (size_t)j->band_rows;
    if (j->kind == THERMAL_TSPL) {
        if (!is_all_byte(j->band, total, 0xFF)) {
            emit(j, "BITMAP 0,%d,%d,%d,0,", j->band_y, j->stride, j->band_rows);
            put(j, j->band, total);
            put(j, "\r\n", 2);
        }
        memset(j->band, 0xFF, (size_t)j->stride * THERMAL_BAND_ROWS);
    } else {
        // ESC/POS GS v 0: skip trailing blank bands to save thermal receipt roll paper,
        // emit intermediate blank bands only if more ink follows later on the page.
        if (is_all_byte(j->band, total, 0x00)) {
            j->pending_blank_bands += j->band_rows;
        } else {
            while (j->pending_blank_bands > 0 && !j->failed) {
                int skip = j->pending_blank_bands > 240 ? 240 : j->pending_blank_bands;
                uint8_t feed[3] = {0x1B, 0x4A, (uint8_t)skip}; // ESC J n: feed n dots
                put(j, feed, sizeof(feed));
                j->pending_blank_bands -= skip;
            }
            uint8_t hdr[8] = {
                0x1D, 0x76, 0x30, 0x00,
                (uint8_t)(j->stride & 0xFF), (uint8_t)((j->stride >> 8) & 0xFF),
                (uint8_t)(j->band_rows & 0xFF), (uint8_t)((j->band_rows >> 8) & 0xFF),
            };
            put(j, hdr, sizeof(hdr));
            put(j, j->band, total);
        }
        memset(j->band, 0x00, (size_t)j->stride * THERMAL_BAND_ROWS);
    }

    j->band_y += j->band_rows;
    j->band_rows = 0;
    return j->failed ? -1 : 0;
}

static void *begin(const printer_driver_t *d, const printer_io_t *io, int dpi, int paper)
{
    if (!d || !io || !io->write || (dpi != 203 && dpi != 300) || paper < 0 || paper >= d->npapers)
        return NULL;
    thermal_job_t *j = calloc(1, sizeof(*j));
    if (!j)
        return NULL;
    j->io = *io;
    j->kind = *(const thermal_kind_t *)d->model;
    j->paper = &d->papers[paper];
    j->in_dpi = dpi;
    j->native_dpi = (j->kind == THERMAL_BROTHER_QL) ? THERMAL_DPI_300 : THERMAL_DPI_203;

    if (j->kind == THERMAL_ESCPOS_80) {
        j->out_w = 576;
        j->stride = 72;
    } else if (j->kind == THERMAL_ESCPOS_58) {
        j->out_w = 384;
        j->stride = 48;
    } else if (j->kind == THERMAL_BROTHER_QL) {
        // Brother QL 300 dpi printhead is always 90 bytes (720 dots) wide;
        // printable dots for the selected roll width are centered/placed inside it.
        j->out_w = (j->paper->width * THERMAL_DPI_300 / 2540) & ~7;
        if (j->out_w > BROTHER_QL_BYTES * 8)
            j->out_w = BROTHER_QL_BYTES * 8;
        if (j->out_w < 64)
            j->out_w = 64;
        j->stride = BROTHER_QL_BYTES;
    } else {
        j->out_w = (j->paper->width * THERMAL_DPI_203 / 2540 + 7) & ~7;
        if (j->out_w < 64)
            j->out_w = 64;
        if (j->out_w > 832)
            j->out_w = 832; // max 104 mm 4-inch thermal printhead
        j->stride = j->out_w / 8;
    }

    int alloc_rows = uses_band_buffer(j->kind) ? THERMAL_BAND_ROWS : 1;
    j->band = malloc((size_t)j->stride * (size_t)alloc_rows);
    if (j->kind == THERMAL_ZPL || j->kind == THERMAL_CPCL)
        j->hex = malloc((size_t)j->stride * 2 + 1);
    if (!j->band || ((j->kind == THERMAL_ZPL || j->kind == THERMAL_CPCL) && !j->hex)) {
        free(j->band);
        free(j->hex);
        free(j);
        return NULL;
    }

    if (j->kind == THERMAL_ESCPOS_80 || j->kind == THERMAL_ESCPOS_58) {
        const uint8_t init_cmd[2] = {0x1B, 0x40}; // ESC @ initialize
        put(j, init_cmd, sizeof(init_cmd));
    } else if (j->kind == THERMAL_BROTHER_QL) {
        // Brother QL raster initialization: 200 NUL invalidate bytes + ESC @ + ESC i a 01
        uint8_t zeros[200];
        memset(zeros, 0, sizeof(zeros));
        put(j, zeros, sizeof(zeros));
        const uint8_t ql_init[6] = {0x1B, 0x40, 0x1B, 0x69, 0x61, 0x01};
        put(j, ql_init, sizeof(ql_init));
    }

    if (j->failed) {
        free(j->band);
        free(j->hex);
        free(j);
        return NULL;
    }
    return j;
}

static int page_begin(void *ctx, int src_w, int src_h, int bpp)
{
    thermal_job_t *j = ctx;
    if (j->open || j->failed || src_w <= 0 || src_h <= 0 || (bpp != 1 && bpp != 3))
        return -1;
    j->src_w = src_w;
    j->src_h = src_h;
    j->bpp = bpp;
    j->next_src_y = 0;
    j->out_y = 0;
    j->band_y = 0;
    j->band_rows = 0;
    j->pending_blank_bands = 0;
    j->open = true;

    if (j->kind == THERMAL_ESCPOS_80 || j->kind == THERMAL_ESCPOS_58) {
        j->out_h = (int)((int64_t)src_h * j->out_w / src_w);
        if (j->out_h < 1)
            j->out_h = 1;
        if (j->out_h > 4800)
            j->out_h = 4800; // cap ~60 cm per receipt page
        memset(j->band, 0x00, (size_t)j->stride * THERMAL_BAND_ROWS);
        return j->failed ? -1 : 0;
    }

    j->out_h = j->paper->height * j->native_dpi / 2540;
    if (j->out_h < 16)
        j->out_h = 16;
    unsigned total_bytes = (unsigned)j->stride * (unsigned)j->out_h;

    switch (j->kind) {
    case THERMAL_TSPL:
        memset(j->band, 0xFF, (size_t)j->stride * THERMAL_BAND_ROWS);
        emit(j, "SIZE %d mm,%d mm\r\nGAP 2 mm,0 mm\r\nDIRECTION 1\r\nCLS\r\n",
             j->paper->width / 100, j->paper->height / 100);
        break;
    case THERMAL_ZPL:
        // ZPL II: ^GFA,<binary_bytes>,<graphic_field_bytes>,<bytes_per_row>,<ASCII_HEX>
        emit(j, "^XA^PW%d^LL%d^LH0,0^FO0,0^GFA,%u,%u,%d,",
             j->out_w, j->out_h, total_bytes, total_bytes, j->stride);
        break;
    case THERMAL_EPL2:
        // EPL2: clear buffer, set width/length+gap, then GW direct binary (0 = black, 1 = white)
        emit(j, "\nN\nq%d\nQ%d,16\nGW0,0,%d,%d,", j->out_w, j->out_h, j->stride, j->out_h);
        break;
    case THERMAL_CPCL:
        // CPCL: ! offset hres vres height copies, PW width, EG bytes_wide rows x y HEX
        emit(j, "! 0 200 200 %d 1\r\nPW %d\r\nEG %d %d 0 0 ",
             j->out_h, j->out_w, j->stride, j->out_h);
        break;
    case THERMAL_EZPL:
        // Godex EZPL: label height/gap, width, darkness, copies, speed, start, Q binary (1 = black)
        emit(j, "^Q%d,2\r\n^W%d\r\n^H8\r\n^P1\r\n^S2\r\n^L\r\nQ0,0,%d,%d\r\n",
             j->paper->height / 100, j->paper->width / 100, j->stride, j->out_h);
        break;
    case THERMAL_BROTHER_QL: {
        // ESC i z: 10-byte print information (continuous tape mode, 300 dpi, LE32 line count)
        uint8_t width_mm = (uint8_t)(j->paper->width / 100);
        uint32_t lines = (uint32_t)j->out_h;
        uint8_t iz[13] = {
            0x1B, 0x69, 0x7A,
            0x86,                         // valid: media type + width + recovery
            0x0A,                         // continuous length tape
            width_mm,                     // media width in mm (e.g. 62)
            0x00,                         // length 0 for continuous roll
            (uint8_t)(lines & 0xFF),
            (uint8_t)((lines >> 8) & 0xFF),
            (uint8_t)((lines >> 16) & 0xFF),
            (uint8_t)((lines >> 24) & 0xFF),
            (uint8_t)(j->pages == 0 ? 0x00 : 0x01), // 0 = first page, 1 = subsequent
            0x00,
        };
        put(j, iz, sizeof(iz));
        // ESC i M 0x40 (auto-cut), ESC i K 0x08 (cut at end), ESC i d 35 0 (35 dots margin), M 00 (uncompressed)
        const uint8_t modes[] = {
            0x1B, 0x69, 0x4D, 0x40,
            0x1B, 0x69, 0x4B, 0x08,
            0x1B, 0x69, 0x64, 0x23, 0x00,
            0x4D, 0x00,
        };
        put(j, modes, sizeof(modes));
        break;
    }
    default:
        j->failed = true;
        break;
    }
    return j->failed ? -1 : 0;
}

static int emit_scaled_row(thermal_job_t *j, const uint8_t *px)
{
    static const uint8_t bayer[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5},
    };
    bool zero_black = is_zero_black(j->kind);
    uint8_t *dst = uses_band_buffer(j->kind)
                       ? j->band + (size_t)j->band_rows * (size_t)j->stride
                       : j->band;
    memset(dst, zero_black ? 0xFF : 0x00, (size_t)j->stride);

    int bit_offset = 0;
    if (j->kind == THERMAL_BROTHER_QL) {
        // Center narrower media inside the 720-dot (90-byte) printhead.
        bit_offset = (BROTHER_QL_BYTES * 8 - j->out_w) / 2;
    }

    if (px) {
        const uint8_t *brow = bayer[j->out_y & 3];
        for (int x = 0; x < j->out_w; x++) {
            int sx = (int)((int64_t)x * j->src_w / j->out_w);
            if (sx >= j->src_w)
                sx = j->src_w - 1;
            int off = sx * j->bpp;
            unsigned g = j->bpp == 1
                             ? px[off]
                             : (77u * px[off] + 150u * px[off + 1] + 29u * px[off + 2]) >> 8;
            bool black = g < (unsigned)brow[x & 3] * 16u + 8u;
            if (black) {
                int dx = x + bit_offset;
                uint8_t bit = (uint8_t)(0x80 >> (dx & 7));
                if (zero_black)
                    dst[dx >> 3] &= (uint8_t)~bit;
                else
                    dst[dx >> 3] |= bit;
            }
        }
    }

    j->out_y++;
    if (uses_band_buffer(j->kind)) {
        j->band_rows++;
        if (j->band_rows >= THERMAL_BAND_ROWS)
            return flush_band(j);
        return 0;
    }

    // Streaming row-by-row protocols (zero full-page buffer required).
    switch (j->kind) {
    case THERMAL_ZPL:
    case THERMAL_CPCL:
        bytes_to_hex(j->hex, dst, j->stride);
        return put(j, j->hex, (size_t)j->stride * 2);
    case THERMAL_EPL2:
    case THERMAL_EZPL:
        return put(j, dst, (size_t)j->stride);
    case THERMAL_BROTHER_QL:
        if (is_all_byte(dst, BROTHER_QL_BYTES, 0x00)) {
            const uint8_t zero_line = 0x5A; // 'Z': zero raster line
            return put(j, &zero_line, 1);
        } else {
            const uint8_t hdr[3] = {0x67, 0x00, BROTHER_QL_BYTES}; // 'g' uncompressed 90 bytes
            if (put(j, hdr, sizeof(hdr)) < 0)
                return -1;
            return put(j, dst, BROTHER_QL_BYTES);
        }
    default:
        return -1;
    }
}

static int page_line(void *ctx, int y, const uint8_t *px)
{
    thermal_job_t *j = ctx;
    if (!j->open || j->failed || y != j->next_src_y || y >= j->src_h)
        return -1;
    j->next_src_y++;
    int target_end = (int)((int64_t)(y + 1) * j->out_h / j->src_h);
    while (j->out_y < target_end && j->out_y < j->out_h) {
        if (emit_scaled_row(j, px) < 0)
            return -1;
    }
    return 0;
}

static int page_end(void *ctx)
{
    thermal_job_t *j = ctx;
    if (!j->open || j->failed || j->next_src_y != j->src_h)
        return -1;
    // Pad any rounding-shortfall trailing rows so declared height matches bytes sent.
    while (j->out_y < j->out_h && !j->failed) {
        if (emit_scaled_row(j, NULL) < 0)
            return -1;
    }
    if (flush_band(j) < 0)
        return -1;

    switch (j->kind) {
    case THERMAL_TSPL:
        emit(j, "PRINT 1,1\r\n");
        break;
    case THERMAL_ZPL:
        emit(j, "^FS^PQ1^XZ\r\n");
        break;
    case THERMAL_EPL2:
        emit(j, "\nP1\n");
        break;
    case THERMAL_CPCL:
        emit(j, "\r\nFORM\r\nPRINT\r\n");
        break;
    case THERMAL_EZPL:
        emit(j, "\r\nE\r\n");
        break;
    case THERMAL_BROTHER_QL: {
        const uint8_t print_cmd = 0x1A; // Ctrl+Z: print with feeding & auto-cut
        put(j, &print_cmd, 1);
        break;
    }
    case THERMAL_ESCPOS_80: {
        const uint8_t feed[3] = {0x1B, 0x64, 0x04};       // ESC d 4: feed 4 lines
        const uint8_t cut[4] = {0x1D, 0x56, 0x42, 0x00};  // GS V 66 0: partial cut
        put(j, feed, sizeof(feed));
        put(j, cut, sizeof(cut));
        break;
    }
    case THERMAL_ESCPOS_58: {
        const uint8_t feed[3] = {0x1B, 0x64, 0x04};
        put(j, feed, sizeof(feed));
        break;
    }
    }
    j->pages++;
    j->open = false;
    return j->failed ? -1 : 0;
}

static int job_end(void *ctx)
{
    thermal_job_t *j = ctx;
    int r = j->failed || j->open ? -1 : 0;
    if (!r && j->io.flush && j->io.flush(j->io.ctx) < 0)
        r = -1;
    free(j->band);
    free(j->hex);
    free(j);
    return r;
}

static int test_page(const printer_driver_t *d, const printer_io_t *io, int dpi, const char *label)
{
    (void)label;
    thermal_job_t *j = begin(d, io, dpi, 0);
    if (!j)
        return -1;
    int w = j->out_w;
    int h = (j->kind == THERMAL_ESCPOS_80 || j->kind == THERMAL_ESCPOS_58)
                ? 320
                : (j->paper->height * j->native_dpi / 2540);
    uint8_t *row = malloc((size_t)w);
    if (!row) {
        j->failed = true;
        return job_end(j);
    }
    int rc = page_begin(j, w, h, 1);
    for (int y = 0; !rc && y < h; y++) {
        memset(row, 255, (size_t)w);
        if (y >= 16 && y < h - 16) {
            for (int x = 16; x < w - 16; x++) {
                if (y < 22 || y >= h - 22 || x < 22 || x >= w - 22)
                    row[x] = 0;
                else if (y >= 60 && y < 140 && ((x - 22) / 16) % 2 == 0)
                    row[x] = 0;
            }
        }
        rc = page_line(j, y, row);
        if (io->progress && !(y % 64))
            io->progress(io->ctx, y, h);
    }
    free(row);
    if (!rc)
        rc = page_end(j);
    int fin = job_end(j);
    return rc ? rc : fin;
}

#define THERMAL_DRIVER(var, id_, name_, mfg_, mdl_, papers_, margin_, kind_ptr_) \
    const printer_driver_t var = { \
        .id = id_, .make_model = name_, .usb_mfg = mfg_, .usb_mdl = mdl_, \
        .color = false, .scanner = false, .resolutions = {300}, .nresolutions = 1, \
        .papers = papers_, .npapers = (int)(sizeof(papers_) / sizeof((papers_)[0])), \
        .margin_left = margin_, .margin_right = margin_, \
        .margin_top = margin_, .margin_bottom = margin_, \
        .model = kind_ptr_, \
        .job_begin = begin, .page_begin = page_begin, .page_line = page_line, \
        .page_end = page_end, .job_end = job_end, .test_page = test_page, \
    }

THERMAL_DRIVER(thermal_tspl_driver, "thermal-tspl", "TSPL2 Thermal Label (203 dpi)",
               "Generic", "TSPL Label", label_papers, 200, &k_tspl);
THERMAL_DRIVER(thermal_zpl_driver, "thermal-zpl", "Zebra ZPL II Label (203 dpi)",
               "Zebra", "ZPL II Label", label_papers, 200, &k_zpl);
THERMAL_DRIVER(thermal_epl2_driver, "thermal-epl2", "Zebra / Eltron EPL2 Label (203 dpi)",
               "Zebra", "EPL2 Label", label_papers, 200, &k_epl2);
THERMAL_DRIVER(thermal_cpcl_driver, "thermal-cpcl", "CPCL Mobile / Label (203 dpi)",
               "Generic", "CPCL Label", label_papers, 200, &k_cpcl);
THERMAL_DRIVER(thermal_ezpl_driver, "thermal-ezpl", "Godex EZPL Label (203 dpi)",
               "Godex", "EZPL Label", label_papers, 200, &k_ezpl);
THERMAL_DRIVER(thermal_brother_ql_driver, "thermal-brother-ql", "Brother QL Label (300 dpi)",
               "Brother", "QL-700", brother_ql_papers, 200, &k_brother_ql);
THERMAL_DRIVER(thermal_escpos_80_driver, "thermal-escpos-80", "ESC/POS 80mm Receipt (203 dpi)",
               "Generic", "ESC/POS 80mm", escpos80_papers, 100, &k_escpos80);
THERMAL_DRIVER(thermal_escpos_58_driver, "thermal-escpos-58", "ESC/POS 58mm Receipt (203 dpi)",
               "Generic", "ESC/POS 58mm", escpos58_papers, 100, &k_escpos58);
