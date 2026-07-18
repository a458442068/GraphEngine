cmake_minimum_required(VERSION 3.25)
cmake_policy(SET CMP0167 NEW)
project(GraphEngine VERSION 0.2.0 LANGUAGES CXX)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.1)
    message(FATAL_ERROR "GraphEngine requires GCC 16.1 or newer with C++26 reflection")
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_FLAGS "-std=c++2c -freflection")
check_cxx_source_compiles([[#include <meta>
#if __cpp_impl_reflection < 202603L
#error unsupported reflection revision
#endif
struct probe { int value; };
static_assert([] consteval {
  return std::meta::nonstatic_data_members_of(
    ^^probe, std::meta::access_context::unchecked()).size() == 1;
}());
int main() {}]] GRAPH_ENGINE_HAS_REFLECTION)
unset(CMAKE_REQUIRED_FLAGS)
if(NOT GRAPH_ENGINE_HAS_REFLECTION)
    message(FATAL_ERROR "GCC reflection support is required (-freflection, <meta> revision 202603)")
endif()

option(GRAPH_ENGINE_BUILD_TESTS "Build GraphEngine tests" ON)
option(GRAPH_ENGINE_BUILD_RUNTIME "Build Vulkan/SDL/stdexec runtime" OFF)
option(GRAPH_ENGINE_BUILD_GPU_TOOLS "Build available Vulkan and Slang integrations" ON)

if(GRAPH_ENGINE_BUILD_TESTS)
    enable_testing()
endif()

set(BUILD_TESTING OFF CACHE BOOL "Disable dependency test suites" FORCE)

set(BOOST_INCLUDE_LIBRARIES graph CACHE STRING "" FORCE)
add_subdirectory(third_party/boost EXCLUDE_FROM_ALL)

set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/zstd/build/cmake EXCLUDE_FROM_ALL)

set(YYJSON_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YYJSON_BUILD_MISC OFF CACHE BOOL "" FORCE)
set(YYJSON_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/yyjson EXCLUDE_FROM_ALL)

set(VMA_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/VulkanMemoryAllocator EXCLUDE_FROM_ALL)

if(GRAPH_ENGINE_BUILD_TESTS)
    set(CATCH_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/Catch2 EXCLUDE_FROM_ALL)
endif()

