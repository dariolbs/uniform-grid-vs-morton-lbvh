CXX ?= c++
CXXFLAGS ?= -O2 -g
CPPFLAGS ?=
PYTHON ?= python3
RSVG ?= rsvg-convert
TEX_ENV ?= nix develop --command

BUILD_DIR := build
INCLUDES := -Isrc
STANDARD := -std=c++17
WARNINGS := -Wall -Wextra -Wpedantic
THREAD_FLAGS := -pthread
LIB_SOURCES := src/uniform_grid.cpp src/morton_bvh.cpp src/brute_force.cpp
HEADERS := $(wildcard src/collision/*.hpp)

.PHONY: all test benchmark benchmark-grid smoke analysis paper slides clean

all: $(BUILD_DIR)/broadphase_demo

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/broadphase_demo: $(LIB_SOURCES) src/main.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) $(WARNINGS) $(THREAD_FLAGS) $(INCLUDES) \
		$(LIB_SOURCES) src/main.cpp -o $@

$(BUILD_DIR)/broadphase_tests: $(LIB_SOURCES) tests/test_broadphase.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) $(WARNINGS) $(THREAD_FLAGS) $(INCLUDES) \
		$(LIB_SOURCES) tests/test_broadphase.cpp -o $@

$(BUILD_DIR)/grid_benchmark: $(LIB_SOURCES) src/benchmark_uniform_grid.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) $(WARNINGS) $(THREAD_FLAGS) $(INCLUDES) \
		$(LIB_SOURCES) src/benchmark_uniform_grid.cpp -o $@

$(BUILD_DIR)/broadphase_benchmark: $(LIB_SOURCES) src/benchmark_broadphase.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(STANDARD) $(WARNINGS) $(THREAD_FLAGS) $(INCLUDES) \
		$(LIB_SOURCES) src/benchmark_broadphase.cpp -o $@

benchmark: $(BUILD_DIR)/broadphase_benchmark
	./$(BUILD_DIR)/broadphase_benchmark

benchmark-grid: $(BUILD_DIR)/grid_benchmark
	./$(BUILD_DIR)/grid_benchmark

smoke: $(BUILD_DIR)/broadphase_benchmark
	./$(BUILD_DIR)/broadphase_benchmark --repetitions 1 --sizes 500 --scenes uniform

analysis:
	$(PYTHON) data/analyze.py
	$(RSVG) -f pdf -o data/scalability.pdf data/scalability.svg
	$(RSVG) -f pdf -o data/boxplots_80000.pdf data/boxplots_80000.svg

paper: analysis
	mkdir -p $(BUILD_DIR)/latex result
	$(TEX_ENV) bash -c 'cd paper && latexmk -pdf -interaction=nonstopmode -outdir=../$(BUILD_DIR)/latex paper.tex'
	cp $(BUILD_DIR)/latex/paper.pdf result/paper.pdf

slides:
	mkdir -p $(BUILD_DIR)/latex $(BUILD_DIR)/slides result
	$(PYTHON) slides/prepare_figures.py data/scalability.svg data/boxplots_80000.svg $(BUILD_DIR)/slides
	$(RSVG) -f pdf -o $(BUILD_DIR)/slides/scalability-en.pdf $(BUILD_DIR)/slides/scalability-en.svg
	$(RSVG) -f pdf -o $(BUILD_DIR)/slides/boxplots-80000-en.pdf $(BUILD_DIR)/slides/boxplots-80000-en.svg
	$(TEX_ENV) bash -c 'cd slides && latexmk -lualatex -interaction=nonstopmode -outdir=../$(BUILD_DIR)/latex slides.tex'
	cp $(BUILD_DIR)/latex/slides.pdf result/slides.pdf

test: $(BUILD_DIR)/broadphase_tests
	./$(BUILD_DIR)/broadphase_tests

clean:
	rm -rf $(BUILD_DIR)
