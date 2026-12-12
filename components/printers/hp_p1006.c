// SPDX-License-Identifier: GPL-3.0-or-later
// XQX & ZjStream framing adapted from Rick Richardson's foo2xqx / foo2zjs (GPL-2.0-or-later).
// Supports HP XQX (P1005/P1006/P1007/P1008/P1505/M1005/M1120, 600 dpi 2bpp, requires .dl)
// and HP Pro ZjStream (P1102/P1102w/P1566/P1606dn/M1132/M1212nf/M12a, 600 dpi 1bpp, flash firmware).
#include "printer_driver.h"
#include "mono_raster.h"
#include "hp_p1006_expand.h"
#include <time.h>
#include <stdio.h>
#include "jbig.h"
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <stdint.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
void hp_jbig_checkpoint(void) {
#ifdef ESP_PLATFORM
    vTaskDelay(1);
#endif
}

typedef union alloc_node {
    struct { union alloc_node *prev,*next; size_t size; } a;
    max_align_t align;
} alloc_node;
static _Thread_local alloc_node *allocs;
static _Thread_local jmp_buf *oom;
void hp_jbig_oom(void) {
#ifdef ESP_PLATFORM
    ESP_LOGE("hp_p1006","JBIG allocation failed: aborting this print job");
#endif
    if (oom) longjmp(*oom,1);
    abort();
}
void *hp_jbig_malloc(size_t n) {
    if (n>SIZE_MAX-sizeof(alloc_node)) return NULL;
#ifdef ESP_PLATFORM
    // JBIG's many small blocks must not consume scarce internal Wi-Fi/USB RAM.
    alloc_node *a=heap_caps_malloc(sizeof(*a)+n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    alloc_node *a=malloc(sizeof(*a)+n);
#endif
    if (!a) return NULL;
    a->a.prev=NULL; a->a.next=allocs; a->a.size=n;
    if (allocs) allocs->a.prev=a;
    allocs=a; return a+1;
}
void hp_jbig_free(void *p) {
    if (!p) return;
    alloc_node *a=(alloc_node *)p-1;
    if (a->a.prev) a->a.prev->a.next=a->a.next; else allocs=a->a.next;
    if (a->a.next) a->a.next->a.prev=a->a.prev;
    free(a);
}
void *hp_jbig_realloc(void *p,size_t n) {
    if (!p) return hp_jbig_malloc(n);
    alloc_node *a=(alloc_node *)p-1; void *q=hp_jbig_malloc(n);
    if (!q) return NULL;
    memcpy(q,p,n<a->a.size?n:a->a.size); hp_jbig_free(p); return q;
}

typedef struct {
    printer_io_t io;
    int paper, scale_shift, width, height, stride, wire_stride, src_w, src_h, bpp, y;
    unsigned ink_pixels;
    unsigned char *raw, *chunk, *expanded;
    size_t used;
    unsigned char bih[20];
    bool first, header, failed, open, p1006, zjs;
    uint64_t expand_us, encode_us;
} hp_job;
// P1006's native mode is 2 bits/pixel at 600 video pixels/inch. Keep
// the 600-dpi one-bit image in PSRAM and expand just one JBIG stripe, including
// its two predecessor rows, instead of allocating an 8+ MB two-bit page.
#define HP_STRIPE_ROWS 128
static _Thread_local hp_job *encoding_job;
static uint64_t hp_now_us(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000+(uint64_t)t.tv_nsec/1000;
}
unsigned char *hp_jbig_stripe(unsigned long y,unsigned long rows,unsigned long width,int layer,int plane)
{
    hp_job *j=encoding_job;
    if (!j) return NULL;
    if (layer || plane || rows!=HP_STRIPE_ROWS || width!=(unsigned)j->wire_stride*8) hp_jbig_oom();
    uint64_t started = j->p1006 ? hp_now_us() : 0;
    memset(j->expanded,0,(HP_STRIPE_ROWS+2)*j->wire_stride);
    for (int r=0;r<HP_STRIPE_ROWS+2;r++) {
        long sy=(long)y+r-2;
        if (sy<0 || sy>=j->height) continue;
        const unsigned char *in=j->raw+(size_t)sy*j->stride;
        unsigned char *out=j->expanded+(size_t)r*j->wire_stride;
        if (j->p1006)
            hp_p1006_expand_row(out,in,(unsigned)j->width);
        else
            for (int x=0;x<j->width;x++) if(in[x>>3] & (0x80>>(x&7)))
                out[x>>2] |= 0xc0>>((x&3)*2); // P1008 retains its original path
    }
    if (j->p1006) j->expand_us += hp_now_us()-started;
    return j->expanded+2*j->wire_stride;
}
static int put(hp_job *j, const void *p, size_t n) {
    if (j->failed) return -1;
    if (j->io.write(j->io.ctx, p, n) < 0) j->failed = true;
    return j->failed ? -1 : 0;
}
static void u32(hp_job *j, unsigned v) {
    unsigned char b[] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v};
    put(j,b,4);
}
static void rec(hp_job *j, unsigned type, unsigned n) { u32(j,type); u32(j,n); }
static void item(hp_job *j, unsigned type, unsigned v) { u32(j,type); u32(j,4); u32(j,v); }
#ifndef PRINTSERVER_PROFILE_HP_P1008
static const int hp_proto_zjs = 1;
static void u16(hp_job *j, unsigned v) {
    unsigned char b[] = {(unsigned char)(v >> 8), (unsigned char)v};
    put(j, b, 2);
}
static void zjs_chunk(hp_job *j, unsigned type, unsigned rsvd, unsigned items, unsigned payload) {
    u32(j, 16u + payload);
    u32(j, type);
    u32(j, items);
    u16(j, rsvd);
    u16(j, 0x5a5au);
}
static void zjs_item(hp_job *j, unsigned item_id, unsigned val) {
    u32(j, 12u);
    u16(j, item_id);
    unsigned char tp[] = {1, 0};
    put(j, tp, 2);
    u32(j, val);
}
#endif
static void block(hp_job *j) {
    if (!j->used || j->failed) return;
#ifndef PRINTSERVER_PROFILE_HP_P1008
    if (j->zjs) {
        size_t pad = (4u - (j->used & 3u)) & 3u;
        zjs_chunk(j, 5u, 0u, 0u, (unsigned)(j->used + pad));
        put(j, j->chunk, j->used);
        if (pad) {
            static const unsigned char zero[3] = {0, 0, 0};
            put(j, zero, pad);
        }
        j->first = false;
        j->used = 0;
        if (j->io.progress) j->io.progress(j->io.ctx, j->height, j->height);
        return;
    }
#endif
    rec(j,5,4); item(j,0x80000000,j->first ? 64 : 48); item(j,0x40000000,0);
    if (j->first) { u32(j,0x40000002); u32(j,20); put(j,j->bih,20); }
    else item(j,0x40000003,1);
    item(j,0x80000001,0xdeadbeef);
    rec(j,7,j->used); put(j,j->chunk,j->used); rec(j,6,0);
    j->first = false; j->used = 0;
    if (j->io.progress) j->io.progress(j->io.ctx,j->height,j->height);
}
static void encoded(unsigned char *p, size_t n, void *ctx) {
    hp_job *j = ctx;
    if (!j->header) {
        if (n != 20) { j->failed = true; return; }
        memcpy(j->bih,p,20); j->header = true;
#ifndef PRINTSERVER_PROFILE_HP_P1008
        if (j->zjs) {
            zjs_chunk(j, 4u, 0u, 0u, 20u);
            put(j, j->bih, 20);
        }
#endif
        return;
    }
    while (n && !j->failed) {
        size_t a = n < 65536-j->used ? n : 65536-j->used;
        memcpy(j->chunk+j->used,p,a); j->used+=a; p+=a; n-=a;
        if (j->used==65536) block(j);
    }
}
static const printer_paper_t papers[] = {
    {"A4","iso_a4_210x297mm",21000,29700}, {"Letter","na_letter_8.5x11in",21590,27940},
    {"A5","iso_a5_148x210mm",14800,21000}, {"A6","iso_a6_105x148mm",10500,14800}
};
#ifndef PRINTSERVER_PROFILE_HP_P1008
static const printer_paper_t zjs_papers[] = {
    {"A4", "iso_a4_210x297mm", 21000, 29700},
    {"Letter", "na_letter_8.5x11in", 21590, 27940},
    {"Legal", "na_legal_8.5x14in", 21590, 35560},
    {"B5", "jis_b5_182x257mm", 18200, 25700},
    {"Executive", "na_executive_7.25x10.5in", 18415, 26670},
    {"A5", "iso_a5_148x210mm", 14800, 21000},
    {"A6", "iso_a6_105x148mm", 10500, 14800},
    {"EnvDL", "iso_dl_110x220mm", 11000, 22000},
    {"EnvC5", "iso_c5_162x229mm", 16200, 22900},
    {"Env10", "na_number-10_4.125x9.5in", 10478, 24130},
    {"EnvMonarch", "na_monarch_3.875x7.5in", 9843, 19050},
};
static const unsigned zjs_paper_codes[] = {9, 1, 5, 13, 7, 11, 70, 27, 28, 20, 37};
static const unsigned zjs_media_codes[] = {1, 1, 1, 1, 1, 1, 1, 267, 267, 267, 267};
#endif
static void *begin(const printer_driver_t *d, const printer_io_t *io, int dpi, int paper) {
    bool valid_dpi = dpi == 600;
#if defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_HP_P1008)
    valid_dpi = valid_dpi || dpi == 300;
#endif
    if (!io || !io->write || !valid_dpi || paper<0 || paper>=d->npapers) return NULL;
    hp_job *j=calloc(1,sizeof(*j)); if (!j) return NULL;
    j->io=*io; j->paper=paper; j->p1006=strcmp(d->id,"hp-p1008")!=0;
#ifndef PRINTSERVER_PROFILE_HP_P1008
    j->zjs = d->model == &hp_proto_zjs;
#endif
    j->scale_shift = dpi == 300;
    // foo2xqx and foo2zjs -z2 both clip 96 dots (4.064 mm) at each edge at 600 dpi.
    const printer_paper_t *paper_def = &d->papers[paper];
    j->width=paper_def->width*600/2540-192;
    j->height=paper_def->height*600/2540-192;
    j->stride=((j->width+127)&~127)/8;
    j->wire_stride=j->zjs ? j->stride : ((j->width*2+127)&~127)/8;
    j->raw=calloc(j->height,j->stride); j->chunk=malloc(65536);
    j->expanded=j->zjs ? NULL : malloc((HP_STRIPE_ROWS+2)*j->wire_stride);
    if (!j->raw || !j->chunk || (!j->zjs && !j->expanded)) { free(j->raw); free(j->chunk); free(j->expanded); free(j); return NULL; }
    static const char pre[]="\033%-12345X@PJL JOB\n@PJL SET JAMRECOVERY=OFF\n@PJL SET DENSITY=3\n@PJL SET ECONOMODE=OFF\n@PJL SET RET=MEDIUM\n@PJL INFO STATUS\n@PJL USTATUS DEVICE = ON\n@PJL USTATUS JOB = ON\n@PJL USTATUS PAGE = ON\n@PJL USTATUS TIMED = 30\n@PJL SET JOBATTR=\"JobAttr4=20261212000000\"";
    put(j,pre,sizeof(pre)); // includes required NUL before universal exit
#ifndef PRINTSERVER_PROFILE_HP_P1008
    if (j->zjs) {
        const char magic[]="\033%-12345XJZJZ"; put(j,magic,sizeof(magic)-1);
        zjs_chunk(j, 0u, 24u, 2u, 24u); // ZJT_START_DOC (MODEL_HP_PRO simplex)
        zjs_item(j, 1u, 0u);            // ZJI_DMCOLLATE = 0
        zjs_item(j, 2u, 1u);            // ZJI_DMDUPLEX = DMDUPLEX_OFF
    } else
#endif
    {
        const char magic[]="\033%-12345X,XQX"; put(j,magic,sizeof(magic)-1);
        rec(j,1,7); item(j,0x80000000,84); item(j,0x10000005,1); item(j,0x10000001,0);
        item(j,0x10000002,0); item(j,0x10000000,0); item(j,0x10000003,1); item(j,0x80000001,0xdeadbeef);
    }
    if (j->failed) { free(j->raw); free(j->chunk); free(j->expanded); free(j); return NULL; }
    return j;
}
static int page_begin(void *ctx,int w,int h,int bpp) {
    hp_job *j=ctx;
    if (j->failed || j->open || w<=0 || h<=0 || w>5200 || h>8600 || (bpp!=1 && bpp!=3)) return -1;
    j->src_w=w; j->src_h=h; j->bpp=bpp; j->y=0; j->open=true; j->ink_pixels=0;
    memset(j->raw,0,(size_t)j->stride*j->height); return 0;
}
#if defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_HP_P1008)
// At 300 dpi four input pixels fill one byte on each of two output rows.
// Read each source pixel once and keep the same four dither phases as mono_pack.
static inline unsigned pack_300_pair(uint8_t *top, uint8_t *bottom, const uint8_t *src,
                                     int width, int row, int bpp)
{
    static const uint8_t matrix[4][4] = {
        {8,136,40,168}, {200,72,232,104}, {56,184,24,152}, {248,120,216,88}
    };
    const uint8_t *a = matrix[row & 3], *b = matrix[(row + 1) & 3];
    unsigned ink = 0;
    for (int x = 0; x < width; x += 8) {
        unsigned upper = 0, lower = 0;
        if (bpp == 1) {
            // White text-page margins need no comparisons or bit packing.
            uint32_t pixels;
            memcpy(&pixels, src, sizeof(pixels));
            if (pixels == UINT32_MAX) {
                *top++ = 0;
                *bottom++ = 0;
                src += 4;
                continue;
            }
        }
        for (unsigned k = 0; k < 4; ++k, src += bpp) {
            unsigned gray = bpp == 1 ? src[0] : (77u * src[0] + 150u * src[1] + 29u * src[2]) >> 8;
            unsigned a0 = gray < a[(k & 1) * 2], a1 = gray < a[(k & 1) * 2 + 1];
            unsigned b0 = gray < b[(k & 1) * 2], b1 = gray < b[(k & 1) * 2 + 1];
            upper = (upper << 2) | (a0 << 1) | a1;
            lower = (lower << 2) | (b0 << 1) | b1;
            ink += a0 + a1 + b0 + b1;
        }
        *top++ = (uint8_t)upper;
        *bottom++ = (uint8_t)lower;
    }
    return ink;
}
#endif

