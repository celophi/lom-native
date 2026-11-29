if(NOT TARGET lom_data)
    set(LOM_EVENT_OPCODES_SPEC "${CMAKE_CURRENT_LIST_DIR}/../../game/tools/data/scenes/event_opcodes.json")
    set(LOM_EVENT_OPCODES_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/generate_event_opcodes.py")
    set(LOM_EVENT_OPCODES_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/data")
    set(LOM_EVENT_OPCODES_INC "${LOM_EVENT_OPCODES_DIR}/event_opcodes.inc")
    file(MAKE_DIRECTORY "${LOM_EVENT_OPCODES_DIR}")
    add_custom_command(OUTPUT "${LOM_EVENT_OPCODES_INC}"
        COMMAND ${Python3_EXECUTABLE} "${LOM_EVENT_OPCODES_GENERATOR}" "${LOM_EVENT_OPCODES_SPEC}" "${LOM_EVENT_OPCODES_INC}"
        DEPENDS "${LOM_EVENT_OPCODES_SPEC}" "${LOM_EVENT_OPCODES_GENERATOR}"
        VERBATIM)
    set(LOM_MOD_TABLES_SPEC "${CMAKE_CURRENT_LIST_DIR}/../../game/tools/data/overlays/mod_tables.json")
    set(LOM_MOD_TABLES_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/generate_mod_tables.py")
    set(LOM_GAME_CONFIG "${CMAKE_CURRENT_LIST_DIR}/../../game/config")
    set(LOM_UNIT_LAYOUTS "${CMAKE_CURRENT_LIST_DIR}/../../tools/build")
    set(LOM_MOD_TABLES_INC "${LOM_EVENT_OPCODES_DIR}/mod_tables.inc")
    file(GLOB LOM_MOD_TABLES_INPUTS
        "${LOM_GAME_CONFIG}/*/symbols/field_symbol_addrs.txt" "${LOM_GAME_CONFIG}/*/symbols/wmap_symbol_addrs.txt"
        "${LOM_GAME_CONFIG}/*/symbols/cload_symbol_addrs.txt" "${LOM_GAME_CONFIG}/*/overlays/FIELD.BIN.yaml"
        "${LOM_GAME_CONFIG}/*/overlays/WMAP.BIN.yaml" "${LOM_GAME_CONFIG}/*/overlays/CLOAD.BIN.yaml"
        "${LOM_UNIT_LAYOUTS}/unit_globals_layout*.txt")
    add_custom_command(OUTPUT "${LOM_MOD_TABLES_INC}"
        COMMAND ${Python3_EXECUTABLE} "${LOM_MOD_TABLES_GENERATOR}" "${LOM_MOD_TABLES_SPEC}" "${LOM_GAME_CONFIG}" "${LOM_UNIT_LAYOUTS}" "${LOM_MOD_TABLES_INC}"
        DEPENDS "${LOM_MOD_TABLES_SPEC}" "${LOM_MOD_TABLES_GENERATOR}" ${LOM_MOD_TABLES_INPUTS}
        VERBATIM)
    set(LOM_SHIFT_JIS_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/../../tools/build/generate_shift_jis.py")
    set(LOM_SHIFT_JIS_INC "${LOM_EVENT_OPCODES_DIR}/shift_jis.inc")
    add_custom_command(OUTPUT "${LOM_SHIFT_JIS_INC}"
        COMMAND ${Python3_EXECUTABLE} "${LOM_SHIFT_JIS_GENERATOR}" "${LOM_SHIFT_JIS_INC}"
        DEPENDS "${LOM_SHIFT_JIS_GENERATOR}"
        VERBATIM)
    add_library(lom_data STATIC
        "${CMAKE_CURRENT_LIST_DIR}/scene_file.c"
        "${CMAKE_CURRENT_LIST_DIR}/event_script.c"
        "${CMAKE_CURRENT_LIST_DIR}/scene_facts.c"
        "${CMAKE_CURRENT_LIST_DIR}/scene_resources.c"
        "${CMAKE_CURRENT_LIST_DIR}/overlay_tables.c"
        "${CMAKE_CURRENT_LIST_DIR}/game_text.c"
        "${LOM_EVENT_OPCODES_INC}"
        "${LOM_MOD_TABLES_INC}"
        "${LOM_SHIFT_JIS_INC}")
    target_compile_features(lom_data PUBLIC c_std_11)
    target_include_directories(lom_data PUBLIC "${CMAKE_CURRENT_LIST_DIR}" PRIVATE "${LOM_EVENT_OPCODES_DIR}")
endif()
