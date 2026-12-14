# Host tests for the mixer's DSP and SysEx: no board needed.
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../include

test: test_mixer
	./test_mixer

test_mixer: test_mixer.cpp ../src/Mixer.cpp ../include/Mixer.hpp ../include/MixerSpec.hpp ../include/Protocol.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mixer.cpp ../src/Mixer.cpp -lm

# CPU: the DSP alone at -O2, 16 channels with everything on (a rough guide for the Teensy)
bench_mixer: test_mixer.cpp ../src/Mixer.cpp
	$(CXX) -O2 -std=c++17 $(INC) -o $@ test_mixer.cpp ../src/Mixer.cpp -lm

clean:
	rm -f test_mixer bench_mixer

.PHONY: test clean
