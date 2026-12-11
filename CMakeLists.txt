cmake_minimum_required(VERSION 3.25)

set(PLATFORM "win" CACHE STRING "Platform")
set(ARCH "x64" CACHE STRING "Arch")

option(BUILD_SHARED "Option to build shared library" ON)
option(BUILD_STATIC "Option to build static library" ON)

message(STATUS "PLATFORM: ${PLATFORM}")
message(STATUS "ARCH: ${ARCH}")

message(STATUS "BUILD_SHARED: ${BUILD_SHARED}")
message(STATUS "BUILD_STATIC: ${BUILD_STATIC}")

if(PLATFORM STREQUAL "macos")
   set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0)
elseif(PLATFORM STREQUAL "ios" OR PLATFORM STREQUAL "ios-simulator")
   set(CMAKE_SYSTEM_NAME iOS)
   if (PLATFORM STREQUAL "ios-simulator")
      set(CMAKE_OSX_SYSROOT iphonesimulator)
   endif()
   set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)
elseif(PLATFORM STREQUAL "tvos")
   set(CMAKE_SYSTEM_NAME tvOS)
   set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)
elseif(PLATFORM STREQUAL "android")
   set(CMAKE_SYSTEM_NAME Android)
   set(CMAKE_SYSTEM_VERSION 30)
   set(CMAKE_ANDROID_ARCH_ABI arm64-v8a)
endif()

file(READ Source/FreeImage.h version)
string(REGEX MATCH "FREEIMAGE_MAJOR_VERSION[ ]+([0-9]+)" _tmp ${version})
set(VERSION_MAJOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "FREEIMAGE_MINOR_VERSION[ ]+([0-9]+)" _tmp ${version})
set(VERSION_MINOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "FREEIMAGE_RELEASE_SERIAL[ ]+([0-9]+)" _tmp ${version})
set(VERSION_PATCH "${CMAKE_MATCH_1}")

project(freeimage VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}")

if(PLATFORM STREQUAL "win")
   if(ARCH STREQUAL "x86")
      add_compile_definitions($<$<COMPILE_LANGUAGE:C,CXX>:WIN32>)
   endif()
elseif(PLATFORM STREQUAL "macos")
   if (ARCH STREQUAL "arm64")
      set(CMAKE_OSX_ARCHITECTURES arm64)
   elseif(ARCH STREQUAL "x64")
      set(CMAKE_OSX_ARCHITECTURES x86_64)
   endif()
   set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
   set(CMAKE_INSTALL_RPATH "@executable_path")
elseif(PLATFORM STREQUAL "ios" OR PLATFORM STREQUAL "ios-simulator" OR PLATFORM STREQUAL "tvos")
   set(CMAKE_OSX_ARCHITECTURES arm64)
elseif(PLATFORM STREQUAL "linux" OR PLATFORM STREQUAL "android")
   set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
   set(CMAKE_INSTALL_RPATH "$ORIGIN")
endif()

# OpenEXR 3.3 requires C++17 (std::any)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)

