CXXFLAGS ?= -O2 -Wall -Wextra
BISON ?= bison
FLEX ?= flex
PYTHON ?= python3

.PHONY: all test clean
all: build/config-translator

build/parser.cpp: src/parser.y
	mkdir -p build
	$(BISON) --defines=build/parser.hpp -o $@ $<

build/lexer.cpp: src/lexer.l build/parser.cpp
	$(FLEX) -o $@ $<

build/config-translator: build/parser.cpp build/lexer.cpp src/main.cpp src/values.cpp src/values.hpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -Isrc -Ibuild \
		build/parser.cpp build/lexer.cpp src/main.cpp src/values.cpp $(LDFLAGS) -o $@

test: all
	$(PYTHON) -m unittest discover -s tests -v

clean:
	rm -rf build
