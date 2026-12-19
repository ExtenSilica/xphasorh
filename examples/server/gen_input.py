#!/usr/bin/env python3
"""Xphasorh bench samples. Same LCG as examples/neorv32/main.c, shifted by 17.

160 samples by 6 terminal currents. The twiddles live in relay_tables.h, the
same constants the software baseline uses, so they are not part of the input.
"""
import struct
import sys

NSAMP = 160
NCH = 6
MAGIC = 0x5853494E


def payload():
    out = bytearray()
    s = 12345
    for _n in range(NSAMP):
        for _c in range(NCH):
            s = (s * 1103515245 + 12345) & 0xFFFFFFFF
            sample = (s >> 17) & 0xFFFF
            if sample >= 0x8000:
                sample -= 0x10000
            out += struct.pack("<h", sample)
    return bytes(out)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: gen_input.py xs_input.bin")
    body = payload()
    blob = struct.pack("<II", MAGIC, len(body)) + body
    with open(sys.argv[1], "wb") as f:
        f.write(blob)
    print(f"xs_input {len(blob)} bytes n_in {len(body)}")


if __name__ == "__main__":
    main()
