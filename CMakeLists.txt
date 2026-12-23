# NFSU2VITA - Need for Speed Underground 2 (static recompilation) -> PS Vita. ELF -> SELF -> VPK.
cmake_minimum_required(VERSION 3.20)

# vita: the VPK (default). host: the macOS development build (cmake/host.cmake).
set(NFSU_PLATFORM "vita" CACHE STRING "Target: vita or host")
set_property(CACHE NFSU_PLATFORM PROPERTY STRINGS vita host)
if(NFSU_PLATFORM STREQUAL "host")
  project(NFSU2HOST C CXX)
  include(cmake/host.cmake)
  return()
endif()

option(NFSU_RUNTIME_CHECK "Only compile the runtime sources that build without the generated code (CI)" OFF)
# Built with clang and lld only (cmake/vita-clang.cmake, LLVM from NFSU_LLVM), with ThinLTO and PGO.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "${CMAKE_SOURCE_DIR}/cmake/vita-clang.cmake" CACHE PATH "toolchain file")
endif()

project(NFSU2VITA C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# GNU mode keeps newlib's POSIX declarations (ftruncate, strcasecmp) visible.
set(CMAKE_CXX_EXTENSIONS ON)

include("${VITASDK}/share/vita.cmake" REQUIRED)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "This project builds with clang only: use the toolchain file cmake/vita-clang.cmake")
endif()

set(VITA_APP_NAME "NFS Underground 2")
set(VITA_TITLEID  "NFSU2VITA")
set(NFSU_VERSION  "0.9.10")
# The system's NN.NN has no 0.9.10: it stays 00.99 until 1.0.0.
set(VITA_VERSION  "00.99")

option(NFSU_LOG_DEBUG        "Verbose runtime logging" OFF)
option(NFSU_ASSERT_SOFT      "Log failed assertions instead of trapping" OFF)
# Profile-guided optimisation: cmake/clang.cmake.
option(NFSU_PGO_GENERATE "Instrument for a PGO profile" OFF)
set(NFSU_PGO_USE "" CACHE STRING "Profile to optimise with: an indexed .profdata")
option(NFSU_PGO_DEFAULT "Optimise with pgo/nfsu2.proftext when NFSU_PGO_USE is empty" ON)
if(NFSU_PGO_GENERATE AND NFSU_PGO_USE)
  message(FATAL_ERROR "NFSU_PGO_GENERATE and NFSU_PGO_USE exclude each other")
endif()
# The profile names file-local functions by source path, so it is stored with @NFSU_SOURCE_DIR@ in its place.
if(NFSU_PGO_DEFAULT AND NOT NFSU_PGO_GENERATE AND NOT NFSU_PGO_USE
   AND EXISTS "${CMAKE_SOURCE_DIR}/pgo/nfsu2.proftext")
  file(READ "${CMAKE_SOURCE_DIR}/pgo/nfsu2.proftext" NFSU_PGO_TEXT)
  string(REPLACE "@NFSU_SOURCE_DIR@" "${CMAKE_SOURCE_DIR}" NFSU_PGO_TEXT "${NFSU_PGO_TEXT}")
  file(WRITE "${CMAKE_BINARY_DIR}/pgo/nfsu2.proftext" "${NFSU_PGO_TEXT}")
  unset(NFSU_PGO_TEXT)
  execute_process(COMMAND "${NFSU_LLVM_PROFDATA}" merge -o "${CMAKE_BINARY_DIR}/pgo/nfsu2.profdata"
                          "${CMAKE_BINARY_DIR}/pgo/nfsu2.proftext" RESULT_VARIABLE NFSU_PGO_MERGE)
  if(NFSU_PGO_MERGE)
    message(FATAL_ERROR "llvm-profdata could not index pgo/nfsu2.proftext (${NFSU_PGO_MERGE})")
  endif()
  set(NFSU_PGO_USE "${CMAKE_BINARY_DIR}/pgo/nfsu2.profdata")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/pgo/nfsu2.proftext")
endif()

include(cmake/shaders.cmake)
# Diagnostics for development (src/dev: hitch log, mixer counters, benchmark figures, blind driver, scene log).
option(DEV_TOOLS "Development: compile the diagnostics in src/dev (they need that folder)" OFF)
# Online play (src/roam, the online menu, the nfsu2.xyz link, Vita races): off builds the game without it, as before 1.0.0.
option(NFSU_ONLINE "Online play: free roam on nfsu2.xyz, Vita races and the online menu" ON)
# Off (releases and development): no account making and no cloud saves; a passphrase only signs in to its name.
option(NFSU_XYZ_ACCOUNTS "nfsu2.xyz accounts (passphrase, sign-in) and cloud saves; off: a username free at nfsu2.xyz is enough" OFF)
include(cmake/sources.cmake)

nfsu_add_shaders(NFSU_SHADER_SOURCES)

