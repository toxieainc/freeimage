/* zbuild_freeimage.h -- FreeImage build configuration of the bundled zlib-ng
 *
 * zlib-ng normally gets these defines from its own CMake/configure feature checks. FreeImage compiles zlib-ng as
 * part of its own build systems (Visual Studio projects, CMake, makefiles), so they are derived from the
 * compiler/target here instead. The build systems force-include this file into every zlib-ng source file
 * (MSVC: /FI, GCC/Clang: -include), as zlib-ng tests some of these macros before including any header.
 *
 * - zlib compatible API and ABI (ZLIB_COMPAT), incl. the gz* file functions, exactly like the zlib it replaces
 * - runtime CPU detection: the optimized code paths are selected at runtime (zlib-ng itself does not require more
 *   than the instruction set the compiler targets)
 * - x86/x64: SSE2 ... AVX-512 code. The files that need more than the compiler's baseline instruction set get
 *   per-file compiler flags from the FreeImage build systems (as zlib-ng's own build does), which then also define
 *   FREEIMAGE_ZLIB_X86_FLAGS for the zlib-ng sources (MSVC needs no flags):
 *     *_sse2.c: -msse2 (32-bit), *_ssse3.c: -mssse3 (the makefiles use -mssse3 for everything on x86 anyway),
 *     chorba_sse41.c: -msse4.1, adler32_sse42.c: -msse4.2, crc32_pclmulqdq.c: -msse4.2 -mpclmul,
 *     *_avx2.c: -mavx2 -mbmi2 (MSVC: /arch:AVX2), *_avx512*.c / crc32_vpclmulqdq.c: AVX-512 flags (MSVC: /arch:AVX512)
 *   Without FREEIMAGE_ZLIB_X86_FLAGS, GCC/Clang builds only use the instruction sets the compiler targets anyway
 *   (e.g. SSE2, and SSSE3 with -mssse3).
 * - Arm64: NEON (always available, no flags needed). The CRC32 instructions are used with MSVC (runtime check)
 *   or if the compiler targets them (__ARM_FEATURE_CRC32, e.g. Apple M1 and newer), otherwise the generic code.
 * - other CPUs (32-bit Arm, WebAssembly, ...): the generic C code
 */

#ifndef ZBUILD_FREEIMAGE_H
#define ZBUILD_FREEIMAGE_H

#define ZLIB_COMPAT
#define WITH_GZFILEOP
#define WITH_OPTIM
/* the generic fallbacks are always compiled in (the build systems don't need per-CPU source lists) */
#define WITH_ALL_FALLBACKS

/* compiler features */
#if defined(__GNUC__) || defined(__clang__)
#  define HAVE_BUILTIN_CTZ
#  define HAVE_BUILTIN_CTZLL
#  define HAVE_ATTRIBUTE_ALIGNED
#  if !defined(_WIN32) && !defined(__CYGWIN__)
#    define HAVE_VISIBILITY_HIDDEN
#  endif
#endif
#if defined(_MSC_VER) && !defined(__clang__) && (_MSC_VER < 1930)
   /* the SSE2/SSE4.1 Chorba CRC variants need Visual Studio 2022 or later (as zlib-ng's CMake build checks) */
#  define WITHOUT_CHORBA_SSE
#endif

/* x86 / x64 */
#if (defined(_M_X64) || defined(_M_AMD64) || defined(__x86_64__) || defined(__amd64__) || defined(_M_IX86) || defined(__i386__)) && !defined(_M_ARM64EC)
#  define X86_FEATURES
#  if defined(_MSC_VER)
#    define HAVE_CPUID_MS
#  elif defined(__GNUC__) || defined(__clang__)
#    define HAVE_CPUID_GNU
#  endif
#  if (defined(_MSC_VER) && !defined(__clang__)) || defined(FREEIMAGE_ZLIB_X86_FLAGS)
     /* (MSVC compiles all intrinsics without flags, the /arch flags of the AVX2/AVX-512 files are as in zlib-ng's build) */
#    define X86_SSE2
#    define X86_SSSE3
#    define X86_SSE41
#    define X86_SSE42
#    define X86_PCLMULQDQ_CRC
#    define X86_AVX2
#    define X86_AVX512
#    define X86_AVX512VNNI
#    define X86_VPCLMULQDQ_CRC
#  else
#    if defined(__SSE2__) || defined(__x86_64__)
#      define X86_SSE2
#    endif
#    if defined(__SSSE3__) && defined(X86_SSE2)
#      define X86_SSSE3
#    endif
#  endif
#endif

/* Arm64 */
#if defined(__aarch64__) || defined(_M_ARM64)
#  define ARM_FEATURES
#  define ARM_NEON
#  if defined(_MSC_VER) || defined(__clang__) || (defined(__GNUC__) && __GNUC__ >= 9)
#    define ARM_NEON_HASLD4 /* vld1q_u8_x4 etc. available (MSVC defines them as macros) */
#  endif
#  if defined(_MSC_VER) && !defined(__clang__)
#    define ARM_CRC32
#  elif defined(__ARM_FEATURE_CRC32)
#    define ARM_CRC32
#  endif
#  if defined(__linux__)
#    define HAVE_SYS_AUXV_H
#    define ARM_AUXV_HAS_CRC32
#    if defined(__ANDROID__)
#      define ARM_ASM_HWCAP /* HWCAP_CRC32 is in asm/hwcap.h on Android */
#    endif
#  endif
#endif

#endif /* ZBUILD_FREEIMAGE_H */
