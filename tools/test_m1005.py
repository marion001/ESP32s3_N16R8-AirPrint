# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python3 tools/test_m1005.py on a host with a C compiler."""
from pathlib import Path
from struct import pack
from subprocess import run
from tempfile import TemporaryDirectory

HARNESS = r'''
#include "m1005_filter.h"
#include <stdio.h>
#include <stdlib.h>
static int output(const uint8_t *p, size_t n) {
    return fwrite(p,1,n,stdout)==n ? 0 : -1;
}
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    m1005_filter f = {0};
    uint8_t buf[4096];
    size_t n, chunk = atoi(argv[1]);
    if (!chunk || chunk > sizeof(buf)) return 1;
    while ((n=fread(buf,1,chunk,stdin)))
        if (m1005_feed(&f,buf,n,output)) return 2;
    return f.active ? 3 : 0;
}
'''

def record(kind, n=0):
    return pack(">II", kind, n)

def item(key, value):
    if isinstance(value, int):
        value = pack(">I", value)
    return record(key, len(value)) + value

def block(first, data, size):
    attr = item(0x40000002, bytes(range(20))) if first else item(0x40000003, 1)
    return (record(5, 4) + item(0x80000000, size) + item(0x40000000, 0)
            + attr + item(0x80000001, 0xdeadbeef)
            + record(7, len(data)) + data + record(6))

def page(windows, tray, paper):
    return (record(3, 2) + item(0x20000006, tray) + item(0x20000000, paper)
            + block(True, bytes(range(256))*256, 72 if windows else 64)
            + block(windows, b"\x1b%-12345X,XQX" + record(2), 72 if windows else 48)
            + record(4))

def main():
    start = b"\x1b%-12345X@PJL JOB\n\x1b%-12345X,XQX" + record(1, 1) + item(1, b"")
    end = record(2) + b"\x1b%-12345X@PJL EOJ\n\x1b%-12345X"
    win = start + page(True, 4, 0)*2 + end
    good = start + page(False, 7, 1)*2 + end
    manual = start + page(True, 4, 1) + end
    raw = b"@PJL INFO STATUS\r\n"
    with TemporaryDirectory() as tmp:
        exe = Path(tmp)/"test"
        run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I",
             str(Path(__file__).resolve().parents[1]/"src"), "-x", "c", "-", "-o", str(exe)],
            input=HARNESS.encode(), check=True)
        for chunk in (1, 7, 8, 13, 59, 1023, 4096):
            for data, expected in ((win, good), (good, good), (manual, manual), (raw, raw)):
                result = run([exe, str(chunk)], input=data, capture_output=True, check=True)
                assert result.stdout == expected, (chunk, len(data))
        for data in (start + record(3, 1) + record(1, 0xffffffff), win[:4000], win[:90]):
            assert run([exe, "13"], input=data, capture_output=True).returncode in (2, 3)
    print("PASS: M1005 split TCP, two pages, 64 KiB JBIG, passthrough and malformed records")

if __name__ == "__main__":
    main()
