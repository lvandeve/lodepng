#!/usr/bin/env python3
"""Structured seed corpus generator for lodepng_encode_fuzzer (pair encode-roundtrip).

Emits seeds in the exact byte layout documented in lodepng_encode_fuzzer.cc
(fixed front-to-back cursor). Each seed targets a distinct dark encode-side region
identified in projects/lodepng/coverage-pipeline-report.md (Phase 2, 2026-12-13).

Usage: gen_encode_seeds.py <output_zip>
"""
import struct
import sys
import zipfile

PIX_OFF = 19
OPT_OFF = 1043  # pixel region is fixed at 1024 bytes

def printable(b: int) -> int:
    return 0x20 + (b % 0x5F)

def pixel_region(seed: int, fill: int = 0xA5) -> bytes:
    out = bytearray((fill * i) % 256 for i in range(1024))
    for i in range(0, 1024, 17):
        out[i] = (seed >> (i % 8)) & 0xFF
    return bytes(out)

def build_seed(combo_out, combo_in, w, h, npal=0,
               pal=None, pixseed=0x1234, pixfill=0xA5,
               auto_convert=1, force_palette=0, filter_palette_zero=1,
               text_compression=0, add_id=1, interlace=0, key_defined=0, use_lz77=1,
               btype=2, fstr=5, wsexp=11,
               bkgd=False, phys=False, time_=False, gama=False, chrm=False,
               srgb=False, cicp=False, iccp=None,
               exif=None, sbit=False, mdcv=False, clli=False, itext=False,
               text2=False, pal_alpha=False,
               text_key=b"Comment", text_str=b"fuzz seed text"):
    b = bytearray(4096)  # generous; sliced to actual length at the end
    b[0] = combo_out
    b[1] = combo_in
    b[2] = w - 1
    b[3] = h - 1
    b[4] = npal
    pal = pal or [(255, 0, 0), (0, 255, 0), (0, 0, 255), (128, 128, 128)]
    for i in range(12):
        b[5 + i] = pal[(i // 3) % 4][i % 3]
    struct.pack_into("<H", b, 17, pixseed)
    b[PIX_OFF:OPT_OFF] = pixel_region(pixseed, pixfill)
    o = OPT_OFF
    optA = (auto_convert | force_palette << 1 | filter_palette_zero << 2 |
            text_compression << 3 | add_id << 4 | interlace << 5 |
            key_defined << 6 | use_lz77 << 7)
    b[o] = optA; o += 1
    b[o] = btype; o += 1
    b[o] = fstr; o += 1
    b[o] = wsexp; o += 1
    togA = ((1 if bkgd else 0) | (2 if phys else 0) | (4 if time_ else 0) |
            (8 if gama else 0) | (16 if chrm else 0) | (32 if srgb else 0) |
            (64 if cicp else 0) | (128 if iccp is not None else 0))
    b[o] = togA; o += 1
    togB = ((1 if sbit else 0) | (2 if mdcv else 0) | (8 if clli else 0) |
            (16 if itext else 0) | (32 if text2 else 0) | (64 if pal_alpha else 0) |
            (4 if exif is not None else 0))
    b[o] = togB; o += 1
    b[o] = (len(text_key) - 1) % 12; o += 1   # harness klen = v%12+1
    b[o] = len(text_str) % 49; o += 1         # harness slen = v%49
    if sbit and not auto_convert:
        bd = [1, 2, 4, 8, 16, 8, 16, 1, 2, 4, 8, 8, 16, 8, 16][combo_out]
        v = max(1, min(bd, bd // 2 if bd > 1 else 1))
        for _ in range(4):
            b[o] = v - 1; o += 1              # harness reads %bd+1
    for ch in text_key[:12]:
        b[o] = printable(ch); o += 1
    for ch in text_str[:48]:
        b[o] = printable(ch); o += 1
    if phys:
        struct.pack_into("<H", b, o, 2835); o += 2
        struct.pack_into("<H", b, o, 2835); o += 2
        b[o] = 1; o += 1
    if time_:
        struct.pack_into("<H", b, o, 2026); o += 2
        b[o] = 12 - 1; o += 1                  # month = v%12+1
        b[o] = 13 - 1; o += 1                  # day = v%31+1
        b[o] = 11; o += 1
        b[o] = 22; o += 1
        b[o] = 33 % 61; o += 1
    if gama:
        b[o:o] = struct.pack("<I", 45455)[:3]; o += 3  # LE24
    if chrm:
        for v in (31270, 32900, 64000, 33000, 30000, 60000, 15000, 6000):
            struct.pack_into("<H", b, o, v); o += 2
    if srgb:
        b[o] = 0; o += 1
    if cicp:
        b[o:o+4] = bytes((9, 16, 0, 1)); o += 4
    if iccp is not None:
        struct.pack_into("<H", b, o, 127); o += 2  # size = v%512+1 = 128
        b[o:o+len(icc_bytes())] = icc_bytes(); o += len(icc_bytes())
    if mdcv:
        for v in (20000, 10000, 40000, 20000, 8000, 4000, 15635, 16450):
            struct.pack_into("<H", b, o, v); o += 2
        struct.pack_into("<I", b, o, 10000); o += 4
        struct.pack_into("<I", b, o, 1); o += 4
    if clli:
        struct.pack_into("<I", b, o, 1000); o += 4
        struct.pack_into("<I", b, o, 400); o += 4
    if exif is not None:
        e = exif_bytes()
        b[o] = len(e) - 1; o += 1              # size = v%128+1
        b[o:o+len(e)] = e; o += len(e)
    return bytes(b[:o])

def icc_bytes():
    """Minimal RGB-headed profile blob: 'acsp' signature + 'RGB ' at 16..19."""
    p = bytearray(128)
    struct.pack_into(">I", p, 0, 128)          # profile size
    p[4:8] = b"none"
    struct.pack_into(">H", p, 8, 0x0210)       # version
    p[12:16] = b"mntr"
    p[16:20] = b"RGB "                         # data colour space -> isRGBICCProfile
    p[36:40] = b"XYZ "
    p[40:44] = b"acsp"                         # signature
    return bytes(p)

def exif_bytes():
    """Tiny TIFF-style Exif blob ('II' marker + minimal IFD0)."""
    b = bytearray(b"II" + struct.pack("<H", 42) + struct.pack("<I", 8))
    b += struct.pack("<H", 1)                  # one entry
    b += struct.pack("<HHI", 0x0100, 3, 16)    # ImageWidth, SHORT, 16
    b += struct.pack("<I", 0)                  # next IFD
    return bytes(b)

SEEDS = {
    "rgba8-auto-minsum": dict(combo_out=13, combo_in=13, w=16, h=16, pixseed=0x0101),
    "rgba8-pinned-btype0": dict(combo_out=13, combo_in=13, w=8, h=8,
                                auto_convert=0, btype=0, fstr=0, pixseed=0x0202),
    "rgb8-btype1": dict(combo_out=5, combo_in=5, w=12, h=12, btype=1, fstr=4,
                        auto_convert=0, pixseed=0x0303),
    "gray1-pinned": dict(combo_out=0, combo_in=0, w=10, h=10, auto_convert=0,
                         btype=2, fstr=6, pixseed=0x0404, pixfill=0x33),
    "gray16-auto": dict(combo_out=4, combo_in=4, w=6, h=6, btype=2, pixseed=0x0505,
                        pixfill=0x77),
    "pal8-alpha": dict(combo_out=10, combo_in=10, w=14, h=14, npal=8, auto_convert=0,
                       btype=2, pal_alpha=True, pixseed=0x0606),
    "pal4-auto": dict(combo_out=9, combo_in=9, w=11, h=11, npal=16, auto_convert=1,
                      pixseed=0x0707),
    "key-rgb": dict(combo_out=5, combo_in=5, w=9, h=9, key_defined=True,
                    pixseed=0x0808),
    "interlace-rgba": dict(combo_out=13, combo_in=13, w=15, h=15, interlace=1,
                           pixseed=0x0909),
    "interlace-gray16-pinned": dict(combo_out=4, combo_in=4, w=7, h=7, interlace=1,
                                    auto_convert=0, pixseed=0x0a0a),
    "texts-ztxt-itext": dict(combo_out=13, combo_in=13, w=10, h=10,
                             text_compression=True, itext=True, text2=True,
                             text_key=b"Title", text_str=b"seed text 0b", pixseed=0x0b0b),
    "anc-bkgd-phys-time": dict(combo_out=13, combo_in=13, w=10, h=10,
                               auto_convert=0, bkgd=True, phys=True, time_=True,
                               pixseed=0x0c0c),
    "anc-gama-chrm-srgb-cicp": dict(combo_out=5, combo_in=5, w=8, h=8, gama=True,
                                    chrm=True, srgb=True, cicp=True, pixseed=0x0d0d),
    "iccp-rgb": dict(combo_out=13, combo_in=13, w=8, h=8, iccp=True, pixseed=0x0e0e),
    "sbit-gray16-pinned": dict(combo_out=4, combo_in=4, w=6, h=6, auto_convert=0,
                               sbit=True, pixseed=0x0f0f),
    "mdcv-clli-exif": dict(combo_out=13, combo_in=13, w=8, h=8, mdcv=True, clli=True,
                           exif=True, pixseed=0x1010),
    "predefined-filters": dict(combo_out=10, combo_in=10, w=9, h=9, npal=4,
                               auto_convert=0, filter_palette_zero=0, fstr=8,
                               pixseed=0x1111),
    "bruteforce-gray8": dict(combo_out=3, combo_in=3, w=4, h=4, fstr=7, btype=1,
                             pixseed=0x1212),
}

def main():
    out = sys.argv[1]
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, kw in SEEDS.items():
            z.writestr(name, build_seed(**kw))
    print("wrote %d seeds to %s" % (len(SEEDS), out))

if __name__ == "__main__":
    main()
