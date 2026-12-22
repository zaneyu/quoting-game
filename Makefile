CXX ?= c++
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -Werror
HDR = include/game.hpp include/policy.hpp include/prompts.hpp

.PHONY: all test study wasm clean
all: build/test_game build/study

build/test_game: tests/test_game.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@

build/study: src/study.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@

TESTS = rules brute policies overflow prompts simulation
test: $(TESTS:%=test-%)
test-%: build/test_game
	./build/test_game $*

study: build/study
	./build/study results/study.json

wasm:
	web/build-wasm.sh

clean:
	rm -rf build
