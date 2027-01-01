LodePNG
-------

PNG encoder and decoder in C and C++, without dependencies

Home page: http://lodev.org/lodepng/

### Documentation

Detailed documentation is included in a large comment in the second half of the
header file `lodepng.h`.

Source code examples using LodePNG can be found in the examples directory.

An FAQ can be found on http://lodev.org/lodepng/

### Building

Only two files are needed to encode and decode PNGs:

* `lodepng.cpp` (or renamed to `lodepng.c`)
* `lodepng.h`

All other files are just source code examples, tests, misc utilities, etc...,
which are normally not needed in projects using this.

You can include the files directly in your project's source tree and its
makefile, IDE project file, or other build system. No library is necessary.

In addition to C++, LodePNG also supports ANSI C (C89), with all the same
functionality: C++ only adds extra convenience API.

For C, rename `lodepng.cpp` to `lodepng.c`.

Consider using git submodules to include LodePNG in your project.

### Compiling in C++

If you have a hypothetical `your_program.cpp` that #includes and uses `lodepng.h`,
you can build as follows:

`g++ your_program.cpp lodepng.cpp -Wall -Wextra -pedantic -ansi -O3`

or:

`clang++ your_program.cpp lodepng.cpp -Wall -Wextra -pedantic -ansi -O3`

This shows compiler flags it was designed for, but normally one would use the
compiler or build system of their project instead of those commands, and other
C++ compilers are supported.

### Compiling in C

Rename `lodepng.cpp` to `lodepng.c` for this.

If you have a hypothetical your_program.c that #includes and uses lodepng.h,
you can build as follows:

`gcc your_program.c lodepng.c -ansi -pedantic -Wall -Wextra -O3`

or

`clang your_program.c lodepng.c -ansi -pedantic -Wall -Wextra -O3`

This shows compiler flags it was designed for, but normally one would use the
compiler or build system of their project instead of those commands, and other
C compilers are supported.

### Building lodepng - Using vcpkg

You can download and install lodepng using the [vcpkg](https://github.com/Microsoft/vcpkg) dependency manager:

    git clone https://github.com/Microsoft/vcpkg.git
    cd vcpkg
    ./bootstrap-vcpkg.sh
    ./vcpkg integrate install
    ./vcpkg install lodepng

The lodepng port in vcpkg is kept up to date by Microsoft team members and community contributors. If the version is out of date, please [create an issue or pull request](https://github.com/Microsoft/vcpkg) on the vcpkg repository.

### Makefile

There is a Makefile, but this is not intended for using LodePNG itself since the
way to use that one is to include its source files in your program. The Makefile
only builds development and testing utilities. It can be used as follows:

`make -j`

### Optional Utilities

lodepng_util.cpp contains utility functions to read internal details of PNG
files such as chunks or filter types. These are not needed for normal PNG
encoding or decoding, only for very specific use cases that require to know this
type of PNG image details.

lodepng_color.cpp contains utility functions for color space conversions using
color profiles (ICC, sRGB, etc...) that can be encoded within PNG images. These
utilities are not needed to just encode/decode the pixel color bytes from the
PNG image, nor to get/set the ICC profile or other color model information
itself, nor to deal with the regular RGB vs grayscale vs palette color types
that PNG images support, this is only an optional tool for handling conversions
to specific color spaces (e.g. for HDR and wide gamut). Note that you can also
use well established libraries like lcms2 for this instead.

pngdetail.cpp is a command line utility that can show metadata and internals of
PNG images, for manual debugging and testing, and is not needed as part of the
LodePNG library.

All these utilities (and any other file other than lodepng.cpp and lodepng.h)
are optional, only include them in your project if actually needed, to reduce
the amount of parsing code and attack surface in your project.
