/*
LodePNG lodepng_util fuzzer (pipeline pair `icc-util`).

Threat model:
- Untrusted input: an ICC profile blob and raw RGBA pixels. lodepng_util.cpp is
  project-own code that parses untrusted ICC profiles (parseICC: tag tables,
  'curv'/'para' curve types, s15Fixed16 matrices, bounds-checked word compares)
  and drives the colour-conversion pipeline (convertToXYZ/convertFromXYZ/
  convertRGBModel) over that profile plus gAMA/cHRM/sRGB chunk values.
- Entry points: parseICC (static, reached via the public converters), curve
  evaluation (iccForwardTRC/iccBackwardTRC incl. LUT and parametric formulas),
  chromaticity matrix maths (invMatrix, getChrmMatrixXYZ, adaptation matrices),
  plus lodepng_util's PNG parse helpers (getChunkInfo/getChunks/getFilterTypes/
  getFilterTypesInterlaced) on raw fuzz bytes, and insertChunks round-trip.

Coverage rationale (2026-12-13 report): lodepng_util.cpp (1,460 lines) is NOT
compiled by the OSS-Fuzz build at all — 0% coverage, a missing-module build-scope
finding; the build-configuration change to compile it rides inside this pair.
Mutation-resistant gates justify structured seeds: parseICC requires magic words
('acsp' header family, tag signatures wtpt/rXYZ/gXYZ/bXYZ/chad/rTRC..., 'curv'
and 'para' data types with count fields) — cited lodepng_util.cpp:558-714.

Input layout (front-to-back cursor; missing bytes read as 0):
  [0]     model selector for state_in.info_png (%4): 0 iCCP, 1 gAMA+cHRM,
          2 sRGB, 3 none
  [1]     rendering intent (%4)
  [2]     w (%8), [3] h (%8) -> +1
  [4]     out selector (%2): 0 default (sRGB), 1 attach the same profile to out
  [5..6]  ICC blob size LE16 (%2048) + 1
  [..]    ICC blob bytes
  [..]    pixel bytes (RGBA8, tiled over w*h*4; missing filled from an LCG seeded
          by the first bytes)
No abort/property: sanitizers are the finding channel; all lodepng error returns
are graceful (documented positive error codes).
*/
#include "lodepng_util.h"
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

struct Reader {
  const uint8_t* p;
  size_t n;
  size_t pos = 0;
  explicit Reader(const uint8_t* data, size_t size) : p(data), n(size) {}
  uint8_t u8() { return pos < n ? p[pos++] : 0u; }
  unsigned u16() { return (unsigned)u8() | ((unsigned)u8() << 8); }
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 8 || size > (1u << 17)) return 0;
  Reader r(data, size);
  unsigned sel = r.u8() % 4;
  unsigned intent = r.u8() % 4;
  unsigned w = (r.u8() % 8) + 1;
  unsigned h = (r.u8() % 8) + 1;
  unsigned outsel = r.u8() % 2;
  unsigned iccsz = (r.u16() % 2048) + 1;
  std::vector<unsigned char> icc(iccsz);
  for (unsigned i = 0; i < iccsz; ++i) icc[i] = r.u8();

  lodepng::State st_in;
  st_in.info_raw.colortype = LCT_RGBA;
  st_in.info_raw.bitdepth = 8;
  if (sel == 0) {
    lodepng_set_icc(&st_in.info_png, "icc", icc.data(), iccsz);
  } else if (sel == 1) {
    st_in.info_png.gama_defined = 1;
    st_in.info_png.gama_gamma = 45455;
    st_in.info_png.chrm_defined = 1;
    st_in.info_png.chrm_white_x = 31270; st_in.info_png.chrm_white_y = 32900;
    st_in.info_png.chrm_red_x = 64000; st_in.info_png.chrm_red_y = 33000;
    st_in.info_png.chrm_green_x = 30000; st_in.info_png.chrm_green_y = 60000;
    st_in.info_png.chrm_blue_x = 15000; st_in.info_png.chrm_blue_y = 6000;
  } else if (sel == 2) {
    st_in.info_png.srgb_defined = 1;
    st_in.info_png.srgb_intent = intent;
  }

  std::vector<unsigned char> pix((size_t)w * h * 4);
  uint32_t lcg = 0x9e3779b9u * (unsigned)icc[0] + (unsigned)w + (unsigned)h;
  for (size_t i = 0; i < pix.size(); ++i) {
    if (r.pos < r.n) pix[i] = r.u8();
    else { lcg = lcg * 1664525u + 1013904223u; pix[i] = (unsigned char)(lcg >> 24); }
  }

  std::vector<float> xyz((size_t)w * h * 4);
  float wp[3] = {0.0f, 0.0f, 0.0f};
  if (lodepng::convertToXYZ(xyz.data(), wp, pix.data(), w, h, &st_in) == 0) {
    lodepng::State st_out;
    st_out.info_raw.colortype = LCT_RGBA;
    st_out.info_raw.bitdepth = 8;
    if (outsel == 1) lodepng_set_icc(&st_out.info_png, "icc", icc.data(), iccsz);
    std::vector<unsigned char> out(pix.size());
    lodepng::convertFromXYZ(out.data(), xyz.data(), w, h, &st_out, wp, intent);
    std::vector<unsigned char> out2(pix.size());
    lodepng::convertRGBModel(out2.data(), pix.data(), w, h, &st_out, &st_in, intent);
    std::vector<unsigned char> out3(pix.size());
    lodepng::convertToSrgb(out3.data(), pix.data(), w, h, &st_in);
  }

  /* lodepng_util PNG parse helpers over raw fuzz bytes (all graceful on error) */
  std::vector<unsigned char> png(data, data + size);
  std::vector<std::string> names[3];
  std::vector<std::vector<unsigned char> > chunks[3];
  lodepng::getChunks(names, chunks, png);
  std::vector<std::string> cnames;
  std::vector<size_t> csizes;
  lodepng::getChunkInfo(cnames, csizes, png);
  std::vector<unsigned char> ft;
  lodepng::getFilterTypes(ft, png);
  std::vector<std::vector<unsigned char> > fti;
  lodepng::getFilterTypesInterlaced(fti, png);
  lodepng::insertChunks(png, chunks);
  return 0;
}
