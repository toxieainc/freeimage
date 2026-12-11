/*
 * jconfigint.h for FreeImage
 *
 * This file replaces the jconfigint.h that the libjpeg-turbo CMake build generates from jconfigint.h.in.
 * The compiler and CPU dependent values are derived from predefined macros instead of configure checks.
 */

/* libjpeg-turbo build number */
#define BUILD  "FreeImage"

/* How to hide global symbols. */
#if defined(__GNUC__) && !defined(_WIN32) && !defined(__CYGWIN__)
#define HIDDEN  __attribute__((visibility("hidden")))
#else
#define HIDDEN
#endif

/* Compiler's inline keyword */
#undef inline

/* How to obtain function inlining. */
#if defined(_MSC_VER)
#define INLINE  __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define INLINE  inline __attribute__((always_inline))
#else
#define INLINE  inline
#endif

/* How to obtain thread-local storage
 * (only used by the TurboJPEG API, which is not part of the FreeImage build) */
#if defined(_MSC_VER)
#define THREAD_LOCAL  __declspec(thread)
#else
#define THREAD_LOCAL  __thread
#endif

/* Define to the full name of this package. */
#define PACKAGE_NAME  "libjpeg-turbo"

/* Version number of package */
#define VERSION  "3.2.1"

/* The size of `size_t', as computed by sizeof. */
#if defined(_WIN64) || defined(__LP64__) || defined(_LP64) || (defined(__SIZEOF_SIZE_T__) && (__SIZEOF_SIZE_T__ == 8))
#define SIZEOF_SIZE_T  8
#else
#define SIZEOF_SIZE_T  4
#endif

/* Define if your compiler has __builtin_ctzl() and sizeof(unsigned long) == sizeof(size_t). */
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_WIN64)
#define HAVE_BUILTIN_CTZL
#endif

/* Define to 1 if you have the <intrin.h> header file. */
#if defined(_MSC_VER)
#define HAVE_INTRIN_H
#endif

#if defined(_MSC_VER) && defined(HAVE_INTRIN_H)
#if (SIZEOF_SIZE_T == 8)
#define HAVE_BITSCANFORWARD64
#elif (SIZEOF_SIZE_T == 4)
#define HAVE_BITSCANFORWARD
#endif
#endif

#if defined(__has_attribute)
#if __has_attribute(fallthrough)
#define FALLTHROUGH  __attribute__((fallthrough));
#else
#define FALLTHROUGH
#endif
#else
#define FALLTHROUGH
#endif

/*
 * Define BITS_IN_JSAMPLE as either
 *   8   for 8-bit sample values (the usual setting)
 *   12  for 12-bit sample values
 * Only 8 and 12 are legal data precisions for lossy JPEG according to the
 * JPEG standard, and the IJG code does not support anything else!
 */

#ifndef BITS_IN_JSAMPLE
#define BITS_IN_JSAMPLE  8      /* use 8 or 12 */
#endif

#undef C_ARITH_CODING_SUPPORTED
#undef D_ARITH_CODING_SUPPORTED
#undef WITH_SIMD

#if BITS_IN_JSAMPLE == 8

/* Support arithmetic encoding */
#define C_ARITH_CODING_SUPPORTED 1

/* Support arithmetic decoding */
#define D_ARITH_CODING_SUPPORTED 1

/* Use accelerated SIMD routines (FREEIMAGE_LIBJPEG_SIMD is set by the build when it compiles the SIMD code
   of the target CPU: x86/x64 assembly with NASM, or Arm Neon intrinsics on 64-bit Arm) */
#ifdef FREEIMAGE_LIBJPEG_SIMD
#define WITH_SIMD 1
#if defined(__x86_64__) || defined(_M_X64) || defined(_M_AMD64)
#define SIMD_ARCHITECTURE  X86_64
#elif defined(__i386__) || defined(_M_IX86)
#define SIMD_ARCHITECTURE  I386
#elif defined(__aarch64__) || defined(_M_ARM64)
#define SIMD_ARCHITECTURE  ARM64
#else
#error "FREEIMAGE_LIBJPEG_SIMD is only supported for x86, x64 and 64-bit Arm"
#endif
#endif

/* #undef WITH_SIMDE */

#endif

/* #undef WITH_PROFILE */
