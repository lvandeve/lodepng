#!/usr/bin/env python3
"""Structured seed corpus for lodepng_util_fuzzer (pair icc-util).

Builds ICC profile skeletons that satisfy parseICC's structural contract
(lodepng_util.cpp:558-714): >=132 bytes, version at 8, inputspace at 16
('RGB '/'GRAY'), illuminant s15Fixed16 at 68, numtags at 128, 12-byte tag
entries with in-bounds offsets/sizes, magic-typed tag data ('XYZ ', 'curv',
'para', 'sf32'). Each seed wraps the profile in the harness input layout
documented in lodepng_util_fuzzer.cc.

Usage: gen_icc_seeds.py <output_zip>
"""
import struct
import sys
import zipfile

def s15f16(x: float) -> bytes:
    return struct.pack(">i", int(round(x * 65536.0)))

def xyz_tag(x, y, z):
    return b"XYZ " + b"\0" * 4 + s15f16(x) + s15f16(y) + s15f16(z)

def curv_tag(points=None, gamma=None):
    body = b"curv" + b"\0" * 4
    if points is None:
        if gamma is None:  # linear
            body += struct.pack(">I", 0)
        else:
            body += struct.pack(">I", 1) + struct.pack(">H", int(gamma * 256)) + b"\0\0"
    else:
        body += struct.pack(">I", len(points)) + b"".join(struct.pack(">H", v) for v in points)
    return body

def para_tag(ptype, gamma=2.4, a=0.9479, b=0.0521, c=0.0774, d=0.04045, e=0.0, f=0.0):
    body = b"para" + b"\0" * 4 + struct.pack(">H", ptype) + b"\0\0" + s15f16(gamma)
    if ptype >= 1:
        body += s15f16(a) + s15f16(b)
    if ptype >= 2:
        body += s15f16(c)
    if ptype >= 3:
        body += s15f16(d)
    if ptype == 4:
        body += s15f16(e) + s15f16(f)
    return body

def chad_tag(m):
    return b"sf32" + b"\0" * 4 + b"".join(s15f16(v) for v in m)

def icc_profile(space=b"RGB ", tags=None):
    if tags is None:
        tags = [
            (b"wtpt", xyz_tag(0.9642, 1.0, 0.8249)),
            (b"rXYZ", xyz_tag(0.4360, 0.2225, 0.0139)),
            (b"gXYZ", xyz_tag(0.3851, 0.7168, 0.0970)),
            (b"bXYZ", xyz_tag(0.1431, 0.0606, 0.7141)),
            (b"rTRC", curv_tag(gamma=2.2)),
            (b"gTRC", curv_tag(gamma=2.2)),
            (b"bTRC", curv_tag(gamma=2.2)),
        ]
    num = len(tags)
    table_off = 132
    data_off = table_off + 12 * num
    table = b""
    blob = b""
    for sig, data in tags:
        table += sig + struct.pack(">II", data_off + len(blob), len(data))
        blob += data
    hdr = bytearray(132)
    struct.pack_into(">I", hdr, 0, data_off + len(blob))
    hdr[4:8] = b"none"
    struct.pack_into(">I", hdr, 8, 0x02100000)
    hdr[12:16] = b"mntr"
    hdr[16:20] = space
    hdr[36:40] = b"acsp"
    hdr[68:80] = s15f16(0.9642) + s15f16(1.0) + s15f16(0.8249)
    struct.pack_into(">I", hdr, 128, num)
    return bytes(hdr) + table + blob

def wrap(icc, sel=0, intent=1, w=4, h=4, outsel=0, pixels=b""):
    b = bytearray()
    b.append(sel)
    b.append(intent)
    b.append(w - 1)
    b.append(h - 1)
    b.append(outsel)
    b += struct.pack("<H", len(icc) - 1)
    b += icc
    b += pixels
    return bytes(b)

