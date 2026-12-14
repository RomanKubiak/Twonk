# Host tests for everything that does not need the Teensy. The DSP has no
# Arduino in it on purpose, so all of it builds and runs here.
#
#   make        build and run
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../include

SRC = $(wildcard ../src/*.cpp)
HDR = $(wildcard ../include/*.hpp)

test: test_sysex test_polychain test_mod test_voice test_sequencer test_features test_destinations
	./test_sysex
	./test_polychain
	./test_mod
	ASAN_OPTIONS=detect_leaks=0 ./test_voice
	ASAN_OPTIONS=detect_leaks=0 ./test_sequencer
	ASAN_OPTIONS=detect_leaks=0 ./test_features
	ASAN_OPTIONS=detect_leaks=0 ./test_destinations

test_sysex: test_sysex.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_sysex.cpp ../src/SysEx.cpp ../src/Params.cpp -lm

test_polychain: test_polychain.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_polychain.cpp ../src/PolyChain.cpp -lm

test_mod: test_mod.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mod.cpp ../src/Mod.cpp ../src/Feedback.cpp \
	    ../src/DelayLines.cpp ../src/Distortion.cpp ../src/ExternalInput.cpp \
	    ../src/Highpass.cpp -lm

test_voice: test_voice.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_voice.cpp $(SRC) -lm

test_sequencer: test_sequencer.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_sequencer.cpp $(SRC) -lm

test_features: test_features.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_features.cpp $(SRC) -lm

test_destinations: test_destinations.cpp $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_destinations.cpp $(SRC) -lm

clean:
	rm -f test_sysex test_polychain test_mod test_voice test_sequencer test_features test_destinations

.PHONY: test clean