set(FREEIMAGE_SOURCES
   Source/FreeImage/BitmapAccess.cpp
   Source/FreeImage/ColorLookup.cpp
   Source/FreeImage/ConversionRGBA16.cpp
   Source/FreeImage/ConversionRGBAF.cpp
   Source/FreeImage/FreeImage.cpp
   Source/FreeImage/FreeImageC.c
   Source/FreeImage/FreeImageIO.cpp
   Source/FreeImage/GetType.cpp
   Source/FreeImage/LFPQuantizer.cpp
   Source/FreeImage/MemoryIO.cpp
   Source/FreeImage/PixelAccess.cpp
   Source/FreeImage/J2KHelper.cpp
   Source/FreeImage/MNGHelper.cpp
   Source/FreeImage/Plugin.cpp
   Source/FreeImage/PluginBMP.cpp
   Source/FreeImage/PluginCUT.cpp
   Source/FreeImage/PluginDDS.cpp
   Source/FreeImage/PluginEXR.cpp
   Source/FreeImage/PluginG3.cpp
   Source/FreeImage/PluginGIF.cpp
   Source/FreeImage/PluginHDR.cpp
   Source/FreeImage/PluginICO.cpp
   Source/FreeImage/PluginIFF.cpp
   Source/FreeImage/PluginJ2K.cpp
   Source/FreeImage/PluginJNG.cpp
   Source/FreeImage/PluginJP2.cpp
   Source/FreeImage/PluginJPEG.cpp
   Source/FreeImage/PluginJXR.cpp
   Source/FreeImage/PluginKOALA.cpp
   Source/FreeImage/PluginMNG.cpp
   Source/FreeImage/PluginPCD.cpp
   Source/FreeImage/PluginPCX.cpp
   Source/FreeImage/PluginPFM.cpp
   Source/FreeImage/PluginPICT.cpp
   Source/FreeImage/PluginPNG.cpp
   Source/FreeImage/PluginPNM.cpp
   Source/FreeImage/PluginPSD.cpp
   Source/FreeImage/PluginRAS.cpp
   Source/FreeImage/PluginRAW.cpp
   Source/FreeImage/PluginSGI.cpp
   Source/FreeImage/PluginTARGA.cpp
   Source/FreeImage/PluginTIFF.cpp
   Source/FreeImage/PluginWBMP.cpp
   Source/FreeImage/PluginWebP.cpp
   Source/FreeImage/PluginXBM.cpp
   Source/FreeImage/PluginXPM.cpp
   Source/FreeImage/PSDParser.cpp
   Source/FreeImage/TIFFLogLuv.cpp
   Source/FreeImage/Conversion.cpp
   Source/FreeImage/Conversion16_555.cpp
   Source/FreeImage/Conversion16_565.cpp
   Source/FreeImage/Conversion24.cpp
   Source/FreeImage/Conversion32.cpp
   Source/FreeImage/Conversion4.cpp
   Source/FreeImage/Conversion8.cpp
   Source/FreeImage/ConversionFloat.cpp
   Source/FreeImage/ConversionRGB16.cpp
   Source/FreeImage/ConversionRGBF.cpp
   Source/FreeImage/ConversionType.cpp
   Source/FreeImage/ConversionUINT16.cpp
   Source/FreeImage/Halftoning.cpp
   Source/FreeImage/tmoColorConvert.cpp
   Source/FreeImage/tmoDrago03.cpp
   Source/FreeImage/tmoFattal02.cpp
   Source/FreeImage/tmoReinhard05.cpp
   Source/FreeImage/ToneMapping.cpp
   Source/FreeImage/NNQuantizer.cpp
   Source/FreeImage/WuQuantizer.cpp
   Source/FreeImage/CacheFile.cpp
   Source/FreeImage/MultiPage.cpp
   Source/FreeImage/ZLibInterface.cpp
   Source/Metadata/Exif.cpp
   Source/Metadata/FIRational.cpp
   Source/Metadata/FreeImageTag.cpp
   Source/Metadata/IPTC.cpp
   Source/Metadata/TagConversion.cpp
   Source/Metadata/TagLib.cpp
   Source/Metadata/XTIFF.cpp
   Source/FreeImageToolkit/Background.cpp
   Source/FreeImageToolkit/BSplineRotate.cpp
   Source/FreeImageToolkit/Channels.cpp
   Source/FreeImageToolkit/ClassicRotate.cpp
   Source/FreeImageToolkit/Colors.cpp
   Source/FreeImageToolkit/CopyPaste.cpp
   Source/FreeImageToolkit/Display.cpp
   Source/FreeImageToolkit/Flip.cpp
   Source/FreeImageToolkit/JPEGTransform.cpp
   Source/FreeImageToolkit/MultigridPoissonSolver.cpp
   Source/FreeImageToolkit/Rescale.cpp
   Source/FreeImageToolkit/Resize.cpp
   Source/LibJPEG/jsimd_freeimage.c
   Source/LibJPEG/src/jcapimin.c
   Source/LibJPEG/src/wrapper/jcapistd-8.c
   Source/LibJPEG/src/wrapper/jcapistd-12.c
   Source/LibJPEG/src/wrapper/jcapistd-16.c
   Source/LibJPEG/src/wrapper/jccoefct-8.c
   Source/LibJPEG/src/wrapper/jccoefct-12.c
   Source/LibJPEG/src/wrapper/jccolor-8.c
   Source/LibJPEG/src/wrapper/jccolor-12.c
   Source/LibJPEG/src/wrapper/jccolor-16.c
   Source/LibJPEG/src/wrapper/jcdctmgr-8.c
   Source/LibJPEG/src/wrapper/jcdctmgr-12.c
   Source/LibJPEG/src/wrapper/jcdiffct-8.c
   Source/LibJPEG/src/wrapper/jcdiffct-12.c
   Source/LibJPEG/src/wrapper/jcdiffct-16.c
   Source/LibJPEG/src/jchuff.c
   Source/LibJPEG/src/jcicc.c
   Source/LibJPEG/src/jcinit.c
   Source/LibJPEG/src/jclhuff.c
   Source/LibJPEG/src/wrapper/jclossls-8.c
   Source/LibJPEG/src/wrapper/jclossls-12.c
   Source/LibJPEG/src/wrapper/jclossls-16.c
   Source/LibJPEG/src/wrapper/jcmainct-8.c
   Source/LibJPEG/src/wrapper/jcmainct-12.c
   Source/LibJPEG/src/wrapper/jcmainct-16.c
   Source/LibJPEG/src/jcmarker.c
   Source/LibJPEG/src/jcmaster.c
   Source/LibJPEG/src/jcomapi.c
   Source/LibJPEG/src/jcparam.c
   Source/LibJPEG/src/jcphuff.c
   Source/LibJPEG/src/wrapper/jcprepct-8.c
   Source/LibJPEG/src/wrapper/jcprepct-12.c
   Source/LibJPEG/src/wrapper/jcprepct-16.c
   Source/LibJPEG/src/wrapper/jcsample-8.c
   Source/LibJPEG/src/wrapper/jcsample-12.c
   Source/LibJPEG/src/wrapper/jcsample-16.c
   Source/LibJPEG/src/jctrans.c
   Source/LibJPEG/src/jdapimin.c
   Source/LibJPEG/src/wrapper/jdapistd-8.c
   Source/LibJPEG/src/wrapper/jdapistd-12.c
   Source/LibJPEG/src/wrapper/jdapistd-16.c
   Source/LibJPEG/src/jdatadst.c
   Source/LibJPEG/src/jdatasrc.c
   Source/LibJPEG/src/wrapper/jdcoefct-8.c
   Source/LibJPEG/src/wrapper/jdcoefct-12.c
   Source/LibJPEG/src/wrapper/jdcolor-8.c
   Source/LibJPEG/src/wrapper/jdcolor-12.c
   Source/LibJPEG/src/wrapper/jdcolor-16.c
   Source/LibJPEG/src/wrapper/jddctmgr-8.c
   Source/LibJPEG/src/wrapper/jddctmgr-12.c
   Source/LibJPEG/src/wrapper/jddiffct-8.c
   Source/LibJPEG/src/wrapper/jddiffct-12.c
   Source/LibJPEG/src/wrapper/jddiffct-16.c
   Source/LibJPEG/src/jdhuff.c
   Source/LibJPEG/src/jdicc.c
   Source/LibJPEG/src/jdinput.c
   Source/LibJPEG/src/jdlhuff.c
   Source/LibJPEG/src/wrapper/jdlossls-8.c
   Source/LibJPEG/src/wrapper/jdlossls-12.c
   Source/LibJPEG/src/wrapper/jdlossls-16.c
   Source/LibJPEG/src/wrapper/jdmainct-8.c
   Source/LibJPEG/src/wrapper/jdmainct-12.c
   Source/LibJPEG/src/wrapper/jdmainct-16.c
   Source/LibJPEG/src/jdmarker.c
   Source/LibJPEG/src/jdmaster.c
   Source/LibJPEG/src/wrapper/jdmerge-8.c
   Source/LibJPEG/src/wrapper/jdmerge-12.c
   Source/LibJPEG/src/jdphuff.c
   Source/LibJPEG/src/wrapper/jdpostct-8.c
   Source/LibJPEG/src/wrapper/jdpostct-12.c
   Source/LibJPEG/src/wrapper/jdpostct-16.c
   Source/LibJPEG/src/wrapper/jdsample-8.c
   Source/LibJPEG/src/wrapper/jdsample-12.c
   Source/LibJPEG/src/wrapper/jdsample-16.c
   Source/LibJPEG/src/jdtrans.c
   Source/LibJPEG/src/jerror.c
   Source/LibJPEG/src/jfdctflt.c
   Source/LibJPEG/src/wrapper/jfdctfst-8.c
   Source/LibJPEG/src/wrapper/jfdctfst-12.c
   Source/LibJPEG/src/wrapper/jfdctint-8.c
   Source/LibJPEG/src/wrapper/jfdctint-12.c
   Source/LibJPEG/src/wrapper/jidctflt-8.c
   Source/LibJPEG/src/wrapper/jidctflt-12.c
   Source/LibJPEG/src/wrapper/jidctfst-8.c
   Source/LibJPEG/src/wrapper/jidctfst-12.c
   Source/LibJPEG/src/wrapper/jidctint-8.c
   Source/LibJPEG/src/wrapper/jidctint-12.c
   Source/LibJPEG/src/wrapper/jidctred-8.c
   Source/LibJPEG/src/wrapper/jidctred-12.c
   Source/LibJPEG/src/jmemmgr.c
   Source/LibJPEG/src/jmemnobs.c
   Source/LibJPEG/src/jpeg_nbits.c
   Source/LibJPEG/src/wrapper/jquant1-8.c
   Source/LibJPEG/src/wrapper/jquant1-12.c
   Source/LibJPEG/src/wrapper/jquant2-8.c
   Source/LibJPEG/src/wrapper/jquant2-12.c
   Source/LibJPEG/src/wrapper/jutils-8.c
   Source/LibJPEG/src/wrapper/jutils-12.c
   Source/LibJPEG/src/wrapper/jutils-16.c
   Source/LibJPEG/src/jaricom.c
   Source/LibJPEG/src/jcarith.c
   Source/LibJPEG/src/jdarith.c
   Source/LibJPEG/src/transupp.c
   Source/LibPNG/png.c
   Source/LibPNG/pngerror.c
   Source/LibPNG/pngget.c
   Source/LibPNG/pngmem.c
   Source/LibPNG/pngpread.c
   Source/LibPNG/pngread.c
   Source/LibPNG/pngrio.c
   Source/LibPNG/pngrtran.c
   Source/LibPNG/pngrutil.c
   Source/LibPNG/pngset.c
   Source/LibPNG/pngtrans.c
   Source/LibPNG/pngwio.c
   Source/LibPNG/pngwrite.c
   Source/LibPNG/pngwtran.c
   Source/LibPNG/pngwutil.c
   Source/LibTIFF4/tif_aux.c
   Source/LibTIFF4/tif_close.c
   Source/LibTIFF4/tif_codec.c
   Source/LibTIFF4/tif_color.c
   Source/LibTIFF4/tif_compress.c
   Source/LibTIFF4/tif_dir.c
   Source/LibTIFF4/tif_dirinfo.c
   Source/LibTIFF4/tif_dirread.c
   Source/LibTIFF4/tif_dirwrite.c
   Source/LibTIFF4/tif_dumpmode.c
   Source/LibTIFF4/tif_error.c
   Source/LibTIFF4/tif_extension.c
   Source/LibTIFF4/tif_fax3.c
   Source/LibTIFF4/tif_fax3sm.c
   Source/LibTIFF4/tif_flush.c
   Source/LibTIFF4/tif_getimage.c
   Source/LibTIFF4/tif_hash_set.c
   Source/LibTIFF4/tif_jpeg.c
   Source/LibTIFF4/tif_lerc.c
   Source/LibTIFF4/tif_luv.c
   Source/LibTIFF4/tif_lzma.c
   Source/LibTIFF4/tif_lzw.c
   Source/LibTIFF4/tif_next.c
   Source/LibTIFF4/tif_ojpeg.c
   Source/LibTIFF4/tif_open.c
   Source/LibTIFF4/tif_packbits.c
   Source/LibTIFF4/tif_pixarlog.c
   Source/LibTIFF4/tif_predict.c
   Source/LibTIFF4/tif_print.c
   Source/LibTIFF4/tif_read.c
   Source/LibTIFF4/tif_strip.c
   Source/LibTIFF4/tif_swab.c
   Source/LibTIFF4/tif_thunder.c
   Source/LibTIFF4/tif_tile.c
   Source/LibTIFF4/tif_version.c
   Source/LibTIFF4/tif_warning.c
   Source/LibTIFF4/tif_webp.c
   Source/LibTIFF4/tif_write.c
   Source/LibTIFF4/tif_zip.c
   Source/ZLib/adler32.c
   Source/ZLib/compress.c
   Source/ZLib/cpu_features.c
   Source/ZLib/crc32.c
   Source/ZLib/crc32_braid_comb.c
   Source/ZLib/deflate.c
   Source/ZLib/deflate_fast.c
   Source/ZLib/deflate_huff.c
   Source/ZLib/deflate_medium.c
   Source/ZLib/deflate_quick.c
   Source/ZLib/deflate_rle.c
   Source/ZLib/deflate_slow.c
   Source/ZLib/deflate_stored.c
   Source/ZLib/functable.c
   Source/ZLib/gzlib.c
   Source/ZLib/gzread.c
   Source/ZLib/gzwrite.c
   Source/ZLib/infback.c
   Source/ZLib/inflate.c
   Source/ZLib/inftrees.c
   Source/ZLib/insert_string.c
   Source/ZLib/insert_string_roll.c
   Source/ZLib/trees.c
   Source/ZLib/uncompr.c
   Source/ZLib/zutil.c
   Source/ZLib/arch/generic/adler32_c.c
   Source/ZLib/arch/generic/adler32_fold_c.c
   Source/ZLib/arch/generic/chunkset_c.c
   Source/ZLib/arch/generic/compare256_c.c
   Source/ZLib/arch/generic/crc32_braid_c.c
   Source/ZLib/arch/generic/crc32_chorba_c.c
   Source/ZLib/arch/generic/crc32_fold_c.c
   Source/ZLib/arch/generic/slide_hash_c.c
   Source/ZLib/arch/x86/adler32_avx2.c
   Source/ZLib/arch/x86/adler32_avx512.c
   Source/ZLib/arch/x86/adler32_avx512_vnni.c
   Source/ZLib/arch/x86/adler32_sse42.c
   Source/ZLib/arch/x86/adler32_ssse3.c
   Source/ZLib/arch/x86/chorba_sse2.c
   Source/ZLib/arch/x86/chorba_sse41.c
   Source/ZLib/arch/x86/chunkset_avx2.c
   Source/ZLib/arch/x86/chunkset_avx512.c
   Source/ZLib/arch/x86/chunkset_sse2.c
   Source/ZLib/arch/x86/chunkset_ssse3.c
   Source/ZLib/arch/x86/compare256_avx2.c
   Source/ZLib/arch/x86/compare256_avx512.c
   Source/ZLib/arch/x86/compare256_sse2.c
   Source/ZLib/arch/x86/crc32_pclmulqdq.c
   Source/ZLib/arch/x86/crc32_vpclmulqdq.c
   Source/ZLib/arch/x86/slide_hash_avx2.c
   Source/ZLib/arch/x86/slide_hash_sse2.c
   Source/ZLib/arch/x86/x86_features.c
   Source/ZLib/arch/arm/adler32_neon.c
   Source/ZLib/arch/arm/arm_features.c
   Source/ZLib/arch/arm/chunkset_neon.c
   Source/ZLib/arch/arm/compare256_neon.c
   Source/ZLib/arch/arm/crc32_armv8.c
   Source/ZLib/arch/arm/slide_hash_neon.c
   Source/LibOpenJPEG/bio.c
   Source/LibOpenJPEG/cio.c
   Source/LibOpenJPEG/dwt.c
   Source/LibOpenJPEG/event.c
   Source/LibOpenJPEG/function_list.c
   Source/LibOpenJPEG/ht_dec.c
   Source/LibOpenJPEG/image.c
   Source/LibOpenJPEG/invert.c
   Source/LibOpenJPEG/j2k.c
   Source/LibOpenJPEG/jp2.c
   Source/LibOpenJPEG/mct.c
   Source/LibOpenJPEG/mqc.c
   Source/LibOpenJPEG/openjpeg.c
   Source/LibOpenJPEG/opj_clock.c
   Source/LibOpenJPEG/opj_malloc.c
   Source/LibOpenJPEG/pi.c
   Source/LibOpenJPEG/sparse_array.c
   Source/LibOpenJPEG/t1.c
   Source/LibOpenJPEG/t2.c
   Source/LibOpenJPEG/tcd.c
   Source/LibOpenJPEG/tgt.c
   Source/LibOpenJPEG/thread.c
   Source/OpenEXR/Iex/IexBaseExc.cpp
   Source/OpenEXR/Iex/IexMathFloatExc.cpp
   Source/OpenEXR/Iex/IexMathFpu.cpp
   Source/OpenEXR/Iex/IexThrowErrnoExc.cpp
   Source/OpenEXR/IlmThread/IlmThread.cpp
   Source/OpenEXR/IlmThread/IlmThreadPool.cpp
   Source/OpenEXR/IlmThread/IlmThreadSemaphore.cpp
   Source/OpenEXR/IlmThread/IlmThreadSemaphoreOSX.cpp
   Source/OpenEXR/IlmThread/IlmThreadSemaphorePosix.cpp
   Source/OpenEXR/IlmThread/IlmThreadSemaphorePosixCompat.cpp
   Source/OpenEXR/IlmThread/IlmThreadSemaphoreWin32.cpp
   Source/OpenEXR/Imath/half.cpp
   Source/OpenEXR/Imath/ImathColorAlgo.cpp
   Source/OpenEXR/Imath/ImathFun.cpp
   Source/OpenEXR/Imath/ImathMatrixAlgo.cpp
   Source/OpenEXR/Imath/ImathRandom.cpp
   Source/OpenEXR/OpenEXR/ImfAcesFile.cpp
   Source/OpenEXR/OpenEXR/ImfAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfB44Compressor.cpp
   Source/OpenEXR/OpenEXR/ImfBoxAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfChannelList.cpp
   Source/OpenEXR/OpenEXR/ImfChannelListAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfChromaticities.cpp
   Source/OpenEXR/OpenEXR/ImfChromaticitiesAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfCompositeDeepScanLine.cpp
   Source/OpenEXR/OpenEXR/ImfCompression.cpp
   Source/OpenEXR/OpenEXR/ImfCompressionAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfCompressor.cpp
   Source/OpenEXR/OpenEXR/ImfContext.cpp
   Source/OpenEXR/OpenEXR/ImfContextInit.cpp
   Source/OpenEXR/OpenEXR/ImfConvert.cpp
   Source/OpenEXR/OpenEXR/ImfCRgbaFile.cpp
   Source/OpenEXR/OpenEXR/ImfDeepCompositing.cpp
   Source/OpenEXR/OpenEXR/ImfDeepFrameBuffer.cpp
   Source/OpenEXR/OpenEXR/ImfDeepImageStateAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfDeepScanLineInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfDeepScanLineInputPart.cpp
   Source/OpenEXR/OpenEXR/ImfDeepScanLineOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfDeepScanLineOutputPart.cpp
   Source/OpenEXR/OpenEXR/ImfDeepTiledInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfDeepTiledInputPart.cpp
   Source/OpenEXR/OpenEXR/ImfDeepTiledOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfDeepTiledOutputPart.cpp
   Source/OpenEXR/OpenEXR/ImfDoubleAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfDwaCompressor.cpp
   Source/OpenEXR/OpenEXR/ImfEnvmap.cpp
   Source/OpenEXR/OpenEXR/ImfEnvmapAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfFastHuf.cpp
   Source/OpenEXR/OpenEXR/ImfFloatAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfFloatVectorAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfFrameBuffer.cpp
   Source/OpenEXR/OpenEXR/ImfFramesPerSecond.cpp
   Source/OpenEXR/OpenEXR/ImfGenericInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfGenericOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfHeader.cpp
   Source/OpenEXR/OpenEXR/ImfHuf.cpp
   Source/OpenEXR/OpenEXR/ImfIDManifest.cpp
   Source/OpenEXR/OpenEXR/ImfIDManifestAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfInputPart.cpp
   Source/OpenEXR/OpenEXR/ImfInputPartData.cpp
   Source/OpenEXR/OpenEXR/ImfIntAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfIO.cpp
   Source/OpenEXR/OpenEXR/ImfKeyCode.cpp
   Source/OpenEXR/OpenEXR/ImfKeyCodeAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfLineOrderAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfLut.cpp
   Source/OpenEXR/OpenEXR/ImfMatrixAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfMisc.cpp
   Source/OpenEXR/OpenEXR/ImfMultiPartInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfMultiPartOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfMultiView.cpp
   Source/OpenEXR/OpenEXR/ImfOpaqueAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfOutputPart.cpp
   Source/OpenEXR/OpenEXR/ImfOutputPartData.cpp
   Source/OpenEXR/OpenEXR/ImfPartType.cpp
   Source/OpenEXR/OpenEXR/ImfPizCompressor.cpp
   Source/OpenEXR/OpenEXR/ImfPreviewImage.cpp
   Source/OpenEXR/OpenEXR/ImfPreviewImageAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfPxr24Compressor.cpp
   Source/OpenEXR/OpenEXR/ImfRational.cpp
   Source/OpenEXR/OpenEXR/ImfRationalAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfRgbaFile.cpp
   Source/OpenEXR/OpenEXR/ImfRgbaYca.cpp
   Source/OpenEXR/OpenEXR/ImfRle.cpp
   Source/OpenEXR/OpenEXR/ImfRleCompressor.cpp
   Source/OpenEXR/OpenEXR/ImfScanLineInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfStandardAttributes.cpp
   Source/OpenEXR/OpenEXR/ImfStdIO.cpp
   Source/OpenEXR/OpenEXR/ImfStringAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfStringVectorAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfSystemSpecific.cpp
   Source/OpenEXR/OpenEXR/ImfTestFile.cpp
   Source/OpenEXR/OpenEXR/ImfThreading.cpp
   Source/OpenEXR/OpenEXR/ImfTileDescriptionAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfTiledInputFile.cpp
   Source/OpenEXR/OpenEXR/ImfTiledInputPart.cpp
   Source/OpenEXR/OpenEXR/ImfTiledMisc.cpp
   Source/OpenEXR/OpenEXR/ImfTiledOutputFile.cpp
   Source/OpenEXR/OpenEXR/ImfTiledOutputPart.cpp
   Source/OpenEXR/OpenEXR/ImfTiledRgbaFile.cpp
   Source/OpenEXR/OpenEXR/ImfTileOffsets.cpp
   Source/OpenEXR/OpenEXR/ImfTimeCode.cpp
   Source/OpenEXR/OpenEXR/ImfTimeCodeAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfVecAttribute.cpp
   Source/OpenEXR/OpenEXR/ImfVersion.cpp
   Source/OpenEXR/OpenEXR/ImfWav.cpp
   Source/OpenEXR/OpenEXR/ImfZip.cpp
   Source/OpenEXR/OpenEXR/ImfZipCompressor.cpp
   Source/OpenEXR/OpenEXRCore/attributes.c
   Source/OpenEXR/OpenEXRCore/base.c
   Source/OpenEXR/OpenEXRCore/channel_list.c
   Source/OpenEXR/OpenEXRCore/chunk.c
   Source/OpenEXR/OpenEXRCore/coding.c
   Source/OpenEXR/OpenEXRCore/compression.c
   Source/OpenEXR/OpenEXRCore/context.c
   Source/OpenEXR/OpenEXRCore/debug.c
   Source/OpenEXR/OpenEXRCore/decoding.c
   Source/OpenEXR/OpenEXRCore/encoding.c
   Source/OpenEXR/OpenEXRCore/float_vector.c
   Source/OpenEXR/OpenEXRCore/internal_b44.c
   Source/OpenEXR/OpenEXRCore/internal_b44_table.c
   Source/OpenEXR/OpenEXRCore/internal_dwa.c
   Source/OpenEXR/OpenEXRCore/internal_huf.c
   Source/OpenEXR/OpenEXRCore/internal_piz.c
   Source/OpenEXR/OpenEXRCore/internal_pxr24.c
   Source/OpenEXR/OpenEXRCore/internal_rle.c
   Source/OpenEXR/OpenEXRCore/internal_structs.c
   Source/OpenEXR/OpenEXRCore/internal_zip.c
   Source/OpenEXR/OpenEXRCore/memory.c
   Source/OpenEXR/OpenEXRCore/opaque.c
   Source/OpenEXR/OpenEXRCore/pack.c
   Source/OpenEXR/OpenEXRCore/parse_header.c
   Source/OpenEXR/OpenEXRCore/part.c
   Source/OpenEXR/OpenEXRCore/part_attr.c
   Source/OpenEXR/OpenEXRCore/preview.c
   Source/OpenEXR/OpenEXRCore/std_attr.c
   Source/OpenEXR/OpenEXRCore/string.c
   Source/OpenEXR/OpenEXRCore/string_vector.c
   Source/OpenEXR/OpenEXRCore/unpack.c
   Source/OpenEXR/OpenEXRCore/validation.c
   Source/OpenEXR/OpenEXRCore/write_header.c
   Source/OpenEXR/deflate/lib/adler32.c
   Source/OpenEXR/deflate/lib/deflate_compress.c
   Source/OpenEXR/deflate/lib/deflate_decompress.c
   Source/OpenEXR/deflate/lib/utils.c
   Source/OpenEXR/deflate/lib/zlib_compress.c
   Source/OpenEXR/deflate/lib/zlib_decompress.c
   Source/OpenEXR/deflate/lib/arm/cpu_features.c
   Source/OpenEXR/deflate/lib/x86/cpu_features.c
   Source/LibRawLite/src/write/tiff_writer.cpp
   Source/LibRawLite/src/write/file_write.cpp
   Source/LibRawLite/src/write/apply_profile.cpp
   Source/LibRawLite/src/tables/cameralist.cpp
   Source/LibRawLite/src/tables/wblists.cpp
   Source/LibRawLite/src/tables/colordata.cpp
   Source/LibRawLite/src/tables/colorconst.cpp
   Source/LibRawLite/src/libraw_datastream.cpp
   Source/LibRawLite/src/libraw_c_api.cpp
   Source/LibRawLite/src/integration/rawspeed_glue.cpp
   Source/LibRawLite/src/integration/dngsdk_glue.cpp
   Source/LibRawLite/src/x3f/x3f_parse_process.cpp
   Source/LibRawLite/src/x3f/x3f_utils_patched.cpp
   Source/LibRawLite/src/utils/open.cpp
   Source/LibRawLite/src/utils/utils_libraw.cpp
   Source/LibRawLite/src/utils/init_close_utils.cpp
   Source/LibRawLite/src/utils/utils_dcraw.cpp
   Source/LibRawLite/src/utils/decoder_info.cpp
   Source/LibRawLite/src/utils/thumb_utils.cpp
   Source/LibRawLite/src/utils/phaseone_processing.cpp
   Source/LibRawLite/src/utils/read_utils.cpp
   Source/LibRawLite/src/utils/curves.cpp
   Source/LibRawLite/src/postprocessing/postprocessing_utils_dcrdefs.cpp
   Source/LibRawLite/src/postprocessing/postprocessing_utils.cpp
   Source/LibRawLite/src/postprocessing/postprocessing_aux.cpp
   Source/LibRawLite/src/postprocessing/aspect_ratio.cpp
   Source/LibRawLite/src/postprocessing/mem_image.cpp
   Source/LibRawLite/src/postprocessing/dcraw_process.cpp
   Source/LibRawLite/src/demosaic/misc_demosaic.cpp
   Source/LibRawLite/src/demosaic/dcb_demosaic.cpp
   Source/LibRawLite/src/demosaic/dht_demosaic.cpp
   Source/LibRawLite/src/demosaic/xtrans_demosaic.cpp
   Source/LibRawLite/src/demosaic/ahd_demosaic.cpp
   Source/LibRawLite/src/demosaic/aahd_demosaic.cpp
   Source/LibRawLite/src/decoders/unpack_thumb.cpp
   Source/LibRawLite/src/decoders/decoders_libraw.cpp
   Source/LibRawLite/src/decoders/kodak_decoders.cpp
   Source/LibRawLite/src/decoders/decoders_libraw_dcrdefs.cpp
   Source/LibRawLite/src/decoders/generic.cpp
   Source/LibRawLite/src/decoders/unpack.cpp
   Source/LibRawLite/src/decoders/canon_600.cpp
   Source/LibRawLite/src/decoders/load_mfbacks.cpp
   Source/LibRawLite/src/decoders/fp_dng.cpp
   Source/LibRawLite/src/decoders/smal.cpp
   Source/LibRawLite/src/decoders/fuji_compressed.cpp
   Source/LibRawLite/src/decoders/dng.cpp
   Source/LibRawLite/src/decoders/crx.cpp
   Source/LibRawLite/src/decoders/decoders_dcraw.cpp
   Source/LibRawLite/src/preprocessing/subtract_black.cpp
   Source/LibRawLite/src/preprocessing/ext_preprocess.cpp
   Source/LibRawLite/src/preprocessing/raw2image.cpp
   Source/LibRawLite/src/metadata/identify.cpp
   Source/LibRawLite/src/metadata/exif_gps.cpp
   Source/LibRawLite/src/metadata/mediumformat.cpp
   Source/LibRawLite/src/metadata/sony.cpp
   Source/LibRawLite/src/metadata/ciff.cpp
   Source/LibRawLite/src/metadata/p1.cpp
   Source/LibRawLite/src/metadata/fuji.cpp
   Source/LibRawLite/src/metadata/nikon.cpp
   Source/LibRawLite/src/metadata/cr3_parser.cpp
   Source/LibRawLite/src/metadata/adobepano.cpp
   Source/LibRawLite/src/metadata/pentax.cpp
   Source/LibRawLite/src/metadata/normalize_model.cpp
   Source/LibRawLite/src/metadata/canon.cpp
   Source/LibRawLite/src/metadata/identify_tools.cpp
   Source/LibRawLite/src/metadata/tiff.cpp
   Source/LibRawLite/src/metadata/kodak.cpp
   Source/LibRawLite/src/metadata/olympus.cpp
   Source/LibRawLite/src/metadata/samsung.cpp
   Source/LibRawLite/src/metadata/minolta.cpp
   Source/LibRawLite/src/metadata/misc_parsers.cpp
   Source/LibRawLite/src/metadata/makernotes.cpp
   Source/LibRawLite/src/metadata/leica.cpp
   Source/LibRawLite/src/metadata/hasselblad_model.cpp
   Source/LibRawLite/src/metadata/epson.cpp
   Source/LibRawLite/src/decoders/olympus14.cpp
   Source/LibRawLite/src/decoders/pana8.cpp
   Source/LibRawLite/src/decoders/sonycc.cpp
   Source/LibRawLite/src/decompressors/losslessjpeg.cpp
   Source/LibWebP/sharpyuv/sharpyuv.c
   Source/LibWebP/sharpyuv/sharpyuv_cpu.c
   Source/LibWebP/sharpyuv/sharpyuv_csp.c
   Source/LibWebP/sharpyuv/sharpyuv_dsp.c
   Source/LibWebP/sharpyuv/sharpyuv_gamma.c
   Source/LibWebP/sharpyuv/sharpyuv_neon.c
   Source/LibWebP/sharpyuv/sharpyuv_sse2.c
   Source/LibWebP/src/dec/alpha_dec.c
   Source/LibWebP/src/dec/buffer_dec.c
   Source/LibWebP/src/dec/frame_dec.c
   Source/LibWebP/src/dec/idec_dec.c
   Source/LibWebP/src/dec/io_dec.c
   Source/LibWebP/src/dec/quant_dec.c
   Source/LibWebP/src/dec/tree_dec.c
   Source/LibWebP/src/dec/vp8_dec.c
   Source/LibWebP/src/dec/vp8l_dec.c
   Source/LibWebP/src/dec/webp_dec.c
   Source/LibWebP/src/demux/anim_decode.c
   Source/LibWebP/src/demux/demux.c
   Source/LibWebP/src/dsp/alpha_processing.c
   Source/LibWebP/src/dsp/alpha_processing_mips_dsp_r2.c
   Source/LibWebP/src/dsp/alpha_processing_neon.c
   Source/LibWebP/src/dsp/alpha_processing_sse2.c
   Source/LibWebP/src/dsp/alpha_processing_sse41.c
   Source/LibWebP/src/dsp/cost.c
   Source/LibWebP/src/dsp/cost_mips32.c
   Source/LibWebP/src/dsp/cost_mips_dsp_r2.c
   Source/LibWebP/src/dsp/cost_neon.c
   Source/LibWebP/src/dsp/cost_sse2.c
   Source/LibWebP/src/dsp/cpu.c
   Source/LibWebP/src/dsp/dec.c
   Source/LibWebP/src/dsp/dec_clip_tables.c
   Source/LibWebP/src/dsp/dec_mips32.c
   Source/LibWebP/src/dsp/dec_mips_dsp_r2.c
   Source/LibWebP/src/dsp/dec_msa.c
   Source/LibWebP/src/dsp/dec_neon.c
   Source/LibWebP/src/dsp/dec_sse2.c
   Source/LibWebP/src/dsp/dec_sse41.c
   Source/LibWebP/src/dsp/enc.c
   Source/LibWebP/src/dsp/enc_mips32.c
   Source/LibWebP/src/dsp/enc_mips_dsp_r2.c
   Source/LibWebP/src/dsp/enc_msa.c
   Source/LibWebP/src/dsp/enc_neon.c
   Source/LibWebP/src/dsp/enc_sse2.c
   Source/LibWebP/src/dsp/enc_sse41.c
   Source/LibWebP/src/dsp/filters.c
   Source/LibWebP/src/dsp/filters_mips_dsp_r2.c
   Source/LibWebP/src/dsp/filters_msa.c
   Source/LibWebP/src/dsp/filters_neon.c
   Source/LibWebP/src/dsp/filters_sse2.c
   Source/LibWebP/src/dsp/lossless.c
   Source/LibWebP/src/dsp/lossless_avx2.c
   Source/LibWebP/src/dsp/lossless_enc.c
   Source/LibWebP/src/dsp/lossless_enc_avx2.c
   Source/LibWebP/src/dsp/lossless_enc_mips32.c
   Source/LibWebP/src/dsp/lossless_enc_mips_dsp_r2.c
   Source/LibWebP/src/dsp/lossless_enc_msa.c
   Source/LibWebP/src/dsp/lossless_enc_neon.c
   Source/LibWebP/src/dsp/lossless_enc_sse2.c
   Source/LibWebP/src/dsp/lossless_enc_sse41.c
   Source/LibWebP/src/dsp/lossless_mips_dsp_r2.c
   Source/LibWebP/src/dsp/lossless_msa.c
   Source/LibWebP/src/dsp/lossless_neon.c
   Source/LibWebP/src/dsp/lossless_sse2.c
   Source/LibWebP/src/dsp/lossless_sse41.c
   Source/LibWebP/src/dsp/rescaler.c
   Source/LibWebP/src/dsp/rescaler_mips32.c
   Source/LibWebP/src/dsp/rescaler_mips_dsp_r2.c
   Source/LibWebP/src/dsp/rescaler_msa.c
   Source/LibWebP/src/dsp/rescaler_neon.c
   Source/LibWebP/src/dsp/rescaler_sse2.c
   Source/LibWebP/src/dsp/ssim.c
   Source/LibWebP/src/dsp/ssim_sse2.c
   Source/LibWebP/src/dsp/upsampling.c
   Source/LibWebP/src/dsp/upsampling_mips_dsp_r2.c
   Source/LibWebP/src/dsp/upsampling_msa.c
   Source/LibWebP/src/dsp/upsampling_neon.c
   Source/LibWebP/src/dsp/upsampling_sse2.c
   Source/LibWebP/src/dsp/upsampling_sse41.c
   Source/LibWebP/src/dsp/yuv.c
   Source/LibWebP/src/dsp/yuv_mips32.c
   Source/LibWebP/src/dsp/yuv_mips_dsp_r2.c
   Source/LibWebP/src/dsp/yuv_neon.c
   Source/LibWebP/src/dsp/yuv_sse2.c
   Source/LibWebP/src/dsp/yuv_sse41.c
   Source/LibWebP/src/enc/alpha_enc.c
   Source/LibWebP/src/enc/analysis_enc.c
   Source/LibWebP/src/enc/backward_references_cost_enc.c
   Source/LibWebP/src/enc/backward_references_enc.c
   Source/LibWebP/src/enc/config_enc.c
   Source/LibWebP/src/enc/cost_enc.c
   Source/LibWebP/src/enc/filter_enc.c
   Source/LibWebP/src/enc/frame_enc.c
   Source/LibWebP/src/enc/histogram_enc.c
   Source/LibWebP/src/enc/iterator_enc.c
   Source/LibWebP/src/enc/near_lossless_enc.c
   Source/LibWebP/src/enc/picture_csp_enc.c
   Source/LibWebP/src/enc/picture_enc.c
   Source/LibWebP/src/enc/picture_psnr_enc.c
   Source/LibWebP/src/enc/picture_rescale_enc.c
   Source/LibWebP/src/enc/picture_tools_enc.c
   Source/LibWebP/src/enc/predictor_enc.c
   Source/LibWebP/src/enc/quant_enc.c
   Source/LibWebP/src/enc/syntax_enc.c
   Source/LibWebP/src/enc/token_enc.c
   Source/LibWebP/src/enc/tree_enc.c
   Source/LibWebP/src/enc/vp8l_enc.c
   Source/LibWebP/src/enc/webp_enc.c
   Source/LibWebP/src/mux/anim_encode.c
   Source/LibWebP/src/mux/muxedit.c
   Source/LibWebP/src/mux/muxinternal.c
   Source/LibWebP/src/mux/muxread.c
   Source/LibWebP/src/utils/bit_reader_utils.c
   Source/LibWebP/src/utils/bit_writer_utils.c
   Source/LibWebP/src/utils/color_cache_utils.c
   Source/LibWebP/src/utils/filters_utils.c
   Source/LibWebP/src/utils/huffman_encode_utils.c
   Source/LibWebP/src/utils/huffman_utils.c
   Source/LibWebP/src/utils/palette.c
   Source/LibWebP/src/utils/quant_levels_dec_utils.c
   Source/LibWebP/src/utils/quant_levels_utils.c
   Source/LibWebP/src/utils/random_utils.c
   Source/LibWebP/src/utils/rescaler_utils.c
   Source/LibWebP/src/utils/thread_utils.c
   Source/LibWebP/src/utils/utils.c
   Source/LibJXR/image/decode/decode.c
   Source/LibJXR/image/decode/JXRTranscode.c
   Source/LibJXR/image/decode/postprocess.c
   Source/LibJXR/image/decode/segdec.c
   Source/LibJXR/image/decode/strdec.c
   Source/LibJXR/image/decode/strdec_x86.c
   Source/LibJXR/image/decode/strInvTransform.c
   Source/LibJXR/image/decode/strPredQuantDec.c
   Source/LibJXR/image/encode/encode.c
   Source/LibJXR/image/encode/segenc.c
   Source/LibJXR/image/encode/strenc.c
   Source/LibJXR/image/encode/strenc_x86.c
   Source/LibJXR/image/encode/strFwdTransform.c
   Source/LibJXR/image/encode/strPredQuantEnc.c
   Source/LibJXR/image/sys/adapthuff.c
   Source/LibJXR/image/sys/image.c
   Source/LibJXR/image/sys/strcodec.c
   Source/LibJXR/image/sys/strPredQuant.c
   Source/LibJXR/image/sys/strTransform.c
   Source/LibJXR/jxrgluelib/JXRGlue.c
   Source/LibJXR/jxrgluelib/JXRGlueJxr.c
   Source/LibJXR/jxrgluelib/JXRGluePFC.c
   Source/LibJXR/jxrgluelib/JXRMeta.c
)

