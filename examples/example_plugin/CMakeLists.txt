# Example native plugin using the public C API (include/nierframework/API.h).
add_library(example_plugin SHARED Plugin.cpp)
target_include_directories(example_plugin PRIVATE ${CMAKE_SOURCE_DIR}/include)
# Same Dear ImGui as the framework; the context/allocators are shared at runtime.
target_link_libraries(example_plugin PRIVATE imgui)
set_target_properties(example_plugin PROPERTIES FOLDER examples)
