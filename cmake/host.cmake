# macOS development build (NFSU_PLATFORM=host): the generated game code and the runtime with the host backend in
# src/host. A src/host/<name>.cpp replaces src/platform/<name>.cpp; the GXM device is replaced by src/host/gxm_*.

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Debug, RelWithDebInfo or Release" FORCE)
endif()

option(DEV_TOOLS "Compile the diagnostics in src/dev" ON)
include(cmake/sources.cmake)

option(NFSU_HOST_ASAN "Address and undefined-behaviour sanitizers" OFF)
set(NFSU_GAME_OPT "-O1" CACHE STRING "Optimisation level of the generated code")
set(NFSU_HOST_VERSION "host" CACHE STRING "Version the host game reports (a server with --online-min refuses \"host\")")
set(NFSU_GENERATED_DIR "${CMAKE_SOURCE_DIR}/src/ug2/generated" CACHE PATH "Generated game code (tools/recompiler)")

# Same floating-point rules as the Vita build, so both run the same arithmetic.
set(NFSU_HOST_FLAGS -ffp-contract=off -fno-math-errno -Wall -Wextra -ffile-prefix-map=${CMAKE_SOURCE_DIR}/=)
if(NFSU_HOST_ASAN)
  list(APPEND NFSU_HOST_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
# The host build is a development build: native functions stay switchable in the settings file.
set(NFSU_HOST_DEFINES NFSU_HOST=1 WITH_MMX NATIVE_FUNCTIONS=1 AUDIO_FAST_PATHS=1 RENDER_FAST_PATHS=1 DEV_SETTINGS)
if(DEV_TOOLS)
  list(APPEND NFSU_HOST_DEFINES DEV_TOOLS)
endif()
# Offload renderer producer core: 0 game thread, 1 render thread, 2 a worker (the host does not pin it); empty off.
set(NFSU_OFFLOAD_CORE "2" CACHE STRING "Offload renderer producer core: 0 inline, 1 render thread, 2 worker; empty off")
if(NOT NFSU_OFFLOAD_CORE STREQUAL "")
  if(NOT NFSU_OFFLOAD_CORE MATCHES "^[0-2]$")
    message(FATAL_ERROR "NFSU_OFFLOAD_CORE=${NFSU_OFFLOAD_CORE}: use 0, 1 or 2")
  endif()
  set(NFSU_OFFLOAD_DEFINES NFSU_OFFLOAD_CORE=${NFSU_OFFLOAD_CORE})
endif()
set(NFSU_INCLUDES ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/ug2 ${NFSU_GENERATED_DIR})

# Runtime: the platform-neutral sources, with host replacements by file name.
set(NFSU_HOST_RUNTIME_SOURCES ${NFSU_PLATFORM_SOURCES} ${NFSU_LIB_SOURCES} ${NFSU_WINAPI_SOURCES}
    ${NFSU_GENERATED_HEADER_SOURCES} ${NFSU_GAME_PORT_SOURCES})
list(FILTER NFSU_HOST_RUNTIME_SOURCES EXCLUDE REGEX "^src/platform/gxm/")
file(GLOB NFSU_HOST_BACKEND_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} src/host/*.cpp src/host/*.mm)
foreach(src ${NFSU_HOST_BACKEND_SOURCES})
  get_filename_component(name ${src} NAME_WE)
  list(REMOVE_ITEM NFSU_HOST_RUNTIME_SOURCES src/platform/${name}.cpp)
endforeach()

file(GLOB NFSU_GENERATED_SOURCES CONFIGURE_DEPENDS "${NFSU_GENERATED_DIR}/*.cpp")
if(NOT NFSU_GENERATED_SOURCES)
  message(FATAL_ERROR "${NFSU_GENERATED_DIR} is empty; run tools/recompiler/generate.py first.")
endif()
include(cmake/server_module.cmake)

add_library(ug2_game OBJECT ${NFSU_GENERATED_SOURCES} ${NFSU_SERVER_SOURCES})
target_compile_options(ug2_game PRIVATE ${NFSU_HOST_FLAGS} ${NFSU_GAME_OPT} -fno-slp-vectorize -w)
target_compile_definitions(ug2_game PRIVATE ${NFSU_HOST_DEFINES})
target_include_directories(ug2_game PRIVATE ${NFSU_INCLUDES})
# Method registration runs once.
set(NFSU_LIGHT_SOURCES ${NFSU_GENERATED_SOURCES} ${NFSU_SERVER_SOURCES})
list(FILTER NFSU_LIGHT_SOURCES INCLUDE REGEX "/ug2(srv)?\\.cpp$")
set_source_files_properties(${NFSU_LIGHT_SOURCES} PROPERTIES COMPILE_OPTIONS -O0)

add_library(ug2_runtime OBJECT ${NFSU_HOST_RUNTIME_SOURCES} ${NFSU_HOST_BACKEND_SOURCES} ${NFSU_SERVER_STUB_SOURCES})
target_compile_options(ug2_runtime PRIVATE ${NFSU_HOST_FLAGS} -O2 -g)
target_compile_definitions(ug2_runtime PRIVATE ${NFSU_HOST_DEFINES} ${NFSU_OFFLOAD_DEFINES} NFSU_VERSION="${NFSU_HOST_VERSION}")
target_include_directories(ug2_runtime PRIVATE ${NFSU_INCLUDES} ${NFSU_SERVER_STUB_INCLUDE})

# TLS for the nfsu2.xyz link (src/platform/tls.cpp): Mbed TLS built from a source tree, when there is one.
set(NFSU_HOST_MBEDTLS "${CMAKE_SOURCE_DIR}/build-mbedtls/mbedtls-3.6.2" CACHE PATH "Mbed TLS 3.6 source tree; empty: no TLS")
set(NFSU_HOST_TLS_LIBRARIES "")
if(NFSU_HOST_MBEDTLS AND EXISTS "${NFSU_HOST_MBEDTLS}/library/ssl_tls.c")
  file(GLOB NFSU_HOST_MBEDTLS_SOURCES "${NFSU_HOST_MBEDTLS}/library/*.c")
  add_library(nfsu_host_mbedtls STATIC ${NFSU_HOST_MBEDTLS_SOURCES})
  target_compile_options(nfsu_host_mbedtls PRIVATE -O2 -w)
  target_include_directories(nfsu_host_mbedtls PUBLIC "${NFSU_HOST_MBEDTLS}/include" PRIVATE "${NFSU_HOST_MBEDTLS}/library")
  set_property(SOURCE src/platform/tls.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_TLS)
  set_property(SOURCE src/platform/tls.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${NFSU_HOST_MBEDTLS}/include")
  set(NFSU_HOST_TLS_LIBRARIES nfsu_host_mbedtls)
  target_sources(ug2_runtime PRIVATE ${NFSU_CLOUD_UPLOAD_SOURCES})
  set_property(SOURCE src/cloud/vault.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${NFSU_HOST_MBEDTLS}/include")
  set_property(SOURCE src/ug2/cloud_saves.cpp APPEND PROPERTY COMPILE_DEFINITIONS NFSU_CLOUD_UPLOAD)
  message(STATUS "Free roam's TLS: Mbed TLS from ${NFSU_HOST_MBEDTLS}")
endif()

# Shadow compare of the native functions (native_shadow=on): the runtime only, so the game's objects are shared.
option(NFSU_NATIVE_SHADOW "Shadow compare of native functions (native_shadow=on)" OFF)
if(NFSU_NATIVE_SHADOW)
  target_compile_definitions(ug2_runtime PRIVATE NFSU_NATIVE_SHADOW)
endif()

add_executable(ug2host src/ug2/main.cpp $<TARGET_OBJECTS:ug2_game> $<TARGET_OBJECTS:ug2_runtime>)
target_compile_options(ug2host PRIVATE ${NFSU_HOST_FLAGS} -O2 -g)
target_compile_definitions(ug2host PRIVATE ${NFSU_HOST_DEFINES} ${NFSU_OFFLOAD_DEFINES} NFSU_VERSION="${NFSU_HOST_VERSION}")
target_include_directories(ug2host PRIVATE ${NFSU_INCLUDES})
find_package(Threads REQUIRED)
target_link_libraries(ug2host PRIVATE Threads::Threads z)
target_link_libraries(ug2host PRIVATE ${NFSU_HOST_TLS_LIBRARIES})
if(APPLE)
  target_link_libraries(ug2host PRIVATE "-framework CoreFoundation")
  # The guest game loop runs on the main thread: 8 times the Vita's 4 MB, as pf::Thread does.
  target_link_options(ug2host PRIVATE -Wl,-stack_size,0x2000000)
  # roam_game.c's weak carpaint_report has no definition in this build.
  target_link_options(ug2host PRIVATE -Wl,-U,_carpaint_report)
endif()

# Test of the guest file layer: ninja ug2filetest, then build-host/ug2filetest <scratch folder>.
add_executable(ug2filetest EXCLUDE_FROM_ALL tests/file_layer.cpp src/lib/file.cpp src/host/filesystem.cpp
               src/platform/config.cpp src/platform/settings.cpp src/platform/cfgfile.cpp src/platform/textfile.cpp
               src/host/log.cpp src/lib/mutex.cpp src/host/sync.cpp)
target_compile_options(ug2filetest PRIVATE ${NFSU_HOST_FLAGS} -O1 -g)
target_compile_definitions(ug2filetest PRIVATE ${NFSU_HOST_DEFINES})
target_include_directories(ug2filetest PRIVATE ${NFSU_INCLUDES})

# Test of guest block placement: ninja ug2memtest, then build-host/ug2memtest.
add_executable(ug2memtest EXCLUDE_FROM_ALL tests/memmap.cpp src/lib/memmap.cpp src/lib/mutex.cpp src/host/sync.cpp
               src/host/log.cpp)
target_compile_options(ug2memtest PRIVATE ${NFSU_HOST_FLAGS} -O1 -g)
target_compile_definitions(ug2memtest PRIVATE ${NFSU_HOST_DEFINES})
target_include_directories(ug2memtest PRIVATE ${NFSU_INCLUDES})

# Test of the native VP6 decoder: ninja ug2vp6test with -DNFSU_HOST_FFMPEG=<folder with include/ and lib/ of a minimal
# FFmpeg>, then build-host/ug2vp6test <file.vp6> <reference.yuv>.
set(NFSU_HOST_FFMPEG "" CACHE PATH "FFmpeg install folder for ug2vp6test")
if(NFSU_HOST_FFMPEG)
  add_executable(ug2vp6test EXCLUDE_FROM_ALL tests/vp6_native.cpp src/ug2/vp6native.cpp src/host/sync.cpp src/host/log.cpp)
  target_compile_options(ug2vp6test PRIVATE ${NFSU_HOST_FLAGS} -O2 -g)
  target_compile_definitions(ug2vp6test PRIVATE NFSU_VP6_NATIVE)
  target_include_directories(ug2vp6test PRIVATE ${NFSU_HOST_FFMPEG}/include ${CMAKE_SOURCE_DIR}/src/ug2
                             ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(ug2vp6test PRIVATE ${NFSU_HOST_FFMPEG}/lib/libavcodec.a ${NFSU_HOST_FFMPEG}/lib/libavutil.a)
endif()
