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

//if compressible is true, the test will also assert that the compressed string is smaller
void testCompressStringZlib(const std::string& text, bool compressible) {
  if(text.size() < 500) std::cout << "compress test with text: " << text << std::endl;
  else std::cout << "compress test with text length: " << text.size() << std::endl;

  std::vector<unsigned char> in(text.size());
  for(size_t i = 0; i < text.size(); i++) in[i] = (unsigned char)text[i];
  unsigned char* out = 0;
  size_t outsize = 0;
  unsigned error = 0;

  error = lodepng_zlib_compress(&out, &outsize, in.empty() ? 0 : &in[0], in.size(), &lodepng_default_compress_settings);
  ASSERT_NO_PNG_ERROR(error);
  if(compressible) assertTrue(outsize < in.size());

  unsigned char* out2 = 0;
  size_t outsize2 = 0;

  error = lodepng_zlib_decompress(&out2, &outsize2, out, outsize, &lodepng_default_decompress_settings);
  ASSERT_NO_PNG_ERROR(error);
  ASSERT_EQUALS(outsize2, in.size());
  for(size_t i = 0; i < in.size(); i++) ASSERT_EQUALS(in[i], out2[i]);

  free(out);
  free(out2);
}

TEST(Zlib, CompressString) {
  testCompressStringZlib("", false);
  testCompressStringZlib("a", false);
  testCompressStringZlib("aa", false);
  testCompressStringZlib("ababababababababababababababababababababababababababababababababababababababababababab", true);
  testCompressStringZlib("abaaaabaabbbaabbabbababbbbabababbbaabbbaaaabbbbabbbabbbaababbbbbaaabaabbabaaaabbbbbbab", true);
  testCompressStringZlib("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab", true);
  testCompressStringZlib("omnomnomnomnomnomnomnomnomnomnom", true);
  testCompressStringZlib("the quick brown fox jumps over the lazy dog. the quick brown fox jumps over the lazy dog.", true);
  testCompressStringZlib("abracadabra", false);
  testCompressStringZlib("hello hello hello hello hello hello hello hello hello hello hello?", true);
  testCompressStringZlib("WPgZX2D*um0H::,4/KU\"kt\"Ne\"#Qa.&#<aF9{jag]|{hv,IXez\
\\DKn5zYdV{XxBi=n|1J-TwakWvp[b8|-kOcZ@QkAxJSMeZ0l&<*w0BP/CXM(LFH'", false);
  testCompressStringZlib("asdfhlkhfafsduyfbasiuytfgbiasuidygiausygdifaubsydfsdf", false);
  testCompressStringZlib("418541499849814614617987416457317375467441841687487", true);
  testCompressStringZlib("3.141592653589793238462643383279502884197169399375105820974944592307816406286", true);
  testCompressStringZlib("lodepng_zlib_decompress(&out2, &outsize2, out, outsize, &lodepng_default_decompress_settings);", true);
}




// Test an inflate stream that ends with an empty non-compressed block,
// such that its LEN/NLEN are the last four bytes of the input. Go's
// comress/flate adds such empty block at the end in certain versions.
TEST(Zlib, InflateEmptyBlockAtEnd) {
  std::cout << "testInflateEmptyBlockAtEnd" << std::endl;
  unsigned char* out = 0;
  size_t outsize = 0;

  const unsigned char empty_stored[] = {0x01, 0x00, 0x00, 0xff, 0xff};
  ASSERT_NO_PNG_ERROR(lodepng_inflate(&out, &outsize, empty_stored, sizeof(empty_stored),
                                      &lodepng_default_decompress_settings));
  ASSERT_EQUALS(0, outsize);
  free(out);
  out = 0;
  outsize = 0;

  /* Go's compress/flate output for "hello hello hello world" (level 6): a fixed
     Huffman block followed by an empty final stored block. */
  const unsigned char go_flate[] = {0xca, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0x40, 0x26, 0xcb, 0xf3,
                                    0x8b, 0x72, 0x52, 0x00, 0x01, 0x00, 0x00, 0xff, 0xff};
  ASSERT_NO_PNG_ERROR(lodepng_inflate(&out, &outsize, go_flate, sizeof(go_flate),
                                      &lodepng_default_decompress_settings));
  ASSERT_EQUALS(23, outsize);
  assertTrue(memcmp(out, "hello hello hello world", 23) == 0);
  free(out);
  out = 0;
  outsize = 0;

  /* but do give an error when LEN/NLEN are cut short */
  const unsigned char truncated[] = {0x01, 0x00, 0x00, 0xff};
  assertTrue(lodepng_inflate(&out, &outsize, truncated, sizeof(truncated),
                             &lodepng_default_decompress_settings) != 0);
  free(out);
}
