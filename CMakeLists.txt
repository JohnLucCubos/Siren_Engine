cmake_minimum_required(VERSION 3.25)
project(Siren VERSION 0.0.1 LANGUAGES CXX)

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

add_subdirectory(engine)
add_subdirectory(sandbox)

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT siren_sandbox)