# Native VP6 movies (movies=vp6preferred or vp6only): the minimal FFmpeg that tools/vita/build_ffmpeg_vp6.py builds, linked when present.
set(NFSU_FFMPEG_DIR "${CMAKE_SOURCE_DIR}/build-ffmpeg-vp6/install" CACHE PATH "FFmpeg for VP6 (build_ffmpeg_vp6.py)")
set(NFSU_FFMPEG_LIBS "")
if(EXISTS "${NFSU_FFMPEG_DIR}/lib/libavcodec.a" AND EXISTS "${NFSU_FFMPEG_DIR}/lib/libavutil.a")
  # FFmpeg is built without short enums: this file uses libavcodec's structures directly, and stays out of LTO,
  # which refuses to merge modules with different enum sizes.
  set_source_files_properties(src/ug2/vp6native.cpp PROPERTIES COMPILE_DEFINITIONS NFSU_VP6_NATIVE
                              COMPILE_OPTIONS "-I${NFSU_FFMPEG_DIR}/include;-fno-short-enums;-fno-lto")
  set(NFSU_FFMPEG_LIBS "${NFSU_FFMPEG_DIR}/lib/libavcodec.a" "${NFSU_FFMPEG_DIR}/lib/libavutil.a")
  message(STATUS "Native VP6 movies: FFmpeg from ${NFSU_FFMPEG_DIR}")
else()
  message(STATUS "Native VP6 movies: off (run tools/vita/build_ffmpeg_vp6.py to enable)")
endif()

set(NFSU_ARCH_FLAGS -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard)
# Every multiply and add rounded on its own (the VFPv3 unit has no fused multiply-add).
set(NFSU_FP_FLAGS -ffp-contract=off)
set(NFSU_COMMON_FLAGS
  ${NFSU_ARCH_FLAGS}
  ${NFSU_FP_FLAGS}
  # Math functions do not set errno: sqrt is a single vsqrt.f64.
  -fno-math-errno
  -fno-exceptions -fno-asynchronous-unwind-tables -fno-unwind-tables
  -ffunction-sections -fdata-sections
  -Wall -Wextra
  # __FILE__ in assertions and logs: paths relative to the repository, nothing from the build machine.
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}/=
)
# Generated code only sees the stable defines; debug switches stay in the runtime to avoid full rebuilds.
option(NFSU_FPU_DOUBLE "x87 values in double (the default is float, as the game runs the x87 at 24-bit precision)" OFF)
if(NFSU_FPU_DOUBLE)
  add_compile_definitions(NFSU_FPU_DOUBLE=1)
endif()
# Each switch fixes its choice at compile time; DEV_SETTINGS lets the settings file decide, key by key.
option(NATIVE_FUNCTIONS "Hand-written native functions in place of their translated originals" ON)
option(AUDIO_FAST_PATHS "Native and NEON routines in the audio mixer" ON)
option(RENDER_FAST_PATHS "Fast paths of the Direct3D layer and the renderer" ON)
option(DEV_SETTINGS "Development: the settings file can switch each of these, without a rebuild" OFF)
set(NFSU_DEFINES VITA __vita__ WITH_MMX)
foreach(switch NATIVE_FUNCTIONS AUDIO_FAST_PATHS RENDER_FAST_PATHS)
  if(${switch})
    list(APPEND NFSU_DEFINES ${switch}=1)
  else()
    list(APPEND NFSU_DEFINES ${switch}=0)
  endif()
endforeach()
if(DEV_SETTINGS)
  list(APPEND NFSU_DEFINES DEV_SETTINGS)
endif()
if(DEV_TOOLS)
  list(APPEND NFSU_DEFINES DEV_TOOLS)
endif()
if(NFSU_ONLINE)
  list(APPEND NFSU_DEFINES NFSU_ONLINE)
endif()
if(NFSU_XYZ_ACCOUNTS)
  list(APPEND NFSU_DEFINES NFSU_XYZ_ACCOUNTS)
endif()
set(NFSU_RUNTIME_DEFINES ${NFSU_DEFINES} NFSU_VERSION="${NFSU_VERSION}")
# Offload renderer: where the draw flushes are recorded. 0: inline on the game thread, 1: inside the render thread
# at the splice, 2: a worker on core 2. Empty: off.
# A compile-time choice; no settings key selects the core.
set(NFSU_OFFLOAD_CORE "2" CACHE STRING "Offload renderer producer core: 0 inline, 1 render thread, 2 worker on core 2; empty off")
if(NOT NFSU_OFFLOAD_CORE STREQUAL "")
  if(NOT NFSU_OFFLOAD_CORE MATCHES "^[0-2]$")
    message(FATAL_ERROR "NFSU_OFFLOAD_CORE=${NFSU_OFFLOAD_CORE}: use 0 (game thread), 1 (render thread) or 2 (core 2)")
  endif()
  list(APPEND NFSU_RUNTIME_DEFINES NFSU_OFFLOAD_CORE=${NFSU_OFFLOAD_CORE})
endif()
# Free roam's network thread (roam_net): 1 runs it in the render core's idle time, below the render thread; 2 beside
# audio; 3 where CapUnlocker opens it (else 1). A compile-time choice; no settings key selects the core.
set(NFSU_ROAM_CORE "3" CACHE STRING "Free roam's network thread core: 1, 2 or 3")
if(NOT NFSU_ROAM_CORE MATCHES "^[1-3]$")
  message(FATAL_ERROR "NFSU_ROAM_CORE=${NFSU_ROAM_CORE}: use 1, 2 or 3")