set(FREEIMAGE_INCLUDE_DIRS
   Source
   Source/Metadata
   Source/FreeImageToolkit
   Source/LibJPEG/src
   Source/LibPNG
   Source/ZLib
   Source/LibOpenJPEG
   Source/OpenEXR
   Source/OpenEXR/Iex
   Source/OpenEXR/IlmThread
   Source/OpenEXR/Imath
   Source/OpenEXR/OpenEXR
   Source/OpenEXR/OpenEXRCore
   Source/OpenEXR/deflate
   Source/LibRawLite
   Source/LibRawLite/dcraw
   Source/LibRawLite/internal
   Source/LibRawLite/libraw
   Source/LibRawLite/src
   Source/LibWebP
   Source/LibJXR
   Source/LibJXR/common/include
   Source/LibJXR/image/sys
   Source/LibJXR/jxrgluelib
)

add_compile_definitions(
   DISABLE_PERF_MEASUREMENT
   OPJ_STATIC
)

# (C/C++ only: NASM must not see WIN32 when assembling the x64 code of libjpeg-turbo)
if(PLATFORM STREQUAL "win")
   add_compile_definitions(
      $<$<COMPILE_LANGUAGE:C,CXX>:WIN32>
      $<$<COMPILE_LANGUAGE:C,CXX>:LIBRAW_NODLL>
      $<$<COMPILE_LANGUAGE:C,CXX>:FREEIMAGE_EXPORTS>
   )
