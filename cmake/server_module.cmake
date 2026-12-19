# server.dll translated as a second guest module (tools/recompiler/games/ug2_server.py) into the generated folder's
# server/, or the stand-in (src/ug2/srvstub, runtime target only) when the game folder had none: LAN hosting then
# reports the game's own error. Only DEV_SETTINGS builds have it (free_roam_hosting is a Developer setting; Vita races
# host without it); a release build has neither, and LoadLibraryA("server") fails as before. The executable's generated
# sources keep their flags either way.
set(NFSU_SERVER_SOURCES "")
set(NFSU_SERVER_STUB_SOURCES "")
set(NFSU_SERVER_STUB_INCLUDE "")
if(NOT DEV_SETTINGS AND NOT NFSU_PLATFORM STREQUAL "host")
  message(STATUS "server.dll: not in a release build")
elseif(EXISTS "${NFSU_GENERATED_DIR}/server/ug2srv.cpp")
  file(GLOB NFSU_SERVER_SOURCES CONFIGURE_DEPENDS "${NFSU_GENERATED_DIR}/server/*.cpp")
  message(STATUS "server.dll: translated (${NFSU_GENERATED_DIR}/server)")
else()
  set(NFSU_SERVER_STUB_SOURCES ${CMAKE_SOURCE_DIR}/src/ug2/srvstub/server/ug2srv.cpp)
  set(NFSU_SERVER_STUB_INCLUDE ${CMAKE_SOURCE_DIR}/src/ug2/srvstub)
  message(STATUS "server.dll: not translated, the stand-in is built (LAN hosting not available)")
endif()
