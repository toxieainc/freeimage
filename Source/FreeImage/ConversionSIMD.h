// ==========================================================
// SIMD helpers for pixel format conversions
//
// Ported from Visual Pinball X (src/renderer/Texture.h), contributed under the FreeImage licenses by its author.
//
// - x86/x64: SSE2, and SSSE3 where needed. MSVC checks for SSSE3 at runtime, all other
//   compilers only use it if it is enabled at compile time (-mssse3, set by the makefiles and CMake for x86 targets)
// - ARM with NEON: the same code via sse2neon (Source/SSE2NEON); with MSVC only when building with /Zc:preprocessor
//   (CMake sets it for the conversion files on MSVC ARM64)
// - all other CPUs and big endian builds: plain C
//
// Design and implementation by
// - Visual Pinball X developers
//
// This file is part of FreeImage 3
//
// COVERED CODE IS PROVIDED UNDER THIS LICENSE ON AN "AS IS" BASIS, WITHOUT WARRANTY
// OF ANY KIND, EITHER EXPRESSED OR IMPLIED, INCLUDING, WITHOUT LIMITATION, WARRANTIES
// THAT THE COVERED CODE IS FREE OF DEFECTS, MERCHANTABLE, FIT FOR A PARTICULAR PURPOSE
// OR NON-INFRINGING. THE ENTIRE RISK AS TO THE QUALITY AND PERFORMANCE OF THE COVERED
// CODE IS WITH YOU. SHOULD ANY COVERED CODE PROVE DEFECTIVE IN ANY RESPECT, YOU (NOT
// THE INITIAL DEVELOPER OR ANY OTHER CONTRIBUTOR) ASSUME THE COST OF ANY NECESSARY
// SERVICING, REPAIR OR CORRECTION. THIS DISCLAIMER OF WARRANTY CONSTITUTES AN ESSENTIAL
// PART OF THIS LICENSE. NO USE OF ANY COVERED CODE IS AUTHORIZED HEREUNDER EXCEPT UNDER
// THIS DISCLAIMER.
//
// Use at your own risk!
// ==========================================================

#ifndef FREEIMAGE_CONVERSIONSIMD_H
#define FREEIMAGE_CONVERSIONSIMD_H

#include "FreeImage.h"
#include <stddef.h>

// The SIMD paths assume the little endian pixel layout: 3 color bytes followed by alpha (byte 3)
#if !defined(FREEIMAGE_BIGENDIAN) && (FI_RGBA_ALPHA == 3)
	#if defined(_M_X64) || defined(_M_AMD64) || defined(__x86_64__) || (defined(_M_IX86_FP) && (_M_IX86_FP >= 2)) || defined(__SSE2__)
		#include <emmintrin.h>
		#define FI_SIMD_SSE2
		#if defined(_MSC_VER) && !defined(__clang__)
			// MSVC always compiles SSSE3 intrinsics, so check the CPU at runtime (XP era CPUs like the Pentium 4 or Athlon 64 lack SSSE3)
			#include <intrin.h>
			#include <tmmintrin.h>
			#define FI_SIMD_SSSE3_RUNTIME
		#elif defined(__SSSE3__)
			#include <tmmintrin.h>
			#define FI_SIMD_SSSE3
		#endif
	#elif (defined(_M_ARM64) || defined(__aarch64__) || defined(__ARM_NEON) || defined(__ARM_NEON__)) && !(defined(_MSC_VER) && !defined(__clang__) && (!defined(_MSVC_TRADITIONAL) || _MSVC_TRADITIONAL))
		// (sse2neon needs the conforming preprocessor with MSVC: /Zc:preprocessor)
		#include "../SSE2NEON/sse2neon.h"
		#define FI_SIMD_SSE2
		#define FI_SIMD_SSSE3
	#endif
#endif

#if defined(FI_SIMD_SSSE3) || defined(FI_SIMD_SSSE3_RUNTIME)
	#define FI_SIMD_SSSE3_CODE
#endif

// ----------------------------------------------------------

#ifdef FI_SIMD_SSSE3_CODE
static inline bool
FISimd_HasSSSE3() {
#ifdef FI_SIMD_SSSE3
	return true;
#else
	static int ssse3_supported = -1; // benign race: all threads compute the same value
	if (ssse3_supported == -1) {
		int cpuInfo[4];
		__cpuid(cpuInfo, 1);
		ssse3_supported = (cpuInfo[2] >> 9) & 1;
	}
	return ssse3_supported != 0;
#endif
}
#endif

