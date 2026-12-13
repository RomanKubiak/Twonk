# The XIAO firmware's engine, on the host: make (runs it), make clean
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -fsanitize=address,undefined
SRC = ../src/Engine.cpp

test_engine: test_engine.cpp $(SRC) ../src/Engine.hpp ../src/UsbMidi.hpp
	$(CXX) $(CXXFLAGS) -I../src -o $@ test_engine.cpp $(SRC)
	./$@

clean:
	rm -f test_engine

.PHONY: clean
