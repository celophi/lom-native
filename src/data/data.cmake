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
    add_library(lom_data STATIC
        "${CMAKE_CURRENT_LIST_DIR}/scene_file.c"
        "${CMAKE_CURRENT_LIST_DIR}/event_script.c"
        "${CMAKE_CURRENT_LIST_DIR}/scene_facts.c"
        "${LOM_EVENT_OPCODES_INC}")
    target_compile_features(lom_data PUBLIC c_std_11)
    target_include_directories(lom_data PUBLIC "${CMAKE_CURRENT_LIST_DIR}" PRIVATE "${LOM_EVENT_OPCODES_DIR}")
endif()
