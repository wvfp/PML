# PML API — PMLRuntime facade (task 30)
# texture_cache.cpp implements a cache of SkImages and needs Skia headers.
# It is compiled into pml_backend_skia when Skia is enabled; with Skia OFF
# the (unused) TextureCache has no implementation and PMLContext only holds
# an (never-created) unique_ptr to the incomplete type.
set(PML_API_SOURCES
    api.cpp
    context.cpp
    editor_protocol.cpp
)
add_library(pml_api ${PML_API_SOURCES})

target_include_directories(pml_api PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..    # src/pml/ — for internal cross-module includes
    ${CMAKE_CURRENT_SOURCE_DIR}/../.. # src/ — for #include "pml/api/api.h" style paths
)

target_link_libraries(pml_api PUBLIC
    pml_core           # types.h, error.h — exposed in public header
)

target_link_libraries(pml_api PRIVATE
    pml_frontend       # Lexer, Parser, Expander
    pml_evaluator      # evaluate(), Environment, BuiltinProcedure
    pml_graphics       # render, canvas, objects
    pml_graphics3d     # 3D primitives, camera, transforms
    pml_backend        # BackendRegistry (indirect via graphics)
    pml_layer          # Layer, Composition, compositor builtins
    pml_filter         # ImageFilter constructors and builtins
    pml_asset          # AssetCache for image loading
    pml_sprites        # StyleRegistry, PaletteManager
    pml_animation      # Timeline, easing
    pml_skeleton       # SkeletonTemplate, SkeletonInstance, IK
    pml_module         # ModuleLoader, Module
)

# texture_cache.cpp needs Skia headers.
if(PML_USE_SKIA AND TARGET skia_headers)
    target_link_libraries(pml_api PRIVATE skia_headers)
endif()