else()
   add_compile_definitions(
      $<$<COMPILE_LANGUAGE:C,CXX>:__ANSI__>
   )
endif()

if(PLATFORM STREQUAL "win")
   add_compile_options(
      $<$<COMPILE_LANGUAGE:C,CXX>:-msse4.1>
   )
else()
   add_compile_options(
      $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-function-declaration>
      $<$<COMPILE_LANGUAGE:C,CXX>:-ffast-math>
   )
endif()

# libjpeg-turbo SIMD code: x86/x64 assembly (needs NASM 2.13 or later: on the PATH, or set ASM_NASM / CMAKE_ASM_NASM_COMPILER),
# 64-bit Arm Neon intrinsics. Other CPUs (and x86/x64 without NASM) use the plain C code, which is much slower.
set(LIBJPEG_SIMD_CPU "")
if(EMSCRIPTEN)
   # plain C
elseif(CMAKE_OSX_ARCHITECTURES)
   if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
      set(LIBJPEG_SIMD_CPU "x86_64")
   elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
      set(LIBJPEG_SIMD_CPU "arm64")
   endif()
elseif(MSVC)
   if(MSVC_C_ARCHITECTURE_ID STREQUAL "x64")
      set(LIBJPEG_SIMD_CPU "x86_64")
   elseif(MSVC_C_ARCHITECTURE_ID STREQUAL "X86")
      set(LIBJPEG_SIMD_CPU "i386")
   elseif(MSVC_C_ARCHITECTURE_ID STREQUAL "ARM64")
      set(LIBJPEG_SIMD_CPU "arm64")
   endif()
