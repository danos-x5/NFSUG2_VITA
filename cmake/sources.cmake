# Hand-written runtime sources. The generated game code is globbed separately.

# Direct3D frame model and texture layouts (platform neutral).
set(NFSU_RENDER_SOURCES
  src/platform/overlay.cpp
  src/platform/render.cpp
  src/platform/render_plan.cpp
  src/platform/smoke.cpp
  src/platform/trails.cpp
  src/platform/texmem.cpp
  src/platform/texture.cpp
)
# Direct3D 9 and D3DX layer.
set(NFSU_D3D9_SOURCES
  src/lib/winapi/d3d9.cpp
  src/lib/winapi/d3d9_device.cpp
  src/lib/winapi/d3d9_native.cpp
  src/lib/winapi/d3d9_record.cpp
  src/lib/winapi/d3d9_resources.cpp
  src/lib/winapi/d3d9_state.cpp
  src/lib/winapi/d3dx9.cpp
)

set(NFSU_PLATFORM_SOURCES
  ${NFSU_RENDER_SOURCES}
  src/platform/cfgfile.cpp
  src/platform/config.cpp
  src/platform/cores.cpp
  src/platform/filesystem.cpp
  src/platform/jobs.cpp
  src/platform/ime.cpp
  src/platform/imetext.cpp
  src/platform/log.cpp
  src/platform/memfuncs.cpp
  src/platform/mp3dec.cpp
  src/platform/mp4.cpp
  src/platform/limiter.cpp
  src/platform/perf.cpp
  src/platform/sampler.cpp
  src/platform/settings.cpp
  src/platform/stall.cpp
  src/platform/time.cpp
  src/platform/video.cpp
  src/platform/sha256.cpp
  src/platform/sync.cpp
  src/platform/textfile.cpp
  src/platform/msgqueue.cpp
  src/platform/netbackend.cpp
  src/platform/mmx_selftest.cpp
  src/platform/fpu_selftest.cpp
  src/platform/gxm/gxm_device.cpp
  src/platform/gxm/gpu_heap.cpp
  src/platform/gxm/gxm_render.cpp
)

set(NFSU_LIB_SOURCES
  src/lib/audio.cpp
  src/lib/controls.cpp
  src/lib/cpu.cpp
  src/lib/event.cpp
  src/lib/file.cpp
  src/lib/fpucontrol.cpp
  src/lib/gamepad.cpp
  src/lib/gamethreads.cpp
  src/lib/heap.cpp
  src/lib/jump.cpp
  src/lib/library.cpp
  src/lib/memlog.cpp
  src/lib/mutex.cpp
  src/lib/palette.cpp
  src/lib/registry.cpp
  src/lib/renderer.cpp
  src/lib/surface.cpp
  src/lib/thread.cpp
  src/lib/timer.cpp
  src/lib/winapp.cpp
  src/lib/window.cpp
)

set(NFSU_WINAPI_SOURCES
  ${NFSU_D3D9_SOURCES}
  src/lib/winapi/advapi32.cpp
  src/lib/winapi/com.cpp
  src/lib/winapi/ddraw.cpp
  src/lib/winapi/dinput.cpp
  src/lib/winapi/dinput8.cpp
  src/lib/winapi/dsound.cpp
  src/lib/winapi/gdi32.cpp
  src/lib/winapi/iforce2.cpp
  src/lib/winapi/imports.cpp
  src/lib/winapi/kernel32.cpp
  src/lib/winapi/netapi32.cpp
  src/lib/winapi/ole32.cpp
  src/lib/winapi/shell32.cpp
  src/lib/winapi/shfolder.cpp
  src/lib/winapi/support.cpp
  src/lib/winapi/tapi32.cpp
  src/lib/winapi/user32.cpp
  src/lib/winapi/waitprobe.cpp
  src/lib/winapi/winmm.cpp
  src/lib/winapi/ws2_32.cpp
  src/lib/winapi/netshare.cpp
  src/lib/winapi/ddraw/idirectdraw2.cpp
  src/lib/winapi/ddraw/idirectdrawpalette.cpp
  src/lib/winapi/ddraw/idirectdrawsurface.cpp
  src/lib/winapi/dinput/idirectinput2.cpp
  src/lib/winapi/dinput/idirectinput8.cpp
  src/lib/winapi/dinput/idirectinputdevice.cpp
  src/lib/winapi/dsound/idirectsound.cpp
  src/lib/winapi/dsound/idirectsound3dlistener.cpp
  src/lib/winapi/dsound/idirectsoundbuffer.cpp
)