// 5/6-bit to 8-bit channel expansion, rounded to nearest: round(x*255/31) and round(x*255/63)
// (the SIMD path computes the same values as (x*527+23)>>6 and (x*259+33)>>6)
static const BYTE FISimd_Expand5To8[32] = { 0, 8, 16, 25, 33, 41, 49, 58, 66, 74, 82, 90, 99, 107, 115, 123, 132, 140, 148, 156, 165, 173, 181, 189, 197, 206, 214, 222, 230, 239, 247, 255 };
static const BYTE FISimd_Expand6To8[64] = { 0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 45, 49, 53, 57, 61, 65, 69, 73, 77, 81, 85, 89, 93, 97, 101, 105, 109, 113, 117, 121, 125,
                                            130, 134, 138, 142, 146, 150, 154, 158, 162, 166, 170, 174, 178, 182, 186, 190, 194, 198, 202, 206, 210, 215, 219, 223, 227, 231, 235, 239, 243, 247, 251, 255 };

/**
16-bit to 8-bit channel value, rounded to nearest: round(v / 257), the exact inverse of the usual 8 to 16-bit expansion (v * 257)
*/
static inline BYTE
FISimd_Round16To8(const WORD v) {
	return (BYTE)(((unsigned)v * 255u + 32895u) >> 16);
}

// ----------------------------------------------------------

/**
Swap the 1st and 3rd byte of each 3-byte pixel, in place (BGR <-> RGB)
*/
static inline void
FISimd_SwapRedBlue24(BYTE *const bits, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSSE3_CODE
	if (FISimd_HasSSSE3()) {
		// align the writes
		for (; ((reinterpret_cast<size_t>(bits + o*3) & 15) != 0) && (o < width_in_pixels); ++o) {
			const BYTE tmp = bits[o*3];
			bits[o*3] = bits[o*3 + 2];
			bits[o*3 + 2] = tmp;
		}
		const __m128i mask0a = _mm_setr_epi8(2, 1, 0, 5, 4, 3, 8, 7, 6, 11, 10, 9, 14, 13, 12, -1);
		const __m128i mask0b = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1);
		const __m128i mask1a = _mm_setr_epi8(-1, 15, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask1b = _mm_setr_epi8(0, -1, 4, 3, 2, 7, 6, 5, 10, 9, 8, 13, 12, 11, -1, 15);
		const __m128i mask1c = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, -1);
		const __m128i mask2a = _mm_setr_epi8(14, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask2b = _mm_setr_epi8(-1, 3, 2, 1, 6, 5, 4, 9, 8, 7, 12, 11, 10, 15, 14, 13);
		for (; o + 15 < width_in_pixels; o += 16) {
			// 16 pixels = 3 vectors, all loaded before any store, so working in place is fine
			__m128i *const p = reinterpret_cast<__m128i *>(bits + o*3);
			const __m128i c0 = _mm_load_si128(p);
			const __m128i c1 = _mm_load_si128(p + 1);
			const __m128i c2 = _mm_load_si128(p + 2);
			_mm_store_si128(p,     _mm_or_si128(_mm_shuffle_epi8(c0, mask0a), _mm_shuffle_epi8(c1, mask0b)));
			_mm_store_si128(p + 1, _mm_or_si128(_mm_or_si128(_mm_shuffle_epi8(c0, mask1a), _mm_shuffle_epi8(c1, mask1b)), _mm_shuffle_epi8(c2, mask1c)));
			_mm_store_si128(p + 2, _mm_or_si128(_mm_shuffle_epi8(c1, mask2a), _mm_shuffle_epi8(c2, mask2b)));
		}
	}
#endif
	for (; o < width_in_pixels; ++o) {
		const BYTE tmp = bits[o*3];
		bits[o*3] = bits[o*3 + 2];
		bits[o*3 + 2] = tmp;
	}
}

