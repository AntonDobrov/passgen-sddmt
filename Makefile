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
SOURCES := $(wildcard src/*.cpp src/*.hpp tests/*.cpp tests/*.hpp)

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
	cmake -E rm -rf build/debug build/release

help:
	@printf '%s\n' \
	    'make / make debug  - Build the debug executable' \
	    'make release       - Build the release executable' \
	    'make run           - Build and run the debug executable' \
	    'make test          - Build and run registered CTest tests' \
	    'make format        - Format C++ sources (modifies files)' \
	    'make format-check  - Check formatting without modifying files' \
	    'make clean         - Remove debug and release build directories' \
	    'make help          - Show available commands'

.PHONY: deb lint-deb

deb:
	./build_deb.sh

lint-deb:
	lintian dist/passgen_$$(cat VERSION)_$$(dpkg --print-architecture).deb
