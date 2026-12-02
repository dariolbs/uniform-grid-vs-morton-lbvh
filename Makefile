CXX ?= c++
CXXFLAGS ?= -O2 -g
CPPFLAGS ?=

BUILD_DIR := build
INCLUDES := -Iinclude
STANDARD := -std=c++17
WARNINGS := -Wall -Wextra -Wpedantic
THREAD_FLAGS := -pthread
LIB_SOURCES := src/uniform_grid.cpp src/morton_bvh.cpp src/brute_force.cpp
HEADERS := $(wildcard include/collision/*.hpp)

.PHONY: all test benchmark benchmark-grid clean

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

test: $(BUILD_DIR)/broadphase_tests
	./$(BUILD_DIR)/broadphase_tests

clean:
	rm -rf $(BUILD_DIR)
