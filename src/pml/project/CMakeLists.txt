add_library(pml_project STATIC
    project.cpp
    builder.cpp
    rules.cpp
    baseline.cpp
    exporters.cpp
)

target_include_directories(pml_project PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_compile_definitions(pml_project PRIVATE
    PML_STDLIB_DIR="${CMAKE_SOURCE_DIR}/stdlib"
)

target_link_libraries(pml_project PUBLIC
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_backend
    pml_layer
    pml_sprites
    pml_animation
    pml_module
    pml_api
    nlohmann_json::nlohmann_json
)