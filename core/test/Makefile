# Host tests for the parts that need no window and no audio device. OdysseyLink
# is replaced by a recording stub with the same header, so SynthPlayer is tested
# exactly as it is built.
#
#   make        build and run
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../include -I../../odyssey/include -I.

test: test_synth
	./test_synth

test_synth: test_synth.cpp link_stub.cpp ../src/SynthPattern.cpp ../src/SynthPlayer.cpp \
            $(wildcard ../include/Synth*.hpp) ../include/OdysseyLink.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ \
	    test_synth.cpp link_stub.cpp ../src/SynthPattern.cpp ../src/SynthPlayer.cpp

clean:
	rm -f test_synth

.PHONY: test clean
