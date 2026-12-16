cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not allowed. "
        "Use 'cmake -S . -B build/debug'."
    )
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/VERSION"
)
project(passgen VERSION "${APP_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

add_library(passgen_core STATIC src/core.cpp)
target_include_directories(passgen_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(passgen src/main.cpp)
target_link_libraries(passgen PRIVATE passgen_core)
target_compile_definitions(passgen PRIVATE APP_VERSION="${PROJECT_VERSION}")
