// ==========================================================
// Upsampling / downsampling classes
//
// Design and implementation by
// - Hervé Drolon (drolon@infonie.fr)
// - Detlev Vendt (detlev.vendt@brillit.de)
// - Carsten Klein (cklein05@users.sourceforge.net)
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

#include "Resize.h"

#include "half.h"
#include "../FreeImage/ConversionSIMD.h" // FI_SIMD_SSE2: SSE2 on x86/x64, NEON (via sse2neon) on ARM

// --------------------------------------------------------------------------
// Generic resampling of all non palletized formats (except 16-bit 555/565):
// 8-, 24- and 32-bit FIT_BITMAP, FIT_UINT16, FIT_RGB(A)16, FIT_RGB(A)16F, FIT_FLOAT and FIT_RGB(A)F.
// All channels of a pixel are filtered the same way, so these only differ by their sample type and
// the number of channels. Accumulates in float (SIMD where available):
// - horizontal pass: each source row is converted to float once (3-channel pixels padded to 4 floats),
//   each destination pixel is then a sum of weighted float4 pixels
// - vertical pass: weighted source rows are accumulated row-wise into a float row buffer (cache friendly,
//   instead of walking down the columns)
// Integer results are rounded and clamped as before: CLAMP((int)(v + 0.5), 0, max)
// With FI_RESCALE_PREMULTIPLY_ALPHA, the first pass premultiplies the colors of RGBA images by alpha and the last one
// divides them by alpha again; the intermediate image of 32-bit images then has 16 bits per channel (FIT_RGBA16, values
// scaled by 257), so the premultiplied colors of nearly transparent pixels keep their precision.
// The colors are weighted by (alpha + E) instead of alpha (E = 1/255 of opaque alpha): fully transparent areas then
// keep their averaged colors (instead of black, which would show up when the result is filtered again with straight
// alpha, e.g. by bilinear texture sampling or mipmaps), the division never divides by (almost) zero, and the
// transparent colors still contribute at most 1/256 next to opaque pixels.
// --------------------------------------------------------------------------

namespace {

static inline void
ResizeFree(void *mem) {
	if (mem) {
		FreeImage_Aligned_Free(mem);
	}
}

/// number of channels of a format handled by the generic code, 0 if not handled
static unsigned
ResizeChannels(FIBITMAP *dib, const RGBQUAD *pal) {
	switch (FreeImage_GetImageType(dib)) {
		case FIT_BITMAP:
		{
			// palletized images use the specific code
			const unsigned bpp = FreeImage_GetBPP(dib);
			return pal ? 0 : (bpp == 8) ? 1 : (bpp == 24) ? 3 : (bpp == 32) ? 4 : 0;
		}
		case FIT_UINT16:
		case FIT_FLOAT:
			return 1;
		case FIT_RGB16:
		case FIT_RGB16F:
		case FIT_RGBF:
			return 3;
		case FIT_RGBA16:
		case FIT_RGBA16F:
		case FIT_RGBAF:
			return 4;
		default:
			return 0;
	}
}

/// number of channels of a filter pass handled by the generic code, 0 if not handled
/// (e.g. the implicit 8 to 24/32-bit conversions use the specific code)
static unsigned
ResizeDirectChannels(FIBITMAP *src, FIBITMAP *dst, const RGBQUAD *src_pal) {
	const unsigned channels = ResizeChannels(src, src_pal);
	return (channels && (channels == ResizeChannels(dst, NULL))) ? channels : 0;
}

// sample type traits: conversion from/to float
template <typename T> struct ResizeSample;
template <> struct ResizeSample<BYTE> {
	static inline float toFloat(BYTE v) { return (float)v; }
	static inline BYTE fromFloat(float v) { return (BYTE)CLAMP<int>((int)(v + 0.5f), 0, 0xFF); }
};
template <> struct ResizeSample<WORD> {
	static inline float toFloat(WORD v) { return (float)v; }
	static inline WORD fromFloat(float v) { return (WORD)CLAMP<int>((int)(v + 0.5f), 0, 0xFFFF); }
};
template <> struct ResizeSample<half> {
	static inline float toFloat(half v) { return (float)v; }
	static inline half fromFloat(float v) { return half(v); }
};
template <> struct ResizeSample<float> {
	static inline float toFloat(float v) { return v; }
	static inline float fromFloat(float v) { return v; }
};

/// converts n samples to float
template <typename T> static inline void
ResizeToFloat(const T *src, unsigned n, float *dst) {
	for (unsigned i = 0; i < n; i++) {
		dst[i] = ResizeSample<T>::toFloat(src[i]);
	}
}

/// converts n floats to samples (rounded and clamped for integer samples)
template <typename T> static inline void
ResizeFromFloat(const float *src, unsigned n, T *dst) {
	for (unsigned i = 0; i < n; i++) {
		dst[i] = ResizeSample<T>::fromFloat(src[i]);
	}
}

/// acc[i] (+)= weight * src[i] for n samples (first: acc[i] = weight * src[i])
template <typename T> static inline void
ResizeAccumulate(float *acc, const T *src, unsigned n, float weight, bool first) {
	if (first) {
		for (unsigned i = 0; i < n; i++) {
			acc[i] = weight * ResizeSample<T>::toFloat(src[i]);
		}
	} else {
		for (unsigned i = 0; i < n; i++) {
			acc[i] += weight * ResizeSample<T>::toFloat(src[i]);
		}
	}
}

#ifdef FI_SIMD_SSE2

template <> inline void
ResizeToFloat<BYTE>(const BYTE *src, unsigned n, float *dst) {
	const __m128i zero = _mm_setzero_si128();
	unsigned i = 0;
	for (; i + 16 <= n; i += 16) {
		const __m128i v = _mm_loadu_si128((const __m128i *)(src + i));
		const __m128i lo = _mm_unpacklo_epi8(v, zero);
		const __m128i hi = _mm_unpackhi_epi8(v, zero);
		_mm_storeu_ps(dst + i, _mm_cvtepi32_ps(_mm_unpacklo_epi16(lo, zero)));
		_mm_storeu_ps(dst + i + 4, _mm_cvtepi32_ps(_mm_unpackhi_epi16(lo, zero)));
		_mm_storeu_ps(dst + i + 8, _mm_cvtepi32_ps(_mm_unpacklo_epi16(hi, zero)));
		_mm_storeu_ps(dst + i + 12, _mm_cvtepi32_ps(_mm_unpackhi_epi16(hi, zero)));
	}
	for (; i < n; i++) {
		dst[i] = (float)src[i];
	}
}

template <> inline void
ResizeFromFloat<BYTE>(const float *src, unsigned n, BYTE *dst) {
	// (int)(v + 0.5) truncates like the scalar code, the saturating packs clamp to [0, 255]
	const __m128 half_ = _mm_set1_ps(0.5f);
	unsigned i = 0;
	for (; i + 16 <= n; i += 16) {
		const __m128i a = _mm_cvttps_epi32(_mm_add_ps(_mm_loadu_ps(src + i), half_));
		const __m128i b = _mm_cvttps_epi32(_mm_add_ps(_mm_loadu_ps(src + i + 4), half_));
		const __m128i c = _mm_cvttps_epi32(_mm_add_ps(_mm_loadu_ps(src + i + 8), half_));
		const __m128i d = _mm_cvttps_epi32(_mm_add_ps(_mm_loadu_ps(src + i + 12), half_));
		_mm_storeu_si128((__m128i *)(dst + i), _mm_packus_epi16(_mm_packs_epi32(a, b), _mm_packs_epi32(c, d)));
	}
	for (; i < n; i++) {
		dst[i] = ResizeSample<BYTE>::fromFloat(src[i]);
	}
}

template <> inline void
ResizeToFloat<WORD>(const WORD *src, unsigned n, float *dst) {
	const __m128i zero = _mm_setzero_si128();
	unsigned i = 0;
	for (; i + 8 <= n; i += 8) {
		const __m128i v = _mm_loadu_si128((const __m128i *)(src + i));
		_mm_storeu_ps(dst + i, _mm_cvtepi32_ps(_mm_unpacklo_epi16(v, zero)));
		_mm_storeu_ps(dst + i + 4, _mm_cvtepi32_ps(_mm_unpackhi_epi16(v, zero)));
	}
	for (; i < n; i++) {
		dst[i] = (float)src[i];
	}
}

template <> inline void
ResizeFromFloat<WORD>(const float *src, unsigned n, WORD *dst) {
	// clamp in float, then pack the unsigned 16-bit values with the signed saturating pack (offset by 32768)
	const __m128 half_ = _mm_set1_ps(0.5f);
	const __m128 zero = _mm_setzero_ps();
	const __m128 max_ = _mm_set1_ps(65535.f);
	const __m128i bias32 = _mm_set1_epi32(32768);
	const __m128i bias16 = _mm_set1_epi16((short)0x8000);
	unsigned i = 0;
	for (; i + 8 <= n; i += 8) {
		const __m128i a = _mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(_mm_loadu_ps(src + i), half_), zero), max_));
		const __m128i b = _mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(_mm_loadu_ps(src + i + 4), half_), zero), max_));
		const __m128i packed = _mm_packs_epi32(_mm_sub_epi32(a, bias32), _mm_sub_epi32(b, bias32));
		_mm_storeu_si128((__m128i *)(dst + i), _mm_add_epi16(packed, bias16));
	}
	for (; i < n; i++) {
		dst[i] = ResizeSample<WORD>::fromFloat(src[i]);
	}
}

