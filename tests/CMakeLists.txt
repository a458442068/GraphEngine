function(graph_engine_add_test target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE Catch2::Catch2WithMain ${ARGN})
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME ${target} COMMAND ${target})
endfunction()

graph_engine_add_test(graph_engine_core_tests core_tests.cpp graph_engine_core)
graph_engine_add_test(graph_engine_render_tests render_graph_tests.cpp graph_engine_core)
graph_engine_add_test(graph_engine_asset_shader_tests asset_shader_tests.cpp graph_engine_core)
graph_engine_add_test(graph_engine_dependency_tests dependency_tests.cpp
    graph_engine_json graph_engine_image)
graph_engine_add_test(graph_engine_editor_model_tests editor_model_tests.cpp graph_engine_editor_model)

if(TARGET graph_engine_async)
    graph_engine_add_test(graph_engine_async_tests async_tests.cpp graph_engine_async)
    graph_engine_add_test(graph_engine_hot_reload_tests hot_reload_tests.cpp graph_engine_hot_reload)
endif()

if(TARGET graph_engine_gltf)
    graph_engine_add_test(graph_engine_gltf_tests gltf_tests.cpp graph_engine_gltf)
    target_compile_definitions(graph_engine_gltf_tests PRIVATE
        GRAPH_ENGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
endif()

if(TARGET graph_engine_slang)
    graph_engine_add_test(graph_engine_slang_tests slang_tests.cpp graph_engine_slang)
endif()

if(TARGET graph_engine_production_reload)
    graph_engine_add_test(graph_engine_production_reload_tests production_reload_tests.cpp
        graph_engine_production_reload graph_engine_editor_model)
endif()

if(TARGET graph_engine_vulkan)
    graph_engine_add_test(graph_engine_platform_tests platform_tests.cpp graph_engine_vulkan)
endif()