/**
Swap the 1st and 3rd byte of each 4-byte pixel, in place (BGRA <-> RGBA)
*/
static inline void
FISimd_SwapRedBlue32(BYTE *const bits, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSE2
	// align the writes (if bits is not 4-byte aligned, this simply handles the whole line)
	for (; ((reinterpret_cast<size_t>(bits + o*4) & 15) != 0) && (o < width_in_pixels); ++o) {
		const BYTE tmp = bits[o*4];
		bits[o*4] = bits[o*4 + 2];
		bits[o*4 + 2] = tmp;
	}
	const __m128i brMask = _mm_set1_epi32(0x00FF00FF);
	for (; o + 3 < width_in_pixels; o += 4) {
		__m128i *const p = reinterpret_cast<__m128i *>(bits + o*4);
		const __m128i v = _mm_load_si128(p);
		const __m128i ga = _mm_andnot_si128(brMask, v); // bytes 1 and 3
		const __m128i br = _mm_and_si128(brMask, v);    // bytes 0 and 2
		// swap bytes 0 and 2 (= the two 16-bit halves of each br lane), then merge bytes 1 and 3 back
		const __m128i rb = _mm_shufflehi_epi16(_mm_shufflelo_epi16(br, _MM_SHUFFLE(2, 3, 0, 1)), _MM_SHUFFLE(2, 3, 0, 1));
		_mm_store_si128(p, _mm_or_si128(ga, rb));
	}
#endif
	for (; o < width_in_pixels; ++o) {
		const BYTE tmp = bits[o*4];
		bits[o*4] = bits[o*4 + 2];
		bits[o*4 + 2] = tmp;
	}
}

/**
24-bit to 32-bit, alpha set to 0xFF
*/
static inline void
FISimd_Convert24To32(BYTE *const target, const BYTE *const source, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSSE3_CODE
	if (FISimd_HasSSSE3()) {
		// align the writes
		for (; ((reinterpret_cast<size_t>(target + o*4) & 15) != 0) && (o < width_in_pixels); ++o) {
			target[o*4 + FI_RGBA_RED]   = source[o*3 + FI_RGBA_RED];
			target[o*4 + FI_RGBA_GREEN] = source[o*3 + FI_RGBA_GREEN];
			target[o*4 + FI_RGBA_BLUE]  = source[o*3 + FI_RGBA_BLUE];
			target[o*4 + FI_RGBA_ALPHA] = 0xFF;
		}
		const __m128i mask  = _mm_setr_epi8(0, 1, 2, -1, 3, 4, 5, -1, 6, 7, 8, -1, 9, 10, 11, -1);
		const __m128i alpha = _mm_set1_epi32((int)0xFF000000u);
		for (; o + 15 < width_in_pixels; o += 16) {
			const __m128i c0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*3));
			const __m128i c1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*3 + 16));
			const __m128i c2 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*3 + 32));
			__m128i *const p = reinterpret_cast<__m128i *>(target + o*4);
			_mm_store_si128(p,     _mm_or_si128(_mm_shuffle_epi8(c0, mask), alpha));
			_mm_store_si128(p + 1, _mm_or_si128(_mm_shuffle_epi8(_mm_alignr_epi8(c1, c0, 12), mask), alpha));
			_mm_store_si128(p + 2, _mm_or_si128(_mm_shuffle_epi8(_mm_alignr_epi8(c2, c1,  8), mask), alpha));
			_mm_store_si128(p + 3, _mm_or_si128(_mm_shuffle_epi8(_mm_alignr_epi8(c2, c2,  4), mask), alpha));
		}
	}
#endif
	for (; o < width_in_pixels; ++o) {
		target[o*4 + FI_RGBA_RED]   = source[o*3 + FI_RGBA_RED];
		target[o*4 + FI_RGBA_GREEN] = source[o*3 + FI_RGBA_GREEN];
		target[o*4 + FI_RGBA_BLUE]  = source[o*3 + FI_RGBA_BLUE];
		target[o*4 + FI_RGBA_ALPHA] = 0xFF;
	}
}