template <> inline void
ResizeAccumulate<BYTE>(float *acc, const BYTE *src, unsigned n, float weight, bool first) {
	const __m128i zero = _mm_setzero_si128();
	const __m128 w = _mm_set1_ps(weight);
	unsigned i = 0;
	for (; i + 16 <= n; i += 16) {
		const __m128i v = _mm_loadu_si128((const __m128i *)(src + i));
		const __m128i lo = _mm_unpacklo_epi8(v, zero);
		const __m128i hi = _mm_unpackhi_epi8(v, zero);
		__m128 p0 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpacklo_epi16(lo, zero)));
		__m128 p1 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpackhi_epi16(lo, zero)));
		__m128 p2 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpacklo_epi16(hi, zero)));
		__m128 p3 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpackhi_epi16(hi, zero)));
		if (!first) {
			p0 = _mm_add_ps(p0, _mm_loadu_ps(acc + i));
			p1 = _mm_add_ps(p1, _mm_loadu_ps(acc + i + 4));
			p2 = _mm_add_ps(p2, _mm_loadu_ps(acc + i + 8));
			p3 = _mm_add_ps(p3, _mm_loadu_ps(acc + i + 12));
		}
		_mm_storeu_ps(acc + i, p0);
		_mm_storeu_ps(acc + i + 4, p1);
		_mm_storeu_ps(acc + i + 8, p2);
		_mm_storeu_ps(acc + i + 12, p3);
	}
	for (; i < n; i++) {
		acc[i] = (first ? 0.f : acc[i]) + weight * (float)src[i];
	}
}

template <> inline void
ResizeAccumulate<WORD>(float *acc, const WORD *src, unsigned n, float weight, bool first) {
	const __m128i zero = _mm_setzero_si128();
	const __m128 w = _mm_set1_ps(weight);
	unsigned i = 0;
	for (; i + 8 <= n; i += 8) {
		const __m128i v = _mm_loadu_si128((const __m128i *)(src + i));
		__m128 p0 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpacklo_epi16(v, zero)));
		__m128 p1 = _mm_mul_ps(w, _mm_cvtepi32_ps(_mm_unpackhi_epi16(v, zero)));
		if (!first) {
			p0 = _mm_add_ps(p0, _mm_loadu_ps(acc + i));
			p1 = _mm_add_ps(p1, _mm_loadu_ps(acc + i + 4));
		}
		_mm_storeu_ps(acc + i, p0);
		_mm_storeu_ps(acc + i + 4, p1);
	}
	for (; i < n; i++) {
		acc[i] = (first ? 0.f : acc[i]) + weight * (float)src[i];
	}
}

template <> inline void
ResizeAccumulate<float>(float *acc, const float *src, unsigned n, float weight, bool first) {
	const __m128 w = _mm_set1_ps(weight);
	unsigned i = 0;
	for (; i + 4 <= n; i += 4) {
		__m128 p = _mm_mul_ps(w, _mm_loadu_ps(src + i));
		if (!first) {
			p = _mm_add_ps(p, _mm_loadu_ps(acc + i));
		}
		_mm_storeu_ps(acc + i, p);
	}
	for (; i < n; i++) {
		acc[i] = (first ? 0.f : acc[i]) + weight * src[i];
	}
}

#endif // FI_SIMD_SSE2

/// converts a source row to float, with 3-channel pixels padded to 4 floats (the padding floats must be zero)
template <typename T> static inline void
ResizeRowToFloat(const T *src, unsigned width, unsigned channels, float *dst) {
	if (channels != 3) {
		ResizeToFloat<T>(src, width * channels, dst);
	} else {
		for (unsigned x = 0; x < width; x++, src += 3, dst += 4) {
			dst[0] = ResizeSample<T>::toFloat(src[0]);
			dst[1] = ResizeSample<T>::toFloat(src[1]);
			dst[2] = ResizeSample<T>::toFloat(src[2]);
		}
	}
}

/// horizontal filtering of a float row: 1 channel, or 3/4 channels stored as float4 pixels.
/// Writes dst_width * channels floats to 'out' (which must have room for 1 more float with 3 channels)
static void
ResizeFilterRow(CWeightsTable &weightsTable, const float *in, unsigned channels, unsigned dst_width, float *out) {
	if (channels == 1) {
		for (unsigned x = 0; x < dst_width; x++) {
			const unsigned iLeft = weightsTable.getLeftBoundary(x);
			const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;
			const float *const weights = weightsTable.getWeights(x);
			const float *const pixel = in + iLeft;
			unsigned i = 0;
			float value = 0;
#ifdef FI_SIMD_SSE2
			__m128 acc = _mm_setzero_ps();
			for (; i + 4 <= iLimit; i += 4) {
				acc = _mm_add_ps(acc, _mm_mul_ps(_mm_loadu_ps(pixel + i), _mm_loadu_ps(weights + i)));
			}
			acc = _mm_add_ps(acc, _mm_movehl_ps(acc, acc));
			acc = _mm_add_ss(acc, _mm_shuffle_ps(acc, acc, 1));
			value = _mm_cvtss_f32(acc);
#endif
			for (; i < iLimit; i++) {
				value += weights[i] * pixel[i];
			}
			out[x] = value;
		}
	} else {
		for (unsigned x = 0; x < dst_width; x++) {
			const unsigned iLeft = weightsTable.getLeftBoundary(x);
			const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;
			const float *const weights = weightsTable.getWeights(x);
			const float *pixel = in + iLeft * 4;
#ifdef FI_SIMD_SSE2
			__m128 acc = _mm_setzero_ps();
			for (unsigned i = 0; i < iLimit; i++, pixel += 4) {
				acc = _mm_add_ps(acc, _mm_mul_ps(_mm_load_ps(pixel), _mm_set1_ps(weights[i])));
			}
			// (with 3 channels, the 4th float is overwritten by the next pixel)
			_mm_storeu_ps(out + x * channels, acc);
#else
			float v0 = 0, v1 = 0, v2 = 0, v3 = 0;
			for (unsigned i = 0; i < iLimit; i++, pixel += 4) {
				const float w = weights[i];
				v0 += w * pixel[0];
				v1 += w * pixel[1];
				v2 += w * pixel[2];
				v3 += w * pixel[3];
			}
			float *const o = out + x * channels;
			o[0] = v0;
			o[1] = v1;
			o[2] = v2;
			if (channels == 4) {
				o[3] = v3;
			}
#endif
		}
	}
}

/// sample scaling and alpha handling of a filter pass. The float values are in the units of the 8-bit image if one side
/// of the pass is an 8-bit image (the FIT_RGBA16 intermediate image of premultiplied 32-bit images holds them * 257)
struct ResizePass {
	float inScale;			// float value = input sample * inScale
	float outScale;			// output sample = float value * outScale
	float alphaMax;			// float value of opaque alpha
	bool premultiply;		// premultiply the input colors by alpha (4 channels)
	bool unpremultiply;		// divide the output colors by alpha (4 channels)
	unsigned alpha;			// index of alpha in a pixel (FI_RGBA_ALPHA for 32-bit images, 3 for the others)
};

#ifdef FI_SIMD_SSE2
/// (color lanes from c, alpha lane from a; alpha is lane 3 with SIMD)
static inline __m128
ResizeBlendAlpha(__m128 c, __m128 a) {
	const __m128 color_mask = _mm_castsi128_ps(_mm_set_epi32(0, -1, -1, -1));
	return _mm_or_ps(_mm_and_ps(color_mask, c), _mm_andnot_ps(color_mask, a));
}
#endif

/// premultiplying: weight of the colors (alpha + E) relative to opaque (alphaMax + E)
static inline float
ResizeAlphaEpsilon(const ResizePass &pass) {
	return pass.alphaMax * (1.f / 255.f);
}

/// scales input values and premultiplies the colors by alpha (4 channels)
static void
ResizeInput(float *v, unsigned samples, const ResizePass &pass) {
	const float s = pass.inScale;
	if (pass.premultiply) {
		// color *= (alpha * s + E) * s / (alphaMax + E), alpha *= s
		const float e = ResizeAlphaEpsilon(pass);
		const float m = s / (pass.alphaMax + e);
		unsigned i = 0;
#ifdef FI_SIMD_SSE2
		const __m128 mv = _mm_set1_ps(m);
		const __m128 sv = _mm_set1_ps(s);
		const __m128 ev = _mm_set1_ps(e);
		for (; i + 4 <= samples; i += 4) {
			const __m128 px = _mm_loadu_ps(v + i);
			const __m128 a = _mm_mul_ps(_mm_shuffle_ps(px, px, _MM_SHUFFLE(3, 3, 3, 3)), sv);
			const __m128 f = _mm_mul_ps(_mm_add_ps(a, ev), mv);
			_mm_storeu_ps(v + i, _mm_mul_ps(px, ResizeBlendAlpha(f, sv)));
		}
#endif
		for (; i + 4 <= samples; i += 4) {
			float *const px = v + i;
			const float f = (px[pass.alpha] * s + e) * m;
			for (unsigned c = 0; c < 4; c++) {
				px[c] *= (c == pass.alpha) ? s : f;
			}
		}
	} else if (s != 1) {
		for (unsigned i = 0; i < samples; i++) {
			v[i] *= s;
		}
	}
}