static int line(void *ctx,int y,const uint8_t *p) {
    hp_job *j=ctx;
    if (!j->open || j->failed || y!=j->y || y>=j->src_h) return -1;
    j->y++;
    int row = (y << j->scale_shift) - 96;
    int rows = 1 << j->scale_shift;
#if defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_HP_P1008)
    if (p && j->p1006 && rows == 2 && row >= 0 && row + 1 < j->height &&
        j->width % 8 == 0 && j->src_w * 2 >= j->width + 96) {
        uint8_t *top = j->raw + (size_t)row * j->stride;
        if (j->bpp == 1)
            j->ink_pixels += pack_300_pair(top, top + j->stride, p + 48, j->width, row, 1);
        else
            j->ink_pixels += pack_300_pair(top, top + j->stride, p + 48 * 3, j->width, row, 3);
        return 0;
    }
#endif
    for (int offset = 0; p && offset < rows; ++offset) {
        int target = row + offset;
        if (target < 0 || target >= j->height)
            continue;
        unsigned char *out = j->raw + (size_t)target * j->stride;
        j->ink_pixels += mono_pack(out, j->width, p, j->src_w, j->bpp,
                                   96, j->scale_shift, target);
    }
    return 0;
}
static int page_end(void *ctx) {
    hp_job *j=ctx;
    if (!j->open || j->y!=j->src_h || j->failed) return -1;
#ifdef ESP_PLATFORM
    ESP_LOGI("hp_p1006","raster %dx%d source=%dx%d bpp=%d ink_pixels=%u; wire=%s",
        j->width,j->height,j->src_w,j->src_h,j->bpp,j->ink_pixels,
        j->zjs ? "600x600/1bpp (ZjStream)" : "1200x600/2bpp (XQX)");
#endif
#ifndef PRINTSERVER_PROFILE_HP_P1008
    if (j->zjs) {
        // foo2zjs -z2 -P -L0 (MODEL_HP_PRO, simplex 600x600 dpi 1bpp)
        zjs_chunk(j, 2u, 156u, 13u, 156u); // ZJT_START_PAGE (13 * 12 = 156)
        zjs_item(j, 17u, (unsigned)j->width);   // ZJI_VIDEO_X
        zjs_item(j, 18u, (unsigned)j->height);  // ZJI_VIDEO_Y
        zjs_item(j, 16u, 1u);                   // ZJI_VIDEO_BPP = 1
        zjs_item(j, 12u, (unsigned)j->width);   // ZJI_RASTER_X
        zjs_item(j, 13u, (unsigned)j->height);  // ZJI_RASTER_Y
        zjs_item(j, 7u, 1u);                    // ZJI_NBIE = 1
        zjs_item(j, 8u, 600u);                  // ZJI_RESOLUTION_X
        zjs_item(j, 9u, 600u);                  // ZJI_RESOLUTION_Y
        zjs_item(j, 22u, 1u);                   // ZJI_RET = 1
        zjs_item(j, 5u, 7u);                    // ZJI_DMDEFAULTSOURCE = DMBIN_AUTO
        zjs_item(j, 4u, 1u);                    // ZJI_DMCOPIES = 1
        zjs_item(j, 3u, zjs_paper_codes[j->paper]); // ZJI_DMPAPER
        zjs_item(j, 6u, zjs_media_codes[j->paper]); // ZJI_DMMEDIATYPE
    } else
#endif
    {
        rec(j,3,15); item(j,0x80000000,180); item(j,0x20000005,1); item(j,0x20000006,7);
        item(j,0x20000000,1); item(j,0x20000007,1); item(j,0x20000008,600); item(j,0x20000009,600);
        item(j,0x2000000d,j->wire_stride*8); item(j,0x2000000e,j->height); item(j,0x2000000a,2);
        item(j,0x2000000f,j->width); item(j,0x20000010,j->height); item(j,0x20000011,0);
        // Windows DMPAPER values; small-sheet feed still needs hardware testing.
        static const unsigned paper_codes[]={9,1,11,70};
        item(j,0x20000001,paper_codes[j->paper]); item(j,0x80000001,0xdeadbeef);
    }
    struct jbg_enc_state enc;
    unsigned char *planes[]={j->raw}; j->first=true; j->header=false; j->used=0;
    jmp_buf guard; oom=&guard;
    encoding_job = j->zjs ? NULL : j;
    if (setjmp(guard)) {
        while (allocs) hp_jbig_free(allocs+1);
        oom=NULL; encoding_job=NULL; j->failed=true; return -1;
    }
    jbg_enc_init(&enc,j->wire_stride*8,j->height,1,planes,encoded,j);
    jbg_enc_options(&enc,JBG_ILEAVE|JBG_SMID,JBG_DELAY_AT|JBG_LRLTWO|JBG_TPDON|JBG_TPBON|JBG_DPON,128,0,0);
    uint64_t encode_start=j->p1006 ? hp_now_us() : 0;
    jbg_enc_out(&enc);
    if (j->p1006) j->encode_us += hp_now_us()-encode_start;
    jbg_enc_free(&enc); oom=NULL; encoding_job=NULL; block(j);
#ifndef PRINTSERVER_PROFILE_HP_P1008
    if (j->zjs) {
        zjs_chunk(j, 6u, 0u, 0u, 0u); // ZJT_END_JBIG
        zjs_chunk(j, 3u, 0u, 0u, 0u); // ZJT_END_PAGE
    } else
#endif
    {
        rec(j,4,0);
    }
    j->open=false;
#if defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_HP_P1008)
    // Complete the page transfer before returning to document decoding.
    if (!j->failed && j->io.flush && j->io.flush(j->io.ctx) < 0)
        j->failed = true;
#endif
    return j->failed ? -1:0;
}
#ifndef PRINTSERVER_PROFILE_HP_P1008
static void stats(void *ctx,char *buf,size_t n) {
    hp_job *j=ctx;
    if (j->zjs)
        snprintf(buf,n,"HP ZjStream JBIG+output=%.3f s (1bpp direct)",j->encode_us/1e6);
    else
        snprintf(buf,n,"HP P1006 expand=%.3f s JBIG+output=%.3f s (expansion included)",
                 j->expand_us/1e6,j->encode_us/1e6);
}
#endif
static int end(void *ctx) {
    hp_job *j=ctx;
    if (j->open) j->failed=true;
    if (!j->failed) {
#ifndef PRINTSERVER_PROFILE_HP_P1008
        if (j->zjs) zjs_chunk(j, 1u, 0u, 0u, 0u); // ZJT_END_DOC
        else
#endif
        rec(j,2,0);
        const char tail[]="\033%-12345X@PJL EOJ\n\033%-12345X"; put(j,tail,sizeof(tail)-1);
    }
    int rc=j->failed ? -1:0;
    if (!rc && j->io.flush && j->io.flush(j->io.ctx)<0) rc=-1;
    free(j->raw); free(j->chunk); free(j->expanded); free(j); return rc;
}
#if defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_HP_P1008)
static int abort_job(void *ctx) {
    hp_job *j = ctx;
    // A page buffered for JBIG has no XQX/ZjStream page header until page_end starts.
    // Drop an incomplete raster page and close the valid prefix of the job.
    // end() still reports failure after a partial USB write or encoder error.
    j->open = false;
    return end(j);
}
#endif
static int test(const printer_driver_t *d,const printer_io_t *io,int dpi,const char *label) {
    (void)label;
    hp_job *j=begin(d,io,dpi,0); if (!j) return -1;
    int w=d->papers[0].width*dpi/2540,h=d->papers[0].height*dpi/2540;
    unsigned char *p=malloc(w); if (!p) { j->failed=true; return end(j); }
    page_begin(j,w,h,1);
    for (int y=0;y<h;y++) {
        memset(p,255,w);
        for (int x=120;x<w-120;x++) if (y>=120 && y<h-120 &&
            (y<126 || y>=h-126 || x<126 || x>=w-126 || (y>=400 && y<700)))
            p[x]=(y>=400 && y<700) ? (x*256/w):0;
        line(j,y,p); if (io->progress && !(y%64)) io->progress(io->ctx,y,h);
    }
    free(p); int rc=page_end(j); if (end(j)<0) rc=-1; return rc;
}
#ifdef PRINTSERVER_PROFILE_HP_P1008
// OpenPrinting ships the same XQX options and P1006 bootstrap for P1008.
// Require the actual P1008 VID/PID for the dedicated experimental profile.
const printer_driver_t hp_p1008_driver={
    .id="hp-p1008",.make_model="HP LaserJet P1008",
    .usb_vid=0x03f0,.usb_pid=0x4917,
    .color=false,.scanner=false,
    .resolutions={600},.nresolutions=1,.papers=papers,
    .npapers=3,  // A4, Letter and A5 are present in the upstream P1008 PPD.
    .margin_left=407,.margin_right=407,.margin_top=407,.margin_bottom=407,
    .job_begin=begin,.page_begin=page_begin,.page_line=line,.page_end=page_end,.job_end=end,.test_page=test
};
#else
#if defined(PRINTSERVER_PROFILE_HP)
#define HP_XQX_RES {300}
#define HP_XQX_ABORT .job_abort=abort_job,
#else
#define HP_XQX_RES {600}
#define HP_XQX_ABORT
#endif
#define HP_XQX_DRIVER(var, id_, name_, mdl_, pid_) \
    const printer_driver_t var = { \
        .id=id_, .make_model=name_, .usb_mfg="HP", .usb_mdl=mdl_, \
        .usb_vid=0x03f0, .usb_pid=pid_, \
        .color=false, .scanner=false, \
        .resolutions=HP_XQX_RES, .nresolutions=1, .papers=papers, .npapers=4, \
        .margin_left=407, .margin_right=407, .margin_top=407, .margin_bottom=407, \
        .job_stats=stats, HP_XQX_ABORT \
        .job_begin=begin, .page_begin=page_begin, .page_line=line, .page_end=page_end, .job_end=end, .test_page=test \
    }