/**
32-bit to 24-bit, alpha dropped
*/
static inline void
FISimd_Convert32To24(BYTE *const target, const BYTE *const source, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSSE3_CODE
	if (FISimd_HasSSSE3()) {
		// align the writes
		for (; ((reinterpret_cast<size_t>(target + o*3) & 15) != 0) && (o < width_in_pixels); ++o) {
			target[o*3 + FI_RGBA_BLUE]  = source[o*4 + FI_RGBA_BLUE];
			target[o*3 + FI_RGBA_GREEN] = source[o*4 + FI_RGBA_GREEN];
			target[o*3 + FI_RGBA_RED]   = source[o*4 + FI_RGBA_RED];
		}
		const __m128i mask0a = _mm_setr_epi8(0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1);
		const __m128i mask0b = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 4);
		const __m128i mask1a = _mm_setr_epi8(5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask1b = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 4, 5, 6, 8, 9);
		const __m128i mask2a = _mm_setr_epi8(10, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask2b = _mm_setr_epi8(-1, -1, -1, -1, 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14);
		for (; o + 15 < width_in_pixels; o += 16) {
			const __m128i c0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*4));
			const __m128i c1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*4 + 16));
			const __m128i c2 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*4 + 32));
			const __m128i c3 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o*4 + 48));
			__m128i *const p = reinterpret_cast<__m128i *>(target + o*3);
			_mm_store_si128(p,     _mm_or_si128(_mm_shuffle_epi8(c0, mask0a), _mm_shuffle_epi8(c1, mask0b)));
			_mm_store_si128(p + 1, _mm_or_si128(_mm_shuffle_epi8(c1, mask1a), _mm_shuffle_epi8(c2, mask1b)));
			_mm_store_si128(p + 2, _mm_or_si128(_mm_shuffle_epi8(c2, mask2a), _mm_shuffle_epi8(c3, mask2b)));
		}
	}
#endif
	for (; o < width_in_pixels; ++o) {
		target[o*3 + FI_RGBA_BLUE]  = source[o*4 + FI_RGBA_BLUE];
		target[o*3 + FI_RGBA_GREEN] = source[o*4 + FI_RGBA_GREEN];
		target[o*3 + FI_RGBA_RED]   = source[o*4 + FI_RGBA_RED];
	}
}

/**
Expand one 16-bit RGB555 or RGB565 pixel to 8 bits per channel with rounding
*/
template<bool rgb565>
static inline void
FISimd_Expand16Pixel(BYTE *const target, const WORD v) {
	if (rgb565) {
		target[FI_RGBA_RED]   = FISimd_Expand5To8[(v & FI16_565_RED_MASK) >> FI16_565_RED_SHIFT];
		target[FI_RGBA_GREEN] = FISimd_Expand6To8[(v & FI16_565_GREEN_MASK) >> FI16_565_GREEN_SHIFT];
		target[FI_RGBA_BLUE]  = FISimd_Expand5To8[(v & FI16_565_BLUE_MASK) >> FI16_565_BLUE_SHIFT];
	} else {
		target[FI_RGBA_RED]   = FISimd_Expand5To8[(v & FI16_555_RED_MASK) >> FI16_555_RED_SHIFT];
		target[FI_RGBA_GREEN] = FISimd_Expand5To8[(v & FI16_555_GREEN_MASK) >> FI16_555_GREEN_SHIFT];
		target[FI_RGBA_BLUE]  = FISimd_Expand5To8[(v & FI16_555_BLUE_MASK) >> FI16_555_BLUE_SHIFT];
	}
}

#ifdef FI_SIMD_SSE2
/**
Expand 8 RGB555 or RGB565 pixels to 8 bits per channel with rounding, as two vectors of 4 x 32-bit pixels (alpha 0xFF)
*/
template<bool rgb565>
static inline void
FISimd_Expand16x8(const __m128i v, __m128i &pixels0to3, __m128i &pixels4to7) {
	const __m128i mask5 = _mm_set1_epi16(0x1F);
	const __m128i c527  = _mm_set1_epi16(527);
	const __m128i c23   = _mm_set1_epi16(23);

	// (the mask drops the unused top bit of RGB555)
	const __m128i r5 = _mm_and_si128(_mm_srli_epi16(v, rgb565 ? FI16_565_RED_SHIFT : FI16_555_RED_SHIFT), mask5);    // 0..31
	const __m128i gx = _mm_and_si128(_mm_srli_epi16(v, FI16_565_GREEN_SHIFT), _mm_set1_epi16(rgb565 ? 0x3F : 0x1F)); // 0..63 or 0..31
	const __m128i b5 = _mm_and_si128(v, mask5);                                                                      // 0..31

	// bit-identical to the tables above: (x*527+23)>>6 for 5 bits, (x*259+33)>>6 for 6 bits; max 31*527+23 = 16360 fits in 16 bits
	const __m128i r = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(r5, c527), c23), 6);
	const __m128i g = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(gx, _mm_set1_epi16(rgb565 ? 259 : 527)), _mm_set1_epi16(rgb565 ? 33 : 23)), 6);
	const __m128i b = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(b5, c527), c23), 6);

	// two bytes per 16-bit lane: [byte 0, byte 1 = green] and [byte 2, alpha], then interleave to 4-byte pixels
	const __m128i alphaHi = _mm_set1_epi16(-256); // 0xFF00