/// divides the colors by alpha (4 channels) and scales the output values
static void
ResizeOutput(float *v, unsigned samples, const ResizePass &pass) {
	const float s = pass.outScale;
	if (pass.unpremultiply) {
		// color *= (alphaMax + E) * s / (max(alpha, 0) + E), alpha *= s
		const float e = ResizeAlphaEpsilon(pass);
		const float num = (pass.alphaMax + e) * s;
		unsigned i = 0;
#ifdef FI_SIMD_SSE2
		const __m128 numv = _mm_set1_ps(num);
		const __m128 sv = _mm_set1_ps(s);
		const __m128 ev = _mm_set1_ps(e);
		const __m128 zero = _mm_setzero_ps();
		for (; i + 4 <= samples; i += 4) {
			const __m128 px = _mm_loadu_ps(v + i);
			const __m128 a = _mm_shuffle_ps(px, px, _MM_SHUFFLE(3, 3, 3, 3));
			const __m128 f = _mm_div_ps(numv, _mm_add_ps(_mm_max_ps(a, zero), ev));
			_mm_storeu_ps(v + i, _mm_mul_ps(px, ResizeBlendAlpha(f, sv)));
		}
#endif
		for (; i + 4 <= samples; i += 4) {
			float *const px = v + i;
			const float a = px[pass.alpha];
			const float f = num / (MAX(a, 0.f) + e);
			for (unsigned c = 0; c < 4; c++) {
				px[c] *= (c == pass.alpha) ? s : f;
			}
		}
	} else if (s != 1) {
		for (unsigned i = 0; i < samples; i++) {
			v[i] *= s;
		}
	}
}

template <typename Tin, typename Tout> static bool
ResizeDirectH(CWeightsTable &weightsTable, FIBITMAP *const src, unsigned height, unsigned src_width, unsigned src_offset_x, unsigned src_offset_y, FIBITMAP *const dst, unsigned dst_width, unsigned channels, const ResizePass &pass) {
	const unsigned in_floats = src_width * ((channels == 1) ? 1 : 4);
	float *const in = (float *)FreeImage_Aligned_Malloc(in_floats * sizeof(float), 16);
	float *const out = (float *)FreeImage_Aligned_Malloc((dst_width * channels + 1) * sizeof(float), 16);
	if (!in || !out) {
		ResizeFree(in);
		ResizeFree(out);
		return false;
	}
	memset(in, 0, in_floats * sizeof(float)); // (zero padding floats of 3-channel pixels)

	for (unsigned y = 0; y < height; y++) {
		const Tin *const src_bits = (const Tin *)FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x * channels;
		Tout *const dst_bits = (Tout *)FreeImage_GetScanLine(dst, y);
		ResizeRowToFloat<Tin>(src_bits, src_width, channels, in);
		ResizeInput(in, in_floats, pass);
		ResizeFilterRow(weightsTable, in, channels, dst_width, out);
		ResizeOutput(out, dst_width * channels, pass);
		ResizeFromFloat<Tout>(out, dst_width * channels, dst_bits);
	}

	ResizeFree(in);
	ResizeFree(out);
	return true;
}

template <typename Tin, typename Tout> static bool
ResizeDirectV(CWeightsTable &weightsTable, FIBITMAP *const src, unsigned width, unsigned src_offset_x, unsigned src_offset_y, FIBITMAP *const dst, unsigned dst_height, unsigned channels, const ResizePass &pass) {
	// rows are processed in chunks (of whole pixels), so the accumulator stays in the L1 cache
	const unsigned CHUNK = 2048;
	const unsigned row_samples = width * channels;
	const unsigned chunk = MIN(CHUNK, row_samples);
	float *const acc = (float *)FreeImage_Aligned_Malloc(chunk * sizeof(float), 16);
	// premultiplied source rows are converted to float first
	float *const tmp = pass.premultiply ? (float *)FreeImage_Aligned_Malloc(chunk * sizeof(float), 16) : NULL;
	if (!acc || (pass.premultiply && !tmp)) {
		ResizeFree(acc);
		ResizeFree(tmp);
		return false;
	}

	const unsigned src_pitch = FreeImage_GetPitch(src);
	const BYTE *const src_base = FreeImage_GetBits(src) + src_offset_y * src_pitch + src_offset_x * channels * sizeof(Tin);

	for (unsigned y = 0; y < dst_height; y++) {
		const unsigned iLeft = weightsTable.getLeftBoundary(y);
		const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;
		const float *const weights = weightsTable.getWeights(y);
		const BYTE *const src_rows = src_base + iLeft * src_pitch;
		Tout *const dst_bits = (Tout *)FreeImage_GetScanLine(dst, y);

		for (unsigned c = 0; c < row_samples; c += CHUNK) {
			const unsigned n = MIN(CHUNK, row_samples - c);
			if (iLimit == 0) {
				memset(acc, 0, n * sizeof(float));
			}
			for (unsigned i = 0; i < iLimit; i++) {
				const Tin *const row = (const Tin *)(src_rows + i * src_pitch) + c;
				if (pass.premultiply) {
					ResizeToFloat<Tin>(row, n, tmp);
					ResizeInput(tmp, n, pass);
					ResizeAccumulate<float>(acc, tmp, n, weights[i], i == 0);
				} else {
					ResizeAccumulate<Tin>(acc, row, n, weights[i] * pass.inScale, i == 0);
				}
			}
			ResizeOutput(acc, n, pass);
			ResizeFromFloat<Tout>(acc, n, dst_bits + c);
		}
	}

	ResizeFree(acc);
	ResizeFree(tmp);
	return true;
}

template <typename Tin, typename Tout> static inline bool
ResizeDirectPass(bool horizontal, CWeightsTable &weightsTable, FIBITMAP *const src, unsigned length, unsigned src_size, unsigned src_offset_x, unsigned src_offset_y, FIBITMAP *const dst, unsigned dst_size, unsigned channels, const ResizePass &pass) {
	return horizontal ? ResizeDirectH<Tin, Tout>(weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass)
	                  : ResizeDirectV<Tin, Tout>(weightsTable, src, length, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
}

/// horizontal or vertical filtering of the formats handled by the generic code, by sample types
static bool
ResizeDirect(bool horizontal, CWeightsTable &weightsTable, FIBITMAP *const src, unsigned length, unsigned src_size, unsigned src_offset_x, unsigned src_offset_y, FIBITMAP *const dst, unsigned dst_size, unsigned channels, bool premultiply, bool unpremultiply) {
	ResizePass pass = { 1.f, 1.f, 1.f, premultiply && (channels == 4), unpremultiply && (channels == 4), 3 };
	const FREE_IMAGE_TYPE dst_type = FreeImage_GetImageType(dst);
	switch (FreeImage_GetImageType(src)) {
		case FIT_BITMAP:
			pass.alphaMax = 255.f;
			pass.alpha = FI_RGBA_ALPHA;
			if (dst_type == FIT_BITMAP) {
				return ResizeDirectPass<BYTE, BYTE>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
			}
			// into the FIT_RGBA16 intermediate image of a premultiplied 32-bit image
			pass.outScale = 257.f;
			return ResizeDirectPass<BYTE, WORD>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
		case FIT_UINT16:
		case FIT_RGB16:
		case FIT_RGBA16:
			if (dst_type == FIT_BITMAP) {
				// from the FIT_RGBA16 intermediate image of a premultiplied 32-bit image
				pass.alphaMax = 255.f;
				pass.inScale = 1.f / 257.f;
				pass.alpha = FI_RGBA_ALPHA;
				return ResizeDirectPass<WORD, BYTE>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
			}
			pass.alphaMax = 65535.f;
			return ResizeDirectPass<WORD, WORD>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
		case FIT_RGB16F:
		case FIT_RGBA16F:
			return ResizeDirectPass<half, half>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
		default: // FIT_FLOAT, FIT_RGBF, FIT_RGBAF
			return ResizeDirectPass<float, float>(horizontal, weightsTable, src, length, src_size, src_offset_x, src_offset_y, dst, dst_size, channels, pass);
	}
}

} // namespace

