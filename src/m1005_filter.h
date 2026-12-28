// SPDX-License-Identifier: GPL-3.0-or-later
// HP M1005 Windows XQX quirks documented by Juephy, issue #4.
// Keep PJL and compressed data verbatim. Buffer only small record headers.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
    uint8_t buf[1024];
    size_t used, need, matched;
    uint32_t data_left, items, type;
    bool active, value_pending, windows, first_seen;
    unsigned fixed_pages, fixed_blocks;
} m1005_filter;

static uint32_t m1005_u32(const uint8_t *b)
{
    return ((uint32_t)b[0]<<24) | ((uint32_t)b[1]<<16) | ((uint32_t)b[2]<<8) | b[3];
}

// Called only after checking every item boundary.
static void m1005_record(m1005_filter *f)
{
    uint8_t *tray = NULL, *paper = NULL, *size = NULL, *bih = NULL;
    for (size_t i = 8; i < f->used;) {
        uint32_t key = m1005_u32(f->buf+i), len = m1005_u32(f->buf+i+4);
        uint8_t *v = f->buf+i+8;
        if (len == 4) {
            if (key == 0x20000006) tray = v;
            if (key == 0x20000000) paper = v;
            if (key == 0x80000000) size = v;
        }
        if (key == 0x40000002 && len == 20) bih = v;
        i += 8 + len;
    }
    if (f->type == 3) {
        f->first_seen = false;
        f->windows = tray && paper && m1005_u32(tray) == 4 && m1005_u32(paper) == 0;
        if (f->windows) {
            tray[3] = 7;
            paper[3] = 1;
            f->fixed_pages++;
        }
    } else if (f->type == 5 && f->windows && bih) {
        if (!f->first_seen) {
            if (size) {
                memset(size, 0, 3);
                size[3] = 64;
            }
            f->first_seen = true;
        } else {
            // Continuation has no BIH. XQX item lengths exclude the record header.
            static const uint8_t continuation[] = {
                0,0,0,5, 0,0,0,4,
                128,0,0,0, 0,0,0,4, 0,0,0,48,
                64,0,0,0, 0,0,0,4, 0,0,0,0,
                64,0,0,3, 0,0,0,4, 0,0,0,1,
                128,0,0,1, 0,0,0,4, 222,173,190,239
            };
            memcpy(f->buf, continuation, sizeof(continuation));
            f->used = sizeof(continuation);
            f->fixed_blocks++;
        }
    } else if (f->type == 4 || f->type == 2) {
        f->windows = false;
        if (f->type == 2) f->active = false;
    }
}

static int m1005_feed(m1005_filter *f, const uint8_t *p, size_t n,
                      int (*write_bytes)(const uint8_t *, size_t))
{
    static const uint8_t magic[] = "\033%-12345X,XQX";
    while (n) {
        if (!f->active || f->data_left) {
            size_t k = 0;
            if (f->data_left) {
                k = n < f->data_left ? n : f->data_left;
                f->data_left -= k;
            } else {
                while (k < n) {
                    uint8_t c = p[k++];
                    f->matched = c == magic[f->matched] ? f->matched+1 : (c == magic[0]);
                    if (f->matched == sizeof(magic)-1) {
                        f->matched = 0;
                        f->active = true;
                        f->need = 8;
                        break;
                    }
                }
            }
            int err = write_bytes(p,k);
            if (err) return err;
            p += k;
            n -= k;
            continue;
        }
        size_t k = f->need - f->used;
        if (k > n) k = n;
        memcpy(f->buf + f->used, p, k);
        p += k;
        n -= k;
        f->used += k;
        if (f->used < f->need) continue;
        if (f->used == 8) {
            f->type = m1005_u32(f->buf);
            uint32_t count = m1005_u32(f->buf+4);
            if (f->type == 7) f->data_left = count;
            else if (f->type == 1 || f->type == 3 || f->type == 5) {
                if (count > (sizeof(f->buf)-8)/8) return -1;
                f->items = count;
            } else if ((f->type != 2 && f->type != 4 && f->type != 6) || count)
                return -1;
        }
        if (f->items && f->used > 8) {
            if (!f->value_pending) {
                uint32_t len = m1005_u32(f->buf + f->used - 4);
                if (len > sizeof(f->buf) - f->used) return -1;
                if (len) {
                    f->need += len;
                    f->value_pending = true;
                    continue;
                }
            }
            f->value_pending = false;
            f->items--;
        }
        if (f->items) {
            if (f->used > sizeof(f->buf) - 8) return -1;
            f->need += 8;
            continue;
        }
        if (f->type != 7) m1005_record(f);
        int err = write_bytes(f->buf,f->used);
        if (err) return err;
        f->need = 8;
        f->used = 0;
    }
    return 0;
}
