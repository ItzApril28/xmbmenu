cmake_minimum_required(VERSION 3.21)
# Geode 6.0.0 enforces C++23 at compile time; C++20 fails the static_assert in
# Geode/platform/platform.hpp.  Older Geode SDKs supported C++20.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(PSPXMBMenu VERSION 1.0.0)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/XMBAssetLoader.cpp
    src/XMBWaveNode.cpp
    src/XMBBootNode.cpp
    src/PSPXMBMenu.cpp
    src/PSPXMBMenuUI.cpp
    src/PSPXMBMenuOnline.cpp
    src/PSPXMBMenuInput.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})