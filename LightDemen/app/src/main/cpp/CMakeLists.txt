cmake_minimum_required(VERSION 3.22.1)
project(lightdemen LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# Assimp (static, import-only) for FBX / OBJ / STL / GLB / GLTF / PLY / DAE /
# 3DS / OFF / X model loading.
# ---------------------------------------------------------------------------
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL_PDB OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_FRAMEWORK OFF CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_USE_CCACHE OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_3DS_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_COLLADA_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_FBX_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_OFF_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_PLY_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_STL_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_X_IMPORTER ON CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
    assimp
    URL https://github.com/assimp/assimp/archive/refs/tags/v5.4.3.tar.gz
)
set(FETCHCONTENT_QUIET OFF)
FetchContent_MakeAvailable(assimp)

# ---------------------------------------------------------------------------
# Shader compilation (GLSL -> SPIR-V -> C header).
# ---------------------------------------------------------------------------
find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
find_program(XXD_EXECUTABLE xxd REQUIRED)

set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(SHADER_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${SHADER_GEN_DIR}")

set(SHADER_HEADERS "")
function(add_ld_shader NAME SRC_FILE)
    set(OUT_SPV "${SHADER_GEN_DIR}/${NAME}.spv")
    set(OUT_HEADER "${SHADER_GEN_DIR}/${NAME}_spv.h")
    add_custom_command(
        OUTPUT "${OUT_HEADER}"
        COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 "${SHADER_SRC_DIR}/${SRC_FILE}" -o "${OUT_SPV}"
        # Older xxd builds (Ubuntu 22.04) lack -n, so run inside the output dir
        # and let the file name define the generated C array name.
        COMMAND "${CMAKE_COMMAND}" -E chdir "${SHADER_GEN_DIR}" "${XXD_EXECUTABLE}" -i "${NAME}.spv" "${NAME}_spv.h"
        DEPENDS "${SHADER_SRC_DIR}/${SRC_FILE}"
        COMMENT "Compiling shader ${SRC_FILE}"
        VERBATIM
    )
    list(APPEND SHADER_HEADERS "${OUT_HEADER}")
    set(SHADER_HEADERS "${SHADER_HEADERS}" PARENT_SCOPE)
endfunction()

add_ld_shader(fullscreen_vert fullscreen.vert)
add_ld_shader(background_frag background.frag)
add_ld_shader(grid_frag grid.frag)
add_ld_shader(mesh_vert mesh.vert)
add_ld_shader(mesh_frag mesh.frag)

add_custom_target(lightdemen_shaders ALL DEPENDS ${SHADER_HEADERS})

# ---------------------------------------------------------------------------
# Light Demen native library.
# ---------------------------------------------------------------------------
add_library(lightdemen SHARED
    lightdemen_jni.cpp
    renderer.cpp
    model_loader.cpp
    stb_impl.cpp
)

add_dependencies(lightdemen lightdemen_shaders)

target_include_directories(lightdemen PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${SHADER_GEN_DIR}"
)

target_compile_options(lightdemen PRIVATE
    -O2
    -fno-omit-frame-pointer
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-sign-compare
)

find_library(ANDROID_LIB android)
find_library(LOG_LIB log)
find_library(VULKAN_LIB vulkan)

target_link_libraries(lightdemen PRIVATE
    assimp
    ${ANDROID_LIB}
    ${LOG_LIB}
    ${VULKAN_LIB}
)