add_library(graph_engine_core INTERFACE)
target_include_directories(graph_engine_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(graph_engine_core INTERFACE -freflection
    -Wno-deprecated-variadic-comma-omission)

target_link_libraries(graph_engine_core INTERFACE Boost::headers Boost::graph libzstd_static)
target_compile_definitions(graph_engine_core INTERFACE GRAPH_ENGINE_HAS_ZSTD=1)

add_library(graph_engine_json INTERFACE)
target_link_libraries(graph_engine_json INTERFACE graph_engine_core yyjson)

add_library(graph_engine_image STATIC src/asset/image_decoder.cpp)
target_link_libraries(graph_engine_image PUBLIC graph_engine_core)
target_include_directories(graph_engine_image PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
target_compile_options(graph_engine_image PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_library(graph_engine_editor_model STATIC src/editor/snapshot.cpp)
target_link_libraries(graph_engine_editor_model PUBLIC graph_engine_core)
target_include_directories(graph_engine_editor_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(graph_engine_editor_model PRIVATE -Wall -Wextra -Wpedantic -Werror)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stdexec/include/stdexec/execution.hpp")
    find_package(Threads REQUIRED)
    add_library(graph_engine_async INTERFACE)
    target_link_libraries(graph_engine_async INTERFACE graph_engine_core Threads::Threads)
    target_include_directories(graph_engine_async SYSTEM INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stdexec/include)
    add_library(graph_engine_hot_reload STATIC src/asset/hot_reload.cpp)
    target_link_libraries(graph_engine_hot_reload PUBLIC graph_engine_async)
    target_include_directories(graph_engine_hot_reload PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(graph_engine_hot_reload PRIVATE -Wall -Wextra -Wpedantic -Werror)
else()
    message(WARNING "stdexec submodule is missing; async targets are disabled")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simdjson/CMakeLists.txt")
    set(SIMDJSON_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/simdjson EXCLUDE_FROM_ALL)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fastgltf/CMakeLists.txt" AND TARGET simdjson::simdjson)
    set(FASTGLTF_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(FASTGLTF_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(FASTGLTF_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/fastgltf EXCLUDE_FROM_ALL)
    add_library(graph_engine_gltf STATIC src/asset/gltf_importer.cpp)
    target_link_libraries(graph_engine_gltf PUBLIC graph_engine_core graph_engine_image fastgltf::fastgltf)
    target_include_directories(graph_engine_gltf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(graph_engine_gltf PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(GRAPH_ENGINE_BUILD_GPU_TOOLS)
    find_package(Vulkan 1.4 REQUIRED)
    add_library(graph_engine_vulkan STATIC
        src/platform/vulkan_context.cpp
        src/platform/vma_allocator.cpp
        src/platform/vulkan_descriptors.cpp
        src/platform/vulkan_barriers.cpp
        src/platform/vulkan_pipeline.cpp
        src/platform/vulkan_pipeline_layout.cpp
        src/platform/vulkan_timeline.cpp
        src/platform/vulkan_upload.cpp)
    target_link_libraries(graph_engine_vulkan PUBLIC graph_engine_core graph_engine_async Vulkan::Vulkan
        GPUOpen::VulkanMemoryAllocator)
    target_include_directories(graph_engine_vulkan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(graph_engine_vulkan PRIVATE -Wall -Wextra -Wpedantic -Werror
        -Wno-unused-parameter -Wno-unused-variable -Wno-missing-field-initializers)
    add_executable(graph_engine_vulkan_probe examples/vulkan_probe.cpp)
    target_link_libraries(graph_engine_vulkan_probe PRIVATE graph_engine_vulkan)
    add_executable(graph_engine_vulkan_upload_smoke examples/vulkan_upload_smoke.cpp)
    target_link_libraries(graph_engine_vulkan_upload_smoke PRIVATE graph_engine_vulkan graph_engine_slang)

    set(SLANG_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_GFX OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANG_RHI OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGD OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGC OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGI OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGRT OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_REPLAYER OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_DXIL OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANG_GLSLANG OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_CUDA OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_OPTIX OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_AFTERMATH OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_PCH OFF CACHE BOOL "" FORCE)
    set(SLANG_LIB_TYPE STATIC CACHE STRING "" FORCE)
    add_subdirectory(third_party/slang EXCLUDE_FROM_ALL)
    if(TARGET slang)
        add_library(graph_engine_slang STATIC src/shader/slang_compiler.cpp)
        target_link_libraries(graph_engine_slang PUBLIC graph_engine_core slang)
        target_include_directories(graph_engine_slang PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_compile_options(graph_engine_slang PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(TARGET graph_engine_hot_reload)
            add_library(graph_engine_production_reload STATIC src/asset/production_reload.cpp)
            target_link_libraries(graph_engine_production_reload PUBLIC
                graph_engine_hot_reload graph_engine_slang)
            target_include_directories(graph_engine_production_reload PUBLIC
                ${CMAKE_CURRENT_SOURCE_DIR}/include)
            target_compile_options(graph_engine_production_reload PRIVATE
                -Wall -Wextra -Wpedantic -Werror)
        endif()
    else()
        message(FATAL_ERROR "Slang submodule did not define the slang target")
    endif()
endif()

if(GRAPH_ENGINE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(GRAPH_ENGINE_BUILD_RUNTIME)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stdexec/include/stdexec/execution.hpp")
        message(FATAL_ERROR "Missing stdexec submodule; run scripts/bootstrap_submodules.sh")
    endif()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL/CMakeLists.txt" OR
       NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui/imgui.cpp")
        message(FATAL_ERROR "Missing SDL3 or Dear ImGui submodule")
    endif()
    find_package(Vulkan 1.4 REQUIRED)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/SDL EXCLUDE_FROM_ALL)

    add_library(graph_engine_imgui STATIC
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_demo.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
        third_party/imgui/backends/imgui_impl_sdl3.cpp
        third_party/imgui/backends/imgui_impl_vulkan.cpp)
    target_include_directories(graph_engine_imgui PUBLIC
        third_party/imgui third_party/imgui/backends)
    target_link_libraries(graph_engine_imgui PUBLIC SDL3::SDL3 Vulkan::Vulkan)

    add_executable(graph_engine_editor
        src/editor/editor_main.cpp
        src/editor/panels.cpp)
    target_link_libraries(graph_engine_editor PRIVATE graph_engine_core graph_engine_async
        graph_engine_hot_reload graph_engine_imgui SDL3::SDL3 Vulkan::Vulkan)
    target_link_libraries(graph_engine_editor PRIVATE graph_engine_editor_model)
    target_include_directories(graph_engine_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        find_library(CLANG_RT_OSX NAMES clang_rt.osx
            PATHS /Library/Developer/CommandLineTools/usr/lib/clang/17/lib/darwin
                  /Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/lib/clang/17/lib/darwin
            NO_DEFAULT_PATH)
        if(NOT CLANG_RT_OSX)
            message(FATAL_ERROR "Apple compiler-rt is required to link SDL Objective-C objects with GCC")
        endif()
        target_link_libraries(graph_engine_editor PRIVATE ${CLANG_RT_OSX})
    endif()
endif()