endif()
set_property(SOURCE src/roam/net.cpp src/roam/vitanet.cpp src/roam/carwork.cpp src/roam/carfiles.cpp src/roam/worldcounts.cpp src/roam/roam_glue.cpp
             src/platform/settings.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_ROAM_CORE=${NFSU_ROAM_CORE})
# Texture writes for free roam's cars not shown (jobs::postCar): 1 on a thread of their own on core 1, below the render
# thread; 2 with the other jobs on core 2; 3 as 1, on core 3 where it is open. Empty: as NFSU_ROAM_CORE. A compile-time choice.
set(NFSU_CAR_JOBS_CORE "" CACHE STRING "Free roam's car texture writes: core 1, 2 or 3; empty follows NFSU_ROAM_CORE")
set(NFSU_CAR_JOBS_CORE_USED "${NFSU_CAR_JOBS_CORE}")
if(NFSU_CAR_JOBS_CORE_USED STREQUAL "")
  set(NFSU_CAR_JOBS_CORE_USED ${NFSU_ROAM_CORE})
endif()
if(NOT NFSU_CAR_JOBS_CORE_USED MATCHES "^[1-3]$")
  message(FATAL_ERROR "NFSU_CAR_JOBS_CORE=${NFSU_CAR_JOBS_CORE}: use 1, 2, 3 or empty")
endif()
set_property(SOURCE src/platform/jobs.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_CAR_JOBS_CORE=${NFSU_CAR_JOBS_CORE_USED})
message(STATUS "Free roam: network thread on core ${NFSU_ROAM_CORE}, car texture writes on core ${NFSU_CAR_JOBS_CORE_USED}")
if(NFSU_LOG_DEBUG)
  list(APPEND NFSU_RUNTIME_DEFINES NFSU_LOG_DEBUG)
endif()
if(NFSU_ASSERT_SOFT)
  list(APPEND NFSU_RUNTIME_DEFINES NFSU_ASSERT_SOFT)
endif()
# Shadow compare of native functions (src/ug2/native/shadow.h): development builds only, it adds a check per D3D call.
option(NFSU_NATIVE_SHADOW "Shadow compare of native functions (native_shadow=on)" OFF)
if(NFSU_NATIVE_SHADOW)
  list(APPEND NFSU_RUNTIME_DEFINES NFSU_NATIVE_SHADOW)
endif()

set(NFSU_GENERATED_DIR "${CMAKE_SOURCE_DIR}/src/ug2/generated" CACHE PATH "Generated game code (tools/recompiler)")
set(NFSU_INCLUDES
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/src/ug2
  ${NFSU_GENERATED_DIR}
)

# Compiles the runtime sources that do not need the generated game code; no VPK (CI without game binaries).
if(NFSU_RUNTIME_CHECK)
  add_library(nfsu_runtime_check OBJECT ${NFSU_STANDALONE_SOURCES} ${NFSU_SHADER_SOURCES})
  target_compile_options(nfsu_runtime_check PRIVATE ${NFSU_COMMON_FLAGS} -O3 -Werror)
  target_compile_definitions(nfsu_runtime_check PRIVATE ${NFSU_RUNTIME_DEFINES})
  target_include_directories(nfsu_runtime_check PRIVATE ${NFSU_INCLUDES} ${CMAKE_SOURCE_DIR}/src/ug2/srvstub)
  return()
endif()

file(GLOB NFSU_GENERATED_SOURCES CONFIGURE_DEPENDS "${NFSU_GENERATED_DIR}/*.cpp")
if(NOT NFSU_GENERATED_SOURCES)
  message(FATAL_ERROR "${NFSU_GENERATED_DIR} is empty; run tools/build.py (or step 1 of the README) first.")
endif()
include(cmake/server_module.cmake)

include(cmake/clang.cmake)
set(NFSU_NO_SLP -fno-slp-vectorize)

# Generated game code: large, optimise for size and compile time.
add_library(nfsu_game OBJECT ${NFSU_GENERATED_SOURCES} ${NFSU_SERVER_SOURCES})
# No SLP vectorisation: it packs guest stores into NEON stores through the stack (store forwarding stalls).
set(NFSU_GAME_OPT "-O2" CACHE STRING "Optimisation level of the generated code")
target_compile_options(nfsu_game PRIVATE ${NFSU_COMMON_FLAGS} ${NFSU_GAME_OPT} ${NFSU_NO_SLP} -Wno-unused-label -Wno-unused-variable -Wno-unused-parameter ${NFSU_CLANG_GAME_FLAGS})
# Start-up method registration (nfsu.cpp, runs once) gains nothing from -O2 and compiles much faster at -Og.
set(NFSU_LIGHT_SOURCES ${NFSU_GENERATED_SOURCES} ${NFSU_SERVER_SOURCES})
list(FILTER NFSU_LIGHT_SOURCES INCLUDE REGEX "/ug2(srv)?\\.cpp$")
set_source_files_properties(${NFSU_LIGHT_SOURCES} PROPERTIES COMPILE_OPTIONS -Og)
set_property(SOURCE ${NFSU_LIGHT_SOURCES} APPEND PROPERTY COMPILE_OPTIONS ${NFSU_CLANG_LIGHT_FLAGS})
target_compile_definitions(nfsu_game PRIVATE ${NFSU_DEFINES})
target_include_directories(nfsu_game PRIVATE ${NFSU_INCLUDES})
# Generated code older than NATIVE_OVERRIDES links without the new natives and no error; this stops the build instead.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_custom_target(nfsu_native_check
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/recompiler/check_natives.py
            ${CMAKE_SOURCE_DIR}/tools/recompiler/games/ug2.py ${NFSU_GENERATED_DIR}
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/recompiler/check_text_reads.py
            ${CMAKE_SOURCE_DIR}/src ${NFSU_GENERATED_DIR}
    VERBATIM)
  add_dependencies(nfsu_game nfsu_native_check)
