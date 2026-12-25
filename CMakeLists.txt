cmake_minimum_required(VERSION 3.24)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Forgive older CMake versions" FORCE)
project(PrismEngine C CXX)


set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)


if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wno-unknown-pragmas)
    add_compile_options(-Wno-error=array-bounds)
endif()


# Default to Release mode if the user didn't specify.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()


# --- User Options ---
option(PRISM_BUILD_TEST "Build the test executables (if they exist)" ON)
option(PRISM_BUILD_SHARED_LIBS "Build PrismEngine as a shared library (.dll / .so)" ON)
set(PRISM_PLATFORM_BACKEND "SDL" CACHE STRING "Platform backend (SDL or RGFW)")
set_property(CACHE PRISM_PLATFORM_BACKEND PROPERTY STRINGS "SDL" "RGFW")

if(NOT PRISM_PLATFORM_BACKEND STREQUAL "SDL" AND NOT PRISM_PLATFORM_BACKEND STREQUAL "RGFW")
    message(FATAL_ERROR "Unsupported PRISM_PLATFORM_BACKEND: '${PRISM_PLATFORM_BACKEND}'. Expected 'SDL' or 'RGFW'.")
endif()
message(STATUS "Prism platform backend: ${PRISM_PLATFORM_BACKEND}")


# --- Dependency Packing ---
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE) # Force all dependencies below to build as STATIC libraries





# --- Dependency Fetching ---
include(FetchContent)



find_package(OpenGL REQUIRED)