/**
Returns the color type of a bitmap. In contrast to FreeImage_GetColorType,
this function optionally supports a boolean OUT parameter, that receives TRUE,
if the specified bitmap is greyscale, that is, it consists of grey colors only.
Although it returns the same value as returned by FreeImage_GetColorType for all
image types, this extended function primarily is intended for palletized images,
since the boolean pointed to by 'bIsGreyscale' remains unchanged for RGB(A/F)
images. However, the outgoing boolean is properly maintained for palletized images,
as well as for any non-RGB image type, like FIT_UINTxx and FIT_DOUBLE, for example.
@param dib A pointer to a FreeImage bitmap to calculate the extended color type for
@param bIsGreyscale A pointer to a boolean, that receives TRUE, if the specified bitmap
is greyscale, that is, it consists of grey colors only. This parameter can be NULL.
@return the color type of the specified bitmap
*/
static FREE_IMAGE_COLOR_TYPE
GetExtendedColorType(FIBITMAP *dib, BOOL *bIsGreyscale) {
	const unsigned bpp = FreeImage_GetBPP(dib);
	const unsigned size = CalculateUsedPaletteEntries(bpp);
	const RGBQUAD * const pal = FreeImage_GetPalette(dib);
	FREE_IMAGE_COLOR_TYPE color_type = FIC_MINISBLACK;
	BOOL bIsGrey = TRUE;

	switch (bpp) {
		case 1:
		{
			for (unsigned i = 0; i < size; i++) {
				if ((pal[i].rgbRed != pal[i].rgbGreen) || (pal[i].rgbRed != pal[i].rgbBlue)) {
					color_type = FIC_PALETTE;
					bIsGrey = FALSE;
					break;
				}
			}
			if (bIsGrey) {
				if (pal[0].rgbBlue == 255 && pal[1].rgbBlue == 0) {
					color_type = FIC_MINISWHITE;
				} else if (pal[0].rgbBlue != 0 || pal[1].rgbBlue != 255) {
					color_type = FIC_PALETTE;
				}
			}
			break;
		}

		case 4:
		case 8:
		{
			for (unsigned i = 0; i < size; i++) {
				if ((pal[i].rgbRed != pal[i].rgbGreen) || (pal[i].rgbRed != pal[i].rgbBlue)) {
					color_type = FIC_PALETTE;
					bIsGrey = FALSE;
					break;
				}
				if (color_type != FIC_PALETTE && pal[i].rgbBlue != i) {
					if ((size - i - 1) != pal[i].rgbBlue) {
						color_type = FIC_PALETTE;
						if (!bIsGreyscale) {
							// exit loop if we're not setting
							// bIsGreyscale parameter
							break;
						}
					} else {
						color_type = FIC_MINISWHITE;
					}
				}
			}
			break;
		}

		default:
		{
			color_type = FreeImage_GetColorType(dib);
			bIsGrey = (color_type == FIC_MINISBLACK) ? TRUE : FALSE;
			break;
		}

	}
	if (bIsGreyscale) {
		*bIsGreyscale = bIsGrey;
	}

	return color_type;
}

/**
Returns a pointer to an RGBA palette, created from the specified bitmap.
The RGBA palette is a copy of the specified bitmap's palette, that, additionally
contains the bitmap's transparency information in the rgbReserved member
of the palette's RGBQUAD elements.
@param dib A pointer to a FreeImage bitmap to create the RGBA palette from.
@param buffer A pointer to the buffer to store the RGBA palette.
@return A pointer to the newly created RGBA palette or NULL, if the specified
bitmap is no palletized standard bitmap. If non-NULL, the returned value is
actually the pointer passed in parameter 'buffer'.
*/
static inline RGBQUAD *
GetRGBAPalette(FIBITMAP *dib, RGBQUAD * const buffer) {
	// clone the palette
	const unsigned ncolors = FreeImage_GetColorsUsed(dib);
	if (ncolors == 0) {
		return NULL;
	}
	memcpy(buffer, FreeImage_GetPalette(dib), ncolors * sizeof(RGBQUAD));
	// merge the transparency table
	const unsigned ntransp = MIN(ncolors, FreeImage_GetTransparencyCount(dib));
	const BYTE * const tt = FreeImage_GetTransparencyTable(dib);
	for (unsigned i = 0; i < ntransp; i++) {
		buffer[i].rgbReserved = tt[i];
	}
	for (unsigned i = ntransp; i < ncolors; i++) {
		buffer[i].rgbReserved = 255;
	}
	return buffer;
}

// --------------------------------------------------------------------------

CWeightsTable::CWeightsTable(CGenericFilter *pFilter, unsigned uDstSize, unsigned uSrcSize) {
	double dWidth;
	double dFScale;
	const double dFilterWidth = pFilter->GetWidth();

	// scale factor
	const double dScale = double(uDstSize) / double(uSrcSize);

	if(dScale < 1.0) {
		// minification
		dWidth = dFilterWidth / dScale;
		dFScale = dScale;
	} else {
		// magnification
		dWidth = dFilterWidth;
		dFScale = 1.0;
	}

	// allocate a new line contributions structure
	//
	// window size is the number of sampled pixels
	m_WindowSize = 2 * (int)ceil(dWidth) + 1;
	// length of dst line (no. of rows / cols)
	m_LineLength = uDstSize;

	// allocate list of contributions and the weights of all pixels (the weights are computed in double precision)
	m_WeightTable = (Contribution*)malloc(m_LineLength * sizeof(Contribution));
	m_Weights = (float*)malloc((size_t)m_LineLength * m_WindowSize * sizeof(float));
	double *const dWeights = (double*)malloc(m_WindowSize * sizeof(double));
	if (!m_WeightTable || !m_Weights || !dWeights) {
		free(m_WeightTable);
		free(m_Weights);
		free(dWeights);
		m_WeightTable = NULL;
		m_Weights = NULL;
		m_LineLength = 0;
		return;
	}

	// offset for discrete to continuous coordinate conversion
	const double dOffset = (0.5 / dScale);

	for(unsigned u = 0; u < m_LineLength; u++) {
		// scan through line of contributions
		float *const weights = m_Weights + (size_t)u * m_WindowSize;
		m_WeightTable[u].Weights = weights;

		// inverse mapping (discrete dst 'u' to continous src 'dCenter')
		const double dCenter = (double)u / dScale + dOffset;

		// find the significant edge points that affect the pixel
		const int iLeft = MAX(0, (int)(dCenter - dWidth + 0.5));
		const int iRight = MIN((int)(dCenter + dWidth + 0.5), int(uSrcSize));

		m_WeightTable[u].Left = iLeft;
		m_WeightTable[u].Right = iRight;

		double dTotalWeight = 0;  // sum of weights (initialized to zero)
		for(int iSrc = iLeft; iSrc < iRight; iSrc++) {
			// calculate weights
			const double weight = dFScale * pFilter->Filter(dFScale * ((double)iSrc + 0.5 - dCenter));
			// assert((iSrc-iLeft) < m_WindowSize);
			dWeights[iSrc-iLeft] = weight;
			dTotalWeight += weight;
		}
		for(int iSrc = iLeft; iSrc < iRight; iSrc++) {
			// normalize weight of neighbouring points
			weights[iSrc-iLeft] = (float)(((dTotalWeight > 0) && (dTotalWeight != 1)) ? dWeights[iSrc-iLeft] / dTotalWeight : dWeights[iSrc-iLeft]);
		}

		// simplify the filter, discarding null weights at the right
		{
			int iTrailing = iRight - iLeft - 1;
			while((iTrailing >= 0) && (weights[iTrailing] == 0)) {
				m_WeightTable[u].Right--;
				iTrailing--;
				if(m_WeightTable[u].Right == m_WeightTable[u].Left) {
					break;
				}
			}

		}

	} // next dst pixel

	free(dWeights);
}

CWeightsTable::~CWeightsTable() {
	// free the weights of all pixels and the list of pixels contributions
	free(m_Weights);
	free(m_WeightTable);
}

// --------------------------------------------------------------------------