else()
   # (from the compiler's predefined macros: CMAKE_SYSTEM_PROCESSOR is the host CPU in cross builds without a toolchain file)
   include(CheckCSourceCompiles)
   check_c_source_compiles("#if !defined(__x86_64__) || defined(__ILP32__)\n#error\n#endif\nint main(void) { return 0; }" FREEIMAGE_TARGET_X86_64)
   check_c_source_compiles("#if !defined(__i386__)\n#error\n#endif\nint main(void) { return 0; }" FREEIMAGE_TARGET_I386)
   check_c_source_compiles("#if !defined(__aarch64__) || defined(__ILP32__)\n#error\n#endif\nint main(void) { return 0; }" FREEIMAGE_TARGET_ARM64)
   if(FREEIMAGE_TARGET_X86_64)
      set(LIBJPEG_SIMD_CPU "x86_64")
   elseif(FREEIMAGE_TARGET_I386)
      set(LIBJPEG_SIMD_CPU "i386")
   elseif(FREEIMAGE_TARGET_ARM64)
      set(LIBJPEG_SIMD_CPU "arm64")
   endif()
endif()

# SSSE3 for the SIMD pixel conversions (see Source/FreeImage/ConversionSIMD.h), on x86 targets only
# (MSVC checks for SSSE3 at runtime instead, Windows builds with other compilers already get -msse4.1 above)
if(NOT MSVC AND NOT PLATFORM STREQUAL "win" AND (LIBJPEG_SIMD_CPU STREQUAL "x86_64" OR LIBJPEG_SIMD_CPU STREQUAL "i386"))
   add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-mssse3>)