endif()

# Runtime and Vita backend.
add_library(nfsu_runtime OBJECT ${NFSU_RUNTIME_SOURCES} ${NFSU_SHADER_SOURCES} ${NFSU_SERVER_STUB_SOURCES})
target_compile_options(nfsu_runtime PRIVATE ${NFSU_COMMON_FLAGS} -O3 ${NFSU_CLANG_FLAGS})
target_compile_definitions(nfsu_runtime PRIVATE ${NFSU_RUNTIME_DEFINES})
target_include_directories(nfsu_runtime PRIVATE ${NFSU_INCLUDES} ${NFSU_SERVER_STUB_INCLUDE})
# image.cpp needs zlib.h; the VitaSDK sysroot may lack it, so use the launcher packages' copy when they are given.
if(NFSU_VITA_PACKAGES)
  target_include_directories(nfsu_runtime PRIVATE "${NFSU_VITA_PACKAGES}/arm-vita-eabi/include")
endif()
# The run-time helpers the code generator calls stay out of link-time optimisation, which would drop them.
set_source_files_properties(src/platform/memfuncs.cpp PROPERTIES COMPILE_OPTIONS -fno-lto)

if(NFSU_VITA_PACKAGES)
  # -lz (zlib) for the game: taken from the packages when the VitaSDK sysroot lacks it.
  link_directories("${NFSU_VITA_PACKAGES}/arm-vita-eabi/lib")
endif()
add_executable(NFSU2VITA.elf src/ug2/main.cpp tools/shadercomp/shadercomp.cpp ${NFSU_CLANG_SOURCES}
               $<TARGET_OBJECTS:nfsu_game> $<TARGET_OBJECTS:nfsu_runtime>)
target_compile_options(NFSU2VITA.elf PRIVATE ${NFSU_COMMON_FLAGS} -O2 ${NFSU_CLANG_FLAGS})
target_compile_definitions(NFSU2VITA.elf PRIVATE ${NFSU_RUNTIME_DEFINES})
target_include_directories(NFSU2VITA.elf PRIVATE ${NFSU_INCLUDES})
# Nothing references the main thread's stack size; keep it from being collected so the loader sees it.
target_link_options(NFSU2VITA.elf PRIVATE -Wl,--gc-sections -Wl,--undefined=sceUserMainThreadStackSize)
# memcpy, memmove and memset go to the small-copy versions in src/platform/memfuncs.cpp.
target_link_options(NFSU2VITA.elf PRIVATE -Wl,--wrap=memcpy,--wrap=memmove,--wrap=memset)
set(NFSU_EXTRA_LINK_FLAGS "" CACHE STRING "Extra linker flags")
if(NFSU_EXTRA_LINK_FLAGS)
  target_link_options(NFSU2VITA.elf PRIVATE ${NFSU_EXTRA_LINK_FLAGS})
endif()
target_link_options(NFSU2VITA.elf PRIVATE ${NFSU_CLANG_LINK_FLAGS})
target_link_libraries(NFSU2VITA.elf ${NFSU_CLANG_LIBRARIES})
set_target_properties(NFSU2VITA.elf PROPERTIES LINK_DEPENDS "${NFSU_LLD_SCRIPT}")
target_link_libraries(NFSU2VITA.elf
  stdc++
  ${NFSU_FFMPEG_LIBS}
  SceShaccCg_stub_weak
  $<$<BOOL:${NFSU_ONLINE}>:ScePgf_stub_weak>
  SceKernelModulemgr_stub
  SceIofilemgr_stub
  SceGxm_stub
  SceDisplay_stub
  SceCtrl_stub
  SceTouch_stub
  SceCommonDialog_stub
  SceAppUtil_stub
  SceAudio_stub
  SceAudiodec_stub
  SceVideodec_stub
  SceSysmodule_stub
  ScePower_stub
  SceRtc_stub
  SceLibKernel_stub
  SceKernelThreadMgr_stub
  SceSysmem_stub
  SceProcessmgr_stub
  z
  c
  m
)

vita_create_self(NFSU2VITA.self NFSU2VITA.elf UNSAFE)