FIBITMAP* CResizeEngine::scale(FIBITMAP *src, unsigned dst_width, unsigned dst_height, unsigned src_left, unsigned src_top, unsigned src_width, unsigned src_height, unsigned flags) {

	const FREE_IMAGE_TYPE image_type = FreeImage_GetImageType(src);
	const unsigned src_bpp = FreeImage_GetBPP(src);

	// determine the image's color type
	BOOL bIsGreyscale = FALSE;
	FREE_IMAGE_COLOR_TYPE color_type;
	if (src_bpp <= 8) {
		color_type = GetExtendedColorType(src, &bIsGreyscale);
	} else {
		color_type = FIC_RGB;
	}

	// determine the required bit depth of the destination image
	unsigned dst_bpp;
	unsigned dst_bpp_s1 = 0;
	if (color_type == FIC_PALETTE && !bIsGreyscale) {
		// non greyscale FIC_PALETTE images require a high-color destination
		// image (24- or 32-bits depending on the image's transparent state)
		dst_bpp = FreeImage_IsTransparent(src) ? 32 : 24;
	} else if (src_bpp <= 8) {
		// greyscale images require an 8-bit destination image
		// (or a 32-bit image if the image is transparent);
		// however, if flag FI_RESCALE_TRUE_COLOR is set, we will return
		// a true color (24 bpp) image
		if (FreeImage_IsTransparent(src)) {
			dst_bpp = 32;
			// additionally, for transparent images we always need a
			// palette including transparency information (an RGBA palette)
			// so, set color_type accordingly
			color_type = FIC_PALETTE;
		} else {
			dst_bpp = ((flags & FI_RESCALE_TRUE_COLOR) == FI_RESCALE_TRUE_COLOR) ? 24 : 8;
			// in any case, we use a fast 8-bit temporary image for the
			// first filter operation (stage 1, either horizontal or
			// vertical) and implicitly convert to 24 bpp (if requested
			// by flag FI_RESCALE_TRUE_COLOR) during the second filter
			// operation
			dst_bpp_s1 = 8;
		}
	} else if (src_bpp == 16 && image_type == FIT_BITMAP) {
		// 16-bit 555 and 565 RGB images require a high-color destination
		// image (fixed to 24 bits, since 16-bit RGBs don't support
		// transparency in FreeImage)
		dst_bpp = 24;
	} else {
		// bit depth remains unchanged for all other images
		dst_bpp = src_bpp;
	}

	// make 'stage 1' bpp a copy of the destination bpp if it
	// was not explicitly set
	if (dst_bpp_s1 == 0) {
		dst_bpp_s1 = dst_bpp;
	}

	// filter RGBA images with premultiplied alpha; the intermediate image of 32-bit images then
	// has 16 bits per channel, so the premultiplied colors of nearly transparent pixels keep their precision
	const bool premultiply = ((flags & FI_RESCALE_PREMULTIPLY_ALPHA) == FI_RESCALE_PREMULTIPLY_ALPHA) &&
		(((image_type == FIT_BITMAP) && (src_bpp == 32)) || (image_type == FIT_RGBA16) || (image_type == FIT_RGBAF) || (image_type == FIT_RGBA16F));
	const FREE_IMAGE_TYPE tmp_type = (premultiply && (image_type == FIT_BITMAP)) ? FIT_RGBA16 : image_type;
	const unsigned tmp_bpp = (tmp_type != image_type) ? 64 : dst_bpp_s1;

	// early exit if destination size is equal to source size
	if ((src_width == dst_width) && (src_height == dst_height)) {
		FIBITMAP *out = src;
		FIBITMAP *tmp = src;
		if ((src_width != FreeImage_GetWidth(src)) || (src_height != FreeImage_GetHeight(src))) {
			out = FreeImage_Copy(tmp, src_left, src_top, src_left + src_width, src_top + src_height);
			tmp = out;
		}
		if (src_bpp != dst_bpp) {
			switch (dst_bpp) {
				case 8:
					out = FreeImage_ConvertToGreyscale(tmp);
					break;
				case 24:
					out = FreeImage_ConvertTo24Bits(tmp);
					break;
				case 32:
					out = FreeImage_ConvertTo32Bits(tmp);
					break;
				default:
					break;
			}
			if (tmp != src) {
				FreeImage_Unload(tmp);
				tmp = NULL;
			}
		}

		return (out != src) ? out : FreeImage_Clone(src);
	}

	RGBQUAD pal_buffer[256];
	RGBQUAD *src_pal = NULL;

	// provide the source image's palette to the rescaler for
	// FIC_PALETTE type images (this includes palletized greyscale
	// images with an unordered palette as well as transparent images)
	if ((color_type == FIC_PALETTE) || (src_bpp == 4)) {
		// (the 4-bit code always reads the palette, also for a linear greyscale palette)
		if (dst_bpp == 32) {
			// a 32-bit destination image signals transparency, so
			// create an RGBA palette from the source palette
			src_pal = GetRGBAPalette(src, pal_buffer);
		} else {
			src_pal = FreeImage_GetPalette(src);
		}
	}

	// allocate the dst image
	FIBITMAP *dst = FreeImage_AllocateT(image_type, dst_width, dst_height, dst_bpp, 0, 0, 0);
	if (!dst) {
		return NULL;
	}
	
	if (dst_bpp == 8) {
		RGBQUAD * const dst_pal = FreeImage_GetPalette(dst);
		if (color_type == FIC_MINISWHITE) {
			// build an inverted greyscale palette
			CREATE_GREYSCALE_PALETTE_REVERSE(dst_pal, 256);
		} 
		/*
		else {
			// build a default greyscale palette
			// Currently, FreeImage_AllocateT already creates a default
			// greyscale palette for 8 bpp images, so we can skip this here.
			CREATE_GREYSCALE_PALETTE(dst_pal, 256);
		}
		*/
	}

	// calculate x and y offsets; since FreeImage uses bottom-up bitmaps, the
	// value of src_offset_y is measured from the bottom of the image
	unsigned src_offset_x = src_left;
	unsigned src_offset_y = FreeImage_GetHeight(src) - src_height - src_top;

	/*
	Decide which filtering order (xy or yx) is faster for this mapping. 
	--- The theory ---
	Try to minimize calculations by counting the number of convolution multiplies
	if(dst_width*src_height <= src_width*dst_height) {
		// xy filtering
	} else {
		// yx filtering
	}
	--- The practice ---
	Try to minimize calculations by counting the number of vertical convolutions (the most time consuming task)
	if(dst_width*dst_height <= src_width*dst_height) {
		// xy filtering
	} else {
		// yx filtering
	}
	*/

	if (dst_width <= src_width) {
		// xy filtering
		// -------------

		FIBITMAP *tmp = NULL;

		if (src_width != dst_width) {
			// source and destination widths are different so, we must
			// filter horizontally
			if (src_height != dst_height) {
				// source and destination heights are also different so, we need
				// a temporary image
				tmp = FreeImage_AllocateT(tmp_type, dst_width, src_height, tmp_bpp, 0, 0, 0);
				if (!tmp) {
					FreeImage_Unload(dst);
					return NULL;
				}
			} else {
				// source and destination heights are equal so, we can directly
				// scale into destination image (second filter method will not
				// be invoked)
				tmp = dst;
			}

			// scale source image horizontally into temporary (or destination) image
			if (!horizontalFilter(src, src_height, src_width, src_offset_x, src_offset_y, src_pal, tmp, dst_width, premultiply, premultiply && (tmp == dst))) {
				if (tmp != dst) {
					FreeImage_Unload(tmp);
				}
				FreeImage_Unload(dst);
				return NULL;
			}

			// set x and y offsets to zero for the second filter method
			// invocation (the temporary image only contains the portion of
			// the image to be rescaled with no offsets)
			src_offset_x = 0;
			src_offset_y = 0;

			// also ensure, that the second filter method gets no source
			// palette (the temporary image is palletized only, if it is
			// greyscale; in that case, it is an 8-bit image with a linear
			// palette so, the source palette is not needed or will even be
			// mismatching, if the source palette is unordered)
			src_pal = NULL;
		} else {
			// source and destination widths are equal so, just copy the
			// image pointer
			tmp = src;
		}

		if (src_height != dst_height) {
			// source and destination heights are different so, scale
			// temporary (or source) image vertically into destination image
			if (!verticalFilter(tmp, dst_width, src_height, src_offset_x, src_offset_y, src_pal, dst, dst_height, premultiply && (tmp == src), premultiply)) {
				if (tmp != src && tmp != dst) {
					FreeImage_Unload(tmp);
				}
				FreeImage_Unload(dst);
				return NULL;
			}
		}

		// free temporary image, if not pointing to either src or dst
		if (tmp != src && tmp != dst) {
			FreeImage_Unload(tmp);
		}

	} else {
		// yx filtering
		// -------------

		// Remark:
		// The yx filtering branch could be more optimized by taking into,
		// account that (src_width != dst_width) is always true, which
		// follows from the above condition, which selects filtering order.
		// Since (dst_width <= src_width) == TRUE selects xy filtering,
		// both widths must be different when performing yx filtering.
		// However, to make the code more robust, not depending on that
		// condition and more symmetric to the xy filtering case, these
		// (src_width != dst_width) conditions are still in place.

		FIBITMAP *tmp = NULL;

		if (src_height != dst_height) {
			// source and destination heights are different so, we must
			// filter vertically
			if (src_width != dst_width) {
				// source and destination widths are also different so, we need
				// a temporary image
				tmp = FreeImage_AllocateT(tmp_type, src_width, dst_height, tmp_bpp, 0, 0, 0);
				if (!tmp) {
					FreeImage_Unload(dst);
					return NULL;
				}
			} else {
				// source and destination widths are equal so, we can directly
				// scale into destination image (second filter method will not
				// be invoked)
				tmp = dst;
			}

			// scale source image vertically into temporary (or destination) image
			if (!verticalFilter(src, src_width, src_height, src_offset_x, src_offset_y, src_pal, tmp, dst_height, premultiply, premultiply && (tmp == dst))) {
				if (tmp != dst) {
					FreeImage_Unload(tmp);
				}
				FreeImage_Unload(dst);
				return NULL;
			}

			// set x and y offsets to zero for the second filter method
			// invocation (the temporary image only contains the portion of
			// the image to be rescaled with no offsets)
			src_offset_x = 0;
			src_offset_y = 0;

			// also ensure, that the second filter method gets no source
			// palette (the temporary image is palletized only, if it is
			// greyscale; in that case, it is an 8-bit image with a linear
			// palette so, the source palette is not needed or will even be
			// mismatching, if the source palette is unordered)
			src_pal = NULL;

		} else {
			// source and destination heights are equal so, just copy the
			// image pointer
			tmp = src;
		}

		if (src_width != dst_width) {
			// source and destination heights are different so, scale
			// temporary (or source) image horizontally into destination image
			if (!horizontalFilter(tmp, dst_height, src_width, src_offset_x, src_offset_y, src_pal, dst, dst_width, premultiply && (tmp == src), premultiply)) {
				if (tmp != src && tmp != dst) {
					FreeImage_Unload(tmp);
				}
				FreeImage_Unload(dst);
				return NULL;
			}
		}

		// free temporary image, if not pointing to either src or dst
		if (tmp != src && tmp != dst) {
			FreeImage_Unload(tmp);
		}
	}

	return dst;
} 

