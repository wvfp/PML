cmake_minimum_required(VERSION 3.28)
include(FetchContent)
include(CheckIncludeFileCXX)
find_package(PkgConfig QUIET)
project(pml-cpp
    VERSION 0.4.0
    DESCRIPTION "PML C++23 鈥?Lisp-style DSL for code-to-image generation"
    LANGUAGES C CXX
)

# 鈺愨晲鈺?C++23 standard 鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Suppress warnings inside third-party targets
if(MSVC)
    add_compile_options(/W0)  # honour each third-party's own warning policy

endif()

# 鈺愨晲鈺?Build options 鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲
option(PML_BUILD_TESTS     "Build unit tests"            ON)
option(PML_BUILD_CLI       "Build pml CLI"               ON)
option(PML_BUILD_MCP       "Build pml-mcp JSON-RPC server" ON)
option(PML_BUILD_GIF       "Build gif export backend"    ON)
option(PML_BUILD_SKIA      "Build skia render backend"   ON)
option(PML_BUILD_FREETYPE  "Vendor freetype (unused for now)" OFF)
# Allow fully offline configuration when third_party checkouts are present.
# When OFF, skip the unconditional poly2tri FetchContent (UV mapping only);
# pml_third_party() already prefers local checkouts and needs no network.
option(PML_FETCH_THIRD_PARTY "Fetch missing third-party deps over the network" ON)

# Copy the MSVC ASan runtime DLL next to a target so it can be launched
# directly (including child processes spawned by CLI integration tests).
function(pml_copy_asan_runtime target)
    if(NOT (MSVC AND CMAKE_CXX_FLAGS MATCHES "fsanitize=address"))
        return()
    endif()
    get_filename_component(_pml_msvc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(_asan_dll clang_rt.asan_dynamic-x86_64.dll clang_rt.asan_dbg_dynamic-x86_64.dll)
        if(EXISTS "${_pml_msvc_bin}/${_asan_dll}")
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_pml_msvc_bin}/${_asan_dll}" "$<TARGET_FILE_DIR:${target}>"
                VERBATIM)
        endif()
    endforeach()
endfunction()

# Skia: pre-built at $PML_SKIA_OUT, headers at $PML_SKIA_DIR/include
set(PML_SKIA_DIR  "" CACHE PATH "Skia source root (headers live at <PML_SKIA_DIR>/include)")
set(PML_SKIA_OUT  "" CACHE PATH "Skia pre-built output dir (must contain skia.lib/.a + skcms.lib/.a)")

# 鈺愨晲鈺?Third-party: prefer local checkout, fall back to git clone 鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺?include(FetchContent)

# poly2tri - CDT for UV texture mapping (built as a static library).
# jhasse/poly2tri keeps sources under <root>/poly2tri/ and ships a
# CMakeLists.txt at the root; detect via that CMakeLists rather than a
# hard-coded header path (which used to miss the nested layout and forced a
# needless network clone on every configure).
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/third_party/poly2tri/CMakeLists.txt")
    if(NOT PML_FETCH_THIRD_PARTY)
        message(FATAL_ERROR
            "third_party/poly2tri is missing and PML_FETCH_THIRD_PARTY=OFF. "
            "Clone jhasse/poly2tri into third_party/poly2tri or enable fetching.")
    endif()
    message(STATUS "pml: git clone poly2tri at pinned commit into third_party/poly2tri")
    FetchContent_Declare(poly2tri
        GIT_REPOSITORY https://github.com/jhasse/poly2tri.git
        GIT_TAG        bf2be13216445181452bf3937410973a6dbb122f
        SOURCE_DIR     "${CMAKE_SOURCE_DIR}/third_party/poly2tri"
    )
    FetchContent_MakeAvailable(poly2tri)
else()
    add_subdirectory("${CMAKE_SOURCE_DIR}/third_party/poly2tri"
                     "${CMAKE_BINARY_DIR}/_third_party/poly2tri" EXCLUDE_FROM_ALL)
