add_library(pml_mcp STATIC
    mcp_server.cpp
)

target_include_directories(pml_mcp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..   # for pml/mcp/mcp_server.h → pml/api/api.h etc.
)

target_link_libraries(pml_mcp PUBLIC
    pml_project
    pml_core
    pml_frontend
    pml_evaluator
    pml_graphics
    pml_layer
    pml_sprites
    pml_animation
    pml_skeleton
    pml_module
    pml_api
    nlohmann_json::nlohmann_json
)

add_executable(pml-mcp
    main.cpp
)

target_link_libraries(pml-mcp PRIVATE pml_mcp)

# Force inclusion of backend static initializers (same as the CLI) so that
# render_sprite can negotiate a render backend inside the MCP process.
set(_pml_optional_backends
    pml_backend
    pml_backend_gif
    pml_backend_skia
)
set(_pml_present_backends "")
foreach(_b IN LISTS _pml_optional_backends)
    if(TARGET ${_b})
        list(APPEND _pml_present_backends ${_b})
    endif()
endforeach()
if(_pml_present_backends)
    target_link_libraries(pml_mcp PUBLIC ${_pml_present_backends})
    if(MSVC)
        foreach(_b IN LISTS _pml_present_backends)
            target_link_options(pml-mcp PRIVATE "/WHOLEARCHIVE:$<TARGET_FILE:${_b}>")
        endforeach()
    else()
        set(_wa_backend_files "")
        foreach(_b IN LISTS _pml_present_backends)
            list(APPEND _wa_backend_files "$<TARGET_FILE:${_b}>")
        endforeach()
        target_link_options(pml-mcp PRIVATE
            -Wl,--whole-archive ${_wa_backend_files} -Wl,--no-whole-archive)
    endif()
endif()

pml_copy_asan_runtime(pml-mcp)
install(TARGETS pml-mcp DESTINATION bin)
