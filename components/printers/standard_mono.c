// SPDX-License-Identifier: GPL-3.0-or-later
// Streaming monochrome office & invoice drivers in portable C:
//   - Generic PCL5 / PCL5e / PCL5c (300 / 600 dpi)
//   - Generic PostScript Level 2 / BR-Script / KPDL (300 / 600 dpi)
//   - Generic PCL3 / PCL4 (300 dpi — DeskJet / OfficeJet / legacy LaserJet)
//   - Generic PWG-Raster (RaS2, 300 / 600 dpi — modern USB driverless printers)
//   - Epson ESC/P 24-pin (180 dpi — LQ-310, LQ-300+II, LQ-350, LQ-590, LQ-2190)
// Supports 7 paper sizes: A4, Letter, Legal, B5 (JIS), Executive, A5, A6.
#include "printer_driver.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    STD_PCL5 = 0,
    STD_PS = 1,
    STD_PCL3 = 2,
    STD_PWG = 3,
    STD_ESCP24 = 4,
    STD_L3210 = 5,
} std_kind_t;

typedef struct {
    printer_io_t io;
    std_kind_t kind;
    int dpi, paper, w, h, stride, left, top, sw, sh, bpp, y, rows;
    bool open, failed;
    unsigned char *row, *hex;
    // Epson ESC/P 24-pin state (180 dpi output scaled from 300/600 dpi input)
    int escp_w, escp_h, escp_y, escp_band_rows;
    unsigned char *escp_cols; // escp_w * 3 bytes (24 vertical pins per column)
} standard_job;

static const printer_paper_t papers[] = {
    {"A4", "iso_a4_210x297mm", 21000, 29700},
    {"Letter", "na_letter_8.5x11in", 21590, 27940},
    {"Legal", "na_legal_8.5x14in", 21590, 35560},
    {"B5", "jis_b5_182x257mm", 18200, 25700},
    {"Executive", "na_executive_7.25x10.5in", 18415, 26670},
    {"A5", "iso_a5_148x210mm", 14800, 21000},
    {"A6", "iso_a6_105x148mm", 10500, 14800},
};

// Standard PCL3/PCL5 &l<code>A paper size codes corresponding to papers[] above.
static const int pcl_paper_codes[] = {26, 2, 3, 45, 1, 25, 24};

#define STD_NPAPERS ((int)(sizeof(papers) / sizeof(papers[0])))
#define PWG_HEADER_SIZE 1796

static int put(standard_job *j, const void *p, size_t n)
{
    if (j->failed)
        return -1;
    if (j->io.write(j->io.ctx, p, n) < 0)
        j->failed = true;
    return j->failed ? -1 : 0;
}

static int emit(standard_job *j, const char *fmt, ...)
{
    char s[768];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof(s)) {
        j->failed = true;
        return -1;
    }
    return put(j, s, (size_t)n);
}

static void put_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static std_kind_t kind_for_id(const char *id)
{
    if (!strcmp(id, "generic-postscript"))
        return STD_PS;
    if (!strcmp(id, "generic-pcl3"))
        return STD_PCL3;
    if (!strcmp(id, "generic-pwg"))
        return STD_PWG;
    if (!strcmp(id, "epson-l3210"))
        return STD_L3210;
    if (!strcmp(id, "epson-escp24"))
        return STD_ESCP24;
    return STD_PCL5;
}