# The tools app (src/launcher): starts the game as a fresh process, or, from a LiveArea item, runs Settings or (with
# NFSU_UPDATER) the updater. With NFSU_LAUNCHER the VPK ships it as eboot.bin and the game as game.bin;
# NFSU2VITA.self alone is still the whole game.
option(NFSU_LAUNCHER "VPK: the launcher as eboot.bin, the game as game.bin" ON)
add_executable(NFSU2LAUNCH.elf
  src/launcher/main.cpp src/launcher/mode.cpp src/launcher/cfgui.cpp src/launcher/cfgui_draw.cpp
  src/launcher/cfgui_assets.cpp src/launcher/cfgui_sysfont.cpp src/launcher/mods_edit.cpp src/launcher/save.cpp
  src/launcher/log.cpp ${NFSU_MOD_SOURCES} src/ug2/mods_hook.cpp
  src/ug2/notice_text.cpp src/ug2/language.cpp src/ug2/online_set.cpp src/platform/regfile.cpp
  src/ug2/overlay.cpp src/ug2/overlay_folder.cpp src/launcher/vita_keyboard.cpp
  src/launcher/usernames.cpp src/ug2/online_identity.cpp src/ug2/online_identity_sys.cpp src/ug2/xyz_web.cpp
  src/updater/monocypher/monocypher.c src/updater/monocypher/monocypher-ed25519.c
  src/platform/settings.cpp src/platform/cfgfile.cpp src/platform/textfile.cpp src/platform/sha256.cpp
  src/updater/power_lock.c)
if(NFSU_XYZ_ACCOUNTS)
  target_sources(NFSU2LAUNCH.elf PRIVATE src/launcher/cloud_start.cpp src/cloud/folder.cpp)
endif()
# Start-up screen shots on request (shot_c.req) with the game's screenshot writer, development builds only.
if(DEV_TOOLS)
  target_sources(NFSU2LAUNCH.elf PRIVATE src/launcher/shots.cpp src/dev/screenshot.cpp)
endif()
target_compile_options(NFSU2LAUNCH.elf PRIVATE ${NFSU_COMMON_FLAGS} -O2)
target_compile_definitions(NFSU2LAUNCH.elf PRIVATE ${NFSU_RUNTIME_DEFINES})
target_include_directories(NFSU2LAUNCH.elf PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src/ug2
                           ${CMAKE_SOURCE_DIR}/src/launcher)
