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