static void *begin(const printer_driver_t *d, const printer_io_t *io, int dpi, int paper)
{
    if (!d || !io || !io->write || (dpi != 300 && dpi != 600) || paper < 0 || paper >= STD_NPAPERS)
        return NULL;
    std_kind_t kind = kind_for_id(d->id);
    if ((kind == STD_PCL3 || kind == STD_ESCP24 || kind == STD_L3210) && dpi != 300)
        return NULL;

    standard_job *j = calloc(1, sizeof(*j));
    if (!j)
        return NULL;
    j->io = *io;
    j->kind = kind;
    j->dpi = dpi;
    j->paper = paper;

    if (kind == STD_L3210) {
        // AirPrint supplies 300 dpi. Render one black plane at 360 dpi.
        j->left = j->top = dpi / 4;
        j->w = papers[paper].width * 360 / 2540 - 180;
        j->h = papers[paper].height * 360 / 2540 - 180;
        j->stride = (j->w + 7) / 8;
        j->row = malloc(j->stride);
        if (!j->row) {
            free(j);
            return NULL;
        }
        // Leave IEEE 1284.4 packet mode before sending ESC/P Raster.
        static const char exit_packet[] = "\0\0\0\033\001@EJL 1284.4\n@EJL     \n\033@";
        put(j, exit_packet, sizeof(exit_packet) - 1);
    } else if (kind == STD_PWG) {
        // PWG-Raster uses full page dimensions at input dpi (sGray 8-bit).
        j->left = 0;
        j->top = 0;
        j->w = papers[paper].width * dpi / 2540;
        j->h = papers[paper].height * dpi / 2540;
        j->stride = j->w;
        j->row = malloc((size_t)j->w);
        // Worst-case PackBits expansion + line repeat byte: 1 + w + (w / 128) + 2
        j->hex = malloc((size_t)j->w + (size_t)(j->w / 64) + 16);
        if (!j->row || !j->hex) {
            free(j->row);
            free(j->hex);
            free(j);
            return NULL;
        }
        put(j, "RaS2", 4);
    } else if (kind == STD_ESCP24) {
        // 24-pin 180 dpi graphics (ESC * 39): cap width to narrow-carriage 8.0 in (1440 cols).
        j->left = dpi / 4;
        j->top = dpi / 4;
        j->w = papers[paper].width * dpi / 2540 - 2 * j->left;
        j->h = papers[paper].height * dpi / 2540 - 2 * j->top;
        j->escp_w = (papers[paper].width * 180 / 2540) - 90; // 0.25 in margins @ 180 dpi
        if (j->escp_w > 1440)
            j->escp_w = 1440;
        if (j->escp_w < 180)
            j->escp_w = 180;
        j->escp_h = (papers[paper].height * 180 / 2540) - 90;
        if (j->escp_h < 24)
            j->escp_h = 24;
        j->escp_cols = calloc((size_t)j->escp_w * 3, 1);
        if (!j->escp_cols) {
            free(j);
            return NULL;
        }
        // ESC @ (init), ESC 3 24 (set 24/180 in line spacing for seamless 24-pin graphics)
        const unsigned char init_seq[5] = {0x1B, 0x40, 0x1B, 0x33, 24};
        put(j, init_seq, sizeof(init_seq));
    } else {
        j->left = j->top = dpi / 4; // conservative 6.35 mm edge
        j->w = papers[paper].width * dpi / 2540 - 2 * j->left;
        j->h = papers[paper].height * dpi / 2540 - 2 * j->top;
        j->stride = (j->w + 7) / 8;
        j->row = malloc((size_t)j->stride);
        j->hex = (kind == STD_PS) ? malloc((size_t)(2 * j->stride + 1)) : NULL;
        if (!j->row || (kind == STD_PS && !j->hex)) {
            free(j->row);
            free(j->hex);
            free(j);
            return NULL;
        }
        if (kind == STD_PS)
            emit(j, "%%!PS-Adobe-3.0\n%%%%LanguageLevel: 2\n%%%%Pages: (atend)\n");
        else if (kind == STD_PCL3)
            emit(j, "\033E");
        else
            emit(j, "\033%%-12345X@PJL ENTER LANGUAGE=PCL\r\n\033E");
    }

    if (j->failed) {
        free(j->row);
        free(j->hex);
        free(j->escp_cols);
        free(j);
        return NULL;
    }
    return j;
}