bool CResizeEngine::horizontalFilter(FIBITMAP *const src, unsigned height, unsigned src_width, unsigned src_offset_x, unsigned src_offset_y, const RGBQUAD *const src_pal, FIBITMAP *const dst, unsigned dst_width, bool premultiply, bool unpremultiply) {

	// allocate and calculate the contributions
	CWeightsTable weightsTable(m_pFilter, dst_width, src_width);
	if (!weightsTable.isValid()) {
		return false;
	}

	// all non palletized formats (except 16-bit 555/565): generic code
	const unsigned channels = ResizeDirectChannels(src, dst, src_pal);
	if (channels) {
		return ResizeDirect(true, weightsTable, src, height, src_width, src_offset_x, src_offset_y, dst, dst_width, channels, premultiply, unpremultiply);
	}

	// step through rows
	switch(FreeImage_GetImageType(src)) {
		case FIT_BITMAP:
		{
			switch(FreeImage_GetBPP(src)) {
				case 1:
				{
					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// transparently convert the 1-bit non-transparent greyscale image to 8 bpp
							src_offset_x >>= 3;
							if (src_pal) {
								// we have got a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE * const dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);		// retrieve left boundary
										const unsigned iRight = weightsTable.getRightBoundary(x);	// retrieve right boundary
										float value = 0;

										for (unsigned i = iLeft; i < iRight; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const unsigned pixel = (src_bits[i >> 3] & (0x80 >> (i & 0x07))) != 0;
											value += (weightsTable.getWeight(x, i - iLeft) * (float)*(BYTE *)&src_pal[pixel]);
										}

										// clamp and place result in destination pixel
										dst_bits[x] = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
									}
								}
							} else {
								// we do not have a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE * const dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);		// retrieve left boundary
										const unsigned iRight = weightsTable.getRightBoundary(x);	// retrieve right boundary
										float value = 0;

										for (unsigned i = iLeft; i < iRight; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const unsigned pixel = (src_bits[i >> 3] & (0x80 >> (i & 0x07))) != 0;
											value += (weightsTable.getWeight(x, i - iLeft) * (float)pixel);
										}
										value *= 0xFF;

										// clamp and place result in destination pixel
										dst_bits[x] = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
									}
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 1-bit image to 24 bpp
							src_offset_x >>= 3;
							if (src_pal) {
								// we have got a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
										const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
										float r = 0, g = 0, b = 0;

										for (unsigned i = iLeft; i < iRight; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const float weight = weightsTable.getWeight(x, i - iLeft);
											const unsigned pixel = (src_bits[i >> 3] & (0x80 >> (i & 0x07))) != 0;
											const BYTE * const entry = (BYTE *)&src_pal[pixel];
											r += (weight * (float)entry[FI_RGBA_RED]);
											g += (weight * (float)entry[FI_RGBA_GREEN]);
											b += (weight * (float)entry[FI_RGBA_BLUE]);
										}

										// clamp and place result in destination pixel
										dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
										dst_bits += 3;
									}
								}
							} else {
								// we do not have a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
										const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
										float value = 0;

										for (unsigned i = iLeft; i < iRight; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const unsigned pixel = (src_bits[i >> 3] & (0x80 >> (i & 0x07))) != 0;
											value += (weightsTable.getWeight(x, i - iLeft) * (float)pixel);
										}
										value *= 0xFF;

										// clamp and place result in destination pixel
										const BYTE bval = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_RED]	= bval;
										dst_bits[FI_RGBA_GREEN]	= bval;
										dst_bits[FI_RGBA_BLUE]	= bval;
										dst_bits += 3;
									}
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 1-bit image to 32 bpp; 
							// we always have got a palette here
							src_offset_x >>= 3;

							for (unsigned y = 0; y < height; y++) {
								// scale each row
								const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
								BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

								for (unsigned x = 0; x < dst_width; x++) {
									// loop through row
									const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
									const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
									float r = 0, g = 0, b = 0, a = 0;

									for (unsigned i = iLeft; i < iRight; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(x, i - iLeft);
										const unsigned pixel = (src_bits[i >> 3] & (0x80 >> (i & 0x07))) != 0;
										const BYTE * const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += 4;
								}
							}
						}
						break;
					}
				}
				break;

				case 4:
				{
					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// transparently convert the non-transparent 4-bit greyscale image to 8 bpp; 
							// we always have got a palette for 4-bit images
							src_offset_x >>= 1;

							for (unsigned y = 0; y < height; y++) {
								// scale each row
								const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
								BYTE * const dst_bits = FreeImage_GetScanLine(dst, y);

								for (unsigned x = 0; x < dst_width; x++) {
									// loop through row
									const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
									const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
									float value = 0;

									for (unsigned i = iLeft; i < iRight; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const unsigned pixel = i & 0x01 ? src_bits[i >> 1] & 0x0F : src_bits[i >> 1] >> 4;
										value += (weightsTable.getWeight(x, i - iLeft) * (float)*(BYTE *)&src_pal[pixel]);
									}

									// clamp and place result in destination pixel
									dst_bits[x] = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 4-bit image to 24 bpp; 
							// we always have got a palette for 4-bit images
							src_offset_x >>= 1;

							for (unsigned y = 0; y < height; y++) {
								// scale each row
								const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
								BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

								for (unsigned x = 0; x < dst_width; x++) {
									// loop through row
									const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
									const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
									float r = 0, g = 0, b = 0;

									for (unsigned i = iLeft; i < iRight; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(x, i - iLeft);
										const unsigned pixel = i & 0x01 ? src_bits[i >> 1] & 0x0F : src_bits[i >> 1] >> 4;
										const BYTE * const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits += 3;
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 4-bit image to 32 bpp; 
							// we always have got a palette for 4-bit images
							src_offset_x >>= 1;

							for (unsigned y = 0; y < height; y++) {
								// scale each row
								const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
								BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

								for (unsigned x = 0; x < dst_width; x++) {
									// loop through row
									const unsigned iLeft = weightsTable.getLeftBoundary(x);    // retrieve left boundary
									const unsigned iRight = weightsTable.getRightBoundary(x);  // retrieve right boundary
									float r = 0, g = 0, b = 0, a = 0;

									for (unsigned i = iLeft; i < iRight; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(x, i - iLeft);
										const unsigned pixel = i & 0x01 ? src_bits[i >> 1] & 0x0F : src_bits[i >> 1] >> 4;
										const BYTE * const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += 4;
								}
							}
						}
						break;
					}
				}
				break;

				case 8:
				{
					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// scale the 8-bit non-transparent greyscale image
							// into an 8 bpp destination image
							if (src_pal) { // (without palette: generic code)
								// we have got a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE * const dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
										const BYTE * const pixel = src_bits + iLeft;
										float value = 0;

										// for(i = iLeft to iRight)
										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											value += (weightsTable.getWeight(x, i) * (float)*(BYTE *)&src_pal[pixel[i]]);
										}

										// clamp and place result in destination pixel
										dst_bits[x] = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
									}
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 8-bit image to 24 bpp
							if (src_pal) {
								// we have got a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
										const BYTE * const pixel = src_bits + iLeft;
										float r = 0, g = 0, b = 0;

										// for(i = iLeft to iRight)
										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const float weight = weightsTable.getWeight(x, i);
											const BYTE *const entry = (BYTE *)&src_pal[pixel[i]];
											r += (weight * (float)entry[FI_RGBA_RED]);
											g += (weight * (float)entry[FI_RGBA_GREEN]);
											b += (weight * (float)entry[FI_RGBA_BLUE]);
										}

										// clamp and place result in destination pixel
										dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
										dst_bits += 3;
									}
								}
							} else {
								// we do not have a palette
								for (unsigned y = 0; y < height; y++) {
									// scale each row
									const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
									BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

									for (unsigned x = 0; x < dst_width; x++) {
										// loop through row
										const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
										const BYTE * const pixel = src_bits + iLeft;
										float value = 0;

										// for(i = iLeft to iRight)
										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const float weight = weightsTable.getWeight(x, i);
											value += (weight * (float)pixel[i]);
										}

										// clamp and place result in destination pixel
										const BYTE bval = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_RED]	= bval;
										dst_bits[FI_RGBA_GREEN]	= bval;
										dst_bits[FI_RGBA_BLUE]	= bval;
										dst_bits += 3;
									}
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 8-bit image to 32 bpp; 
							// we always have got a palette here
							for (unsigned y = 0; y < height; y++) {
								// scale each row
								const BYTE * const src_bits = FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
								BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

								for (unsigned x = 0; x < dst_width; x++) {
									// loop through row
									const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
									const BYTE * const pixel = src_bits + iLeft;
									float r = 0, g = 0, b = 0, a = 0;

									// for(i = iLeft to iRight)
									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(x, i);
										const BYTE * const entry = (BYTE *)&src_pal[pixel[i]];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += 4;
								}
							}
						}
						break;
					}
				}
				break;

				case 16:
				{
					// transparently convert the 16-bit non-transparent image to 24 bpp
					if (IS_FORMAT_RGB565(src)) {
						// image has 565 format
						for (unsigned y = 0; y < height; y++) {
							// scale each row
							const WORD * const src_bits = (WORD *)FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
							BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

							for (unsigned x = 0; x < dst_width; x++) {
								// loop through row
								const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
								const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
								const WORD *pixel = src_bits + iLeft;
								float r = 0, g = 0, b = 0;

								// for(i = iLeft to iRight)
								for (unsigned i = 0; i < iLimit; i++) {
									// scan between boundaries
									// accumulate weighted effect of each neighboring pixel
									const float weight = weightsTable.getWeight(x, i);
									r += (weight * (float)((*pixel & FI16_565_RED_MASK) >> FI16_565_RED_SHIFT));
									g += (weight * (float)((*pixel & FI16_565_GREEN_MASK) >> FI16_565_GREEN_SHIFT));
									b += (weight * (float)((*pixel & FI16_565_BLUE_MASK) >> FI16_565_BLUE_SHIFT));
									pixel++;
								}

								// clamp and place result in destination pixel
								dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(((r * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(((g * 0xFF) / 0x3F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(((b * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits += 3;
							}
						}
					} else {
						// image has 555 format
						for (unsigned y = 0; y < height; y++) {
							// scale each row
							const WORD * const src_bits = (WORD *)FreeImage_GetScanLine(src, y + src_offset_y) + src_offset_x;
							BYTE *dst_bits = FreeImage_GetScanLine(dst, y);

							for (unsigned x = 0; x < dst_width; x++) {
								// loop through row
								const unsigned iLeft = weightsTable.getLeftBoundary(x);				// retrieve left boundary
								const unsigned iLimit = weightsTable.getRightBoundary(x) - iLeft;	// retrieve right boundary
								const WORD *pixel = src_bits + iLeft;
								float r = 0, g = 0, b = 0;

								// for(i = iLeft to iRight)
								for (unsigned i = 0; i < iLimit; i++) {
									// scan between boundaries
									// accumulate weighted effect of each neighboring pixel
									const float weight = weightsTable.getWeight(x, i);
									r += (weight * (float)((*pixel & FI16_555_RED_MASK) >> FI16_555_RED_SHIFT));
									g += (weight * (float)((*pixel & FI16_555_GREEN_MASK) >> FI16_555_GREEN_SHIFT));
									b += (weight * (float)((*pixel & FI16_555_BLUE_MASK) >> FI16_555_BLUE_SHIFT));
									pixel++;
								}

								// clamp and place result in destination pixel
								dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(((r * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(((g * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(((b * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits += 3;
							}
						}
					}
				}
				break;

			}
		}
		break;

		default:
			// (all other types are handled by the generic code)
			break;
	}
	return true;
}

/// Performs vertical image filtering
bool CResizeEngine::verticalFilter(FIBITMAP *const src, unsigned width, unsigned src_height, unsigned src_offset_x, unsigned src_offset_y, const RGBQUAD *const src_pal, FIBITMAP *const dst, unsigned dst_height, bool premultiply, bool unpremultiply) {

	// allocate and calculate the contributions
	CWeightsTable weightsTable(m_pFilter, dst_height, src_height);
	if (!weightsTable.isValid()) {
		return false;
	}

	// all non palletized formats (except 16-bit 555/565): generic code
	const unsigned channels = ResizeDirectChannels(src, dst, src_pal);
	if (channels) {
		return ResizeDirect(false, weightsTable, src, width, src_height, src_offset_x, src_offset_y, dst, dst_height, channels, premultiply, unpremultiply);
	}

	// step through columns
	switch(FreeImage_GetImageType(src)) {
		case FIT_BITMAP:
		{
			const unsigned dst_pitch = FreeImage_GetPitch(dst);
			BYTE * const dst_base = FreeImage_GetBits(dst);

			switch(FreeImage_GetBPP(src)) {
				case 1:
				{
					const unsigned src_pitch = FreeImage_GetPitch(src);
					const BYTE * const src_base = FreeImage_GetBits(src) + src_offset_y * src_pitch + (src_offset_x >> 3);

					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// transparently convert the 1-bit non-transparent greyscale image to 8 bpp
							if (src_pal) {
								// we have got a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x;
									const unsigned index = x >> 3;
									const unsigned mask = 0x80 >> (x & 0x07);

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + index;
										float value = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const unsigned pixel = (*src_bits & mask) != 0;
											value += (weightsTable.getWeight(y, i) * (float)*(BYTE *)&src_pal[pixel]);
											src_bits += src_pitch;
										}

										// clamp and place result in destination pixel
										*dst_bits = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits += dst_pitch;
									}
								}
							} else {
								// we do not have a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x;
									const unsigned index = x >> 3;
									const unsigned mask = 0x80 >> (x & 0x07);

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + index;
										float value = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											value += (weightsTable.getWeight(y, i) * (float)((*src_bits & mask) != 0));
											src_bits += src_pitch;
										}
										value *= 0xFF;

										// clamp and place result in destination pixel
										*dst_bits = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits += dst_pitch;
									}
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 1-bit image to 24 bpp
							if (src_pal) {
								// we have got a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x * 3;
									const unsigned index = x >> 3;
									const unsigned mask = 0x80 >> (x & 0x07);

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + index;
										float r = 0, g = 0, b = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const float weight = weightsTable.getWeight(y, i);
											const unsigned pixel = (*src_bits & mask) != 0;
											const BYTE * const entry = (BYTE *)&src_pal[pixel];
											r += (weight * (float)entry[FI_RGBA_RED]);
											g += (weight * (float)entry[FI_RGBA_GREEN]);
											b += (weight * (float)entry[FI_RGBA_BLUE]);
											src_bits += src_pitch;
										}

										// clamp and place result in destination pixel
										dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
										dst_bits += dst_pitch;
									}
								}
							} else {
								// we do not have a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x * 3;
									const unsigned index = x >> 3;
									const unsigned mask = 0x80 >> (x & 0x07);

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + index;
										float value = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											value += (weightsTable.getWeight(y, i) * (float)((*src_bits & mask) != 0));
											src_bits += src_pitch;
										}
										value *= 0xFF;

										// clamp and place result in destination pixel
										const BYTE bval = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_RED]	= bval;
										dst_bits[FI_RGBA_GREEN]	= bval;
										dst_bits[FI_RGBA_BLUE]	= bval;
										dst_bits += dst_pitch;
									}
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 1-bit image to 32 bpp; 
							// we always have got a palette here
							for (unsigned x = 0; x < width; x++) {
								// work on column x in dst
								BYTE *dst_bits = dst_base + x * 4;
								const unsigned index = x >> 3;
								const unsigned mask = 0x80 >> (x & 0x07);

								// scale each column
								for (unsigned y = 0; y < dst_height; y++) {
									// loop through column
									const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
									const BYTE *src_bits = src_base + iLeft * src_pitch + index;
									float r = 0, g = 0, b = 0, a = 0;

									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(y, i);
										const unsigned pixel = (*src_bits & mask) != 0;
										const BYTE * const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
										src_bits += src_pitch;
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += dst_pitch;
								}
							}
						}
						break;
					}
				}
				break;

				case 4:
				{
					const unsigned src_pitch = FreeImage_GetPitch(src);
					const BYTE *const src_base = FreeImage_GetBits(src) + src_offset_y * src_pitch + (src_offset_x >> 1);

					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// transparently convert the non-transparent 4-bit greyscale image to 8 bpp; 
							// we always have got a palette for 4-bit images
							for (unsigned x = 0; x < width; x++) {
								// work on column x in dst
								BYTE *dst_bits = dst_base + x;
								const unsigned index = x >> 1;

								// scale each column
								for (unsigned y = 0; y < dst_height; y++) {
									// loop through column
									const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
									const BYTE *src_bits = src_base + iLeft * src_pitch + index;
									float value = 0;

									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const unsigned pixel = x & 0x01 ? *src_bits & 0x0F : *src_bits >> 4;
										value += (weightsTable.getWeight(y, i) * (float)*(BYTE *)&src_pal[pixel]);
										src_bits += src_pitch;
									}

									// clamp and place result in destination pixel
									*dst_bits = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
									dst_bits += dst_pitch;
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 4-bit image to 24 bpp; 
							// we always have got a palette for 4-bit images
							for (unsigned x = 0; x < width; x++) {
								// work on column x in dst
								BYTE *dst_bits = dst_base + x * 3;
								const unsigned index = x >> 1;

								// scale each column
								for (unsigned y = 0; y < dst_height; y++) {
									// loop through column
									const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
									const BYTE *src_bits = src_base + iLeft * src_pitch + index;
									float r = 0, g = 0, b = 0;

									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(y, i);
										const unsigned pixel = x & 0x01 ? *src_bits & 0x0F : *src_bits >> 4;
										const BYTE *const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										src_bits += src_pitch;
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits += dst_pitch;
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 4-bit image to 32 bpp; 
							// we always have got a palette for 4-bit images
							for (unsigned x = 0; x < width; x++) {
								// work on column x in dst
								BYTE *dst_bits = dst_base + x * 4;
								const unsigned index = x >> 1;

								// scale each column
								for (unsigned y = 0; y < dst_height; y++) {
									// loop through column
									const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
									const BYTE *src_bits = src_base + iLeft * src_pitch + index;
									float r = 0, g = 0, b = 0, a = 0;

									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(y, i);
										const unsigned pixel = x & 0x01 ? *src_bits & 0x0F : *src_bits >> 4;
										const BYTE *const entry = (BYTE *)&src_pal[pixel];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
										src_bits += src_pitch;
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += dst_pitch;
								}
							}
						}
						break;
					}
				}
				break;

				case 8:
				{
					const unsigned src_pitch = FreeImage_GetPitch(src);
					const BYTE *const src_base = FreeImage_GetBits(src) + src_offset_y * src_pitch + src_offset_x;

					switch(FreeImage_GetBPP(dst)) {
						case 8:
						{
							// scale the 8-bit non-transparent greyscale image into an 8 bpp destination image
							if (src_pal) { // (without palette: generic code)
								// we have got a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x;

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + x;
										float value = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											value += (weightsTable.getWeight(y, i) * (float)*(BYTE *)&src_pal[*src_bits]);
											src_bits += src_pitch;
										}

										// clamp and place result in destination pixel
										*dst_bits = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits += dst_pitch;
									}
								}
							}
						}
						break;

						case 24:
						{
							// transparently convert the non-transparent 8-bit image to 24 bpp
							if (src_pal) {
								// we have got a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x * 3;

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + x;
										float r = 0, g = 0, b = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											const float weight = weightsTable.getWeight(y, i);
											const BYTE * const entry = (BYTE *)&src_pal[*src_bits];
											r += (weight * (float)entry[FI_RGBA_RED]);
											g += (weight * (float)entry[FI_RGBA_GREEN]);
											b += (weight * (float)entry[FI_RGBA_BLUE]);
											src_bits += src_pitch;
										}

										// clamp and place result in destination pixel
										dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
										dst_bits += dst_pitch;
									}
								}
							} else {
								// we do not have a palette
								for (unsigned x = 0; x < width; x++) {
									// work on column x in dst
									BYTE *dst_bits = dst_base + x * 3;

									// scale each column
									for (unsigned y = 0; y < dst_height; y++) {
										// loop through column
										const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
										const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
										const BYTE *src_bits = src_base + iLeft * src_pitch + x;
										float value = 0;

										for (unsigned i = 0; i < iLimit; i++) {
											// scan between boundaries
											// accumulate weighted effect of each neighboring pixel
											value += (weightsTable.getWeight(y, i) * (float)*src_bits);
											src_bits += src_pitch;
										}

										// clamp and place result in destination pixel
										const BYTE bval = (BYTE)CLAMP<int>((int)(value + 0.5f), 0, 0xFF);
										dst_bits[FI_RGBA_RED]	= bval;
										dst_bits[FI_RGBA_GREEN]	= bval;
										dst_bits[FI_RGBA_BLUE]	= bval;
										dst_bits += dst_pitch;
									}
								}
							}
						}
						break;

						case 32:
						{
							// transparently convert the transparent 8-bit image to 32 bpp; 
							// we always have got a palette here
							for (unsigned x = 0; x < width; x++) {
								// work on column x in dst
								BYTE *dst_bits = dst_base + x * 4;

								// scale each column
								for (unsigned y = 0; y < dst_height; y++) {
									// loop through column
									const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
									const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
									const BYTE *src_bits = src_base + iLeft * src_pitch + x;
									float r = 0, g = 0, b = 0, a = 0;

									for (unsigned i = 0; i < iLimit; i++) {
										// scan between boundaries
										// accumulate weighted effect of each neighboring pixel
										const float weight = weightsTable.getWeight(y, i);
										const BYTE * const entry = (BYTE *)&src_pal[*src_bits];
										r += (weight * (float)entry[FI_RGBA_RED]);
										g += (weight * (float)entry[FI_RGBA_GREEN]);
										b += (weight * (float)entry[FI_RGBA_BLUE]);
										a += (weight * (float)entry[FI_RGBA_ALPHA]);
										src_bits += src_pitch;
									}

									// clamp and place result in destination pixel
									dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(r + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(g + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(b + 0.5f), 0, 0xFF);
									dst_bits[FI_RGBA_ALPHA]	= (BYTE)CLAMP<int>((int)(a + 0.5f), 0, 0xFF);
									dst_bits += dst_pitch;
								}
							}
						}
						break;
					}
				}
				break;

				case 16:
				{
					// transparently convert the 16-bit non-transparent image to 24 bpp
					const unsigned src_pitch = FreeImage_GetPitch(src) / sizeof(WORD);
					const WORD *const src_base = (WORD *)FreeImage_GetBits(src) + src_offset_y * src_pitch + src_offset_x;

					if (IS_FORMAT_RGB565(src)) {
						// image has 565 format
						for (unsigned x = 0; x < width; x++) {
							// work on column x in dst
							BYTE *dst_bits = dst_base + x * 3;

							// scale each column
							for (unsigned y = 0; y < dst_height; y++) {
								// loop through column
								const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
								const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
								const WORD *src_bits = src_base + iLeft * src_pitch + x;
								float r = 0, g = 0, b = 0;

								for (unsigned i = 0; i < iLimit; i++) {
									// scan between boundaries
									// accumulate weighted effect of each neighboring pixel
									const float weight = weightsTable.getWeight(y, i);
									r += (weight * (float)((*src_bits & FI16_565_RED_MASK) >> FI16_565_RED_SHIFT));
									g += (weight * (float)((*src_bits & FI16_565_GREEN_MASK) >> FI16_565_GREEN_SHIFT));
									b += (weight * (float)((*src_bits & FI16_565_BLUE_MASK) >> FI16_565_BLUE_SHIFT));
									src_bits += src_pitch;
								}

								// clamp and place result in destination pixel
								dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(((r * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(((g * 0xFF) / 0x3F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(((b * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits += dst_pitch;
							}
						}
					} else {
						// image has 555 format
						for (unsigned x = 0; x < width; x++) {
							// work on column x in dst
							BYTE *dst_bits = dst_base + x * 3;

							// scale each column
							for (unsigned y = 0; y < dst_height; y++) {
								// loop through column
								const unsigned iLeft = weightsTable.getLeftBoundary(y);				// retrieve left boundary
								const unsigned iLimit = weightsTable.getRightBoundary(y) - iLeft;	// retrieve right boundary
								const WORD *src_bits = src_base + iLeft * src_pitch + x;
								float r = 0, g = 0, b = 0;

								for (unsigned i = 0; i < iLimit; i++) {
									// scan between boundaries
									// accumulate weighted effect of each neighboring pixel
									const float weight = weightsTable.getWeight(y, i);
									r += (weight * (float)((*src_bits & FI16_555_RED_MASK) >> FI16_555_RED_SHIFT));
									g += (weight * (float)((*src_bits & FI16_555_GREEN_MASK) >> FI16_555_GREEN_SHIFT));
									b += (weight * (float)((*src_bits & FI16_555_BLUE_MASK) >> FI16_555_BLUE_SHIFT));
									src_bits += src_pitch;
								}

								// clamp and place result in destination pixel
								dst_bits[FI_RGBA_RED]	= (BYTE)CLAMP<int>((int)(((r * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_GREEN]	= (BYTE)CLAMP<int>((int)(((g * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits[FI_RGBA_BLUE]	= (BYTE)CLAMP<int>((int)(((b * 0xFF) / 0x1F) + 0.5f), 0, 0xFF);
								dst_bits += dst_pitch;
							}
						}
					}
				}
				break;

			}
		}
		break;

		default:
			// (all other types are handled by the generic code)
			break;
	}
	return true;
}