endif()

# Helper: use local third_party/<name> if present, otherwise git-clone via
# FetchContent_Declare (HTTPS so it works without SSH keys / vcpkg).
function(pml_third_party NAME)
    set(options)
    set(oneValueArgs REPO TAG URL HASH)
    set(multiValueArgs)
    cmake_parse_arguments(PML_TP "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
    if(PML_TP_URL)
        # Tarball download — used for libraries whose canonical git host is
        # slow; the release tarball is hosted on a CDN-cached mirror instead.
        # URL downloads must carry a SHA256 HASH for reproducible verification.
        if(NOT PML_TP_HASH)
            message(FATAL_ERROR
                "pml_third_party(${NAME}): URL downloads require HASH (SHA256)")
        endif()
        set(_local "${CMAKE_SOURCE_DIR}/third_party/${NAME}")
        message(STATUS "pml: download ${PML_TP_URL} into third_party/${NAME}")
        FetchContent_Declare(
            ${NAME}
            URL          "${PML_TP_URL}"
            URL_HASH     SHA256=${PML_TP_HASH}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            SOURCE_DIR   "${_local}"
        )
        FetchContent_MakeAvailable(${NAME})
    elseif(PML_TP_REPO AND PML_TP_TAG)
        set(_local "${CMAKE_SOURCE_DIR}/third_party/${NAME}")
        if(EXISTS "${_local}/CMakeLists.txt")
            message(STATUS "pml: using local third_party/${NAME} at ${_local}")
            add_subdirectory("${_local}" "${CMAKE_BINARY_DIR}/_third_party/${NAME}" EXCLUDE_FROM_ALL)
        else()
            message(STATUS "pml: git clone ${PML_TP_REPO}@${PML_TP_TAG} into third_party/${NAME}")
            FetchContent_Declare(
                ${NAME}
                GIT_REPOSITORY "${PML_TP_REPO}"
                GIT_TAG        "${PML_TP_TAG}"
                SOURCE_DIR     "${_local}"
            )
            FetchContent_MakeAvailable(${NAME})
        endif()
    else()
        message(FATAL_ERROR "pml_third_party(${NAME}): need either URL or REPO+TAG")
    endif()
endfunction()

# Third-party dependency pins (full immutable commit SHAs; tags may move).
# URL-based pml_third_party(... URL ... HASH <sha256>) entries must provide HASH.
pml_third_party(json
    REPO https://github.com/nlohmann/json.git
    TAG  55f93686c01528224f448c19128836e7df245f72  # v3.12.0
)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install    OFF CACHE BOOL "" FORCE)
if(NOT TARGET nlohmann_json::nlohmann_json AND TARGET nlohmann_json)
    add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
endif()

# GoogleTest (in third_party/googletest/)
pml_third_party(googletest
    REPO https://github.com/google/googletest.git
    TAG  52eb8108c5bdec04579160ae17225d66034bd723  # v1.17.0
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK   OFF CACHE BOOL "" FORCE)
# googletest's CMakeLists exposes `gtest` / `gtest_main` (not GTest::gtest);
# add aliases so dependents can use the modern `GTest::gtest` form.
if(NOT TARGET GTest::gtest AND TARGET gtest)
    add_library(GTest::gtest      ALIAS gtest)
    add_library(GTest::gtest_main ALIAS gtest_main)
endif()