# The online set (src/ug2/online_set.txt) as a C string for src/ug2/online_set.cpp, in the game and the launcher.
get_filename_component(NFSU_ONLINE_SET_DIR "${CMAKE_CURRENT_LIST_DIR}/../src/ug2" ABSOLUTE)
file(READ "${NFSU_ONLINE_SET_DIR}/online_set.txt" NFSU_ONLINE_SET_TEXT)
configure_file("${NFSU_ONLINE_SET_DIR}/online_set_text.h.in" "${CMAKE_BINARY_DIR}/generated/online/online_set_text.h"
               @ONLY NEWLINE_STYLE LF)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NFSU_ONLINE_SET_DIR}/online_set.txt")
include_directories("${CMAKE_BINARY_DIR}/generated/online")

# Port code that works with guest addresses of SPEED2.EXE (main.cpp is added by the executable).
file(GLOB NFSU_GAME_PORT_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}
     ${CMAKE_SOURCE_DIR}/src/ug2/*.cpp ${CMAKE_SOURCE_DIR}/src/ug2/native/*.cpp)
list(REMOVE_ITEM NFSU_GAME_PORT_SOURCES src/ug2/main.cpp src/ug2/online_identity.cpp src/ug2/online_identity_sys.cpp
     src/ug2/cloud_saves.cpp src/ug2/xyz_web.cpp)
# Cloud saves (src/cloud, src/ug2/cloud_saves.cpp) only with NFSU_XYZ_ACCOUNTS; their uploads where the game has TLS.
set(NFSU_CLOUD_UPLOAD_SOURCES "")
if(NFSU_XYZ_ACCOUNTS)
  list(APPEND NFSU_GAME_PORT_SOURCES src/cloud/folder.cpp src/ug2/cloud_saves.cpp src/ug2/xyz_web.cpp)
  set(NFSU_CLOUD_UPLOAD_SOURCES src/cloud/vault.cpp src/cloud/stream_http.cpp src/cloud/uploader.cpp)
endif()
# Online free roam (src/roam: th0mk's nfsu2-web core and game side, the nfsu2.xyz link and our hooks) with NFSU_ONLINE;
# without it only the hooks' stand-ins in roam_glue.cpp. The username and its key (online_identity) go with it.
set(NFSU_ROAM_SOURCES
  src/roam/roam_core.c
  src/roam/roam_game.c
  src/roam/net.cpp
  src/roam/vitanet.cpp
  src/roam/wsclient.cpp
  src/roam/xyzlink.cpp
  src/roam/xyzident.cpp
  src/platform/tls.cpp
  src/roam/menuapi.cpp
  src/roam/worlds.cpp
  src/roam/worldcounts.cpp
  src/roam/menulink.cpp
  src/roam/vlan.cpp
  src/roam/lobbypad.cpp
  src/roam/roam_glue.cpp
  src/roam/roam_plat_vita.cpp
  src/roam/carfiles.cpp
  src/roam/carwork.cpp
  src/roam/ridework.cpp
  src/roam/ridemerge.cpp
  src/roam/carunpack.cpp
  src/roam/cartex.cpp
  src/roam/paintwork.cpp
  src/roam/mp/mprace.c
  src/roam/mp/mpcredit.c
  src/roam/mp/mpvita.c
  src/roam/mp/mprules.c
  src/roam/tripcover.cpp
  src/roam/tripcoverpicture.cpp
  src/roam/tripcovertext.cpp
  src/roam/carsfx.c
  src/roam/drift.c
)
set_source_files_properties(${NFSU_ROAM_SOURCES} PROPERTIES COMPILE_DEFINITIONS "ROAM_HOST_VITA;ROAM_SMALL;ROAM_RACES")
# The fork's extras (free_roam_engine_sounds, free_roam_drift): other players' engines, nitrous and hydraulics; drift
# mode's HUD.
set_property(SOURCE src/roam/roam_game.c APPEND PROPERTY COMPILE_DEFINITIONS ROAM_VITA_SOUNDS ROAM_VITA_DRIFT)
set_property(SOURCE src/roam/carsfx.c APPEND PROPERTY COMPILE_DEFINITIONS CARSFX_VITA)
set_source_files_properties(src/roam/roam_core.c src/roam/roam_game.c src/roam/mp/mprace.c src/roam/mp/mpcredit.c
                            src/roam/mp/mpvita.c src/roam/mp/mprules.c src/roam/carsfx.c src/roam/drift.c PROPERTIES
                            COMPILE_OPTIONS "-std=gnu99;-Wno-unused-function;-Wno-unneeded-internal-declaration;-Wno-unused-parameter;-Wno-sign-compare;-Wno-missing-field-initializers")
# th0mk's race files include his headers by name: mprace.h and the rest from src/roam, cpu.h and game.h from mp/.
set_source_files_properties(src/roam/mp/mprace.c src/roam/mp/mpcredit.c src/roam/mp/mpvita.c src/roam/mp/mprules.c PROPERTIES
                            INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/src/roam)
if(NFSU_ONLINE)
  list(APPEND NFSU_GAME_PORT_SOURCES ${NFSU_ROAM_SOURCES} src/ug2/online_identity.cpp src/ug2/online_identity_sys.cpp
       src/updater/monocypher/monocypher.c src/updater/monocypher/monocypher-ed25519.c)
else()
  list(APPEND NFSU_GAME_PORT_SOURCES src/roam/roam_glue.cpp)
endif()
# PC mods (src/mods, a folder each; one without <folder>.def is code they share): setting.cpp and <mod>_settings.cpp
# are the game's too, the rest the launcher's; *_install.cpp and the folders below a mod's come with the mod downloads.
file(GLOB NFSU_MOD_SETTING_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}
     ${CMAKE_SOURCE_DIR}/src/mods/setting.cpp ${CMAKE_SOURCE_DIR}/src/mods/*/*_settings.cpp)
