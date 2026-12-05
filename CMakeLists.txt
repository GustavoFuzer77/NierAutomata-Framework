cmake_minimum_required(VERSION 3.28)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "In-tree builds are not supported. Use: cmake -B build")
endif()

project(NierFramework LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "NierFramework is x64 only (use -A x64).")
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(NIERFW_WITH_TRITON "Build Triton-backed analysis (AnchorResolver extras + tools/nierfw-analyze)" OFF)
option(NIERFW_DEPLOY "Copy dinput8.dll + nierframework/ into NIERFW_GAME_DIR after build" ON)
set(NIERFW_GAME_DIR "C:/Program Files (x86)/Steam/steamapps/common/NieRAutomata"
    CACHE PATH "NieR:Automata install folder (deploy target)")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT everywhere (incl. FetchContent deps) so the DLL has no runtime redist requirement.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/MP> $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

include(cmake/Dependencies.cmake)

# Native plugins of mods under development (gitignored mods/<mod>/, each its own repo): a mod with a CMakeLists.txt is
# built with the framework. It lists its plugin DLL targets with
#     set_property(GLOBAL APPEND PROPERTY NIERFW_MOD_PLUGINS <target>)
# and nierfw-deploy copies them to the game's nierframework/plugins/. Before src/ so the deploy target sees them.
file(GLOB _nierfw_mod_lists "${CMAKE_SOURCE_DIR}/mods/*/CMakeLists.txt")
foreach(_list IN LISTS _nierfw_mod_lists)
    get_filename_component(_dir "${_list}" DIRECTORY)
    get_filename_component(_name "${_dir}" NAME)
    add_subdirectory("${_dir}" "mods/${_name}")
endforeach()

add_subdirectory(src)
add_subdirectory(examples/example_plugin)

add_subdirectory(tools/nierfw-analyze)
add_subdirectory(tools/tests)

# Loader smoke test (runs dinput8.dll outside the game). Not deployed.
add_executable(nierfw-smoketest tools/smoketest/main.cpp)
target_link_libraries(nierfw-smoketest PRIVATE d3d11 dxgi)
set_target_properties(nierfw-smoketest PROPERTIES FOLDER tools)

# Editor support: clangd config with our include paths (gitignored).
configure_file(cmake/clangd.in ${CMAKE_SOURCE_DIR}/.clangd @ONLY)

# Smoke-test plugin that crashes on purpose (never deployed to the game).
add_library(nierfw-crash-plugin SHARED tools/smoketest/crash_plugin/CrashPlugin.cpp)
target_include_directories(nierfw-crash-plugin PRIVATE ${CMAKE_SOURCE_DIR}/include)
set_target_properties(nierfw-crash-plugin PROPERTIES FOLDER tools OUTPUT_NAME crash_plugin)