# libpng depends on zlib 鈥?vendor it too
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
pml_third_party(zlib
    REPO https://github.com/madler/zlib.git
    TAG  51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf  # v1.3.1
)
# zlib's CMakeLists creates `zlib` + `zlibstatic` but no ZLIB::ZLIB alias and
# no installed ZLIBConfig.cmake. libpng's CMakeLists then `find_package(ZLIB
# REQUIRED)`s 鈥?make it succeed by aliasing and pre-setting the cache vars
# BEFORE the libpng subdirectory is added below.
if(NOT TARGET ZLIB::ZLIB AND TARGET zlibstatic)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
    set(_zlib_bin_dir "${CMAKE_BINARY_DIR}/_third_party/zlib")
    if(WIN32)
        set(_zlib_lib "${_zlib_bin_dir}/zlibstatic.lib")
    else()
        set(_zlib_lib "${_zlib_bin_dir}/libzlibstatic.a")
    endif()
    set(ZLIB_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/zlib;${_zlib_bin_dir}" CACHE FILEPATH "zlib include dir" FORCE)
    set(ZLIB_LIBRARY     "${_zlib_lib}"    CACHE FILEPATH "zlib library"     FORCE)
    set(ZLIB_LIBRARY_DEBUG "${_zlib_lib}"  CACHE FILEPATH "zlib library dbg" FORCE)
    set(ZLIB_FOUND TRUE CACHE BOOL "" FORCE)
endif()

# libpng (in third_party/libpng/)
# Set libpng's options BEFORE adding its subdirectory 鈥?its install(EXPORT ...)
# at the end of the file needs these in the cache or it tries to export
# zlibstatic (which is built in-tree, not in any export set).
set(PNG_SHARED   OFF CACHE BOOL "" FORCE)
set(PNG_FRAMEWORK OFF CACHE BOOL "" FORCE)
set(PNG_STATIC   ON  CACHE BOOL "" FORCE)
set(PNG_TESTS    OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_EXPORT      ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_CONFIG_FILE ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL         ON CACHE BOOL "" FORCE)
pml_third_party(libpng
    REPO https://github.com/pnggroup/libpng.git
    TAG  3061454d980de7d53608f594194cfac722721d2a  # v1.6.58
)
# libpng's CMakeLists exposes `png_static` (not PNG::PNG); add an alias.
if(NOT TARGET PNG::PNG AND TARGET png_static)
    add_library(PNG::PNG ALIAS png_static)
endif()

# giflib 鈥?only required when PML_BUILD_GIF=ON.
# giflib 5.2.2 ships a Makefile but no CMakeLists.txt, so we use
# FetchContent_Populate to grab the source and define the target ourselves.
if(PML_BUILD_GIF)
    set(_giflib_src "${CMAKE_SOURCE_DIR}/third_party/giflib")
    if(NOT EXISTS "${_giflib_src}/gif_lib.h")
        message(STATUS "pml: git clone giflib 5.2.2 into third_party/giflib")
        FetchContent_Declare(giflib_populate
            GIT_REPOSITORY https://git.code.sf.net/p/giflib/code
            GIT_TAG        44241952659c5db27da3d9db85d910c2b6904216  # 5.2.2
            SOURCE_DIR     "${_giflib_src}"
        )
        FetchContent_MakeAvailable(giflib_populate)
    endif()
    if(EXISTS "${_giflib_src}/gif_lib.h" AND NOT TARGET GIF::GIF)
        add_library(GIF STATIC
            "${_giflib_src}/dgif_lib.c"
            "${_giflib_src}/egif_lib.c"
            "${_giflib_src}/gifalloc.c"
            "${_giflib_src}/gif_err.c"
            "${_giflib_src}/gif_font.c"
            "${_giflib_src}/gif_hash.c"
            "${_giflib_src}/quantize.c"
            "${_giflib_src}/openbsd-reallocarray.c"
        )
        target_include_directories(GIF PUBLIC "${_giflib_src}")
        # We always use giflib's bundled openbsd_reallocarray() 鈥?undefined
        # HAVE_REALLOCARRAY so the fallback in gif_lib_private.h kicks in.
        target_compile_options(GIF PRIVATE -UHAVE_REALLOCARRAY)
        # gif_font.c uses POSIX strtok_r 鈥?MSVC/Windows has strtok_s instead.
        # strtok_r signatures are identical to strtok_s, so a textual mapping
        # is safe. Also silence MSVC's "deprecated CRT function" noise which
        # giflib triggers with strcpy/strcat.
        target_compile_definitions(GIF PRIVATE
            "strtok_r=strtok_s"
            "_CRT_SECURE_NO_WARNINGS=1"
        )
        target_sources(GIF PRIVATE
            "${_giflib_src}/openbsd-reallocarray.c"
        )
        add_library(GIF::GIF ALIAS GIF)
    endif()
endif()

# freetype 鈥?vendored on demand
if(PML_BUILD_FREETYPE)
    pml_third_party(freetype
        REPO https://github.com/freetype/freetype.git
        TAG  0a0221a1347e2f1e07c395263540026e9a0aa7c7  # VER-2-14-3
    )
endif()

# 鈺愨晲鈺?Skia (pre-built, no compilation) 鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲
if(PML_BUILD_SKIA)
    if(NOT PML_SKIA_DIR OR NOT PML_SKIA_OUT)
        message(FATAL_ERROR
            "PML_BUILD_SKIA=ON requires PML_SKIA_DIR (skia source root) and "
            "PML_SKIA_OUT (compiled output containing skia.lib) to be set.")
    endif()
    if(NOT EXISTS "${PML_SKIA_DIR}/include")
        message(FATAL_ERROR "PML_SKIA_DIR=${PML_SKIA_DIR} has no include/ subdir")
    endif()
if(NOT EXISTS "${PML_SKIA_OUT}/skia.lib" AND NOT EXISTS "${PML_SKIA_OUT}/libskia.a")
        message(FATAL_ERROR "PML_SKIA_OUT=${PML_SKIA_OUT} has neither skia.lib (Windows) nor libskia.a (Linux)")
    endif()

    add_library(skia_headers INTERFACE)
    target_include_directories(skia_headers INTERFACE
        ${PML_SKIA_DIR}              # skia headers use include/core/… paths
        ${PML_SKIA_OUT}/gen          # skia.h
    )
    target_compile_definitions(skia_headers INTERFACE
        SK_DESKTOP_SKIA=1
        SK_GAMMA_APPLY_TO_A8=0
        SK_SUPPORT_LEGACY_PNG_WRITEBUFFER=0
    )

    # ── Skia font manager backend (per platform) ──────────────────────────────
    # Recent Skia removed SkFontMgr::RefDefault(). Each platform has its own
    # factory function. Detect which one is available and set PML_SKIA_USE_*
    # so the source only does #if defined(PML_SKIA_USE_DWRITE) etc.
    if(WIN32)
        # Windows: DirectWrite (SkTypeface_win.h)
        target_compile_definitions(skia_headers INTERFACE
            PML_SKIA_USE_DWRITE=1
        )
    elseif(APPLE)
        # macOS: CoreText (SkFontMgr_mac_ct.h)
        target_compile_definitions(skia_headers INTERFACE
            PML_SKIA_USE_CORETEXT=1
        )
    else()
        # Linux/Unix: fontconfig (SkFontMgr_fontconfig.h)
        # Probe for fontconfig header; if missing, fall back to empty font manager.
        check_include_file_cxx("fontconfig/fontconfig.h" PML_HAVE_FONTCONFIG)
        if(PML_HAVE_FONTCONFIG)
            target_compile_definitions(skia_headers INTERFACE
                PML_SKIA_USE_FONTCONFIG=1
            )
            # Skia's prebuilt libskia.a references FreeType + FontConfig symbols;
            # link the system shared libraries to satisfy them at link time.
            # Probe here, but link AFTER all skia static libs (see pml_skia_deps below).
            if(PkgConfig_FOUND)
                pkg_check_modules(PML_FONTCONFIG IMPORTED_TARGET fontconfig)
            endif()
            # Note: PML_FONTCONFIG is linked below in pml_skia_deps, AFTER skia::*
            # static libs, to satisfy left-to-right static archive resolution.
        else()
            message(WARNING "fontconfig not found — Skia text rendering will use empty font manager (no system fonts)")
            target_compile_definitions(skia_headers INTERFACE
                PML_SKIA_USE_EMPTY=1
            )
        endif()
    endif()

    # Pick lib prefix & extension per platform
    if(WIN32)
        set(_skia_lib_ext ".lib")
        set(_skia_lib_prefix "")
    else()
        set(_skia_lib_ext ".a")
        set(_skia_lib_prefix "lib")
    endif()

    # Primary static libs (per user spec: skia + skcms + core auxiliaries)
    set(_skia_libs
        skia skcms
        sksg skshaper svg skottie skresources
        jsonreader expat bentleyottmann
    )
    foreach(_lib IN LISTS _skia_libs)
        if(EXISTS "${PML_SKIA_OUT}/${_skia_lib_prefix}${_lib}${_skia_lib_ext}")
            add_library(skia::${_lib} STATIC IMPORTED GLOBAL)
            set_target_properties(skia::${_lib} PROPERTIES
                IMPORTED_LOCATION             "${PML_SKIA_OUT}/${_skia_lib_prefix}${_lib}${_skia_lib_ext}"
                INTERFACE_INCLUDE_DIRECTORIES "${PML_SKIA_DIR}/include"
            )
        endif()
    endforeach()

    add_library(pml_skia_deps INTERFACE)
    target_link_libraries(pml_skia_deps INTERFACE
        skia_headers
        skia::skia skia::skcms
        skia::sksg skia::skshaper skia::svg skia::skottie skia::skresources
        skia::jsonreader skia::expat skia::bentleyottmann
    )
    # ── System deps (must come AFTER skia static libs) ─────────────────────────
    # GNU ld resolves static archives left-to-right: by the time libskia.a is
    # processed, it pulls in SkFontHost_FreeType_common.o whose FT_* and Fc_*
    # symbols must already be resolvable.  Shared libs placed before the static
    # archive can be skipped with --as-needed (default on modern Linux), so we
    # link freetype + fontconfig AFTER all skia .a files.
    if(PkgConfig_FOUND AND PML_FONTCONFIG_FOUND)
        target_link_libraries(pml_skia_deps INTERFACE PkgConfig::PML_FONTCONFIG)
    endif()
    if(WIN32)
        target_link_libraries(pml_skia_deps INTERFACE
            gdi32.lib user32.lib ole32.lib oleaut32.lib uuid.lib
            shell32.lib advapi32.lib dwrite.lib
        )
    endif()
    add_library(pml::skia_deps ALIAS pml_skia_deps)
    add_compile_definitions(PML_USE_SKIA=1)
    set(PML_USE_SKIA 1)
endif()

# 鈺愨晲鈺?Subdirectories (bottom-up dependency order) 鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲鈺愨晲
add_subdirectory(src/pml/core)
add_subdirectory(src/pml/frontend)
add_subdirectory(src/pml/backend)        # also pulls in gif via add_subdirectory
add_subdirectory(src/pml/filter)
add_subdirectory(src/pml/evaluator)
add_subdirectory(src/pml/graphics)
add_subdirectory(src/pml/graphics3d)
add_subdirectory(src/pml/layer)
if(PML_BUILD_SKIA)
    add_subdirectory(src/pml/backend/skia)
endif()
add_subdirectory(src/pml/sprites)
add_subdirectory(src/pml/animation)
add_subdirectory(src/pml/skeleton)
add_subdirectory(src/pml/module)
add_subdirectory(src/pml/asset)
add_subdirectory(src/pml/api)
add_subdirectory(src/pml/project)
if(PML_BUILD_CLI)
    add_subdirectory(src/pml/cli)
endif()
if(PML_BUILD_MCP)
    add_subdirectory(src/pml/mcp)
endif()

# Tests & Tools
if(PML_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
