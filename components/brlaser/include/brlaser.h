// SPDX-License-Identifier: GPL-3.0-or-later
// Portable C implementation of the Brother monochrome laser raster protocol
// (brlaser, originally Copyright 2013 Peter De Wachter, GPL-2.0-or-later).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Maximum compressed band payload (matches brlaser block.h: max_block_size_ = 16350).
#define BRLASER_MAX_BLOCK_BYTES 16350
#define BRLASER_LINES_PER_BAND  64

typedef int (*brlaser_write_fn)(void *ctx, const uint8_t *data, size_t len);

typedef struct {
    int resolution;          // 300 or 600 (600 recommended for universal compatibility)
    const char *paper_name;  // PJL PAPER name: "A4", "LETTER", "LEGAL", "B5", "EXECUTIVE", "A5", "A6"
    const char *job_name;    // Plain ASCII job name (defaults to "AirPrint")
    bool economode;
} brlaser_params_t;

typedef struct {
    brlaser_write_fn write;
    void *ctx;
    brlaser_params_t params;
    int pages;
    bool page_open;
    bool failed;

    size_t line_size;
    int lines_in_page;
    int band_lines;
    size_t band_bytes;

    uint8_t *ref_line;       // previous raw 1-bit scanline (line_size bytes)
    uint8_t *enc_buf;        // single encoded line scratch buffer
    size_t enc_cap;
    uint8_t *band_buf;       // compressed band buffer (BRLASER_MAX_BLOCK_BYTES)
} brlaser_job_t;

// Low-level line encoders (also exposed for host/unit tests).
// Returns encoded length in bytes, or 0 if out_cap is insufficient.
size_t brlaser_encode_line_raw(const uint8_t *line, size_t len, uint8_t *out, size_t out_cap);
size_t brlaser_encode_line_delta(const uint8_t *line, const uint8_t *ref, size_t len, uint8_t *out, size_t out_cap);

// Streaming job API.
int brlaser_job_init(brlaser_job_t *job, brlaser_write_fn write_fn, void *ctx, const brlaser_params_t *params);
int brlaser_page_begin(brlaser_job_t *job, size_t line_bytes);
int brlaser_page_line(brlaser_job_t *job, const uint8_t *packed_1bit);
int brlaser_page_end(brlaser_job_t *job);
int brlaser_job_end(brlaser_job_t *job);

#ifdef __cplusplus
}
#endif
