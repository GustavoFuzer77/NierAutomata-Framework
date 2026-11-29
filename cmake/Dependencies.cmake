# Third-party dependencies. Everything lives in third_party/ as git submodules,
# except what upstream projects fetch themselves (bddisasm via kananlib, Zydis via safetyhook).

set(TP ${CMAKE_SOURCE_DIR}/third_party)

# --- spdlog (shared by us and kananlib) -------------------------------------
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_USE_STD_FORMAT OFF CACHE BOOL "" FORCE)
set(SPDLOG_WCHAR_FILENAMES ON CACHE BOOL "" FORCE) # non-ASCII game paths
add_subdirectory(${TP}/spdlog EXCLUDE_FROM_ALL)

# --- kananlib (+ bddisasm/bdshemu fetched by kananlib) -----------------------
# kananlib links spdlog::spdlog from the parent project; bddisasm comes from its own FetchContent.
set(KANANLIB_FETCH_BDDISASM ON CACHE BOOL "" FORCE)
set(KANANLIB_FETCH_SPDLOG OFF CACHE BOOL "" FORCE)
add_subdirectory(${TP}/kananlib EXCLUDE_FROM_ALL)

# --- safetyhook (+ Zydis fetched by safetyhook) ------------------------------
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
add_subdirectory(${TP}/safetyhook EXCLUDE_FROM_ALL)

# --- imgui (core + win32 + dx11 backends) ------------------------------------
add_library(imgui STATIC
    ${TP}/imgui/imgui.cpp
    ${TP}/imgui/imgui_demo.cpp
    ${TP}/imgui/imgui_draw.cpp
    ${TP}/imgui/imgui_tables.cpp
    ${TP}/imgui/imgui_widgets.cpp
    ${TP}/imgui/backends/imgui_impl_win32.cpp
    ${TP}/imgui/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/imgui/backends)
target_link_libraries(imgui PUBLIC d3d11 dxgi)

# --- Lua 5.4 (compiled from the official lua/lua repo sources) ---------------
set(LUA_SOURCES
    lapi.c lauxlib.c lbaselib.c lcode.c lcorolib.c lctype.c ldblib.c ldebug.c ldo.c ldump.c
    lfunc.c lgc.c linit.c liolib.c llex.c lmathlib.c lmem.c loadlib.c lobject.c lopcodes.c
    loslib.c lparser.c lstate.c lstring.c lstrlib.c ltable.c ltablib.c ltm.c lundump.c
    lutf8lib.c lvm.c lzio.c
)
list(TRANSFORM LUA_SOURCES PREPEND ${TP}/lua/)
add_library(lua STATIC ${LUA_SOURCES})
set_target_properties(lua PROPERTIES LINKER_LANGUAGE C)
target_include_directories(lua PUBLIC ${TP}/lua)

# --- sol2 (header-only) -------------------------------------------------------
add_library(sol2 INTERFACE)
target_include_directories(sol2 INTERFACE ${TP}/sol2/include)
target_link_libraries(sol2 INTERFACE lua)
target_compile_definitions(sol2 INTERFACE SOL_ALL_SAFETIES_ON=1 SOL_LUA_VERSION=504)

set_target_properties(imgui lua PROPERTIES FOLDER third_party)
