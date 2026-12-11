/*
 * FreeImage: the SIMD dispatcher of libjpeg-turbo (simd/jsimd.c) may only be compiled together with the
 * SIMD code of the target CPU. The VS projects and CMake define FREEIMAGE_LIBJPEG_SIMD when they build it
 * (x86/x64 assembly with NASM, Arm Neon intrinsics on 64-bit Arm), all other builds use the plain C code.
 */

#ifdef FREEIMAGE_LIBJPEG_SIMD
#include "simd/jsimd.c"
#else
typedef int freeimage_libjpeg_no_simd; /* avoid an empty translation unit */
#endif
