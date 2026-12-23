enable_testing()

# ---- GTest test runner ------------------------------------------------------------------------------------------------------------─
add_executable(pml-tests
    stub.cpp
    test_lexer.cpp
    test_parser.cpp
    test_evaluator.cpp
    test_backend.cpp
    test_graphics.cpp
    test_skeleton.cpp
    test_api.cpp
    test_modules.cpp
    test_animation.cpp
    test_layer.cpp
    test_asset.cpp
    test_polygon_perturb.cpp
    test_stdlib_macros.cpp
    test_texture_pipeline.cpp
    test_shader_cache.cpp
    test_output_paths.cpp
    test_source_spans.cpp
    test_scene_json.cpp
    test_style_pack.cpp
    test_project.cpp
    test_rules.cpp
    pml_builtins_smoke.cpp
)

target_include_directories(pml-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-tests PRIVATE
    GTest::gtest
    GTest::gtest_main
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_graphics3d
    pml_backend
    pml_layer
    pml_filter
    pml_asset
    pml_sprites
    pml_animation
    pml_skeleton
    pml_module
    pml_project
)

# Pixel-level shader/blend-mode regression tests need the Skia backend.
# pml_backend_skia uses pml_backend_gif for animated GIF export.
# IMPORTANT: pml_api must come AFTER all backends since libpml_backend_skia.a
# (textured_draw.cpp.o) references TextureCache symbols from pml_api. GNU ld
# resolves static archives left-to-right, so the consumer must appear before
# the provider in the link line.
if(PML_USE_SKIA AND TARGET pml_backend_skia)
    target_link_libraries(pml-tests PRIVATE pml_backend_skia)
endif()
if(TARGET pml_backend_gif)
    target_sources(pml-tests PRIVATE test_gif.cpp)
    target_link_libraries(pml-tests PRIVATE pml_backend_gif)
endif()
if(TARGET pml_mcp)
    target_sources(pml-tests PRIVATE test_mcp.cpp)
    target_link_libraries(pml-tests PRIVATE pml_mcp)
endif()
target_link_libraries(pml-tests PRIVATE pml_api)
if(TARGET pml)
    target_sources(pml-tests PRIVATE test_cli.cpp)
    target_compile_definitions(pml-tests PRIVATE PML_CLI_EXE="$<TARGET_FILE:pml>")
    add_dependencies(pml-tests pml)
endif()

# ---- Minimal performance benchmark set (manual, not registered with CTest) ------
add_executable(pml-bench
    pml_bench.cpp
)

target_include_directories(pml-bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-bench PRIVATE
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_graphics3d
    pml_backend
    pml_layer
    pml_filter
    pml_asset
    pml_sprites
    pml_animation
    pml_skeleton
    pml_module
)
if(PML_USE_SKIA AND TARGET pml_backend_skia)
    target_link_libraries(pml-bench PRIVATE pml_backend_skia)
endif()
if(TARGET pml_backend_gif)
    target_link_libraries(pml-bench PRIVATE pml_backend_gif)
endif()
target_link_libraries(pml-bench PRIVATE pml_api)
if(TARGET pml_project)
    target_link_libraries(pml-bench PRIVATE pml_project)
    target_compile_definitions(pml-bench PRIVATE PML_BENCH_PROJECT)
endif()

# ---- Builtins smoke test (standalone, no GTest) ------------------------------------------------------------
add_executable(pml-builtins-smoke
    builtins_smoke.cpp
)

target_include_directories(pml-builtins-smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-builtins-smoke PRIVATE
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_graphics3d
    pml_backend
    pml_layer
    pml_asset
    pml_module
    pml_api
)

# ---- Layer unit tests (isolated from pml_sprites build issues) --------------------------------
add_executable(pml-layer-test
    test_layer.cpp
    test_layer_render.cpp
    test_spritesheet.cpp
)

target_include_directories(pml-layer-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-layer-test PRIVATE
    GTest::gtest
    GTest::gtest_main
    pml_core
    pml_graphics
    pml_backend
    pml_layer
    pml_filter
)

# ---- Filter unit tests ----------------------------------------------------------------------------------------------------------------
add_executable(pml-filter-test
    test_filter.cpp
)

target_include_directories(pml-filter-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-filter-test PRIVATE
    GTest::gtest
    GTest::gtest_main
    pml_core
    pml_graphics
    pml_backend
    pml_layer
    pml_filter
)

# ---- For-comp unit tests -------------------------------------------------------------------------------------------------------------
add_executable(pml-for-comp-test
    test_for_comp.cpp
)

target_include_directories(pml-for-comp-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-for-comp-test PRIVATE
    GTest::gtest
    GTest::gtest_main
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_graphics3d
    pml_backend
    pml_layer
    pml_filter
    pml_asset
    pml_sprites
    pml_animation
    pml_skeleton
    pml_module
    pml_api
)

# ---- Scene unit tests ----------------------------------------------------------------------------------------------------------------
add_executable(pml-scene-test
    test_scene.cpp
)

target_include_directories(pml-scene-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pml-scene-test PRIVATE
    GTest::gtest
    GTest::gtest_main
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_graphics3d
    pml_backend
    pml_layer
    pml_filter
    pml_sprites
    pml_animation
    pml_skeleton
    pml_module
    pml_api
)

# Register tests via CTest (runs from repo root so relative paths resolve correctly)
include(GoogleTest)
gtest_discover_tests(pml-tests         PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
gtest_discover_tests(pml-layer-test    PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
gtest_discover_tests(pml-filter-test   PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
gtest_discover_tests(pml-scene-test    PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
gtest_discover_tests(pml-for-comp-test PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Smoke test (standalone, no GTest discovery)
add_test(NAME pml-builtins-smoke COMMAND pml-builtins-smoke WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# MSVC's /fsanitize=address needs clang_rt.asan*_dynamic-x86_64.dll at runtime.
# Copy it next to every test executable: Windows searches the exe's own
# directory first, so this avoids relying on PATH (which CMake mangles due to
# ';' list semantics) and survives VS toolset updates.
if(MSVC AND CMAKE_CXX_FLAGS MATCHES "fsanitize=address")
    get_filename_component(_pml_msvc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(_asan_dll clang_rt.asan_dynamic-x86_64.dll clang_rt.asan_dbg_dynamic-x86_64.dll)
        if(EXISTS "${_pml_msvc_bin}/${_asan_dll}")
            foreach(_tgt pml-tests pml-layer-test pml-filter-test pml-scene-test pml-for-comp-test pml-builtins-smoke)
                add_custom_command(TARGET ${_tgt} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            "${_pml_msvc_bin}/${_asan_dll}" "$<TARGET_FILE_DIR:${_tgt}>"
                    VERBATIM)
            endforeach()
        endif()
    endforeach()
endif()
