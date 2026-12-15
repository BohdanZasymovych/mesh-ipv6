# Adds the shared code to the app. Included from an app's CMakeLists.txt.

target_include_directories(app PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/autostart.c)
target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/led.c)
target_sources_ifdef(CONFIG_MESH_LOW_POWER app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/low_power.c)
target_sources_ifdef(CONFIG_MESH_UPDATE app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/update.c)

# `fwinfo` shell command; the git version and build time are taken when CMake runs (scripts/build.sh always rebuilds from scratch)
if(CONFIG_SHELL)
  execute_process(
    COMMAND git -C ${CMAKE_CURRENT_LIST_DIR} describe --always --dirty --abbrev=7
    OUTPUT_VARIABLE MESH_GIT_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT MESH_GIT_VERSION)
    set(MESH_GIT_VERSION "unknown")
  endif()
  # Local time with its UTC offset, e.g. 2026-12-09 14:30:00 +0200 (__DATE__/__TIME__ have no time zone)
  string(TIMESTAMP MESH_BUILD_TIME "%Y-%m-%d %H:%M:%S %z")
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fwinfo.c)
  target_compile_definitions(app PRIVATE MESH_GIT_VERSION="${MESH_GIT_VERSION}" MESH_BUILD_TIME="${MESH_BUILD_TIME}")
endif()