def png_bytes():
    import zlib
    def chunk(name, data):
        return (struct.pack(">I", len(data)) + name + data +
                struct.pack(">I", zlib.crc32(name + data) & 0xFFFFFFFF))
    sig = b"\x89PNG\r\n\x1a\n"
    ihdr = chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0))
    raw = b"".join(b"\x00" + bytes((i * 7 + j) % 256 for j in range(12)) for i in range(4))
    idat = chunk(b"IDAT", zlib.compress(raw, 6))
    phys = chunk(b"pHYs", struct.pack(">IIB", 2835, 2835, 1))
    unk = chunk(b"prVt", b"x")
    return sig + ihdr + phys + unk + idat + chunk(b"IEND", b"")
D50 = xyz_tag(0.9642, 1.0, 0.8249)
PRIMS = [xyz_tag(0.4360, 0.2225, 0.0139), xyz_tag(0.3851, 0.7168, 0.0970),
         xyz_tag(0.1431, 0.0606, 0.7141)]

SEEDS = {
    "rgb-matrix-gamma22": wrap(icc_profile()),
    "rgb-matrix-lut": wrap(icc_profile(tags=[
        (b"wtpt", D50)] + [(n, p) for n, p in zip(
            (b"rXYZ", b"gXYZ", b"bXYZ"), PRIMS)] + [
        (b"rTRC", curv_tag(points=[int((i / 255.0) * 65535) for i in range(256)])),
        (b"gTRC", curv_tag(points=[int((i / 255.0) * 65535) for i in range(256)])),
        (b"bTRC", curv_tag(points=[int((i / 255.0) * 65535) for i in range(256)])),
    ])),
    "rgb-para4": wrap(icc_profile(tags=[
        (b"wtpt", D50),
        (b"rXYZ", PRIMS[0]), (b"gXYZ", PRIMS[1]), (b"bXYZ", PRIMS[2]),
        (b"rTRC", para_tag(4)), (b"gTRC", para_tag(4)), (b"bTRC", para_tag(4)),
    ]), intent=3),
    "gray-para0": wrap(icc_profile(space=b"GRAY", tags=[(b"wtpt", D50), (b"kTRC", para_tag(0))])),
    "rgb-chad-lut": wrap(icc_profile(tags=[
        (b"wtpt", D50),
        (b"rXYZ", PRIMS[0]), (b"gXYZ", PRIMS[1]), (b"bXYZ", PRIMS[2]),
        (b"chad", chad_tag([1.0, 0, 0, 0, 1.0, 0, 0, 0, 1.0])),
        (b"rTRC", curv_tag(points=[0, 8191, 16383, 24575, 32767, 40959, 49151, 57343, 65535])),
        (b"gTRC", curv_tag(gamma=2.2)),
        (b"bTRC", curv_tag(points=[0, 13107, 26214, 39321, 52428, 65535])),
    ]), outsel=1),
    "rgb-linear": wrap(icc_profile(tags=[
        (b"wtpt", D50),
        (b"rXYZ", PRIMS[0]), (b"gXYZ", PRIMS[1]), (b"bXYZ", PRIMS[2]),
        (b"rTRC", curv_tag()), (b"gTRC", curv_tag()), (b"bTRC", curv_tag()),
    ]), sel=1),
    "crazy-count": wrap(icc_profile(tags=[
        (b"wtpt", D50),
        (b"rTRC", b"curv" + b"\0" * 4 + struct.pack(">I", 0x01000011)),
    ])),
    "truncated-tags": wrap(icc_profile(tags=[])[:136]),
    "rgb-mixed-trc": wrap(icc_profile(tags=[
        (b"wtpt", D50),
        (b"rXYZ", PRIMS[0]), (b"gXYZ", PRIMS[1]), (b"bXYZ", PRIMS[2]),
        (b"rTRC", curv_tag(gamma=2.2)),
        (b"gTRC", para_tag(2)),
        (b"bTRC", curv_tag(points=[0, 21845, 43690, 65535])),
    ])),
    "full-png-input": png_bytes(),
}

def main():
    out = sys.argv[1]
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in SEEDS.items():
            z.writestr(name, data)
    print("wrote %d seeds to %s" % (len(SEEDS), out))

if __name__ == "__main__":
    main()
