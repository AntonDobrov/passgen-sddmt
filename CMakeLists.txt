# Copyright 2026 Anton Dobrov
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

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

# Quality assurance options

option(
    PASSGEN_ENABLE_SANITIZERS
    "Enable AddressSanitizer and UndefinedBehaviorSanitizer"
    OFF
)

option(
    PASSGEN_ENABLE_COVERAGE
    "Enable code coverage instrumentation"
    OFF
)

option(
    PASSGEN_WARNINGS_AS_ERRORS
    "Treat compiler warnings as errors"
    OFF
)

if(PASSGEN_WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
endif()

if(PASSGEN_ENABLE_SANITIZERS)
    add_compile_options(
        -fsanitize=address,undefined
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )

    add_link_options(
        -fsanitize=address,undefined
    )
endif()

if(PASSGEN_ENABLE_COVERAGE)
    add_compile_options(
        --coverage
        -fprofile-abs-path
    )

    add_link_options(
        --coverage
    )
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)

pkg_check_modules(
    MICROHTTPD REQUIRED IMPORTED_TARGET libmicrohttpd
)

find_package(nlohmann_json 3.11 REQUIRED)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

find_path(ZXCVBN_INCLUDE_DIR NAMES zxcvbn.h REQUIRED)
find_library(ZXCVBN_LIBRARY NAMES zxcvbn REQUIRED)

add_compile_options(-Wall -Wextra -Wpedantic)

add_library(passgen_core STATIC src/core.cpp)
target_include_directories(passgen_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(passgen_core PRIVATE PkgConfig::SODIUM)

target_include_directories(passgen_core PRIVATE "${ZXCVBN_INCLUDE_DIR}")
target_link_libraries(passgen_core PRIVATE "${ZXCVBN_LIBRARY}")

add_executable(
    passgen
    src/main.cpp
    src/config.cpp
    src/http_server.cpp
)
target_link_libraries(passgen PRIVATE
    passgen_core
    PkgConfig::SODIUM
    PkgConfig::MICROHTTPD
    nlohmann_json::nlohmann_json
    Threads::Threads)
target_compile_definitions(passgen PRIVATE APP_VERSION="${PROJECT_VERSION}")

include(CTest)

if(BUILD_TESTING)
    #Generator tests
    add_executable(
        test_generator
        tests/test_generator.cpp
    )

    target_link_libraries(
        test_generator PRIVATE
        passgen_core
    )

    foreach(rule RANGE 1 32)
        add_test(
            NAME generator.R${rule}
            COMMAND test_generator R${rule}
        )
    endforeach()

    foreach(scenario E01 E02 E03 E04)
        add_test(
            NAME generator.${scenario}
            COMMAND test_generator ${scenario}
        )
    endforeach()

    #CLI tests
    find_program(BASH_EXECUTABLE NAMES bash REQUIRED)

    foreach(suite IN ITEMS
        commands
        defaults
        lengths_valid
        lengths_invalid
        classes
        aliases
        invalid_classes
        syntax
        assessment
        configuration
    )
        add_test(
            NAME "cli.${suite}"
            COMMAND
                "${BASH_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.sh"
                "$<TARGET_FILE:passgen>"
                "${PROJECT_VERSION}"
                "${suite}"
        )

        set_tests_properties(
            "cli.${suite}"
            PROPERTIES TIMEOUT 20
        )
    endforeach()

    add_test(
        NAME cli_version
        COMMAND passgen --version
    )

    set_tests_properties(cli_version PROPERTIES
        PASS_REGULAR_EXPRESSION "Passgen ${PROJECT_VERSION}"
    )

    add_test(
        NAME cli_help
        COMMAND passgen --help
    )

    set_tests_properties(cli_help PROPERTIES
        PASS_REGULAR_EXPRESSION "Usage:"
    )

    set_tests_properties(cli_version cli_help PROPERTIES
        FAIL_REGULAR_EXPRESSION
            "AddressSanitizer;LeakSanitizer;UndefinedBehaviorSanitizer;runtime error:"
    )

    #Assessment tests
    add_executable(
        passgen_assessment_tests
        tests/test_password_assessment.cpp
    )

    target_link_libraries(
        passgen_assessment_tests
        PRIVATE passgen_core
    )

    foreach(suite IN ITEMS
        lengths
        characters
        patterns
        comparison
        properties
    )
        add_test(
            NAME "assessment.${suite}"
            COMMAND passgen_assessment_tests "${suite}"
        )

        set_tests_properties(
            "assessment.${suite}"
            PROPERTIES TIMEOUT 20
        )
    endforeach()

# HTTP integration tests
find_package(Python3 REQUIRED COMPONENTS Interpreter)

foreach(suite IN ITEMS
    routes
    auth
    http_format
    generate
    assess
    configuration
    lifecycle
)
    add_test(
        NAME "http.${suite}"
        COMMAND
            "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_http.py"
            "$<TARGET_FILE:passgen>"
            "${PROJECT_VERSION}"
            "${suite}"
    )

    set_tests_properties(
        "http.${suite}"
        PROPERTIES
            TIMEOUT 90
            RESOURCE_LOCK passgen_http
    )
endforeach()
endif()

# Installation

install(TARGETS passgen
    RUNTIME DESTINATION bin
)

install(FILES packaging/passgen.conf
    DESTINATION /etc/passgen
)

# Debian package documentation

configure_file(
    packaging/changelog.in
    "${CMAKE_CURRENT_BINARY_DIR}/changelog"
    @ONLY
)

find_program(GZIP_EXECUTABLE gzip REQUIRED)

execute_process(
    COMMAND "${GZIP_EXECUTABLE}" -9n -c
            "${CMAKE_CURRENT_BINARY_DIR}/changelog"
    OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/changelog.gz"
    COMMAND_ERROR_IS_FATAL ANY
)

install(FILES
    packaging/copyright
    docs/openapi.yaml
    "${CMAKE_CURRENT_BINARY_DIR}/changelog.gz"
    DESTINATION share/doc/passgen
)

# Manual page

configure_file(
    docs/passgen.1
    "${CMAKE_CURRENT_BINARY_DIR}/passgen.1"
    COPYONLY
)

execute_process(
    COMMAND "${GZIP_EXECUTABLE}" -9n -c
            "${CMAKE_CURRENT_BINARY_DIR}/passgen.1"
    OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/passgen.1.gz"
    COMMAND_ERROR_IS_FATAL ANY
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/passgen.1.gz"
    DESTINATION share/man/man1
)
