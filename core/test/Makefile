# Host tests for the parts that need no window and no audio device. OdysseyLink
# is replaced by a recording stub with the same header, so SynthPlayer is tested
# exactly as it is built.
#
#   make        build and run
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../include -I../../odyssey/include -I.

test: test_synth test_seq test_session test_presets test_linkwatch test_effects test_modmatrix
	./test_synth
	ASAN_OPTIONS=detect_leaks=0 ./test_seq
	ASAN_OPTIONS=detect_leaks=0 ./test_session
	ASAN_OPTIONS=detect_leaks=0 ./test_presets
	./test_linkwatch
	./test_effects
	./test_modmatrix

test_synth: test_synth.cpp link_stub.cpp ../src/SynthPattern.cpp ../src/SynthPlayer.cpp \
            $(wildcard ../include/Synth*.hpp) ../include/OdysseyLink.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ \
	    test_synth.cpp link_stub.cpp ../src/SynthPattern.cpp ../src/SynthPlayer.cpp

# The session needs rather more of the app: the sequencer, parameters, packs
# and the visualizer routing it also serialises.
SESSION_SRC = ../src/ModMatrix.cpp ../src/Session.cpp ../src/Tb303Bank.cpp ../src/Seq1601.cpp ../src/Sequencer.cpp ../src/Track.cpp ../src/Parameters.cpp \
              ../src/SamplePacks.cpp ../src/VideoControl.cpp ../src/ModSources.cpp \
              ../src/OscSender.cpp ../src/SynthPatches.cpp ../src/SynthPattern.cpp \
              ../src/SynthPlayer.cpp

test_session: test_session.cpp link_stub.cpp $(SESSION_SRC) $(wildcard ../include/*.hpp)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_session.cpp link_stub.cpp $(SESSION_SRC)

test_seq: test_seq.cpp link_stub.cpp ../src/Seq1601.cpp ../src/SynthPatches.cpp \
          ../src/SynthPattern.cpp ../src/SynthPlayer.cpp $(wildcard ../include/*.hpp)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_seq.cpp link_stub.cpp ../src/Seq1601.cpp \
	    ../src/SynthPatches.cpp ../src/SynthPattern.cpp ../src/SynthPlayer.cpp

test_presets: test_presets.cpp link_stub.cpp ../src/SynthPresets.cpp ../src/SynthPatches.cpp \
              $(wildcard ../include/Synth*.hpp) $(wildcard ../../odyssey/include/*.hpp)
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_presets.cpp link_stub.cpp ../src/SynthPresets.cpp ../src/SynthPatches.cpp
test_linkwatch: test_linkwatch.cpp ../include/LinkWatch.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_linkwatch.cpp
test_effects: test_effects.cpp ../src/Effects.cpp ../../odyssey/src/Drive.cpp ../include/Effects.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_effects.cpp ../src/Effects.cpp ../../odyssey/src/Drive.cpp
test_modmatrix: test_modmatrix.cpp ../src/ModMatrix.cpp ../src/Parameters.cpp ../src/AdcCalibration.cpp ../src/Prefs.cpp ../include/ModMatrix.hpp
	$(CXX) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_modmatrix.cpp ../src/ModMatrix.cpp ../src/Parameters.cpp ../src/AdcCalibration.cpp ../src/Prefs.cpp

clean:
	rm -f test_synth test_seq test_session test_presets test_linkwatch test_effects test_modmatrix

.PHONY: test clean
