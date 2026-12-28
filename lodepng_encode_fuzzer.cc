/*
LodePNG encode-direction fuzzer (OSS-Fuzz coverage pipeline pair `encode-roundtrip`).

Threat model:
- Untrusted input: the fuzz bytes drive BOTH the raw pixel buffer and every encoder
  option / ancillary-metadata field that lodepng exposes (color modes, palette, key,
  zlib settings, filter strategy, interlace, tEXt/iTXt/zTXt, tIME, pHYs, bKGD, gAMA,
  cHRM, sRGB, cICP, mDCV, cLLI, sBIT, iCCP, eXIf). This mirrors an application
  encoding attacker-influenced pixels/metadata (e.g. image re-encoding services).
- Entry points: lodepng::encode -> lodepng_encode (whole encoder: auto_convert/color
  stats, scanline filter selection, deflate fixed/dynamic/no-compression, LZ77 hash
  chains, package-merge huffman, Adam7 interlace, ancillary chunk writers, crc32).
- Property: any input the encoder accepts (error == 0) must decode again with a strict
  default decoder (CRC + adler32 verification on) with identical width/height, and
  pixel-identically when the output color mode was pinned (auto_convert = 0 and
  identical in/out color modes). Violations abort -> classified as findings.

Why this target (coverage 2026-12-13): production harness is decode-only; the entire
encode direction of lodepng.cpp (~1700 dark lines) is unreached, see
projects/lodepng/coverage-pipeline-report.md.

Input layout: a fixed front-to-back cursor (missing trailing bytes read as 0), so
seeds are byte-exact and mutation of any byte has local effect. See gen_encode_seeds.py
which emits seeds in this exact layout.

  [0]       combo_out  (output color mode index, %15)
  [1]       combo_in   (input pixel color mode index, %15)
  [2]       w - 1      (w in 1..16)
  [3]       h - 1      (h in 1..16)
  [4]       palette entry count (0..16)
  [5..16]   4 RGB palette triplets (entries cycle through these)
  [17..18]  pixel seed (LE16) for deterministic fill of the unread pixel region
  [19..1042] pixel bytes (up to 1024, tiled over the raw buffer)
  [1043]    optA bits: 0 auto_convert, 1 force_palette, 2 filter_palette_zero,
            3 text_compression, 4 add_id, 5 interlace, 6 key_defined, 7 use_lz77
  [1044]    btype (0..3)
  [1045]    filter_strategy (%9; LFS_PREDEFINED handled separately below)
  [1046]    windowsize exponent (1 << (v%16), max 32768)
  [1047]    toggles A: 0 bKGD, 1 pHYs, 2 tIME, 3 gAMA, 4 cHRM, 5 sRGB, 6 cICP, 7 iCCP
  [1048]    toggles B: 0 eXIf, 1 sBIT, 2 mDCV, 3 cLLI, 4 iTXt, 5 second tEXt,
            6 palette alpha != 255
  [1049]    text key length (1..12)
  [1050]    text string length (0..48)
  [1051..]  text bytes (sanitized to printable ASCII, no NUL)
  then:     6 tIME bytes (LE16 year, month %12+1, day %31+1, hour, min, sec %61)
            5 pHYs bytes (LE16 x, LE16 y, unit %2)
            3 gAMA bytes (LE24 gamma*100000, unvalidated by design)
            16 cHRM bytes (8 x LE16)
            1 sRGB byte (intent %4)
            4 cICP bytes
            20 mDCV bytes (10 x LE16)
            8 cLLI bytes (2 x LE32)
            4 sBIT bytes (each %16 + 1, clamped to the pinned output bitdepth)
            LE16 iCCP size (1..512) + bytes
            1 eXIf size (1..128) + bytes

Contract notes (fuzzer-fault avoidance):
- bKGD and sBIT are only enabled when auto_convert is OFF: their values are only
  spec-valid for the pinned output color mode, and auto_convert may legally pick a
  different mode/bitdepth, which would make the round-trip decode fail spuriously.
- sBIT values are clamped to 1..bitdepth of the pinned output color mode.
- LFS_PREDEFINED uses a 7*h+16 entry buffer of values 0..4 (valid PNG filter types;
  one entry per scanline; extra entries unused).
*/
#include "lodepng.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Reader {
  const uint8_t* p;
  size_t n;
  size_t pos = 0;
  explicit Reader(const uint8_t* data, size_t size) : p(data), n(size) {}
  uint8_t u8() { return pos < n ? p[pos++] : 0u; }
  unsigned u16() { return (unsigned)u8() | ((unsigned)u8() << 8); }
  unsigned u24() { return u16() | ((unsigned)u8() << 16); }
  unsigned u32() { return u16() | ((unsigned)u16() << 16); }
};