target_link_options(NFSU2LAUNCH.elf PRIVATE -Wl,--gc-sections "-Wl,-T,${NFSU_LLD_SCRIPT}")
set_target_properties(NFSU2LAUNCH.elf PROPERTIES LINK_DEPENDS "${NFSU_LLD_SCRIPT}")
target_link_libraries(NFSU2LAUNCH.elf
  stdc++
  SceAppMgr_stub
  SceAppUtil_stub
  SceCtrl_stub
  SceDisplay_stub
  SceIme_stub
  SceIofilemgr_stub
  SceKernelThreadMgr_stub
  SceLibKernel_stub
  ScePgf_stub
  ScePower_stub
  SceProcessmgr_stub
  SceShellSvc_stub
  SceSysmem_stub
  SceSysmodule_stub
  SceTouch_stub
  c
  m
)
# Network code, launcher only: VitaSDK packages from tools/deps.py (curl, mbedTLS, zlib, zstd, liblzma, bzip2,
# vita2d), and libarchive from tools/vita/build_libarchive.py for the mod downloads. curl gives the Online tab's network
# (pings, names, accounts, cloud saves), and the updater when NFSU_UPDATER is on.
option(NFSU_UPDATER "Launcher: the updater (Check for updates, the Update tab, NFSU2UPDT); dormant, off" OFF)
set(NFSU_VITA_PACKAGES "" CACHE PATH "Folder with arm-vita-eabi/include and lib of the launcher's libraries")
set(NFSU_LIBARCHIVE_DIR "${CMAKE_SOURCE_DIR}/build-libarchive/install" CACHE PATH "libarchive (build_libarchive.py)")
set(NFSU_VPK_LAUNCHER_FILES "")
set(NFSU_PACKAGES_LIB "${NFSU_VITA_PACKAGES}/arm-vita-eabi/lib")
set(NFSU_LAUNCHER_NET OFF)
set(NFSU_UPDATER_BUILT OFF)
if(NFSU_VITA_PACKAGES AND EXISTS "${NFSU_PACKAGES_LIB}/libcurl.a")
  set(NFSU_LAUNCHER_NET ON)
  target_sources(NFSU2LAUNCH.elf PRIVATE src/launcher/net_curl.cpp src/launcher/net_ping.cpp src/launcher/net_name.cpp src/launcher/net_names.cpp src/launcher/online_worker.cpp
                 src/launcher/account_net.cpp)
  if(NFSU_XYZ_ACCOUNTS)
    target_sources(NFSU2LAUNCH.elf PRIVATE src/cloud/vault.cpp)
  endif()
  target_compile_definitions(NFSU2LAUNCH.elf PRIVATE NFSU_LAUNCHER_NET)
  if(NFSU_UPDATER)
    set(NFSU_UPDATER_BUILT ON)
    set(NFSU_PROMOTE_SOURCES src/updater/promote.c src/updater/promote_head_template.c src/updater/sha1.c)
    target_sources(NFSU2LAUNCH.elf PRIVATE src/updater/update.cpp src/updater/net.cpp src/updater/unzip.cpp
                   src/updater/session.cpp ${NFSU_PROMOTE_SOURCES})
    target_compile_definitions(NFSU2LAUNCH.elf PRIVATE NFSU_UPDATER)
    target_link_libraries(NFSU2LAUNCH.elf ScePromoterUtil_stub)
  endif()
  # The remote test console in the launcher, development builds only.
  if(DEV_TOOLS)
    target_sources(NFSU2LAUNCH.elf PRIVATE src/launcher/remote.cpp src/dev/console_core.cpp)
    target_compile_definitions(NFSU2LAUNCH.elf PRIVATE NFSU_REMOTE)
  endif()
  target_include_directories(NFSU2LAUNCH.elf PRIVATE "${NFSU_VITA_PACKAGES}/arm-vita-eabi/include")
  target_link_libraries(NFSU2LAUNCH.elf
    "${NFSU_PACKAGES_LIB}/libcurl.a"
    "${NFSU_PACKAGES_LIB}/libmbedtls.a"
    "${NFSU_PACKAGES_LIB}/libmbedx509.a"
    "${NFSU_PACKAGES_LIB}/libmbedcrypto.a"
    "${NFSU_PACKAGES_LIB}/libeverest.a"
    "${NFSU_PACKAGES_LIB}/libp256m.a"
    "${NFSU_PACKAGES_LIB}/libzstd.a"
    "${NFSU_PACKAGES_LIB}/libz.a"
    pthread
    SceNet_stub
    SceNetCtl_stub
  )
  set(NFSU_VPK_LAUNCHER_FILES -a "${CMAKE_SOURCE_DIR}/src/launcher/cacert.pem=launcher/cacert.pem"
      -a "${CMAKE_SOURCE_DIR}/src/launcher/LICENSES.txt=launcher/LICENSES.txt")
  message(STATUS "Launcher network: on; updater: ${NFSU_UPDATER_BUILT} (NFSU_UPDATER)")
  if(EXISTS "${NFSU_PACKAGES_LIB}/liblzma.a" AND EXISTS "${NFSU_LIBARCHIVE_DIR}/lib/libarchive.a")
    target_sources(NFSU2LAUNCH.elf PRIVATE src/launcher/mods_download.cpp src/launcher/unpack.cpp
                   src/launcher/player_zip.cpp src/launcher/file_lock.cpp)
    target_compile_definitions(NFSU2LAUNCH.elf PRIVATE NFSU_MOD_DOWNLOAD)
    target_sources(NFSU2LAUNCH.elf PRIVATE ${NFSU_MOD_INSTALL_SOURCES})
    target_include_directories(NFSU2LAUNCH.elf PRIVATE "${NFSU_LIBARCHIVE_DIR}/include")
    target_link_libraries(NFSU2LAUNCH.elf
      "${NFSU_LIBARCHIVE_DIR}/lib/libarchive.a"
      "${NFSU_PACKAGES_LIB}/liblzma.a"
      "${NFSU_PACKAGES_LIB}/libbz2.a"
    )
    message(STATUS "Mod downloads: on (libarchive from ${NFSU_LIBARCHIVE_DIR})")
  else()
    message(STATUS "Mod downloads: off (run tools/vita/build_libarchive.py to enable)")
  endif()
else()
  message(STATUS "Launcher network, updater and mod downloads: off (set NFSU_VITA_PACKAGES to enable)")
endif()
vita_create_self(NFSU2LAUNCH.self NFSU2LAUNCH.elf UNSAFE)