static int page_begin(void *ctx, int w, int h, int bpp)
{
    standard_job *j = ctx;
    if (j->open || j->failed || w <= 0 || h <= 0 || w > 5200 || h > 8600 || (bpp != 1 && bpp != 3))
        return -1;
    j->sw = w;
    j->sh = h;
    j->bpp = bpp;
    j->y = j->rows = 0;
    j->escp_y = 0;
    j->escp_band_rows = 0;
    j->open = true;

    if (j->kind == STD_PS) {
        emit(j,
             "<< /PageSize [%.6f %.6f] /Duplex false /NumCopies 1 >> setpagedevice\nsave gsave\n"
             "18 %.6f translate\n%.6f %.6f scale\n/DeviceGray setcolorspace\n"
             "<< /ImageType 1 /Width %d /Height %d /BitsPerComponent 1 /Decode [1 0]\n"
             "/ImageMatrix [%d 0 0 -%d 0 %d]\n/DataSource currentfile /ASCIIHexDecode filter >> image\n",
             papers[j->paper].width * 72.0 / 2540, papers[j->paper].height * 72.0 / 2540,
             papers[j->paper].height * 72.0 / 2540 - 18 - j->h * 72.0 / j->dpi, j->w * 72.0 / j->dpi,
             j->h * 72.0 / j->dpi, j->w, j->h, j->w, j->h, j->h);
    } else if (j->kind == STD_PCL3) {
        emit(j, "\033&l%dA\033&l0O\033*t%dR\033*r0A\033*b0M",
             pcl_paper_codes[j->paper], j->dpi);
    } else if (j->kind == STD_PWG) {
        unsigned char *ph = calloc(1, PWG_HEADER_SIZE);
        if (!ph) {
            j->failed = true;
            return -1;
        }
        memcpy(ph, "PwgRaster", 9);
        put_be32(ph + 276, (uint32_t)j->dpi);               // HWResolution X
        put_be32(ph + 280, (uint32_t)j->dpi);               // HWResolution Y
        put_be32(ph + 328, 1);                              // NumCopies
        put_be32(ph + 352, (uint32_t)(papers[j->paper].width * 72 / 2540));  // PageSize W (pt)
        put_be32(ph + 356, (uint32_t)(papers[j->paper].height * 72 / 2540)); // PageSize H (pt)
        put_be32(ph + 372, (uint32_t)j->w);                 // cupsWidth
        put_be32(ph + 376, (uint32_t)j->h);                 // cupsHeight
        put_be32(ph + 384, 8);                              // cupsBitsPerColor
        put_be32(ph + 388, 8);                              // cupsBitsPerPixel
        put_be32(ph + 392, (uint32_t)j->w);                 // cupsBytesPerLine
        put_be32(ph + 396, 0);                              // cupsColorOrder = Chunky
        put_be32(ph + 400, 18);                             // cupsColorSpace = sGray (18)
        put_be32(ph + 420, 1);                              // cupsNumColors
        put(j, ph, PWG_HEADER_SIZE);
        free(ph);
    } else if (j->kind == STD_ESCP24) {
        memset(j->escp_cols, 0, (size_t)j->escp_w * 3);
    } else if (j->kind == STD_L3210) {
        // Graphics, extended units (1440/4), monochrome, MicroWeave, dot spacing.
        static const char setup[] = "\033@\033(G\001\000\001\033(U\005\000\004\004\004\240\005"
                                    "\033(K\002\000\000\001\033(i\001\000\001\033(D\004\000\240\005\004\004";
        put(j, setup, sizeof(setup) - 1);
        int width = j->w + 180, height = j->h + 180;
        emit(j, "\033(S\010%c%c%c%c%c%c%c%c%c", 0, width & 255, width >> 8, 0, 0,
             height & 255, height >> 8, 0, 0);
        emit(j, "\033(c\004%c%c%c%c%c", 0, 90, 0, (height-90) & 255, (height-90) >> 8);
    } else {
        // PCL logical left boundary is 1/4 in on US sizes (Letter/Legal/Executive), ~1/6 in on ISO/JIS.
        bool us_size = (j->paper == 1 || j->paper == 2 || j->paper == 4);
        int x_off = us_size ? 0 : j->dpi / 12;
        emit(j,
             "\033&l%dA\033&l0O\033&l0S\033&l0E\033&a0L\033&u%dD"
             "\033*p%dX\033*p%dY\033*t%dR\033*r0F\033*r%dS\033*r%dT\033*b0M\033*r1A",
             pcl_paper_codes[j->paper], j->dpi, x_off, j->top, j->dpi, j->w, j->h);
    }
    return j->failed ? -1 : 0;
}

