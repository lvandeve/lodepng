#!/usr/bin/env python3
"""Structured seed corpus for lodepng_decode_strict_fuzzer (pair decode-strict-chunks).

Builds valid PNG files (correct CRC32 on every chunk, correct adler32 in the zlib
stream) containing the rare chunk types the production corpus never carries:
sBIT, iCCP, unknown chunks in all 3 positions, plus cICP/mDCV/cLLI/eXIf/sRGB and
text chunks. Targets the strict-verification and chunk-dispatch paths documented
in lodepng_decode_strict_fuzzer.cc.

Usage: gen_decode_seeds.py <output_zip>
"""
import struct
import sys
import zipfile
import zlib

def chunk(name: bytes, data: bytes) -> bytes:
    return (struct.pack(">I", len(data)) + name + data +
            struct.pack(">I", zlib.crc32(name + data) & 0xFFFFFFFF))

def ihdr(w, h, bitdepth, colortype, interlace=0):
    return chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, bitdepth, colortype, 0, 0, interlace))

def idat(w, h, bpp_bytes, pixfill=0x7B):
    """Non-interlaced raw scanlines (filter byte 0 + packed row bytes), zlib-compressed."""
    raw = b"".join(
        b"\x00" + bytes((pixfill * (i + 1) + j) % 256 for j in range(bpp_bytes * w))
        for i in range(h))
    return chunk(b"IDAT", zlib.compress(raw, 6))

def iccp_profile() -> bytes:
    p = bytearray(128)
    struct.pack_into(">I", p, 0, 128)
    p[4:8] = b"none"
    struct.pack_into(">H", p, 8, 0x0210)
    p[12:16] = b"mntr"
    p[16:20] = b"RGB "
    p[36:40] = b"XYZ "
    p[40:44] = b"acsp"
    return bytes(p)

def iccp_chunk(name=b"icc"):
    comp = zlib.compress(iccp_profile(), 9)
    return chunk(b"iCCP", name + b"\x00" + b"\x00" + comp)

SIG = b"\x89PNG\r\n\x1a\n"

def finish(chunks):
    return SIG + b"".join(chunks) + chunk(b"IEND", b"")

SEEDS = {
    # IHDR-only basics per color mode (strict decode baseline, CRC/adler verified)
    "rgba8-basic": finish([ihdr(8, 8, 8, 6), idat(8, 8, 4)]),
    "gray1-basic": finish([ihdr(12, 4, 1, 0), idat(12, 4, 2)]),
    "gray16-basic": finish([ihdr(4, 4, 16, 0), idat(4, 4, 8)]),
    "ga8-basic": finish([ihdr(6, 6, 8, 4), idat(6, 6, 2)]),
    # sBIT variants for every colortype branch of readChunk_sBIT
    "gray8-sbit1": finish([ihdr(8, 8, 8, 0), chunk(b"sBIT", bytes((6,))), idat(8, 8, 1)]),
    "rgb8-sbit3": finish([ihdr(8, 8, 8, 2), chunk(b"sBIT", bytes((5, 6, 7))), idat(8, 8, 3)]),
    "pal8-sbit3": finish([ihdr(8, 2, 8, 3),
                          chunk(b"PLTE", bytes((255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 9, 9))),
                          chunk(b"tRNS", bytes((128, 64, 32, 255))),
                          chunk(b"bKGD", bytes((2,))),
                          chunk(b"sBIT", bytes((4, 5, 6))), idat(8, 2, 1)]),
    "ga8-sbit2": finish([ihdr(6, 6, 8, 4), chunk(b"sBIT", bytes((6, 5))), idat(6, 6, 2)]),
    "rgba16-sbit4": finish([ihdr(4, 4, 16, 6), chunk(b"sBIT", bytes((12, 14, 15, 16))),
                            idat(4, 4, 8)]),
    "gray16-sbit1-16": finish([ihdr(4, 4, 16, 0), chunk(b"sBIT", bytes((16,))), idat(4, 4, 8)]),
    # iCCP with an RGB-headed profile + gAMA/cHRM approximation chunks
    "rgb8-iccp": finish([ihdr(6, 6, 8, 2), iccp_chunk(), chunk(b"gAMA", struct.pack(">I", 45455)),
                         chunk(b"cHRM", struct.pack(">8I", 31270, 32900, 64000, 33000,
                                                    30000, 60000, 15000, 6000)),
                         idat(6, 6, 3)]),
    # unknown chunks in all three positions (retention path)
    "unknown-3pos": finish([ihdr(6, 6, 8, 2), chunk(b"prVt", b"before-PLTE"),
                            chunk(b"spVt", b"after-PLTE"), idat(6, 6, 3),
                            chunk(b"teVt", b"after-IDAT")]),
    # modern HDR/colour metadata chunks
    "hdr-meta": finish([ihdr(6, 6, 8, 2), chunk(b"cICP", bytes((9, 16, 0, 1))),
                        chunk(b"mDCV", struct.pack(">8HII", 20000, 10000, 40000, 20000,
                                                   8000, 4000, 15635, 16450, 10000, 1)),
                        chunk(b"cLLI", struct.pack(">II", 1000, 400)),
                        chunk(b"sRGB", bytes((0,))), idat(6, 6, 3)]),
    # eXIf + tEXt/zTXt/iTXt/tIME/pHYs
    "text-exif": finish([ihdr(6, 6, 8, 2), chunk(b"tEXt", b"Title\x00seed title"),
                         chunk(b"zTXt", b"Comment\x00\x00" + zlib.compress(b"compressed text", 9)),
                         chunk(b"iTXt", b"Key\x00\x00en\x00Key\x00utf8 text"),
                         chunk(b"tIME", struct.pack(">HBBBBB", 2026, 12, 13, 11, 30, 59)),
                         chunk(b"pHYs", struct.pack(">IIB", 2835, 2835, 1)),
                         chunk(b"eXIf", b"II" + struct.pack("<H", 42) + struct.pack("<I", 8) +
                               struct.pack("<H", 0)),
                         idat(6, 6, 3)]),
    # interlaced (Adam7 decode) with sBIT present
    "interlace-sbit": finish([ihdr(8, 8, 8, 2, interlace=1), chunk(b"sBIT", bytes((6, 7, 8))),
                              idat(8, 8, 3, pixfill=0x55)]),
    # partial file: no IEND (default decoder rejects; graceful error path)
    "partial-noend": SIG + ihdr(4, 4, 8, 6) + idat(4, 4, 4),
}

def main():
    out = sys.argv[1]
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in SEEDS.items():
            z.writestr(name, data)
    print("wrote %d seeds to %s" % (len(SEEDS), out))

if __name__ == "__main__":
    main()
