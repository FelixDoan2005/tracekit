# Shortcuts for local development. CMake does the real work; these just save typing.

BUILD_DIR    ?= build
CONFIG       ?= Debug
CLANG_FORMAT ?= clang-format
CLANG_TIDY   ?= clang-tidy
LINT_DIR     ?= $(BUILD_DIR)/lint

SOURCES := $(shell git ls-files --cached --others --exclude-standard "*.hpp" "*.cpp")
# Same files CI lints. tests/package is a separate CMake project, so it has no compile commands here.
LINT_SOURCES := $(wildcard tests/*.cpp examples/*.cpp)

.PHONY: all configure configure-lint build test format format-check lint lint-fix check mca clean

all: test

configure:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(CONFIG)

build: configure
	cmake --build $(BUILD_DIR) --config $(CONFIG) --parallel

test: build
	ctest --test-dir $(BUILD_DIR) -C $(CONFIG) --output-on-failure
	@echo Tests passed.

format:
	$(CLANG_FORMAT) -style=file -i $(SOURCES)

format-check:
	$(CLANG_FORMAT) -style=file --dry-run --Werror $(SOURCES)
	@echo Format check passed.

# The Visual Studio generator can't write compile_commands.json, which clang-tidy needs to
# know the include paths and C++ standard. Ninja can, so lint gets its own build folder.
configure-lint:
	cmake -S . -B $(LINT_DIR) -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

lint: configure-lint
	$(CLANG_TIDY) -p $(LINT_DIR) $(LINT_SOURCES)
	@echo Lint passed.

lint-fix: configure-lint
	$(CLANG_TIDY) -p $(LINT_DIR) --fix $(LINT_SOURCES)

check:
	$(MAKE) format
	$(MAKE) format-check
	$(MAKE) test
	$(MAKE) lint
	@echo All checks passed.

# llvm-mca reports for the hot paths. Needs clang-cl and llvm-mca.
mca:
	cmake -P tools/mca/run_mca.cmake

clean:
	cmake -E rm -rf $(BUILD_DIR)