static int output_pwg_row(standard_job *j)
{
    // Encode 8-bit grayscale row using standard PWG-Raster PackBits:
    //   byte 0: line repeat count (0 = 1 copy)
    //   n < 128 : repeat next byte (n + 1) times
    //   n == 128: fill rest of line with 0xFF (white)
    //   n > 128 : (257 - n) literal bytes follow
    unsigned char *out = j->hex;
    size_t pos = 0;
    out[pos++] = 0; // 1 line (repeat=0)

    int end = j->w;
    while (end > 0 && j->row[end - 1] == 0xFF)
        end--;

    int x = 0;
    while (x < end) {
        int run = 1;
        while (x + run < end && run < 128 && j->row[x + run] == j->row[x])
            run++;
        if (run >= 2) {
            out[pos++] = (unsigned char)(run - 1);
            out[pos++] = j->row[x];
            x += run;
        } else {
            int lit_start = x;
            int lit = 0;
            while (x < end && lit < 128) {
                if (x + 1 < end && j->row[x] == j->row[x + 1])
                    break;
                x++;
                lit++;
            }
            out[pos++] = (unsigned char)(257 - lit);
            memcpy(out + pos, j->row + lit_start, (size_t)lit);
            pos += (size_t)lit;
        }
    }
    if (x < j->w)
        out[pos++] = 128; // white fill to end of line

    j->rows++;
    return put(j, out, pos);
}

static int flush_escp_band(standard_job *j)
{
    if (j->escp_band_rows <= 0 || j->failed)
        return j->failed ? -1 : 0;
    // Trim trailing blank columns to keep dot-matrix carriage movement fast.
    int cols = j->escp_w;
    while (cols > 0) {
        const unsigned char *c = j->escp_cols + (size_t)(cols - 1) * 3;
        if (c[0] | c[1] | c[2])
            break;
        cols--;
    }
    if (cols > 0) {
        unsigned char hdr[5] = {
            0x1B, 0x2A, 39,
            (unsigned char)(cols & 0xFF),
            (unsigned char)((cols >> 8) & 0xFF),
        };
        put(j, hdr, sizeof(hdr));
        put(j, j->escp_cols, (size_t)cols * 3);
    }
    put(j, "\r\n", 2);
    memset(j->escp_cols, 0, (size_t)j->escp_w * 3);
    j->escp_band_rows = 0;
    return j->failed ? -1 : 0;
}

static int output(standard_job *j)
{
    if (j->kind == STD_PS) {
        static const char digits[] = "0123456789abcdef";
        for (int x = 0; x < j->stride; x++) {
            j->hex[x * 2] = digits[j->row[x] >> 4];
            j->hex[x * 2 + 1] = digits[j->row[x] & 15];
        }
        j->hex[j->stride * 2] = '\n';
        put(j, j->hex, (size_t)(j->stride * 2 + 1));
    } else {
        emit(j, "\033*b%dW", j->stride);
        put(j, j->row, (size_t)j->stride);
    }
    j->rows++;
    return j->failed ? -1 : 0;
}

