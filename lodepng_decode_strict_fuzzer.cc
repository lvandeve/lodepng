/*
LodePNG strict-decode + chunk-inspection fuzzer (pipeline pair `decode-strict-chunks`).

Threat model:
- Untrusted input: the fuzz bytes are a PNG file. Unlike the production harness,
  this target runs the decoder with ALL checksum verification ON (chunk CRCs,
  adler32, nlen) — the paths dark on production because the existing harness sets
  ignore_crc/ignore_adler32 — and drives the public per-chunk inspection API
  (lodepng_inspect_chunk dispatch incl. readChunk_sBIT and the rarely-mutated
  ancillary readers) plus unknown-chunk retention.
- Property: none asserted beyond liveness; findings come from sanitizers. Every
  lodepng error return on corrupt input is graceful by design; the harness ignores
  error codes and never aborts on them.

Coverage rationale (2026-12-13 report, projects/lodepng/coverage-pipeline-report.md):
lodepng_inspect_chunk public dispatch (~60 lines), readChunk_sBIT (39), strict CRC
verify path, adler32/update_adler32 (~72), unknown-chunk retention + lodepng_chunk_append (44).
Seeds carry valid CRCs and adler32 (mutation-resistant gates: chunk-name magics +
CRC32 + adler32, cited above); dictionary = PNG chunk-name tokens.
*/
#include "lodepng.h"
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 8 || size > (1u << 20)) return 0;

  /* pass 1: strict decode, keep the PNG's own color type (CRC + adler32 verified) */
  {
    lodepng::State state; /* decoder defaults: ignore_crc=0, ignore_adler32=0 */
    state.decoder.color_convert = 0;
    std::vector<unsigned char> image;
    unsigned w, h;
    lodepng::decode(image, w, h, state, data, size);
  }

  /* pass 2: strict decode with conversion to RGBA (checksums + conversion paths) */
  if (size <= 65536) {
    lodepng::State state;
    state.info_raw.colortype = LCT_RGBA;
    state.info_raw.bitdepth = 8;
    std::vector<unsigned char> image;
    unsigned w, h;
    lodepng::decode(image, w, h, state, data, size);
  }

  /* pass 3: decode retaining unknown chunks (exercises lodepng_chunk_append) */
  if (size <= 65536) {
    lodepng::State state;
    state.decoder.remember_unknown_chunks = 1;
    state.decoder.read_text_chunks = 1;
    state.decoder.color_convert = 0;
    std::vector<unsigned char> image;
    unsigned w, h;
    lodepng::decode(image, w, h, state, data, size);
  }

  /* pass 4: public per-chunk inspection API over the raw chunk stream */
  {
    lodepng::State state;
    state.decoder.color_convert = 0;
    size_t pos = 8; /* skip PNG signature */
    unsigned count = 0;
    while (pos + 12 <= size && count++ < 64) {
      lodepng_inspect_chunk(&state, pos, data, size);
      /* bounds-checked public iteration */
      const unsigned char* chunk = data + pos;
      const unsigned char* end = data + size;
      const unsigned char* next = lodepng_chunk_next_const(chunk, end);
      if (next <= chunk || next > end) break;
      pos = (size_t)(next - data);
    }
  }
  return 0;
}