list(APPEND NFSU_GAME_PORT_SOURCES ${NFSU_MOD_SETTING_SOURCES})
file(GLOB NFSU_MOD_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}
     ${CMAKE_SOURCE_DIR}/src/mods/*.cpp ${CMAKE_SOURCE_DIR}/src/mods/*/*.cpp)
file(GLOB NFSU_MOD_INSTALL_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}
     ${CMAKE_SOURCE_DIR}/src/mods/*/*_install.cpp ${CMAKE_SOURCE_DIR}/src/mods/*/*/*.cpp)
list(REMOVE_ITEM NFSU_MOD_SOURCES ${NFSU_MOD_INSTALL_SOURCES})
if(DEV_TOOLS)
  file(GLOB NFSU_DEV_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src/dev/*.cpp)
  list(APPEND NFSU_GAME_PORT_SOURCES ${NFSU_DEV_SOURCES})
endif()

# Runtime sources that include headers generated from the game binary (ug2_layout.h).
set(NFSU_GENERATED_HEADER_SOURCES
  src/lib/memmap.cpp
)

# Runtime sources that build without the generated code (the CI runtime check).
set(NFSU_STANDALONE_SOURCES
  ${NFSU_PLATFORM_SOURCES}
  ${NFSU_LIB_SOURCES}
  ${NFSU_WINAPI_SOURCES}
  ${NFSU_GAME_PORT_SOURCES}
)

set(NFSU_RUNTIME_SOURCES
  ${NFSU_STANDALONE_SOURCES}
  ${NFSU_GENERATED_HEADER_SOURCES}
)