static int line(void *ctx, int y, const uint8_t *p)
{
    static const unsigned char m[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    standard_job *j = ctx;
    if (!j->open || j->failed || y != j->y || y >= j->sh)
        return -1;
    j->y++;

    if (j->kind == STD_PWG) {
        if (y >= j->h)
            return 0;
        memset(j->row, 0xFF, (size_t)j->w);
        if (p) {
            int copy_w = j->sw < j->w ? j->sw : j->w;
            if (j->bpp == 1) {
                memcpy(j->row, p, (size_t)copy_w);
            } else {
                for (int x = 0; x < copy_w; x++) {
                    int o = x * 3;
                    j->row[x] = (unsigned char)((77u * p[o] + 150u * p[o + 1] + 29u * p[o + 2]) >> 8);
                }
            }
        }
        return output_pwg_row(j);
    }

    if (j->kind == STD_L3210) {
        int limit = (y + 1) * j->h / j->sh;
        while (j->rows < limit) {
            int row = j->rows++;
            if (!p)
                continue;
            memset(j->row, 0, j->stride);
            int bytes = 0;
            for (int x = 0; x < j->w; x++) {
                int o = (x * j->sw / j->w) * j->bpp;
                unsigned g = j->bpp == 1 ? p[o] : (77u*p[o] + 150u*p[o+1] + 29u*p[o+2]) >> 8;
                if (g < m[row & 3][x & 3] * 16u + 8u) {
                    j->row[x >> 3] |= 0x80 >> (x & 7);
                    bytes = (x >> 3) + 1;
                }
            }
            if (!bytes)
                continue;
            // Absolute Y from top margin, X from left edge. ESC i K, raw 1-bit, one row.
            unsigned char header[] = {27,'(','V',2,0,row & 255,row >> 8, 27,'$',90,0,
                                      27,'i',0,0,1,bytes & 255,bytes >> 8,1,0};
            if (put(j, header, sizeof(header)) || put(j, j->row, bytes) || put(j, "\r", 1))
                return -1;
        }
        return 0;
    }

    if (j->kind == STD_ESCP24) {
        int target_end = (int)((int64_t)(y + 1) * j->escp_h / j->sh);
        while (j->escp_y < target_end && j->escp_y < j->escp_h) {
            int pin = j->escp_band_rows;
            int byte_idx = pin >> 3;
            unsigned char bit = (unsigned char)(0x80 >> (pin & 7));
            if (p) {
                const unsigned char *brow = m[j->escp_y & 3];
                for (int x = 0; x < j->escp_w; x++) {
                    int sx = (int)((int64_t)x * j->sw / j->escp_w);
                    if (sx >= j->sw)
                        sx = j->sw - 1;
                    int o = sx * j->bpp;
                    unsigned g = j->bpp == 1
                                     ? p[o]
                                     : (77u * p[o] + 150u * p[o + 1] + 29u * p[o + 2]) >> 8;
                    if (g < (unsigned)brow[x & 3] * 16u + 8u)
                        j->escp_cols[(size_t)x * 3 + (size_t)byte_idx] |= bit;
                }
            }
            j->escp_y++;
            j->escp_band_rows++;
            if (j->escp_band_rows >= 24) {
                if (flush_escp_band(j) < 0)
                    return -1;
            }
        }
        return 0;
    }

    if (y < j->top || y >= j->top + j->h)
        return 0;
    memset(j->row, 0, (size_t)j->stride);
    if (p)
        for (int x = 0; x < j->w && x + j->left < j->sw; x++) {
            int o = (x + j->left) * j->bpp;
            unsigned g = j->bpp == 1 ? p[o] : (77u * p[o] + 150u * p[o + 1] + 29u * p[o + 2]) >> 8;
            if (g < (unsigned)m[(y - j->top) & 3][x & 3] * 16u + 8u)
                j->row[x >> 3] |= (unsigned char)(0x80 >> (x & 7));
        }
    return output(j);
}

static int page_end(void *ctx)
{
    standard_job *j = ctx;
    if (!j->open || j->failed || j->y != j->sh)
        return -1;

    if (j->kind == STD_PWG) {
        memset(j->row, 0xFF, (size_t)j->w);
        while (j->rows < j->h && !j->failed)
            output_pwg_row(j);
    } else if (j->kind == STD_ESCP24) {
        if (flush_escp_band(j) < 0)
            return -1;
        put(j, "\f", 1);
    } else if (j->kind == STD_L3210) {
        put(j, "\f", 1);
    } else {
        memset(j->row, 0, (size_t)j->stride);
        while (j->rows < j->h && !j->failed)
            output(j);
        if (j->kind == STD_PS)
            emit(j, ">\ngrestore\nshowpage restore\n");
        else if (j->kind == STD_PCL3)
            emit(j, "\033*rC\f");
        else
            emit(j, "\033*rB\f");
    }

    j->open = false;
    return j->failed ? -1 : 0;
}

static int end(void *ctx)
{
    standard_job *j = ctx;
    if (j->open)
        j->failed = true;
    if (!j->failed) {
        if (j->kind == STD_PS)
            emit(j, "%%%%Trailer\n%%%%EOF\n\004");
        else if (j->kind == STD_PCL3)
            emit(j, "\033E");
        else if (j->kind == STD_ESCP24 || j->kind == STD_L3210)
            put(j, "\x1B@", 2);
        else if (j->kind == STD_PCL5)
            emit(j, "\033E\033%%-12345X");
    }
    int r = j->failed ? -1 : 0;
    if (!r && j->io.flush && j->io.flush(j->io.ctx) < 0)
        r = -1;
    free(j->row);
    free(j->hex);
    free(j->escp_cols);
    free(j);
    return r;
}

static int test(const printer_driver_t *d, const printer_io_t *io, int dpi, const char *label)
{
    (void)label;
    standard_job *j = begin(d, io, dpi, 0);
    if (!j)
        return -1;
    int w = papers[0].width * dpi / 2540, h = papers[0].height * dpi / 2540;
    unsigned char *p = malloc((size_t)w);
    if (!p) {
        j->failed = true;
        return end(j);
    }
    page_begin(j, w, h, 1);
    for (int y = 0; y < h; y++) {
        memset(p, 255, (size_t)w);
        for (int x = j->left + 8; x < w - j->left - 8; x++)
            if (y >= j->top + 8 && y < h - j->top - 8 &&
                (y < j->top + 12 || y >= h - j->top - 12 || x < j->left + 12 || x >= w - j->left - 12))
                p[x] = 0;
        line(j, y, p);
        if (io->progress && !(y % 64))
            io->progress(io->ctx, y, h);
    }
    free(p);
    int r = page_end(j);
    if (end(j) < 0)
        r = -1;
    return r;
}

#define DRIVER_DUAL_DPI(ID, MFG, NAME)                                                                                 \
    {                                                                                                                  \
        .id = ID, .make_model = NAME, .usb_mfg = MFG, .usb_mdl = NAME, .color = false, .scanner = false,               \
        .resolutions = {300, 600}, .nresolutions = 2, .papers = papers, .npapers = STD_NPAPERS, .margin_left = 635,    \
        .margin_right = 635, .margin_top = 635, .margin_bottom = 635, .job_begin = begin, .page_begin = page_begin,    \
        .page_line = line, .page_end = page_end, .job_end = end, .test_page = test                                     \
    }

#define DRIVER_300_DPI(ID, MFG, NAME)                                                                                  \
    {                                                                                                                  \
        .id = ID, .make_model = NAME, .usb_mfg = MFG, .usb_mdl = NAME, .color = false, .scanner = false,               \
        .resolutions = {300}, .nresolutions = 1, .papers = papers, .npapers = STD_NPAPERS, .margin_left = 635,         \
        .margin_right = 635, .margin_top = 635, .margin_bottom = 635, .job_begin = begin, .page_begin = page_begin,    \
        .page_line = line, .page_end = page_end, .job_end = end, .test_page = test                                     \
    }

const printer_driver_t generic_pcl5_driver = DRIVER_DUAL_DPI("generic-pcl5", "Generic", "Generic PCL5 Laser");
const printer_driver_t generic_postscript_driver = DRIVER_DUAL_DPI("generic-postscript", "Generic", "Generic PostScript Laser");
const printer_driver_t generic_pcl3_driver = DRIVER_300_DPI("generic-pcl3", "Generic", "Generic PCL3 / PCL4");
const printer_driver_t generic_pwg_driver = DRIVER_DUAL_DPI("generic-pwg", "Generic", "Generic PWG-Raster Driverless");
const printer_driver_t epson_escp24_driver = DRIVER_300_DPI("epson-escp24", "Epson", "Epson ESC/P 24-pin (LQ-310 / LQ)");

const printer_driver_t epson_l3210_driver = {
    .id = "epson-l3210", .make_model = "Epson L3210 ESC/P Raster",
    .usb_vid = 0x04b8, .usb_pid = 0x1188, .usb_mfg = "Epson", .usb_mdl = "L3210",
    .resolutions = {300}, .nresolutions = 1, .papers = papers, .npapers = STD_NPAPERS,
    .margin_left = 635, .margin_right = 635, .margin_top = 635, .margin_bottom = 635,
    .job_begin = begin, .page_begin = page_begin, .page_line = line,
    .page_end = page_end, .job_end = end, .test_page = test
};

// P2035 FW 20081120 advertises ACL only. FW 20120105 also advertises PCL.
// Use the generic prefix to bypass the HP XQX firmware downloader.
const printer_driver_t hp_p2035_driver = {
    .id = "generic-pcl5-p2035", .make_model = "HP LaserJet P2035",
    .usb_vid = 0x03f0, .usb_pid = 0x5d17, .usb_mfg = "Hewlett-Packard", .usb_mdl = "HP LaserJet P2035",
    .resolutions = {300, 600}, .nresolutions = 2, .papers = papers, .npapers = STD_NPAPERS,
    .margin_left = 635, .margin_right = 635, .margin_top = 635, .margin_bottom = 635,
    .job_begin = begin, .page_begin = page_begin, .page_line = line,
    .page_end = page_end, .job_end = end, .test_page = test
};