const size_t kNumCombinations = 15;
LodePNGColorType colortypes[kNumCombinations] = {
    LCT_GREY, LCT_GREY, LCT_GREY, LCT_GREY, LCT_GREY,
    LCT_RGB, LCT_RGB, LCT_PALETTE, LCT_PALETTE, LCT_PALETTE, LCT_PALETTE,
    LCT_GREY_ALPHA, LCT_GREY_ALPHA, LCT_RGBA, LCT_RGBA};
unsigned bitdepths[kNumCombinations] = {
    1, 2, 4, 8, 16, 8, 16, 1, 2, 4, 8, 8, 16, 8, 16};

uint8_t printable(uint8_t b) {
  uint8_t c = 0x20 + (b % 0x5f); /* 0x20..0x7e, no NUL */
  return c;
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 19) return 0;
  Reader r(data, size);

  unsigned combo_out = r.u8() % kNumCombinations;
  unsigned combo_in = r.u8() % kNumCombinations;
  unsigned w = (r.u8() % 16) + 1;
  unsigned h = (r.u8() % 16) + 1;
  unsigned npal = r.u8() % 17;
  uint8_t pal[12];
  for (unsigned i = 0; i < 12; ++i) pal[i] = r.u8();
  unsigned pixseed = r.u16();
  uint8_t pix[1024];
  size_t have = 0;
  uint32_t lcg = pixseed * 2654435761u + 1u;
  for (size_t i = 0; i < sizeof(pix); ++i) {
    if (r.pos >= 1043) break; /* pixel region is fixed-size */
    pix[have++] = r.u8();
  }
  for (size_t i = have; i < sizeof(pix); ++i) {
    lcg = lcg * 1664525u + 1013904223u;
    pix[i] = (uint8_t)(lcg >> 24);
  }
  if (r.pos < 1043) r.pos = 1043; /* options region starts here */

  uint8_t optA = r.u8(), btype = r.u8(), fstr_b = r.u8(), wsexp = r.u8();
  uint8_t togA = r.u8(), togB = r.u8(), klen_b = r.u8(), slen_b = r.u8();

  lodepng::State state;
  state.info_raw.colortype = colortypes[combo_in];
  state.info_raw.bitdepth = bitdepths[combo_in];
  state.info_png.color.colortype = colortypes[combo_out];
  state.info_png.color.bitdepth = bitdepths[combo_out];

  for (unsigned i = 0; i < npal; ++i) {
    unsigned j = (i % 4) * 3;
    lodepng_palette_add(&state.info_raw, pal[j], pal[j + 1], pal[j + 2], 255);
    lodepng_palette_add(&state.info_png.color, pal[j], pal[j + 1], pal[j + 2], 255);
  }
  if (npal > 0 && (togB & 0x40)) {
    /* palette alpha < 255 -> tRNS palette path on encode; raw round-trip keeps indices */
    unsigned last = npal - 1;
    state.info_png.color.palette[last * 4 + 3] = (unsigned char)(pixseed & 0xff ? (pixseed & 0xff) : 128);
    state.info_raw.palette[last * 4 + 3] = state.info_png.color.palette[last * 4 + 3];
  }
  if (togA & 0x40 && (colortypes[combo_in] == LCT_GREY || colortypes[combo_in] == LCT_RGB)) {
    state.info_raw.key_defined = 1;
    state.info_raw.key_r = pixseed & 0xffff;
    state.info_raw.key_g = (pixseed * 3) & 0xffff;
    state.info_raw.key_b = (pixseed * 7) & 0xffff;
  }

  unsigned auto_convert = optA & 1;
  /* bKGD (bit0 of togA) and sBIT (bit1 of togB) only with pinned output color mode */
  if (!auto_convert && (togA & 1)) {
    state.info_png.background_defined = 1;
    state.info_png.background_r = pixseed & 0xffff;
    state.info_png.background_g = (pixseed * 5) & 0xffff;
    state.info_png.background_b = (pixseed * 11) & 0xffff;
    if (colortypes[combo_out] == LCT_PALETTE && npal > 0) {
      /* for a palette color mode bKGD is a palette index: caller contract */
      state.info_png.background_r %= npal;
    }
  }
  if (!auto_convert && (togB & 1)) {
    unsigned bd = bitdepths[combo_out];
    unsigned v1 = (r.u8() % bd) + 1, v2 = (r.u8() % bd) + 1;
    unsigned v3 = (r.u8() % bd) + 1, v4 = (r.u8() % bd) + 1;
    state.info_png.sbit_defined = 1;
    state.info_png.sbit_r = v1;
    state.info_png.sbit_g = v2;
    state.info_png.sbit_b = v3;
    state.info_png.sbit_a = v4;
  }
  /* encoder settings */
  state.encoder.auto_convert = auto_convert;
  state.encoder.filter_palette_zero = (optA >> 2) & 1;
  unsigned fstr = fstr_b % 9;
  if (fstr == 8) { /* LFS_PREDEFINED with contract-compliant buffer */
    state.encoder.filter_strategy = LFS_PREDEFINED;
    size_t nf = (size_t)h * 7 + 16;
    static uint8_t pf[16 * 7 + 16];
    for (size_t i = 0; i < nf; ++i) pf[i] = (uint8_t)((pixseed >> (i % 13)) % 5); /* valid PNG filter bytes 0..4 */
    state.encoder.predefined_filters = pf;
  } else {
    state.encoder.filter_strategy = (LodePNGFilterStrategy)fstr;
  }
  state.encoder.zlibsettings.btype = btype % 4;
  state.encoder.zlibsettings.use_lz77 = (optA >> 7) & 1;
  state.encoder.zlibsettings.windowsize = 1u << (wsexp % 16);
  state.encoder.force_palette = (optA >> 1) & 1;
  state.encoder.text_compression = (optA >> 3) & 1;
  state.encoder.add_id = (optA >> 4) & 1;
  state.info_png.interlace_method = (optA >> 5) & 1;

  /* text chunks (bytes consumed through the cursor, generator mirrors this order) */
  unsigned klen = (klen_b % 12) + 1, slen = slen_b % 49;
  std::string k1 = "k", s1 = "s";
  for (unsigned i = 0; i < klen; ++i) k1.push_back((char)printable(r.u8()));
  for (unsigned i = 0; i < slen; ++i) s1.push_back((char)printable(r.u8()));
  lodepng_add_text(&state.info_png, k1.c_str(), s1.c_str());
  if (togB & 0x20) lodepng_add_text(&state.info_png, (k1 + "2").c_str(), (s1 + "2").c_str());
  if (togB & 0x10)
    lodepng_add_itext(&state.info_png, k1.c_str(), "en", (k1 + "t").c_str(), (s1 + "i").c_str());

  /* ancillary metadata */
  if (togA & 2) { state.info_png.phys_defined = 1; state.info_png.phys_x = r.u16(); state.info_png.phys_y = r.u16(); state.info_png.phys_unit = r.u8() % 2; }
  if (togA & 4) { state.info_png.time_defined = 1; state.info_png.time.year = r.u16(); state.info_png.time.month = r.u8() % 12 + 1; state.info_png.time.day = r.u8() % 31 + 1; state.info_png.time.hour = r.u8() % 24; state.info_png.time.minute = r.u8() % 60; state.info_png.time.second = r.u8() % 61; }
  if (togA & 8) { state.info_png.gama_defined = 1; state.info_png.gama_gamma = r.u24(); }
  if (togA & 16) { state.info_png.chrm_defined = 1; state.info_png.chrm_white_x = r.u16(); state.info_png.chrm_white_y = r.u16(); state.info_png.chrm_red_x = r.u16(); state.info_png.chrm_red_y = r.u16(); state.info_png.chrm_green_x = r.u16(); state.info_png.chrm_green_y = r.u16(); state.info_png.chrm_blue_x = r.u16(); state.info_png.chrm_blue_y = r.u16(); }
  if (togA & 32) { state.info_png.srgb_defined = 1; state.info_png.srgb_intent = r.u8() % 4; }
  if (togA & 64) { state.info_png.cicp_defined = 1; state.info_png.cicp_color_primaries = r.u8(); state.info_png.cicp_transfer_function = r.u8(); state.info_png.cicp_matrix_coefficients = r.u8(); state.info_png.cicp_video_full_range_flag = r.u8() % 2; }
  if (togA & 128) {
    unsigned iccsz = (r.u16() % 512) + 1;
    std::vector<uint8_t> icc(iccsz);
    for (unsigned i = 0; i < iccsz; ++i) icc[i] = r.u8();
    lodepng_set_icc(&state.info_png, "icc", icc.data(), iccsz);
  }
  if (togB & 2) { state.info_png.mdcv_defined = 1; state.info_png.mdcv_red_x = r.u16(); state.info_png.mdcv_red_y = r.u16(); state.info_png.mdcv_green_x = r.u16(); state.info_png.mdcv_green_y = r.u16(); state.info_png.mdcv_blue_x = r.u16(); state.info_png.mdcv_blue_y = r.u16(); state.info_png.mdcv_white_x = r.u16(); state.info_png.mdcv_white_y = r.u16(); state.info_png.mdcv_max_luminance = r.u32(); state.info_png.mdcv_min_luminance = r.u32(); }
  if (togB & 8) { state.info_png.clli_defined = 1; state.info_png.clli_max_cll = r.u32(); state.info_png.clli_max_fall = r.u32(); }
  if (togB & 4) {
    unsigned exisz = (r.u8() % 128) + 1;
    std::vector<uint8_t> exi(exisz);
    if (exisz >= 2) { exi[0] = 'I'; exi[1] = 'I'; }
    for (unsigned i = 2; i < exisz; ++i) exi[i] = r.u8();
    lodepng_set_exif(&state.info_png, exi.data(), exisz);
  }
  /* raw pixel buffer in the input color mode */
  LodePNGColorMode rawcm;
  lodepng_color_mode_init(&rawcm);
  rawcm.colortype = colortypes[combo_in];
  rawcm.bitdepth = bitdepths[combo_in];
  size_t rawsize = lodepng_get_raw_size(w, h, &rawcm);
  std::vector<unsigned char> image(rawsize);
  for (size_t i = 0; i < rawsize; ++i) image[i] = pix[i % sizeof(pix)];
  /* lodepng's raw buffer packs bits flat across rows (see lodepng_get_raw_size_lct);
     canonicalise only the trailing bits of the flat buffer beyond w*h*bpp */
  unsigned bppv = (unsigned)lodepng_get_bpp(&rawcm);
  size_t totalbits = (size_t)w * h * bppv;
  if (bppv < 8 && totalbits < rawsize * 8) {
    unsigned trail = (unsigned)(rawsize * 8 - totalbits);
    image[rawsize - 1] &= (unsigned char)(0xffu << trail);
  }

  /* encode (C++ wrapper: exercises lodepng::encode over lodepng_encode) */
  std::vector<unsigned char> encoded;
  unsigned error = lodepng::encode(encoded, image.data(), w, h, state);

  if (error == 0) {
    /* strict round-trip: default decoder state verifies CRC and adler32;
       color_convert pinned off so the raw output matches the pinned color mode */
    lodepng::State state2;
    state2.decoder.color_convert = 0;
    std::vector<unsigned char> back;
    unsigned w2, h2;
    unsigned derror = lodepng::decode(back, w2, h2, state2, encoded.data(), encoded.size());
    if (derror != 0) {
      /* encode produced a PNG that a strict decoder rejects: property violation */
      fprintf(stderr, "PROPVIOL derror=%u encsize=%zu combo_out=%u combo_in=%d w=%u h=%u auto=%u fp=%u ilace=%u npal=%u\n",
              derror, encoded.size(), combo_out, combo_in, w, h, auto_convert,
              state.encoder.force_palette, state.info_png.interlace_method,
              (unsigned)state.info_png.color.palettesize);
      abort();
    }
    if (w2 != w || h2 != h) abort();
    if (!auto_convert && combo_in == combo_out) {
      /* pinned identical raw color modes: pixels must round-trip exactly.
         Compare only the meaningful bits (flat buffer trailing bits are
         unspecified by the PNG raw layout). */
      LodePNGColorMode outcm;
      lodepng_color_mode_init(&outcm);
      outcm.colortype = colortypes[combo_out];
      outcm.bitdepth = bitdepths[combo_out];
      size_t backsize = lodepng_get_raw_size(w2, h2, &outcm);
      if (back.size() != backsize) abort();
      size_t cmpbytes = totalbits / 8;
      if (memcmp(back.data(), image.data(), cmpbytes) != 0) abort();
      if (totalbits % 8) {
        unsigned char trailmask = (unsigned char)(0xffu << (8 - totalbits % 8));
        if ((back[cmpbytes] & trailmask) != (image[cmpbytes] & trailmask)) abort();
      }
      lodepng_color_mode_cleanup(&outcm);
    }
  }
  lodepng_color_mode_cleanup(&rawcm);
  return 0;
}
