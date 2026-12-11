# Unit tests for game-independent code (no game, no D3D).
add_executable(nierfw-tests
    main.cpp
    ${CMAKE_SOURCE_DIR}/src/core/EventBus.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Memory.cpp
    ${CMAKE_SOURCE_DIR}/src/core/ScriptFunctionTable.cpp
    ${CMAKE_SOURCE_DIR}/src/core/AnchorResolver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/Addresses.cpp
    ${CMAKE_SOURCE_DIR}/src/sdk/MemoryPools.cpp
    ${CMAKE_SOURCE_DIR}/src/sdk/Rtti.cpp
    ${CMAKE_SOURCE_DIR}/src/sdk/ScriptSignature.cpp
)
target_include_directories(nierfw-tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(nierfw-tests PRIVATE kananlib spdlog::spdlog)
target_compile_definitions(nierfw-tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(nierfw-tests PRIVATE /EHa /W4 /permissive- /external:anglebrackets /external:W0)
set_target_properties(nierfw-tests PROPERTIES FOLDER tools)
