cmake_minimum_required(VERSION 3.25)
# C is enabled only for ufbx, which is a C library.
project(Siren VERSION 0.0.1 LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Siren v1 targets Windows 11 with MSVC (Visual Studio 2022) only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Dependencies from vcpkg (see vcpkg.json)
find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

# Ogre-Next is built separately; we find it through OGRE_NEXT_DIR (see cmake/FindOgreNext.cmake)
find_package(OgreNext REQUIRED)

# ufbx (FBX reader) is not in vcpkg, so we fetch it from GitHub at a pinned tag.
# It is two files (ufbx.h + ufbx.c), so we build it as a tiny static library.
include(FetchContent)
FetchContent_Declare(ufbx
    GIT_REPOSITORY https://github.com/ufbx/ufbx.git
    GIT_TAG        v0.21.2
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(ufbx)
add_library(ufbx STATIC "${ufbx_SOURCE_DIR}/ufbx.c")
target_include_directories(ufbx PUBLIC "${ufbx_SOURCE_DIR}")

add_subdirectory(engine)
add_subdirectory(sandbox)
add_subdirectory(tools/siren-import)

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT siren_sandbox)