endif()

set(LIBJPEG_SIMD_SOURCES "")
if(LIBJPEG_SIMD_CPU STREQUAL "x86_64" OR LIBJPEG_SIMD_CPU STREQUAL "i386")
   include(CheckLanguage)
   if(NOT CMAKE_GENERATOR STREQUAL "Xcode") # (the Xcode generator does not support NASM)
      check_language(ASM_NASM)
   endif()
   if(CMAKE_ASM_NASM_COMPILER AND NOT CMAKE_GENERATOR STREQUAL "Xcode")
      enable_language(ASM_NASM)
      if(LIBJPEG_SIMD_CPU STREQUAL "x86_64")
         set(LIBJPEG_SIMD_SOURCES
      Source/LibJPEG/simd/x86_64/jsimdcpu.asm
      Source/LibJPEG/simd/x86_64/jfdctflt-sse.asm
      Source/LibJPEG/simd/x86_64/jccolor-sse2.asm
      Source/LibJPEG/simd/x86_64/jcgray-sse2.asm
      Source/LibJPEG/simd/x86_64/jchuff-sse2.asm
      Source/LibJPEG/simd/x86_64/jcphuff-sse2.asm
      Source/LibJPEG/simd/x86_64/jcsample-sse2.asm
      Source/LibJPEG/simd/x86_64/jdcolor-sse2.asm
      Source/LibJPEG/simd/x86_64/jdmerge-sse2.asm
      Source/LibJPEG/simd/x86_64/jdsample-sse2.asm
      Source/LibJPEG/simd/x86_64/jfdctfst-sse2.asm
      Source/LibJPEG/simd/x86_64/jfdctint-sse2.asm
      Source/LibJPEG/simd/x86_64/jidctflt-sse2.asm
      Source/LibJPEG/simd/x86_64/jidctfst-sse2.asm
      Source/LibJPEG/simd/x86_64/jidctint-sse2.asm
      Source/LibJPEG/simd/x86_64/jidctred-sse2.asm
      Source/LibJPEG/simd/x86_64/jquantf-sse2.asm
      Source/LibJPEG/simd/x86_64/jquanti-sse2.asm
      Source/LibJPEG/simd/x86_64/jccolor-avx2.asm
      Source/LibJPEG/simd/x86_64/jcgray-avx2.asm
      Source/LibJPEG/simd/x86_64/jcsample-avx2.asm
      Source/LibJPEG/simd/x86_64/jdcolor-avx2.asm
      Source/LibJPEG/simd/x86_64/jdmerge-avx2.asm
      Source/LibJPEG/simd/x86_64/jdsample-avx2.asm
      Source/LibJPEG/simd/x86_64/jfdctint-avx2.asm
      Source/LibJPEG/simd/x86_64/jidctint-avx2.asm
      Source/LibJPEG/simd/x86_64/jquanti-avx2.asm
         )
         set(LIBJPEG_NASM_FLAGS "-D__x86_64__")
         if(WIN32 OR CYGWIN)
            # (-UWIN32: the Visual Studio generators also pass the C/C++ definitions, incl. WIN32, to NASM,
            #  which would select the 32-bit Windows conventions in simd/nasm/jsimdext.inc)
            string(APPEND LIBJPEG_NASM_FLAGS " -DWIN64 -UWIN32")
         endif()
      else()
         set(LIBJPEG_SIMD_SOURCES
      Source/LibJPEG/simd/i386/jsimdcpu.asm
      Source/LibJPEG/simd/i386/jfdctflt-3dn.asm
      Source/LibJPEG/simd/i386/jidctflt-3dn.asm
      Source/LibJPEG/simd/i386/jquantf-3dn.asm
      Source/LibJPEG/simd/i386/jccolor-mmx.asm
      Source/LibJPEG/simd/i386/jcgray-mmx.asm
      Source/LibJPEG/simd/i386/jcsample-mmx.asm
      Source/LibJPEG/simd/i386/jdcolor-mmx.asm
      Source/LibJPEG/simd/i386/jdmerge-mmx.asm
      Source/LibJPEG/simd/i386/jdsample-mmx.asm
      Source/LibJPEG/simd/i386/jfdctfst-mmx.asm
      Source/LibJPEG/simd/i386/jfdctint-mmx.asm
      Source/LibJPEG/simd/i386/jidctfst-mmx.asm
      Source/LibJPEG/simd/i386/jidctint-mmx.asm
      Source/LibJPEG/simd/i386/jidctred-mmx.asm
      Source/LibJPEG/simd/i386/jquanti-mmx.asm
      Source/LibJPEG/simd/i386/jfdctflt-sse.asm
      Source/LibJPEG/simd/i386/jidctflt-sse.asm
      Source/LibJPEG/simd/i386/jquantf-sse.asm
      Source/LibJPEG/simd/i386/jccolor-sse2.asm
      Source/LibJPEG/simd/i386/jcgray-sse2.asm
      Source/LibJPEG/simd/i386/jchuff-sse2.asm
      Source/LibJPEG/simd/i386/jcphuff-sse2.asm
      Source/LibJPEG/simd/i386/jcsample-sse2.asm
      Source/LibJPEG/simd/i386/jdcolor-sse2.asm
      Source/LibJPEG/simd/i386/jdmerge-sse2.asm
      Source/LibJPEG/simd/i386/jdsample-sse2.asm
      Source/LibJPEG/simd/i386/jfdctfst-sse2.asm
      Source/LibJPEG/simd/i386/jfdctint-sse2.asm
      Source/LibJPEG/simd/i386/jidctflt-sse2.asm
      Source/LibJPEG/simd/i386/jidctfst-sse2.asm
      Source/LibJPEG/simd/i386/jidctint-sse2.asm
      Source/LibJPEG/simd/i386/jidctred-sse2.asm
      Source/LibJPEG/simd/i386/jquantf-sse2.asm
      Source/LibJPEG/simd/i386/jquanti-sse2.asm
      Source/LibJPEG/simd/i386/jccolor-avx2.asm
      Source/LibJPEG/simd/i386/jcgray-avx2.asm
      Source/LibJPEG/simd/i386/jcsample-avx2.asm
      Source/LibJPEG/simd/i386/jdcolor-avx2.asm
      Source/LibJPEG/simd/i386/jdmerge-avx2.asm
      Source/LibJPEG/simd/i386/jdsample-avx2.asm
      Source/LibJPEG/simd/i386/jfdctint-avx2.asm
      Source/LibJPEG/simd/i386/jidctint-avx2.asm
      Source/LibJPEG/simd/i386/jquanti-avx2.asm
         )
         set(LIBJPEG_NASM_FLAGS "")
         if(WIN32 OR CYGWIN)
            string(APPEND LIBJPEG_NASM_FLAGS " -DWIN32")
         endif()
      endif()
      if(CMAKE_ASM_NASM_OBJECT_FORMAT MATCHES "^macho")
         string(APPEND LIBJPEG_NASM_FLAGS " -DMACHO")
      elseif(CMAKE_ASM_NASM_OBJECT_FORMAT MATCHES "^elf")
         string(APPEND LIBJPEG_NASM_FLAGS " -DELF")
      endif()
      if(NOT WIN32 AND NOT CYGWIN)
         string(APPEND LIBJPEG_NASM_FLAGS " -DPIC")
      endif()
      # (NASM before 2.14 needs the trailing slash on include paths)
      string(APPEND CMAKE_ASM_NASM_FLAGS " ${LIBJPEG_NASM_FLAGS} -I\"${CMAKE_CURRENT_SOURCE_DIR}/Source/LibJPEG/simd/nasm/\" -I\"${CMAKE_CURRENT_SOURCE_DIR}/Source/LibJPEG/simd/${LIBJPEG_SIMD_CPU}/\"")
      message(STATUS "libjpeg-turbo SIMD: ${LIBJPEG_SIMD_CPU} assembly (NASM: ${CMAKE_ASM_NASM_COMPILER}, format ${CMAKE_ASM_NASM_OBJECT_FORMAT})")
   else()
      message(WARNING "libjpeg-turbo SIMD disabled: NASM not found (install NASM, or set ASM_NASM / CMAKE_ASM_NASM_COMPILER). JPEG decoding and encoding will be much slower.")
   endif()
