# Offline anchor validator. The kananlib path is always built; Triton-backed analysis is added
# only with NIERFW_WITH_TRITON=ON.
add_executable(nierfw-analyze
    main.cpp
    ${CMAKE_SOURCE_DIR}/src/core/AnchorResolver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Addresses.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Memory.cpp
    ${CMAKE_SOURCE_DIR}/src/core/ScriptFunctionTable.cpp
    ${CMAKE_SOURCE_DIR}/src/sdk/MemoryPools.cpp
    ${CMAKE_SOURCE_DIR}/src/sdk/Rtti.cpp
)
target_include_directories(nierfw-analyze PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(nierfw-analyze PRIVATE kananlib spdlog::spdlog)
target_compile_definitions(nierfw-analyze PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(nierfw-analyze PRIVATE /EHa /W4 /permissive- /external:anglebrackets /external:W0)
set_target_properties(nierfw-analyze PROPERTIES FOLDER tools)

if(NIERFW_WITH_TRITON)
    # TODO: find_package(triton) + Triton-based emulation/taint strategies.
    message(FATAL_ERROR "NIERFW_WITH_TRITON is not implemented yet")
endif()