#if FI_RGBA_BLUE == 0
	const __m128i lo = _mm_or_si128(b, _mm_slli_epi16(g, 8));
	const __m128i hi = _mm_or_si128(r, alphaHi);
#else
	const __m128i lo = _mm_or_si128(r, _mm_slli_epi16(g, 8));
	const __m128i hi = _mm_or_si128(b, alphaHi);
#endif
	pixels0to3 = _mm_unpacklo_epi16(lo, hi);
	pixels4to7 = _mm_unpackhi_epi16(lo, hi);
}
#endif

/**
16-bit RGB555 or RGB565 to 32-bit, channels expanded to 8 bits with rounding, alpha set to 0xFF
*/
template<bool rgb565>
static inline void
FISimd_Convert16To32(BYTE *const target, const WORD *const source, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSE2
	// align the writes
	for (; ((reinterpret_cast<size_t>(target + o*4) & 15) != 0) && (o < width_in_pixels); ++o) {
		FISimd_Expand16Pixel<rgb565>(target + o*4, source[o]);
		target[o*4 + FI_RGBA_ALPHA] = 0xFF;
	}
	for (; o + 7 < width_in_pixels; o += 8) {
		__m128i p0, p1;
		FISimd_Expand16x8<rgb565>(_mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o)), p0, p1);
		__m128i *const p = reinterpret_cast<__m128i *>(target + o*4);
		_mm_store_si128(p,     p0);
		_mm_store_si128(p + 1, p1);
	}
#endif
	for (; o < width_in_pixels; ++o) {
		FISimd_Expand16Pixel<rgb565>(target + o*4, source[o]);
		target[o*4 + FI_RGBA_ALPHA] = 0xFF;
	}
}

/**
16-bit RGB555 or RGB565 to 24-bit, channels expanded to 8 bits with rounding
*/
template<bool rgb565>
static inline void
FISimd_Convert16To24(BYTE *const target, const WORD *const source, const size_t width_in_pixels) {
	size_t o = 0;
#ifdef FI_SIMD_SSSE3_CODE
	if (FISimd_HasSSSE3()) {
		// align the writes
		for (; ((reinterpret_cast<size_t>(target + o*3) & 15) != 0) && (o < width_in_pixels); ++o) {
			FISimd_Expand16Pixel<rgb565>(target + o*3, source[o]);
		}
		// same as FISimd_Convert32To24: 16 pixels of 4 bytes -> 3 vectors of 3-byte pixels
		const __m128i mask0a = _mm_setr_epi8(0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1);
		const __m128i mask0b = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 4);
		const __m128i mask1a = _mm_setr_epi8(5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask1b = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 4, 5, 6, 8, 9);
		const __m128i mask2a = _mm_setr_epi8(10, 12, 13, 14, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
		const __m128i mask2b = _mm_setr_epi8(-1, -1, -1, -1, 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14);
		for (; o + 15 < width_in_pixels; o += 16) {
			__m128i c0, c1, c2, c3;
			FISimd_Expand16x8<rgb565>(_mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o)),     c0, c1);
			FISimd_Expand16x8<rgb565>(_mm_loadu_si128(reinterpret_cast<const __m128i *>(source + o + 8)), c2, c3);
			__m128i *const p = reinterpret_cast<__m128i *>(target + o*3);
			_mm_store_si128(p,     _mm_or_si128(_mm_shuffle_epi8(c0, mask0a), _mm_shuffle_epi8(c1, mask0b)));
			_mm_store_si128(p + 1, _mm_or_si128(_mm_shuffle_epi8(c1, mask1a), _mm_shuffle_epi8(c2, mask1b)));
			_mm_store_si128(p + 2, _mm_or_si128(_mm_shuffle_epi8(c2, mask2a), _mm_shuffle_epi8(c3, mask2b)));
		}
	}
#endif
	for (; o < width_in_pixels; ++o) {
		FISimd_Expand16Pixel<rgb565>(target + o*3, source[o]);
	}
}

#endif // FREEIMAGE_CONVERSIONSIMD_H