HP_XQX_DRIVER(hp_p1006_driver, "hp-p1006", "HP LaserJet P1006 (XQX)", "LaserJet P1006", 0x3e17);
// Additional foo2xqx family models (require matching .dl firmware uploaded via /hp-firmware).
// Experimental until validated on physical printers.
HP_XQX_DRIVER(hp_p1005_driver, "hp-p1005", "HP LaserJet P1005 (XQX)", "LaserJet P1005", 0x3d17);
HP_XQX_DRIVER(hp_p1007_driver, "hp-p1007", "HP LaserJet P1007 (XQX)", "LaserJet P1007", 0x4817);
HP_XQX_DRIVER(hp_p1008_driver, "hp-p1008", "HP LaserJet P1008 (XQX)", "LaserJet P1008", 0x4917);
HP_XQX_DRIVER(hp_p1505_driver, "hp-p1505", "HP LaserJet P1505 (XQX)", "LaserJet P1505", 0x3f17);
HP_XQX_DRIVER(hp_m1005_driver, "hp-m1005", "HP LaserJet M1005 MFP (XQX)", "LaserJet M1005", 0x3b17);
HP_XQX_DRIVER(hp_m1120_driver, "hp-m1120", "HP LaserJet M1120 MFP (XQX)", "LaserJet M1120 MFP", 0x5617);

