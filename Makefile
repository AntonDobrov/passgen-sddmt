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

.DEFAULT_GOAL := debug

.PHONY: debug release run test format format-check clean help

# Optional arguments for the CLI: make run ARGS='--version'
ARGS ?=
SOURCES := $(wildcard src/*.cpp include/*.hpp tests/*.cpp tests/*.hpp)

debug:
	cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
	cmake --build build/debug --parallel

release:
	cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release --parallel

run: debug
	./build/debug/passgen $(ARGS)

test: debug
	ctest --test-dir build/debug --output-on-failure --no-tests=error

format:
	clang-format -i $(SOURCES)

format-check:
	clang-format --dry-run --Werror $(SOURCES)

clean:
	cmake -E rm -rf build/debug build/release $(QUALITY_DIR) $(STRICT_DIR)

help:
	@printf '%s\n' \
	    'make / make debug  - Build the debug executable' \
	    'make release       - Build the release executable' \
	    'make run           - Build and run the debug executable' \
	    'make test          - Build and run registered CTest tests' \
	    'make format        - Format C++ sources (modifies files)' \
	    'make format-check  - Check formatting without modifying files' \
		'make quality-build - Build with sanitizers and coverage' \
		'make quality-test  - Run tests with sanitizers' \
		'make quality       - Run tests and verify code coverage' \
		'make deb           - Build the Debian package' \
		'make lint-deb      - Check the Debian package' \
		'make strict        - Build release with warnings treated as errors' \
		'make check         - Run strict build and static code analysis' \
	    'make clean         - Remove debug and release build directories' \
		'make docker-build  - Build the Docker image from an existing Debian package' \
		'make docker-test   - Run smoke tests against an existing Docker image' \
	    'make help          - Show available commands'

.PHONY: deb lint-deb

deb:
	./build_deb.sh

lint-deb:
	lintian --fail-on error dist/passgen_$$(cat VERSION)_$$(dpkg --print-architecture).deb

QUALITY_DIR := build/quality

.PHONY: quality-build quality-test quality

quality-build:
	cmake -S . -B $(QUALITY_DIR) \
		-DCMAKE_BUILD_TYPE=Debug \
		-DBUILD_TESTING=ON \
		-DPASSGEN_ENABLE_SANITIZERS=ON \
		-DPASSGEN_ENABLE_COVERAGE=ON
	cmake --build $(QUALITY_DIR) --parallel

quality-test: quality-build
	find $(QUALITY_DIR) -name '*.gcda' -delete
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	ctest --test-dir $(QUALITY_DIR) \
		--output-on-failure \
		--no-tests=error \
		--output-junit "$(abspath $(QUALITY_DIR))/junit.xml"

quality: quality-test
	gcovr --root . \
		--filter '^src/core[.]cpp$$' \
		--fail-under-line 70 \
		--html-details $(QUALITY_DIR)/coverage.html \
		--print-summary \
		$(QUALITY_DIR)

STRICT_DIR := build/strict

.PHONY: strict check

strict:
	cmake -S . -B $(STRICT_DIR) \
		-DCMAKE_BUILD_TYPE=Release \
		-DBUILD_TESTING=OFF \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		-DPASSGEN_WARNINGS_AS_ERRORS=ON \
		-DPASSGEN_ENABLE_SANITIZERS=OFF \
		-DPASSGEN_ENABLE_COVERAGE=OFF
	cmake --build $(STRICT_DIR) --parallel

check: strict
	cppcheck \
		--project=$(STRICT_DIR)/compile_commands.json \
		--enable=warning,style,performance \
		--error-exitcode=1

DOCKER_IMAGE ?= passgen
DOCKER_ARCH ?= $(shell dpkg --print-architecture)

.PHONY: docker-build

docker-build:
	docker build \
		--build-arg DEB_FILE=dist/passgen_$$(cat VERSION)_$(DOCKER_ARCH).deb \
		-t $(DOCKER_IMAGE):$$(cat VERSION) \
		-t $(DOCKER_IMAGE):$$(git rev-parse --short=7 HEAD) \
		.

.PHONY: docker-test

docker-test:
	bash tests/test_docker.sh "$(DOCKER_IMAGE):$$(cat VERSION)"
