include(src/mods/manifest.cmake)
include(src/data/data.cmake)

add_library(lom_mods STATIC src/mods/mods.cpp src/mods/mod_scripts.cpp src/mods/mod_edits.cpp src/mods/api/scenes_api.cpp
    src/mods/api/game_data.cpp src/mods/api/overlay_api.cpp src/mods/api/items_api.cpp src/mods/api/lands_api.cpp src/mods/api/text_api.cpp
    src/mods/text_check.cpp src/mods/text_export.cpp)
target_include_directories(lom_mods PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
include(src/ui/notices.cmake)
target_link_libraries(lom_mods PUBLIC lom_mod_manifest lom_notices lom_lua lom_common lom_data)
