# NierFramework runtime: built as dinput8.dll (proxy loader).
file(GLOB_RECURSE NIERFW_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp
)

add_library(nierframework SHARED
    ${NIERFW_SOURCES}
    loader/dinput8.def
    ${CMAKE_SOURCE_DIR}/include/nierframework/API.h
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${NIERFW_SOURCES})

set_target_properties(nierframework PROPERTIES OUTPUT_NAME dinput8)

target_include_directories(nierframework PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(nierframework PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)

target_link_libraries(nierframework PRIVATE
    spdlog::spdlog
    kananlib
    safetyhook::safetyhook
    imgui
    lua
    sol2
)

if(MSVC)
    # /EHa so try/catch(...) and SEH interoperate when reading game memory.
    target_compile_options(nierframework PRIVATE /EHa /W4 /permissive- /bigobj /external:anglebrackets /external:W0)
endif()

# --- Deploy: copy the DLL and the nierframework/ data folder into the game dir ---
if(NIERFW_DEPLOY)
    # Runs on every build (not only when the DLL relinks) so edited scripts/plugins are deployed too.
    get_property(_mod_plugins GLOBAL PROPERTY NIERFW_MOD_PLUGINS)
    set(_plugin_files "$<TARGET_FILE:example_plugin>")
    foreach(_t IN LISTS _mod_plugins)
        string(APPEND _plugin_files "$<SEMICOLON>$<TARGET_FILE:${_t}>")
    endforeach()
    add_custom_target(nierfw-deploy ALL
        COMMAND ${CMAKE_COMMAND}
            -DDLL=$<TARGET_FILE:nierframework>
            -DSRC=${CMAKE_SOURCE_DIR}/data/nierframework
            "-DDST=${NIERFW_GAME_DIR}"
            -DMODS=${CMAKE_SOURCE_DIR}/mods
            "-DPLUGINS=${_plugin_files}"
            -P ${CMAKE_SOURCE_DIR}/cmake/Deploy.cmake
        COMMENT "Deploying NierFramework to ${NIERFW_GAME_DIR}"
        VERBATIM
    )
    add_dependencies(nierfw-deploy nierframework example_plugin ${_mod_plugins})
endif()