# NFSU2UPDT: PS Vita Alive's updater title, which the launcher installs from app0:updater/ to promote an update.
# The nfsu2.xyz link's TLS in the game (src/platform/tls.cpp, with NFSU_ONLINE): VitaSDK's Mbed TLS.
# Its CA list is the launcher's cacert.pem, read at run time. VitaSDK's build locks with pthread mutexes.
if(NFSU_ONLINE AND NFSU_VITA_PACKAGES AND EXISTS "${NFSU_PACKAGES_LIB}/libmbedtls.a")
  set_property(SOURCE src/platform/tls.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_TLS)
  set_property(SOURCE src/platform/tls.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${NFSU_VITA_PACKAGES}/arm-vita-eabi/include")
  # Cloud saves' uploads after each save (src/cloud/uploader.h), with the same Mbed TLS.
  target_sources(nfsu_runtime PRIVATE ${NFSU_CLOUD_UPLOAD_SOURCES})
  set_property(SOURCE src/cloud/vault.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${NFSU_VITA_PACKAGES}/arm-vita-eabi/include")
  set_property(SOURCE src/ug2/cloud_saves.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_CLOUD_UPLOAD)
  target_link_libraries(NFSU2VITA.elf
    "${NFSU_PACKAGES_LIB}/libmbedtls.a"
    "${NFSU_PACKAGES_LIB}/libmbedx509.a"
    "${NFSU_PACKAGES_LIB}/libmbedcrypto.a"
    "${NFSU_PACKAGES_LIB}/libeverest.a"
    "${NFSU_PACKAGES_LIB}/libp256m.a"
    pthread
  )
  if(NOT NFSU_LAUNCHER_NET)
    list(APPEND NFSU_VPK_LAUNCHER_FILES -a "${CMAKE_SOURCE_DIR}/src/launcher/cacert.pem=launcher/cacert.pem")
  endif()
  message(STATUS "Free roam's TLS: on (Mbed TLS from ${NFSU_VITA_PACKAGES})")
elseif(NFSU_ONLINE)
  message(STATUS "Free roam's TLS: off (set NFSU_VITA_PACKAGES): no link to nfsu2.xyz")
endif()

set(NFSU_VPK_HELPER "")
set(NFSU_VPK_UPDATE_ART "")
if(NFSU_UPDATER_BUILT)
  set(NFSU_VITA2D vita2d)
  if(EXISTS "${NFSU_PACKAGES_LIB}/libvita2d.a")
    set(NFSU_VITA2D "${NFSU_PACKAGES_LIB}/libvita2d.a")
  endif()
  add_executable(NFSU2UPDT.elf src/updater/helper.c src/updater/power_lock.c ${NFSU_PROMOTE_SOURCES})
  target_compile_options(NFSU2UPDT.elf PRIVATE ${NFSU_ARCH_FLAGS} -O2 -Wall)
  target_include_directories(NFSU2UPDT.elf PRIVATE "${NFSU_VITA_PACKAGES}/arm-vita-eabi/include")
  target_link_options(NFSU2UPDT.elf PRIVATE -Wl,--gc-sections -Wl,-T,${NFSU_LLD_SCRIPT})
  target_link_libraries(NFSU2UPDT.elf ${NFSU_VITA2D} SceDisplay_stub SceGxm_stub ScePgf_stub SceCommonDialog_stub
    SceSysmodule_stub SceAppMgr_stub ScePromoterUtil_stub SceIofilemgr_stub SceLibKernel_stub SceShellSvc_stub
    SceKernelThreadMgr_stub SceProcessmgr_stub m)
  # vita_create_self appends to these flags on every call.
  set(VITA_MAKE_FSELF_FLAGS "")
  vita_create_self(NFSU2UPDT.self NFSU2UPDT.elf UNSAFE)
  set(NFSU_HELPER_SELF "${CMAKE_BINARY_DIR}/NFSU2UPDT.self")
  set(NFSU_HELPER_SFO "${CMAKE_BINARY_DIR}/NFSU2UPDT_param.sfo")
  add_custom_command(OUTPUT "${NFSU_HELPER_SFO}"
    COMMAND "${VITA_MKSFOEX}" -d PARENTAL_LEVEL=1 -s APP_VER=01.00 -s TITLE_ID=NFSU2UPDT "NFS Underground 2 Updater"
            "${NFSU_HELPER_SFO}"
    COMMENT "Generating the updater's param.sfo"
    VERBATIM)
  set(NFSU_VPK_HELPER -a "${NFSU_HELPER_SELF}=updater/eboot.bin" -a "${NFSU_HELPER_SFO}=updater/param.sfo")
  set(NFSU_VPK_HELPER_DEPENDS "${NFSU_HELPER_SELF}" "${NFSU_HELPER_SFO}"
      "${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/update.png")
  set(NFSU_VPK_UPDATE_ART -a "${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/update.png=sce_sys/livearea/contents/update.png")
endif()

# The LiveArea: Mods and Settings; Check for updates (between the updater markers) only with the updater.
set(NFSU_LIVEAREA_IN "${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/template.xml.in")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NFSU_LIVEAREA_IN}")
file(READ "${NFSU_LIVEAREA_IN}" NFSU_LIVEAREA_TEXT)
if(NOT NFSU_UPDATER_BUILT)
  string(REGEX REPLACE "  <!-- updater -->.*<!-- /updater -->\n" "" NFSU_LIVEAREA_TEXT "${NFSU_LIVEAREA_TEXT}")
endif()
string(REGEX REPLACE "  <!-- /?updater -->\n" "" NFSU_LIVEAREA_TEXT "${NFSU_LIVEAREA_TEXT}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/livearea/template.xml" CONTENT "${NFSU_LIVEAREA_TEXT}" @ONLY
     NEWLINE_STYLE LF)

# Images made from the user's game files (tools/vita/livearea_art.py) replace the plain defaults.
set(NFSU_ART_DIR "${CMAKE_SOURCE_DIR}/sce_sys")
if(NOT NFSU_PLAIN_ART AND EXISTS "${NFSU_ART_DIR}/game/icon0.png" AND EXISTS "${NFSU_ART_DIR}/game/livearea/contents/bg.png"
   AND EXISTS "${NFSU_ART_DIR}/game/livearea/contents/startup.png")
  set(NFSU_ART_DIR "${NFSU_ART_DIR}/game")
elseif(NOT DEFINED NFSU_PLAIN_ART AND NOT DEV_TOOLS AND NOT DEV_SETTINGS)
  # A release build without the logo art must say so: 0.9.5 to 0.9.7 lost it unnoticed.
  message(FATAL_ERROR "No logo images in sce_sys/game. Make them with tools/vita/livearea_art.py \"<game folder>\", "
                      "or configure with -DNFSU_PLAIN_ART=ON for the plain ones.")
endif()
message(STATUS "Icon and LiveArea images: ${NFSU_ART_DIR}")
# The LiveArea's background picture (pic0.png), with the logo images when there is one (user, 24 Dec).
set(NFSU_VPK_PIC0 "")
set(NFSU_VPK_PIC0_DEPENDS "")
if(EXISTS "${NFSU_ART_DIR}/pic0.png")
  set(NFSU_VPK_PIC0 -a "${NFSU_ART_DIR}/pic0.png=sce_sys/pic0.png")
  set(NFSU_VPK_PIC0_DEPENDS "${NFSU_ART_DIR}/pic0.png")
endif()

# Packaged here, not with vita_create_vpk: that macro breaks on folders with spaces in their names.
set(NFSU_SELF "${CMAKE_BINARY_DIR}/NFSU2VITA.self")
set(NFSU_LAUNCH_SELF "${CMAKE_BINARY_DIR}/NFSU2LAUNCH.self")
if(NFSU_LAUNCHER)
  set(NFSU_VPK_EBOOT "${NFSU_LAUNCH_SELF}")
  set(NFSU_VPK_GAME -a "${NFSU_SELF}=game.bin" ${NFSU_VPK_HELPER})
else()
  set(NFSU_VPK_EBOOT "${NFSU_SELF}")
  set(NFSU_VPK_GAME "")
endif()
# Baked visibility tables (tools/visibility/build_table.py), git-ignored: derived from the game's track data.
file(GLOB NFSU_VIS_TABLES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/visibility/*.vis")
set(NFSU_VPK_VIS "")
foreach(table ${NFSU_VIS_TABLES})
  get_filename_component(name "${table}" NAME)
  list(APPEND NFSU_VPK_VIS -a "${table}=visibility/${name}")
endforeach()
list(LENGTH NFSU_VIS_TABLES NFSU_VIS_COUNT)
message(STATUS "Visibility tables in the VPK: ${NFSU_VIS_COUNT}")
set(NFSU_SFO "${CMAKE_BINARY_DIR}/NFSU2VITA.vpk_param.sfo")
set(NFSU_VPK "${CMAKE_BINARY_DIR}/NFSU2VITA.vpk")
set(NFSU_TEMPLATE "${CMAKE_BINARY_DIR}/generated/livearea/template.xml")
# ATTRIBUTE2=12: extended memory budget for the guest arena.
add_custom_command(OUTPUT "${NFSU_SFO}"
  COMMAND "${VITA_MKSFOEX}" -d ATTRIBUTE2=12 -s APP_VER=${VITA_VERSION} -s TITLE_ID=${VITA_TITLEID}
          "${VITA_APP_NAME}" "${NFSU_SFO}"
  DEPENDS "${NFSU_SELF}"
  COMMENT "Generating param.sfo"
  VERBATIM)
add_custom_command(OUTPUT "${NFSU_VPK}"
  COMMAND "${VITA_PACK_VPK}"
          -a "${NFSU_ART_DIR}/icon0.png=sce_sys/icon0.png"
          -a "${NFSU_ART_DIR}/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png"
          -a "${NFSU_ART_DIR}/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png"
          -a "${NFSU_TEMPLATE}=sce_sys/livearea/contents/template.xml"
          ${NFSU_VPK_PIC0}
          ${NFSU_VPK_UPDATE_ART}
          -a "${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/mods.png=sce_sys/livearea/contents/mods.png"
          -a "${CMAKE_SOURCE_DIR}/src/ug2/online_set.txt=online_set.txt"
          ${NFSU_VPK_GAME}
          ${NFSU_VPK_LAUNCHER_FILES}
          ${NFSU_VPK_VIS}
          -s "${NFSU_SFO}" -b "${NFSU_VPK_EBOOT}" "${NFSU_VPK}"
  DEPENDS "${NFSU_SFO}" "${NFSU_SELF}" "${NFSU_LAUNCH_SELF}" "${NFSU_TEMPLATE}" "${NFSU_ART_DIR}/icon0.png"
          "${NFSU_ART_DIR}/livearea/contents/bg.png" "${NFSU_ART_DIR}/livearea/contents/startup.png" ${NFSU_VPK_PIC0_DEPENDS}
          "${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/mods.png" ${NFSU_VPK_HELPER_DEPENDS}
          "${CMAKE_SOURCE_DIR}/src/ug2/online_set.txt"
          ${NFSU_VIS_TABLES}
  COMMENT "Building NFSU2VITA.vpk"
  VERBATIM)
add_custom_target(NFSU2VITA.vpk-vpk ALL DEPENDS "${NFSU_VPK}")
add_dependencies(NFSU2VITA.vpk-vpk NFSU2VITA.self-self NFSU2LAUNCH.self-self)
if(NFSU_UPDATER_BUILT)
  add_dependencies(NFSU2VITA.vpk-vpk NFSU2UPDT.self-self)
endif()
