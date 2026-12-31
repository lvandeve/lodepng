/*
LodePNG Unit Test

Copyright (c) 2005-2027 Lode Vandevenne

This software is provided 'as-is', without any express or implied
warranty. In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
    claim that you wrote the original software. If you use this software
    in a product, an acknowledgment in the product documentation would be
    appreciated but is not required.

    2. Altered source versions must be plainly marked as such, and must not be
    misrepresented as being the original software.

    3. This notice may not be removed or altered from any source
    distribution.
*/

#include "lodepng_unittest.h"


TEST(Chunks, DuplicatePaletteChunks) {
  // 2x1 palette image, indices 0 and 1. The PNG specification allows at
  // most one PLTE and one tRNS chunk, both before the IDAT chunks, and the
  // PLTE length must be a multiple of 3. Accepting a second PLTE/tRNS (or
  // one after IDAT) silently replaces or merges the palette/alpha values,
  // so the same file renders differently in different decoders.
  // Duplicate PLTE after tRNS (second palette would reset the alpha values)
  testBase64Image("iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4AAAABlBMVEX/AAAA/wDSh+9xAAAAAnRSTlMAgJsrThgAAAAGUExURQAA////AFbedqEAAAALSURBVHicY2BgBAAABAACv3o/SgAAAABJRU5ErkJggg==", true, 2, 1, "");
  // Duplicate tRNS (alpha values from both chunks would be merged)
  testBase64Image("iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4AAAABlBMVEX/AAAA/wDSh+9xAAAAAnRSTlMAAHaTzTgAAAABdFJOU/9t5DfrAAAAC0lEQVR4nGNgYAQAAAQAAr96P0oAAAAASUVORK5CYII=", true, 2, 1, "");
  // PLTE after IDAT
  testBase64Image("iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4AAAAC0lEQVR4nGNgYAQAAAQAAr96P0oAAAAGUExURf8AAAD/ANKH73EAAAAASUVORK5CYII=", true, 2, 1, "");
  // tRNS after IDAT
  testBase64Image("iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4AAAABlBMVEX/AAAA/wDSh+9xAAAAC0lEQVR4nGNgYAQAAAQAAr96P0oAAAACdFJOUwCAmytOGAAAAABJRU5ErkJggg==", true, 2, 1, "");
  // PLTE length not a multiple of 3
  testBase64Image("iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4AAAABFBMVEX/AABjvh2YaQAAAAtJREFUeJxjYGAEAAAEAAK/ej9KAAAAAElFTkSuQmCC", true, 2, 1, "");
}
