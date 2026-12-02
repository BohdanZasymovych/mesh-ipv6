# Adds the shared code to the app. Included from an app's CMakeLists.txt.

target_include_directories(app PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/autostart.c)
target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/led.c)
target_sources_ifdef(CONFIG_MESH_LOW_POWER app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/low_power.c)
target_sources_ifdef(CONFIG_MESH_UPDATE app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/update.c)