// HP LaserJet Pro ZjStream family (foo2zjs -z2 -P -L0, 600 dpi 1bpp).
// Firmware is stored in onboard flash (no .dl upload). Disable HP Smart Install once on Windows.
// Experimental until validated on physical printers.
#define HP_ZJS_DRIVER(var, id_, name_, mdl_, pid_) \
    const printer_driver_t var = { \
        .id=id_, .make_model=name_, .usb_mfg="HP", .usb_mdl=mdl_, \
        .usb_vid=0x03f0, .usb_pid=pid_, \
        .color=false, .scanner=false, \
        .resolutions=HP_XQX_RES, .nresolutions=1, .papers=zjs_papers, .npapers=(int)(sizeof(zjs_papers)/sizeof(zjs_papers[0])), \
        .margin_left=407, .margin_right=407, .margin_top=407, .margin_bottom=407, \
        .model=&hp_proto_zjs, \
        .job_stats=stats, HP_XQX_ABORT \
        .job_begin=begin, .page_begin=page_begin, .page_line=line, .page_end=page_end, .job_end=end, .test_page=test \
    }

HP_ZJS_DRIVER(hp_p1102_driver, "hp-p1102", "HP LaserJet Professional P1102 (ZjStream)", "HP LaserJet Professional P1102", 0x002a);
HP_ZJS_DRIVER(hp_p1102w_driver, "hp-p1102w", "HP LaserJet Professional P1102w (ZjStream)", "HP LaserJet Professional P1102w", 0x092a);
HP_ZJS_DRIVER(hp_p1566_driver, "hp-p1566", "HP LaserJet Professional P1566 (ZjStream)", "HP LaserJet Professional P1566", 0x022a);
HP_ZJS_DRIVER(hp_p1606dn_driver, "hp-p1606dn", "HP LaserJet Professional P1606dn (ZjStream)", "HP LaserJet Professional P1606dn", 0x032a);
HP_ZJS_DRIVER(hp_m1132_driver, "hp-m1132", "HP LaserJet Professional M1132 MFP (ZjStream)", "HP LaserJet Professional M1132 MFP", 0x042a);
HP_ZJS_DRIVER(hp_m1212nf_driver, "hp-m1212nf", "HP LaserJet Professional M1212nf MFP (ZjStream)", "HP LaserJet Professional M1212nf MFP", 0x052a);
HP_ZJS_DRIVER(hp_m12a_driver, "hp-m12a", "HP LaserJet Pro M12a (ZjStream)", "HP LaserJet Pro M12a", 0x7d2a);
#endif
