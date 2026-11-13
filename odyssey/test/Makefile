# Host tests for the parts that do not need the Pico SDK. The two SDK
# dependencies the engine has - the timer and the external PSRAM - are stubbed
# in stub/, so the engine, voices and effects are the real sources.
#
#   make        build and run
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
# Dsp.cpp #includes the other DSP sources, so depend on all of them: naming
# only Dsp.cpp once let a Filter.cpp change through and tests ran stale.
ALLSRC    = $(wildcard ../src/*.cpp) $(wildcard ../include/*.hpp)
INC       = -I../include -Istub

# The same set CMakeLists.txt compiles, minus the entry point and the USB/I2S/
# PSRAM hardware layers. Dsp.cpp is the unity translation unit that #includes
# Osc/Env/Lfo/Filter/Drive/Voice, so those are not listed separately here
# either - the test builds the engine exactly as the firmware does.
SRC = ../src/Engine.cpp ../src/Dsp.cpp ../src/Bbd.cpp ../src/Chorus.cpp ../src/Mixer.cpp

# the bump allocator never frees, which is the point, so leak checking is off
test: test_handoff test_proto test_duo test_params test_filter test_vca test_mod test_drive test_levels
	ASAN_OPTIONS=detect_leaks=0 ./test_handoff
	./test_proto
	ASAN_OPTIONS=detect_leaks=0 ./test_duo
	ASAN_OPTIONS=detect_leaks=0 ./test_params
	ASAN_OPTIONS=detect_leaks=0 ./test_filter
	ASAN_OPTIONS=detect_leaks=0 ./test_vca
	ASAN_OPTIONS=detect_leaks=0 ./test_mod
	ASAN_OPTIONS=detect_leaks=0 ./test_drive
	ASAN_OPTIONS=detect_leaks=0 ./test_levels

test_handoff: test_handoff.cpp stub/psram_stub.cpp $(SRC) $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_handoff.cpp stub/psram_stub.cpp $(SRC) -lm

test_proto: test_proto.cpp ../include/Proto.hpp ../include/Config.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_proto.cpp

test_duo: test_duo.cpp $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_duo.cpp ../src/Dsp.cpp -lm

test_params: test_params.cpp stub/psram_stub.cpp $(SRC) $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_params.cpp stub/psram_stub.cpp $(SRC) -lm

test_filter: test_filter.cpp $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_filter.cpp ../src/Filter.cpp -lm

test_vca: test_vca.cpp $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_vca.cpp ../src/Dsp.cpp -lm

test_mod: test_mod.cpp $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mod.cpp ../src/Dsp.cpp -lm

test_drive: test_drive.cpp $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_drive.cpp ../src/Drive.cpp -lm

test_levels: test_levels.cpp stub/psram_stub.cpp $(SRC) $(ALLSRC)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_levels.cpp stub/psram_stub.cpp $(SRC) -lm

clean:
	rm -f test_handoff test_proto test_duo test_params test_filter test_vca test_mod test_drive test_levels test_levels

.PHONY: test clean
