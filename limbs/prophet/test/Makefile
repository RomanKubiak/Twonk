# Host tests for the prophet firmware: the MIDI parser, the controller over MIDI, and upstream's
# engine rendering through it. Built with the host compiler against the same generated data as
# the firmware (upstream's generators, run here into ../build-host/vs_gen). ../build.sh test
# runs this in the build container.
UP      := ../upstream
VS      := $(UP)/instruments/PicoFaceVS
TOOLS   := $(UP)/tools/vs_data
GEN     := ../build-host/vs_gen
CXX     ?= g++
CXXFLAGS := -std=c++17 -O2 -ffast-math -Wall -Wno-maybe-uninitialized -DVS_STORE_HOST_TEST \
            -I../include -I$(VS)/include -I$(GEN)

SRC := test_prophet.cpp ../src/Controller.cpp ../src/MidiParser.cpp \
       $(VS)/src/provs_engine.cpp $(VS)/src/vs_params.cpp $(VS)/src/vs_dump.cpp $(VS)/src/vs_store.cpp

all: test_prophet
	./test_prophet

# roms/ itself (its time changes when a file comes or goes): names with spaces break a wildcard
$(GEN)/vs_banks.h: $(wildcard $(TOOLS)/*.py) ../roms
	rm -rf $(GEN)/provs/gen
	python3 $(TOOLS)/gen_data.py --out $(GEN)/provs/gen --roms ../roms
	python3 $(TOOLS)/gen_pvm.py --out $(GEN)/provs/gen --roms ../roms --no-auto --search ../roms
	python3 $(TOOLS)/embed_banks.py ../roms $@

test_prophet: $(GEN)/vs_banks.h $(SRC) $(wildcard ../include/*.hpp)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) -lm

# the core's Ctrlr panel, from upstream's parameter table (../tools/vs_ctrlr.cpp)
PANEL_SRC := ../tools/vs_ctrlr.cpp $(VS)/src/provs_engine.cpp $(VS)/src/vs_params.cpp $(VS)/src/vs_dump.cpp

vs_ctrlr: $(GEN)/vs_banks.h $(PANEL_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(PANEL_SRC) -lm

panel: vs_ctrlr
	./vs_ctrlr ../../../brain/ctrlr6/prophet-vs/prophet-vs.json ../../../brain/test/prophet-vs-dump.txt

clean:
	rm -f test_prophet vs_ctrlr
	rm -rf ../build-host

.PHONY: all clean panel