elseif(LIBJPEG_SIMD_CPU STREQUAL "arm64")
   set(LIBJPEG_SIMD_SOURCES
      Source/LibJPEG/simd/arm/jccolor-neon.c
      Source/LibJPEG/simd/arm/jcgray-neon.c
      Source/LibJPEG/simd/arm/aarch64/jchuff-neon.c
      Source/LibJPEG/simd/arm/jcphuff-neon.c
      Source/LibJPEG/simd/arm/jcsample-neon.c
      Source/LibJPEG/simd/arm/jdcolor-neon.c
      Source/LibJPEG/simd/arm/jdmerge-neon.c
      Source/LibJPEG/simd/arm/jdsample-neon.c
      Source/LibJPEG/simd/arm/jfdctfst-neon.c
      Source/LibJPEG/simd/arm/jfdctint-neon.c
      Source/LibJPEG/simd/arm/jidctfst-neon.c
      Source/LibJPEG/simd/arm/jidctint-neon.c
      Source/LibJPEG/simd/arm/jidctred-neon.c
      Source/LibJPEG/simd/arm/jquanti-neon.c
      Source/LibJPEG/simd/arm/aarch64/jsimdcpu.c
   )
   # (simd/arm/aarch64/*.c include neon-compat.h from simd/arm)
   set_property(SOURCE ${LIBJPEG_SIMD_SOURCES} APPEND PROPERTY INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/Source/LibJPEG/simd/arm)
   message(STATUS "libjpeg-turbo SIMD: 64-bit Arm Neon")
else()
   message(STATUS "libjpeg-turbo SIMD: none for this CPU (plain C)")
endif()

if(LIBJPEG_SIMD_SOURCES)
   list(APPEND FREEIMAGE_SOURCES ${LIBJPEG_SIMD_SOURCES})
   # the libjpeg-turbo C code (and the dispatcher in jsimd_freeimage.c) must only use the SIMD code when it is compiled in
   add_compile_definitions(FREEIMAGE_LIBJPEG_SIMD)