if(PRISM_PLATFORM_BACKEND STREQUAL "SDL")
    message(STATUS "Fetching SDL3 from GitHub...")
    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.10
        GIT_SHALLOW TRUE
    )
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)

    # Disable unused SDL3 subsystems to minimize compile time and binary size
    set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER OFF CACHE BOOL "" FORCE)
    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
    set(SDL_POWER OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
    set(SDL_TRAY OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_METAL OFF CACHE BOOL "" FORCE)
    set(SDL_OFFSCREEN OFF CACHE BOOL "" FORCE)
    set(SDL_DUMMYVIDEO OFF CACHE BOOL "" FORCE)

    FetchContent_MakeAvailable(SDL3)
endif()


message(STATUS "Fetching Box3D from GitHub...")
FetchContent_Declare(
    box3d
    GIT_REPOSITORY https://github.com/erincatto/box3d.git
    GIT_TAG v0.1.0
    GIT_SHALLOW TRUE
)
set(BOX3D_SAMPLES OFF CACHE BOOL "" FORCE)
set(BOX3D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX3D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX3D_DOCS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(box3d)



message(STATUS "Fetching Assimp from GitHub...")
FetchContent_Declare(
    assimp
    GIT_REPOSITORY https://github.com/assimp/assimp.git
    GIT_TAG v6.0.5
    GIT_SHALLOW TRUE
)
set(ASSIMP_BUILD_WERROR OFF CACHE BOOL "Build with Werror" FORCE)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE) # Required for FBX/GLTF
set(INJECT_DEBUG_POSTFIX OFF CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF)
FetchContent_MakeAvailable(assimp)


# Restore user choices from before
set(BUILD_SHARED_LIBS ${PRISM_BUILD_SHARED_LIBS} CACHE BOOL "" FORCE)



# --- Vendored Dependencies ---

# Dear ImGui with its cimgui C bindings. The definitions are public so every file including cimgui.h sees the same configuration cimgui.h was generated with.
set(CIMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/cimgui)
add_library(ImGui STATIC
    ${CIMGUI_DIR}/cimgui.cpp
    ${CIMGUI_DIR}/imgui/imgui.cpp
    ${CIMGUI_DIR}/imgui/imgui_demo.cpp
    ${CIMGUI_DIR}/imgui/imgui_draw.cpp
    ${CIMGUI_DIR}/imgui/imgui_tables.cpp
    ${CIMGUI_DIR}/imgui/imgui_widgets.cpp
)

target_include_directories(ImGui PUBLIC ${CIMGUI_DIR})
target_compile_definitions(ImGui PUBLIC
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1
    IMGUI_DISABLE_WIN32_FUNCTIONS
    CIMGUI_NO_EXPORT
)





# --- Source Files ---

# 1. Internal systems
file(GLOB_RECURSE ENGINE_SRCS
    "engine/core/*.c" "engine/core/*.cpp"
    "engine/audio/*.c" "engine/audio/*.cpp"
    "engine/render/*.c" "engine/render/*.cpp"
    "engine/render/opengl/*.c" "engine/render/opengl/*.cpp"
    "engine/render/headless/*.c" "engine/render/headless/*.cpp"
    "engine/scene/*.c" "engine/scene/*.cpp"
    "engine/assets/*.c" "engine/assets/*.cpp"
    "engine/runtime/*.c"
    "external/glad/*.c"
    "external/cJSON/*.c"
)

if(PRISM_PLATFORM_BACKEND STREQUAL "SDL")
    file(GLOB_RECURSE PLATFORM_SRCS
        "engine/platform/sdl/*.c" "engine/platform/sdl/*.cpp"
    )
elseif(PRISM_PLATFORM_BACKEND STREQUAL "RGFW")
    file(GLOB_RECURSE PLATFORM_SRCS
        "engine/platform/rgfw/*.c" "engine/platform/rgfw/*.cpp"
        "external/tinycthreads/*.c"
    )
endif()
list(APPEND ENGINE_SRCS ${PLATFORM_SRCS})

# 2. The Public API Implementation (C++ headers)
file(GLOB_RECURSE API_SRCS "engine/api/src/*.cpp")

# 3. Embedded built-in shaders (generated at build time)
set(PRISM_EMBEDDED_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine/assets/shaders")
file(GLOB_RECURSE PRISM_EMBEDDED_SHADERS CONFIGURE_DEPENDS
    "${PRISM_EMBEDDED_SHADER_DIR}/*.vert"
    "${PRISM_EMBEDDED_SHADER_DIR}/*.frag"
    "${PRISM_EMBEDDED_SHADER_DIR}/*.geom"
)
set(PRISM_EMBEDDED_SHADERS_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_shaders.h")
add_custom_command(
    OUTPUT "${PRISM_EMBEDDED_SHADERS_HEADER}"
    COMMAND ${CMAKE_COMMAND}
        -DSHADER_DIR=${PRISM_EMBEDDED_SHADER_DIR}
        -DOUTPUT_FILE=${PRISM_EMBEDDED_SHADERS_HEADER}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_shaders.cmake"
    DEPENDS ${PRISM_EMBEDDED_SHADERS} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_shaders.cmake"
    COMMENT "Embedding built-in shaders into embedded_shaders.h"
    VERBATIM
)





# --- Target 1: Engine Library ---

# If building a DLL, export the symbols
if(PRISM_BUILD_SHARED_LIBS)
    add_library(PrismEngineLib SHARED ${ENGINE_SRCS} ${API_SRCS} "${PRISM_EMBEDDED_SHADERS_HEADER}")
    target_compile_definitions(PrismEngineLib PRIVATE PRISM_BUILD_DLL)
else()
    add_library(PrismEngineLib STATIC ${ENGINE_SRCS} ${API_SRCS} "${PRISM_EMBEDDED_SHADERS_HEADER}")
endif()

# PUBLIC: The user is ONLY allowed to use the C++ headers
target_include_directories(PrismEngineLib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/api/include
)

# PRIVATE: These are needed to compile, but they're blocked from the user.
target_include_directories(PrismEngineLib PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}          # Allows api source to include needed headers
    ${CMAKE_CURRENT_SOURCE_DIR}/engine   # Allows engine modules to include each other
    ${CMAKE_CURRENT_SOURCE_DIR}/external # Allows direct inclusion of third-party headers
    ${CMAKE_CURRENT_BINARY_DIR}/generated # Generated headers (embedded shaders)
    ${box3d_SOURCE_DIR}/src              # Hides physics library
)

# PRIVATE: The engine uses these libraries natively.
target_link_libraries(PrismEngineLib PRIVATE
    box3d::box3d
    OpenGL::GL
    assimp
    ImGui
)

if(PRISM_PLATFORM_BACKEND STREQUAL "SDL")
    target_link_libraries(PrismEngineLib PRIVATE SDL3::SDL3)
elseif(PRISM_PLATFORM_BACKEND STREQUAL "RGFW")
    if(WIN32)
        target_link_libraries(PrismEngineLib PRIVATE gdi32 user32 shell32)
    elseif(APPLE)
        target_link_libraries(PrismEngineLib PRIVATE
            "-framework Cocoa"
            "-framework CoreVideo"
            "-framework OpenGL"
            "-framework IOKit"
        )
    elseif(UNIX)
        find_package(Threads REQUIRED)
        target_link_libraries(PrismEngineLib PRIVATE X11 Xrandr Threads::Threads m dl)
    endif()
endif()



# Host applications must link the shared library. A static engine would bring its own SDL3, Dear ImGui and GLAD into the host and clash with the host's copies.
# On Linux, keep the engine's bundled static libraries from being exported, so the host's copies can't replace them at load time.
# Windows DLLs and macOS two-level namespaces already isolate them.
if(PRISM_BUILD_SHARED_LIBS AND UNIX AND NOT APPLE)
    target_link_options(PrismEngineLib PRIVATE "LINKER:--exclude-libs,ALL")
endif()



# --- Target 2: Test Executables ---
# Compiles each .cpp file in tests/ as its own executable
if(PRISM_BUILD_TEST)
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "tests/*.cpp")

    if(TEST_SOURCES)
        foreach(TEST_SRC ${TEST_SOURCES})
            # Get the filename without extension
            get_filename_component(TEST_NAME ${TEST_SRC} NAME_WE)

            # If there's a file named "main", rename it to "MainTest", and keep others named after their file
            if(TEST_NAME STREQUAL "main")
                set(TARGET_NAME "MainTest")
            else()
                set(TARGET_NAME "${TEST_NAME}")
            endif()

            add_executable(${TARGET_NAME} ${TEST_SRC})
            target_link_libraries(${TARGET_NAME} PRIVATE PrismEngineLib)
        endforeach()
    else()
        message(STATUS "No .cpp files found in tests/. Skipping test executables.")
    endif()
endif()



# --- Target 3: Editor Application ---
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/editor/main.cpp")
    file(GLOB_RECURSE EDITOR_SRCS
        "tools/editor/*.cpp" "tools/editor/*.c"
    )
    add_executable(PrismEditor ${EDITOR_SRCS})
    
    target_link_libraries(PrismEditor PRIVATE PrismEngineLib)
endif()