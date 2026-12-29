# ETAPDF - PDF Reader for Interactive Whiteboards
# Developer: Erdem Uygun
# Developed with AI assistance.
# SPDX-License-Identifier: GPL-3.0-only

cmake_minimum_required(VERSION 3.16)
project(ETAPDF VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-qt6)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
    add_executable(etapdf src/main.cpp)
    target_link_libraries(etapdf PRIVATE Qt6::Widgets Qt6::Concurrent PkgConfig::POPPLER)
    install(TARGETS etapdf DESTINATION bin)
endif()