endif()

# libwebp SSE4.1 and AVX2 code: libwebp selects it at runtime (CPU check), but only compiles it if the compiler targets
# these instruction sets. MSVC always does, other compilers need the flags for these files only (as libwebp's own CMake build does).
if(NOT MSVC AND (LIBJPEG_SIMD_CPU STREQUAL "x86_64" OR LIBJPEG_SIMD_CPU STREQUAL "i386"))
   set_source_files_properties(
      Source/LibWebP/src/dsp/alpha_processing_sse41.c
      Source/LibWebP/src/dsp/dec_sse41.c
      Source/LibWebP/src/dsp/enc_sse41.c
      Source/LibWebP/src/dsp/lossless_enc_sse41.c
      Source/LibWebP/src/dsp/lossless_sse41.c
      Source/LibWebP/src/dsp/upsampling_sse41.c
      Source/LibWebP/src/dsp/yuv_sse41.c
      PROPERTIES COMPILE_OPTIONS "-msse4.1"
   )
   set_source_files_properties(
      Source/LibWebP/src/dsp/lossless_avx2.c
      Source/LibWebP/src/dsp/lossless_enc_avx2.c
      PROPERTIES COMPILE_OPTIONS "-mavx2"
   )
   # tells the libwebp dispatchers (compiled without these flags) to use that code
   add_compile_definitions(WEBP_HAVE_SSE41 WEBP_HAVE_AVX2)
endif()

# zlib-ng: its build configuration (Source/ZLib/zbuild_freeimage.h, instead of zlib-ng's own CMake feature checks) is
# included first in each zlib-ng source file. Its x86/x64 code (SSE2 ... AVX-512) is selected at runtime (CPU check),
# the files that need more than the compiler's baseline instruction set get their flags here, as in zlib-ng's own build.
set(ZLIB_SOURCES ${FREEIMAGE_SOURCES})
list(FILTER ZLIB_SOURCES INCLUDE REGEX "^Source/ZLib/.*\\.c$")
if(MSVC)
   set_property(SOURCE ${ZLIB_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "/FI${CMAKE_CURRENT_SOURCE_DIR}/Source/ZLib/zbuild_freeimage.h")
else()
   set_property(SOURCE ${ZLIB_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "-include" "${CMAKE_CURRENT_SOURCE_DIR}/Source/ZLib/zbuild_freeimage.h")
endif()
if(LIBJPEG_SIMD_CPU STREQUAL "x86_64" OR LIBJPEG_SIMD_CPU STREQUAL "i386")
   set(ZLIB_X86_AVX2_SOURCES
      Source/ZLib/arch/x86/adler32_avx2.c
      Source/ZLib/arch/x86/chunkset_avx2.c
      Source/ZLib/arch/x86/compare256_avx2.c
      Source/ZLib/arch/x86/slide_hash_avx2.c
   )
   set(ZLIB_X86_AVX512_SOURCES
      Source/ZLib/arch/x86/adler32_avx512.c
      Source/ZLib/arch/x86/chunkset_avx512.c
      Source/ZLib/arch/x86/compare256_avx512.c
   )
   if(MSVC AND NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
      set_property(SOURCE ${ZLIB_X86_AVX2_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "/arch:AVX2")
      set_property(SOURCE ${ZLIB_X86_AVX512_SOURCES}
         Source/ZLib/arch/x86/adler32_avx512_vnni.c
         Source/ZLib/arch/x86/crc32_vpclmulqdq.c
         APPEND PROPERTY COMPILE_OPTIONS "/arch:AVX512"
      )
   else()
      # (tells zbuild_freeimage.h that the per-file flags below are set)
      set_property(SOURCE ${ZLIB_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS FREEIMAGE_ZLIB_X86_FLAGS)
      set(ZLIB_AVX512_FLAGS -mavx512f -mavx512dq -mavx512bw -mavx512vl -mbmi2)
      set_property(SOURCE
         Source/ZLib/arch/x86/chorba_sse2.c
         Source/ZLib/arch/x86/chunkset_sse2.c
         Source/ZLib/arch/x86/compare256_sse2.c
         Source/ZLib/arch/x86/slide_hash_sse2.c
         APPEND PROPERTY COMPILE_OPTIONS "-msse2"
      )
      set_property(SOURCE
         Source/ZLib/arch/x86/adler32_ssse3.c
         Source/ZLib/arch/x86/chunkset_ssse3.c
         APPEND PROPERTY COMPILE_OPTIONS "-mssse3"
      )
      set_property(SOURCE Source/ZLib/arch/x86/chorba_sse41.c APPEND PROPERTY COMPILE_OPTIONS "-msse4.1")
      set_property(SOURCE Source/ZLib/arch/x86/adler32_sse42.c APPEND PROPERTY COMPILE_OPTIONS "-msse4.2")
      set_property(SOURCE Source/ZLib/arch/x86/crc32_pclmulqdq.c APPEND PROPERTY COMPILE_OPTIONS "-msse4.2;-mpclmul")
      set_property(SOURCE ${ZLIB_X86_AVX2_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "-mavx2;-mbmi2")
      set_property(SOURCE ${ZLIB_X86_AVX512_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "${ZLIB_AVX512_FLAGS}")
      set_property(SOURCE Source/ZLib/arch/x86/adler32_avx512_vnni.c APPEND PROPERTY COMPILE_OPTIONS "${ZLIB_AVX512_FLAGS};-mavx512vnni")
      set_property(SOURCE Source/ZLib/arch/x86/crc32_vpclmulqdq.c APPEND PROPERTY COMPILE_OPTIONS "${ZLIB_AVX512_FLAGS};-mpclmul;-mvpclmulqdq")
   endif()
endif()

# MSVC ARM64: sse2neon (NEON for the SIMD pixel conversions and rescaling) needs the conforming preprocessor (VS 2019 16.5+),
# only set for the files that use it (without it, ConversionSIMD.h falls back to plain C)
if(MSVC AND MSVC_CXX_ARCHITECTURE_ID MATCHES "^ARM64" AND MSVC_VERSION GREATER_EQUAL 1925)
   set_source_files_properties(
      Source/FreeImage/Conversion.cpp
      Source/FreeImage/Conversion24.cpp
      Source/FreeImage/Conversion32.cpp
      Source/FreeImageToolkit/Resize.cpp
      PROPERTIES COMPILE_OPTIONS "/Zc:preprocessor"
   )
endif()

if(BUILD_SHARED)
   add_library(freeimage_shared SHARED ${FREEIMAGE_SOURCES})

   target_include_directories(freeimage_shared PUBLIC ${FREEIMAGE_INCLUDE_DIRS})

   if(PLATFORM STREQUAL "win" AND ARCH STREQUAL "x64")
      set(FREEIMAGE_OUTPUT_NAME "freeimage64")
   else()
      set(FREEIMAGE_OUTPUT_NAME "freeimage")
   endif()

   set_target_properties(freeimage_shared PROPERTIES
      OUTPUT_NAME ${FREEIMAGE_OUTPUT_NAME}
      VERSION ${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}
   )

   install(TARGETS freeimage_shared
      LIBRARY DESTINATION ${CMAKE_INSTALL_PREFIX}/lib
   )

   install(FILES Source/FreeImage.h DESTINATION ${CMAKE_INSTALL_PREFIX}/include)
endif()

if(BUILD_STATIC)
   add_library(freeimage_static STATIC ${FREEIMAGE_SOURCES})

   target_include_directories(freeimage_static PUBLIC ${FREEIMAGE_INCLUDE_DIRS})

   if(PLATFORM STREQUAL "win")
      set_target_properties(freeimage_static PROPERTIES
         OUTPUT_NAME "freeimage_static"
      )
   else()
      set_target_properties(freeimage_static PROPERTIES
         OUTPUT_NAME "freeimage"
      )
   endif()

   install(TARGETS freeimage_static
      LIBRARY DESTINATION ${CMAKE_INSTALL_PREFIX}/lib
   )

   install(FILES Source/FreeImage.h DESTINATION ${CMAKE_INSTALL_PREFIX}/include)
endif()

# OpenEXRCore uses pthreads on non-Windows platforms
if(NOT PLATFORM STREQUAL "win")
   set(THREADS_PREFER_PTHREAD_FLAG ON)
   find_package(Threads REQUIRED)
   if(BUILD_SHARED)
      target_link_libraries(freeimage_shared PRIVATE Threads::Threads)
   endif()
   if(BUILD_STATIC)
      target_link_libraries(freeimage_static PUBLIC Threads::Threads)
   endif()
endif()
