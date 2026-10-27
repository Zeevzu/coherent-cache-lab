CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
.PHONY: all test clean
all: build/cachelab
build:
	mkdir -p build
build/cachelab: src/main.cpp src/simulator.hpp src/metrics.hpp | build
	$(CXX) $(CXXFLAGS) -Isrc src/main.cpp -o $@
build/test: tests/test.cpp src/simulator.hpp | build
	$(CXX) $(CXXFLAGS) -Isrc tests/test.cpp -o $@
test: build/test
	./build/test
clean:
	rm -rf build
