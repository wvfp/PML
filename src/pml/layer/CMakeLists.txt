# blend_mode_skia.cpp unconditionally includes Skia headers and is only used
# by the Skia backend. Exclude it when Skia is disabled so core/library-only
# builds (e.g. sanitizer builds) remain possible.
set(PML_LAYER_SOURCES
    blend_mode.cpp
    layer.cpp
    composition.cpp
    compositor.cpp
    spritesheet.cpp
    aseprite_writer.cpp
    layer_builtins.cpp
)
if(PML_BUILD_SKIA)
    list(APPEND PML_LAYER_SOURCES blend_mode_skia.cpp)
endif()

add_library(pml_layer STATIC ${PML_LAYER_SOURCES})

target_include_directories(pml_layer PUBLIC
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(pml_layer PUBLIC
    pml_core
    pml_graphics
    pml_backend
    pml_filter
    nlohmann_json::nlohmann_json
)
