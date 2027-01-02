# Host tests for the parts that need no window and no audio device. OdysseyLink
# is replaced by a recording stub with the same header, so SynthPlayer is tested
# exactly as it is built.
#
#   make                   build and run them all, in parallel (make JOBS=4: four at a time)
#   make run-test_looper   build and run one; alone, so the costs some print are the real ones
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../src -I../src/CELLS -I../../limbs/odyssey/include -I../../limbs/mangler -I.

# a cell's folder, by its name: src/<UNIT>/<NAME IN CAPITALS>; $$ in the rules below: it depends on the target's stem
cell = $(wildcard ../src/*/$(shell echo $(1) | tr a-z A-Z))
.SECONDEXPANSION:

TESTS = test_locks test_xypad test_clockin test_keyarp test_recorder test_keytrigger test_seqcell test_pads test_headphones test_thermal test_mediawatch test_insert_presets test_external test_groove test_blast test_rack test_drumcell test_drum_cells test_synth test_seq test_session test_presets test_linkwatch test_effects \
        test_modmatrix test_paths test_looper test_chip test_ctrlr test_vacmod test_transport test_mixer test_mod \
        test_drone test_swarmatron test_proone test_proone_board test_mc202 test_wasp test_pif test_lama test_vcs3 test_mangler test_avr test_typing test_lanaudio test_polyseq test_ton4ble test_arrange test_additive test_schaltwerk \
        test_2k2m test_spring test_hive test_alienator test_mididecode test_videofx test_cell test_cellui \
        test_cellrack test_alienator_cell test_vacmod_cell test_2k2m_cell test_spring_cell test_bbd \
        test_inserts_cell test_screens test_synth_cell test_roll test_drop test_grains test_tresonator test_glitch test_openrig test_sher test_tuner test_resonator test_comb test_delay test_riot test_endless test_choruz test_2k2drive test_dingdong test_fcomp test_pulteq test_openfilter test_insert_sounds test_slicer test_ps101 test_filter test_metasonix test_lemus test_arcade test_machina test_machina_cell

# These need a ROM that is not in the repository (ROMS.md): left out without it.
LX_BANKS = $(and $(wildcard ../src/MIXER/LEX224/upstream/native-hall/desktop/runtime.hpp),$(wildcard ../src/MIXER/LEX224/rom/lex224.bank),$(wildcard ../src/MIXER/LEX224/rom/lex224xl.bank))
ifneq ($(LX_BANKS),)
TESTS += test_lex224
else
$(warning test_lex224 is left out: it needs the submodule brain/src/MIXER/LEX224/upstream, and the ROMs' banks: brain/src/MIXER/LEX224/bank.sh)
endif
QV_ROM = $(wildcard ../src/MIXER/QUADRAVERB/rom/qvv203.bin)
ifneq ($(QV_ROM),)
TESTS += test_quadraverb
else
$(warning test_quadraverb is left out: it needs brain/src/MIXER/QUADRAVERB/rom/qvv203.bin, see brain/ROMS.md)
endif
JD_ROM = $(wildcard ../src/POLY/JD990/rom/jd990_v105.bin)
ifneq ($(JD_ROM),)
TESTS += test_jd990
else
$(warning test_jd990 is left out: it needs brain/src/POLY/JD990/rom/jd990_v105.bin, see brain/ROMS.md)
endif
T7_ROMS = $(wildcard $(patsubst %,../src/DRUMS/TR707/rom/tr707_%.bin,ic34 ic35 ic19 ic22))
ifeq ($(words $(T7_ROMS)),4)
TESTS += test_tr707
else
$(warning test_tr707 is left out: it needs the four sample ROMs in brain/src/DRUMS/TR707/rom, see brain/ROMS.md)
endif
HR_ROMS = $(wildcard ../src/DRUMS/HR16B/rom/hr16b_u16.bin ../src/DRUMS/HR16B/rom/hr16b_u15.bin)
ifeq ($(words $(HR_ROMS)),2)
TESTS += test_hr16b
else
$(warning test_hr16b is left out: it needs the two sample ROMs in brain/src/DRUMS/HR16B/rom, see brain/ROMS.md)
endif
KR_ROMS = $(wildcard ../src/DRUMS/R100/rom/r100_u24.bin)
ifneq ($(KR_ROMS),)
TESTS += test_r100
else
$(warning test_r100 is left out: it needs brain/src/DRUMS/R100/rom/r100_u24.bin, see brain/ROMS.md)
endif
M1_ROMS = $(addprefix ../src/POLY/KORGM1/rom/,m1_ic32.bin m1_ic23.bin m1_ic30.bin $(patsubst %,m1_ic%.bin,36 37 38 39 40 41 42 43) M1preld.syx)
M1_HERE = $(if $(filter 12,$(words $(wildcard $(M1_ROMS)))),yes)
ifeq ($(M1_HERE),yes)
TESTS += test_korgm1
else
$(warning test_korgm1 is left out: it needs the twelve files in brain/src/POLY/KORGM1/rom, see brain/ROMS.md)
endif
PPG_ROMS = $(addprefix ../src/POLY/PPG/rom/,$(patsubst %,w23_%.bin,64 66 68 6a 6c 6e0) w23fact.syx)
PPG_HERE = $(if $(filter 7,$(words $(wildcard $(PPG_ROMS)))),yes)
ifeq ($(PPG_HERE),yes)
TESTS += test_ppg
else
$(warning test_ppg is left out: it needs the seven files in brain/src/POLY/PPG/rom, see brain/ROMS.md)
endif
VC_ROM = $(wildcard ../src/POLY/VIRUSC/rom/virus_c.bin)
TESTS += test_valve test_pro600 test_modular test_dexed
ifneq ($(VC_ROM),)
TESTS += test_virusc
else
$(warning test_virusc is left out: it needs brain/src/POLY/VIRUSC/rom/virus_c.bin, see brain/ROMS.md)
endif
RY_ROMS = $(patsubst %,../src/DRUMS/RY30/rom/ry30_%.bin,prog xj293a0 xj294b0)
ifeq ($(words $(wildcard $(RY_ROMS))),3)
TESTS += test_ry30
else
$(warning test_ry30 is left out: it needs the three ROMs in brain/src/DRUMS/RY30/rom, see brain/ROMS.md)
endif

# As many at once as there are cores and free gigabytes: a compiler with the sanitizers takes up to one.
ifndef JOBS
JOBS := $(shell awk -v c=$$(nproc) '/^MemAvailable/ { m = int($$2 / 1048576); if (m > c) m = c; print (m > 1 ? m : 1) }' /proc/meminfo)
endif
export JOBS

# $(CXX) for a whole program: its sources side by side, each compiled once for all the tests (cxx.py).
PROGRAM = python3 cxx.py $(JOBS) $(CXX)

# These watch a cell keep up with real time, so they run last, one by one.
ALONE = test_cell test_alienator_cell

# All are built, then all are run, so no test is timed against the compiler. Each one's output stays
# together (-O), and one that fails does not stop the others (-k).
test:
	@$(MAKE) --no-print-directory -k -O -j$(JOBS) build
	@$(MAKE) --no-print-directory -k -O -j$(JOBS) $(addprefix run-,$(filter-out $(ALONE),$(TESTS)))
	@$(MAKE) --no-print-directory -k $(addprefix run-,$(ALONE))
	@echo "all $(words $(TESTS)) tests passed"

build: $(TESTS)

# Compile a library's files side by side: $(call each,files,compiler and flags,suffix the object's name drops).
each = printf '%s\n' $(1) | xargs -P $(JOBS) -I{} sh -c '$(2) -c "$$1" -o "$$(basename "$$1" $(3)).o"' _ {}

run-test_seq run-test_session run-test_videofx run-test_presets: export ASAN_OPTIONS = detect_leaks=0
run-test_synth_cell: export TWONK_CELLS = ./synthcells
run-test_slicer: export TWONK_CELLS = ./slicercells
run-test_seqcell: export TWONK_CELLS = ./seqcells
run-test_drum_cells: export TWONK_CELLS = ./drumcells
$(addprefix run-,$(TESTS)): run-%: %
	./$*

test_synth: test_synth.cpp link_stub.cpp ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp \
            $(wildcard ../src/*/Synth*.hpp) ../src/CTRLR/OdysseyLink.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ \
	    test_synth.cpp link_stub.cpp ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp

# The session needs rather more of the app: the sequencer, parameters, packs
# and the visualizer routing it also serialises.
SESSION_SRC = ../src/MOD/ModMatrix.cpp ../src/SESSION/Session.cpp ../src/NOTES/KeyArp.cpp ../src/POLY/PolySeq.cpp ../src/ROLL/NoteLinks.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ACID/TB303/Tb303Bank.cpp ../src/ACID/MC202/Mc202.cpp ../src/NOTES/SEQ1601/Seq1601.cpp ../src/DRUMS/Sequencer.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp ../src/CORE/Parameters.cpp \
              ../src/SAMPLER/SamplePacks.cpp ../src/VJ/VideoControl.cpp ../src/MOD/ModSources.cpp \
              ../src/VJ/OscSender.cpp ../src/CTRLR/SynthPatches.cpp ../src/ROLL/SynthPattern.cpp \
              ../src/ROLL/SynthPlayer.cpp ../src/MOD/XyPad.cpp ../src/CELLS/Synths.cpp

test_session: test_session.cpp link_stub.cpp $(SESSION_SRC) $(wildcard ../src/*/*.hpp ../src/*/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_session.cpp link_stub.cpp $(SESSION_SRC)

test_videofx: test_videofx.cpp link_stub.cpp $(SESSION_SRC) $(wildcard ../src/*/*.hpp ../src/*/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_videofx.cpp link_stub.cpp $(SESSION_SRC)

test_groove: test_groove.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp ../src/DRUMS/Groove.hpp ../src/DRUMS/Track.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_groove.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp

# the piano roll's tools, what its notes hold and the sounds they start
ROLL_SRC = ../src/ROLL/RollTools.cpp ../src/ROLL/SynthPattern.cpp ../src/DRUMS/Groove.cpp ../src/ROLL/NoteLinks.cpp ../src/ROLL/NoteSampler.cpp ../src/CORE/Parameters.cpp
test_roll: test_roll.cpp $(ROLL_SRC) ../src/ROLL/RollTools.hpp ../src/ROLL/SynthPattern.hpp ../src/ROLL/NoteLinks.hpp ../src/ROLL/NoteSampler.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_roll.cpp $(ROLL_SRC)

test_seq: test_seq.cpp link_stub.cpp ../src/NOTES/NoteRoutes.cpp ../src/NOTES/SEQ1601/Seq1601.cpp ../src/CTRLR/SynthPatches.cpp \
          ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp $(wildcard ../src/*/*.hpp ../src/*/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_seq.cpp link_stub.cpp ../src/NOTES/NoteRoutes.cpp ../src/NOTES/SEQ1601/Seq1601.cpp \
	    ../src/CTRLR/SynthPatches.cpp ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp

test_presets: test_presets.cpp link_stub.cpp ../src/CTRLR/SynthPresets.cpp ../src/CTRLR/SynthPatches.cpp \
              $(wildcard ../src/*/Synth*.hpp) $(wildcard ../../limbs/odyssey/include/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_presets.cpp link_stub.cpp ../src/CTRLR/SynthPresets.cpp ../src/CTRLR/SynthPatches.cpp
# the cell IPC: stardust_lpd built as a plain program next to the test, which starts it; its
# panel carried in its sections as the app's build does (src/CELLS/runtime/Sections.S)
# a rack cell's panel (twonk_cell's RACK): the two kits in front of its panel.lua, and its presets if it has some
RACK_LUA = ../src/CELLS/runtime/neon.lua ../src/CELLS/runtime/rack.lua
RACK_DEFS = -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_RACK='"$(abspath ../src/CELLS/runtime/rack.lua)"'
sections_rack_%.o: $$(call cell,$$*)/panel.lua $(RACK_LUA) ../src/CELLS/runtime/Sections.S
	$(CC) -c -o $@ $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath $<)"' $(if $(wildcard $(call cell,$*)/presets.txt),-DCELL_PRESETS='"$(abspath $(call cell,$*)/presets.txt)"') ../src/CELLS/runtime/Sections.S
# stardust_lpd_test carries the JSON panel it had until it got a rack strip: the panels' JSON is tested with it
SD_PANEL = panels/stardust.json panels/stardust.lua
stardust_lpd_test: ../src/MIXER/STARDUST_LPD/main.cpp ../src/MIXER/STARDUST_LPD/StardustCore.h ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp $(SD_PANEL)
	$(CC) -c -o sections.o -DCELL_UI_JSON='"$(abspath panels/stardust.json)"' -DCELL_UI_LUA='"$(abspath panels/stardust.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/STARDUST_LPD -o $@ ../src/MIXER/STARDUST_LPD/main.cpp ../src/CELLS/runtime/Cell.cpp sections.o -lpthread

# ... and with the panel it has now
stardust_rack_test: ../src/MIXER/STARDUST_LPD/main.cpp ../src/MIXER/STARDUST_LPD/StardustCore.h ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/cell/Abi.hpp sections_rack_stardust_lpd.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/STARDUST_LPD -o $@ ../src/MIXER/STARDUST_LPD/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_stardust_lpd.o -lpthread

# the ALIENATOR cell, built as a plain program next to its test as stardust_lpd is
alienator_test: ../src/MIXER/ALIENATOR/main.cpp ../src/MIXER/ALIENATOR/Alienator.cpp ../src/MIXER/ALIENATOR/Alienator.hpp ../src/MIXER/ALIENATOR/panel.lua $(RACK_LUA) ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp
	$(CC) -c -o sections_al.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/ALIENATOR/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/ALIENATOR/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/ALIENATOR -o $@ ../src/MIXER/ALIENATOR/main.cpp ../src/MIXER/ALIENATOR/Alienator.cpp ../src/CELLS/runtime/Cell.cpp sections_al.o -lpthread

test_alienator_cell: test_alienator_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp alienator_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/ALIENATOR -o $@ test_alienator_cell.cpp ../src/MIXER/ALIENATOR/Alienator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the vacmod cell
vacmod_test: ../src/MIXER/VACMOD/main.cpp ../src/MIXER/VACMOD/VacMod.cpp ../src/MIXER/VACMOD/VacMod.hpp ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_vacmod.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/VACMOD -o $@ ../src/MIXER/VACMOD/main.cpp ../src/MIXER/VACMOD/VacMod.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_vacmod.o -lpthread

test_vacmod_cell: test_vacmod_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp vacmod_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/VACMOD -o $@ test_vacmod_cell.cpp ../src/MIXER/VACMOD/VacMod.cpp ../src/CELLS/CellHost.cpp -lpthread

# the 2K2M cell: its front in Lua
tube2k2m_test: ../src/MIXER/TUBE2K2M/main.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.hpp ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_tube2k2m.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/TUBE2K2M -o $@ ../src/MIXER/TUBE2K2M/main.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_tube2k2m.o -lpthread

test_2k2m_cell: test_2k2m_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tube2k2m_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/TUBE2K2M -o $@ test_2k2m_cell.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.cpp ../src/CELLS/CellHost.cpp -lpthread

# the spring and bbd cells
spring_test: ../src/MIXER/SPRING/main.cpp ../src/MIXER/SPRING/Spring.cpp ../src/MIXER/SPRING/Spring.hpp ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_spring.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/SPRING -o $@ ../src/MIXER/SPRING/main.cpp ../src/MIXER/SPRING/Spring.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_spring.o -lpthread

bbd_test: ../src/MIXER/BBD/main.cpp ../src/MIXER/BBD/BucketBrigade.cpp ../src/MIXER/BBD/BucketBrigade.hpp ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_bbd.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/BBD -o $@ ../src/MIXER/BBD/main.cpp ../src/MIXER/BBD/BucketBrigade.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_bbd.o -lpthread

test_spring_cell: test_spring_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp spring_test bbd_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/SPRING -I../src/MIXER/BBD -o $@ test_spring_cell.cpp ../src/MIXER/SPRING/Spring.cpp ../src/MIXER/BBD/BucketBrigade.cpp ../src/CELLS/CellHost.cpp -lpthread

CELL_DEPS = ../src/CELLS/runtime/Cell.cpp ../src/CELLS/runtime/Cell.hpp ../src/CELLS/runtime/Hit.hpp ../src/CELLS/runtime/Sections.S ../src/CELLS/cell/Abi.hpp
# the drop-tune shifter, on the bench and as its cell
drop_test: ../src/MIXER/DROP/main.cpp ../src/MIXER/DROP/DropShifter.cpp ../src/MIXER/DROP/DropShifter.hpp $(CELL_DEPS) sections_rack_drop.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/DROP -o $@ ../src/MIXER/DROP/main.cpp ../src/MIXER/DROP/DropShifter.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_drop.o -lpthread
test_drop: test_drop.cpp ../src/MIXER/DROP/DropShifter.cpp ../src/MIXER/DROP/DropShifter.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp drop_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/DROP -o $@ test_drop.cpp ../src/MIXER/DROP/DropShifter.cpp ../src/CELLS/CellHost.cpp -lpthread

# the granulator, on the bench and as its cell
grains_test: ../src/MIXER/GRAINS/main.cpp ../src/MIXER/GRAINS/Granulator.cpp ../src/MIXER/GRAINS/Granulator.hpp $(CELL_DEPS) sections_rack_grains.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/GRAINS -o $@ ../src/MIXER/GRAINS/main.cpp ../src/MIXER/GRAINS/Granulator.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_grains.o -lpthread
test_grains: test_grains.cpp ../src/MIXER/GRAINS/Granulator.cpp ../src/MIXER/GRAINS/Granulator.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp grains_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/GRAINS -o $@ test_grains.cpp ../src/MIXER/GRAINS/Granulator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the two ladders and delays, on the bench and as their cell
tresonator_test: ../src/MIXER/TRESONATOR/main.cpp ../src/MIXER/TRESONATOR/Resonator.cpp ../src/MIXER/TRESONATOR/Resonator.hpp ../src/CELLS/runtime/Limiter.hpp ../src/MIXER/TRESONATOR/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_tr.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/TRESONATOR/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/TRESONATOR/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/TRESONATOR -o $@ ../src/MIXER/TRESONATOR/main.cpp ../src/MIXER/TRESONATOR/Resonator.cpp ../src/CELLS/runtime/Cell.cpp sections_tr.o -lpthread
test_tresonator: test_tresonator.cpp ../src/MIXER/TRESONATOR/Resonator.cpp ../src/MIXER/TRESONATOR/Resonator.hpp ../src/CELLS/runtime/Limiter.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tresonator_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/CELLS/runtime -I../src/MIXER/TRESONATOR -o $@ test_tresonator.cpp ../src/MIXER/TRESONATOR/Resonator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the glitch sequencer, on the bench and as its cell; some of its effects are other cells' engines
GLITCH_SRC = ../src/MIXER/GLITCH/Glitcher.cpp ../src/MIXER/ALIENATOR/Alienator.cpp ../src/MIXER/BBD/BucketBrigade.cpp ../src/MIXER/SPRING/Spring.cpp \
             ../src/MIXER/DROP/DropShifter.cpp ../src/MIXER/DRIVE/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp
GLITCH_INC = -I../src/MIXER/GLITCH -I../src/MIXER/ALIENATOR -I../src/MIXER/BBD -I../src/MIXER/SPRING -I../src/MIXER/DROP -I../../limbs/odyssey/include
GLITCH_DEPS = $(GLITCH_SRC) ../src/MIXER/GLITCH/Glitcher.hpp ../src/MIXER/ALIENATOR/Alienator.hpp ../src/MIXER/BBD/BucketBrigade.hpp ../src/MIXER/SPRING/Spring.hpp ../src/MIXER/DROP/DropShifter.hpp ../src/MIXER/DRIVE/ToneBender.hpp
glitch_test: ../src/MIXER/GLITCH/main.cpp $(GLITCH_DEPS) ../src/MIXER/GLITCH/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_gl.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/GLITCH/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/GLITCH/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime $(GLITCH_INC) -o $@ ../src/MIXER/GLITCH/main.cpp $(GLITCH_SRC) ../src/CELLS/runtime/Cell.cpp sections_gl.o -lpthread
test_glitch: test_glitch.cpp $(GLITCH_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp glitch_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) $(GLITCH_INC) -o $@ test_glitch.cpp $(GLITCH_SRC) ../src/CELLS/CellHost.cpp -lpthread

# the core's old inserts: the FILTER and the DRIVE with their panels, the others none. The EQ and the compressor are the channel
# strip's sources, the drive the odyssey board's models and the Pro-One's Tone Bender
INSERT_CELLS = filter_test eq_test comp_test drive_test plate_test
sections_empty.o: ../src/CELLS/runtime/Sections.S
	$(CC) -c -o $@ ../src/CELLS/runtime/Sections.S
FILTER_SRC = ../src/MIXER/FILTER/main.cpp ../src/MIXER/FILTER/LadderFilter.cpp ../src/MIXER/FILTER/VaFilter.cpp
FILTER_DEPS = $(FILTER_SRC) ../src/MIXER/FILTER/LadderFilter.hpp ../src/MIXER/FILTER/VaFilter.hpp ../src/MIXER/FILTER/Polivoks.hpp ../src/MIXER/FILTER/Acid.hpp
filter_test: $(FILTER_DEPS) $(CELL_DEPS) open303.a sections_rack_filter.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/FILTER -isystem ../third_party/open303/Source/DSPCode -o $@ $(FILTER_SRC) ../src/CELLS/runtime/Cell.cpp sections_rack_filter.o open303.a -lpthread
test_filter: test_filter.cpp ../src/MIXER/FILTER/Polivoks.hpp ../src/MIXER/FILTER/Acid.hpp open303.a ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp filter_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/MIXER/FILTER -isystem ../third_party/open303/Source/DSPCode -o $@ test_filter.cpp ../src/CELLS/CellHost.cpp open303.a -lpthread
eq_test: ../src/MIXER/EQ/main.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/MIXER/EQ/Equalizer.hpp $(CELL_DEPS) sections_rack_eq.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/EQ/main.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_eq.o -lpthread
comp_test: ../src/MIXER/COMP/main.cpp ../src/MIXER/COMP/Compressor.cpp ../src/MIXER/COMP/Compressor.hpp $(CELL_DEPS) sections_rack_comp.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/COMP/main.cpp ../src/MIXER/COMP/Compressor.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_comp.o -lpthread
drive_test: ../src/MIXER/DRIVE/main.cpp ../src/MIXER/DRIVE/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../src/MIXER/DRIVE/ToneBender.hpp $(CELL_DEPS) sections_rack_drive.o
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -o $@ ../src/MIXER/DRIVE/main.cpp ../src/MIXER/DRIVE/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_drive.o -lpthread
plate_test: ../src/MIXER/PLATE/main.cpp ../src/MIXER/PLATE/Plate.cpp ../src/MIXER/PLATE/Plate.hpp $(CELL_DEPS) sections_rack_plate.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/PLATE -o $@ ../src/MIXER/PLATE/main.cpp ../src/MIXER/PLATE/Plate.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_plate.o -lpthread

INSERTS_UNITS = ../src/MIXER/FILTER/LadderFilter.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/MIXER/COMP/Compressor.cpp ../src/MIXER/DRIVE/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../src/MIXER/PLATE/Plate.cpp
test_inserts_cell: test_inserts_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp $(INSERTS_UNITS) $(INSERT_CELLS)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/FILTER -I../src/MIXER/PLATE -o $@ test_inserts_cell.cpp $(INSERTS_UNITS) ../src/CELLS/CellHost.cpp -lpthread

# the ACID page's synths as cells, and the core's stand-ins for them
# the MANGLER's engine is its own firmware's, plain C
mangler.a: $(wildcard ../../limbs/mangler/pico/src/*.[ch])
	mkdir -p manglerobj
	cd manglerobj && $(call each,$(abspath $(foreach f,bytebeat fx dsp dsp_shape dsp_filter osc pitch stereo,../../limbs/mangler/pico/src/$(f).c)),$(CC) -O2 -Wall -Wextra,.c)
	ar rcs $@ manglerobj/*.o

SYNTH_UNITS = ../src/ACID/PROONE/ProOne.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/ACID/WASP/Wasp.cpp ../src/ACID/PIF/Pif.cpp ../src/ACID/LAIKA/Laika.cpp ../src/ACID/LAMA/Lama.cpp ../src/ACID/LAMA/Voices.cpp ../src/ACID/VCS3/Vcs3.cpp ../src/ACID/MANGLER/Mangler.cpp ../src/ACID/AVR/Avr.cpp ../src/ACID/AVR/AvrCore.cpp ../src/NOTES/StepSeq.cpp ../src/MIXER/DRIVE/ToneBender.cpp mangler.a
synthcells/%: $$(call cell,$$*)/main.cpp ../src/CELLS/runtime/Instrument.hpp ../src/CELLS/cell/Instrument.hpp $(SYNTH_UNITS) $(CELL_DEPS) sections_empty.o
	mkdir -p synthcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -o $@ $< $(SYNTH_UNITS) ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
LAMA_VOICES = ../src/ACID/LAMA/Voices.hpp $(wildcard ../src/ACID/LAMA/voices/*.voice)
synthcells/lama: $(LAMA_VOICES)
AVR_DEPS = $(wildcard ../src/ACID/AVR/*.[hc]pp ../src/ACID/AVR/programs/*.hex)
synthcells/avr: $(AVR_DEPS)
test_synth_cell: $(LAMA_VOICES) test_synth_cell.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/SynthCell.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(SYNTH_UNITS) synthcells/proone synthcells/wasp synthcells/pif synthcells/laika synthcells/lama synthcells/vcs3 synthcells/mangler synthcells/avr
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_synth_cell.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp $(SYNTH_UNITS) -lpthread

# the LOOP page's SLICER: its kit, and its cell playing it
slicercells/slicer: ../src/LOOP/SLICER/main.cpp ../src/CELLS/cell/Slicer.hpp ../src/CELLS/cell/Instrument.hpp $(CELL_DEPS) sections_empty.o
	mkdir -p slicercells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -o $@ $< ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
test_slicer: test_slicer.cpp ../src/LOOP/Slicer.cpp ../src/LOOP/Slicer.hpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp $(SYNTH_UNITS) slicercells/slicer
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_slicer.cpp ../src/LOOP/Slicer.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp $(SYNTH_UNITS) -lpthread

# the NOTES page's sequencers: from the keyboard, from the recorder, and as cells
SEQ_UNITS = ../src/NOTES/SEQ1601/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp ../src/NOTES/SCHALTWERK/Schaltwerk.cpp ../src/NOTES/HIVE/HivePlayer.cpp ../src/NOTES/HIVE/Hive.cpp ../src/NOTES/DARKTIME/DarkTime.cpp ../src/NOTES/StepSeq.cpp ../src/CORE/Parameters.cpp
SEQ_HEADERS = $(addprefix ../src/,$(addprefix NOTES/,SEQ1601/Seq1601.hpp KeyTrigger.hpp SCHALTWERK/Schaltwerk.hpp HIVE/HivePlayer.hpp HIVE/Hive.hpp DARKTIME/DarkTime.hpp) CORE/Few.hpp)
seqcells/%: $$(call cell,$$*)/main.cpp ../src/CELLS/runtime/SeqProcessor.hpp ../src/CELLS/cell/Sequencer.hpp $(SEQ_UNITS) $(SEQ_HEADERS) $(CELL_DEPS) sections_empty.o
	mkdir -p seqcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -isystem ../third_party/json -o $@ $< $(SEQ_UNITS) ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
test_seqcell: test_seqcell.cpp ../src/NOTES/SeqCell.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(SEQ_UNITS) seqcells/seq1601 seqcells/schaltwerk seqcells/hive seqcells/darktime
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_seqcell.cpp ../src/CELLS/CellHost.cpp $(SEQ_UNITS) -lpthread
test_keytrigger: test_keytrigger.cpp ../src/NOTES/SeqRecord.cpp ../src/NOTES/NoteRecorder.cpp ../src/ROLL/SynthPattern.cpp ../src/NOTES/SeqRecord.hpp ../src/NOTES/NoteRecorder.hpp $(SEQ_UNITS) $(SEQ_HEADERS)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_keytrigger.cpp ../src/NOTES/SeqRecord.cpp ../src/NOTES/NoteRecorder.cpp ../src/ROLL/SynthPattern.cpp $(SEQ_UNITS)

# the DRUMSYNTH models as cells, and the core's DrumSynth driving them
GEONKICK_C = $(wildcard ../src/DRUMS/GEONKICK/upstream/*.c)
GEONKICK_INC = -DGEONKICK_SINGLE -I../src/DRUMS/GEONKICK -I../src/DRUMS/GEONKICK/upstream -I../src/DRUMS/GEONKICK/upstream/quamplex_dsp_tools
geonkick.a: $(GEONKICK_C)
	mkdir -p geonkickobj
	cd geonkickobj && for f in $(abspath $(GEONKICK_C)); do $(CC) -O2 -w -DGEONKICK_SINGLE $(addprefix -I,$(abspath ../src/DRUMS/GEONKICK/upstream ../src/DRUMS/GEONKICK/upstream/quamplex_dsp_tools)) -c $$f || exit 1; done
	ar rcs $@ geonkickobj/*.o
DRUM_CELL_DEPS = ../src/CELLS/runtime/Drum.hpp ../src/CELLS/cell/Drum.hpp $(CELL_DEPS) sections_empty.o
drumcells/rackattack: ../src/DRUMS/RACKATTACK/main.cpp ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumModels.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -o $@ $< ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
drumcells/blast: ../src/DRUMS/BLAST/main.cpp ../src/DRUMS/BLAST/BlastDrum.cpp ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumModels.hpp chipemu.a $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) $(CHIP_INC) -I../src/CELLS/runtime -o $@ $< ../src/DRUMS/BLAST/BlastDrum.cpp ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o chipemu.a -lpthread
drumcells/weirddrums: ../src/DRUMS/WEIRDDRUMS/main.cpp ../src/DRUMS/WEIRDDRUMS/WeirdDrums.cpp ../src/DRUMS/WEIRDDRUMS/WeirdDrums.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -I../src/DRUMS/WEIRDDRUMS -o $@ $< ../src/DRUMS/WEIRDDRUMS/WeirdDrums.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
drumcells/geonkick: ../src/DRUMS/GEONKICK/main.cpp ../src/DRUMS/GEONKICK/Geonkick.cpp ../src/DRUMS/GEONKICK/Geonkick.hpp geonkick.a $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) $(GEONKICK_INC) -I../src/CELLS/runtime -o $@ $< ../src/DRUMS/GEONKICK/Geonkick.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o geonkick.a -lpthread -lm
NB = ../src/DRUMS/NIJIMONBELL
drumcells/nijimonbell: $(NB)/main.cpp $(NB)/NijimonBell.cpp $(NB)/NijimonBell.hpp $(wildcard $(NB)/upstream/dsp/*) $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -I$(NB) -I$(NB)/upstream -o $@ $< $(NB)/NijimonBell.cpp $(NB)/upstream/dsp/CowbellEngine.cpp $(NB)/upstream/dsp/CowbellVoice.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
MD = ../src/DRUMS/MESHDRUM
drumcells/meshdrum: $(MD)/main.cpp $(MD)/MeshDrum.cpp $(MD)/MeshDrum.hpp ../src/CELLS/cell/MeshBodies.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) -O3 $(INC) -I../src/CELLS/runtime -I$(MD) -o $@ $< $(MD)/MeshDrum.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
AD = ../src/DRUMS/ACOUSTICDRUM
drumcells/acousticdrum: $(AD)/main.cpp $(AD)/AcousticDrum.cpp $(AD)/AcousticDrum.hpp ../src/CELLS/cell/AcousticDrums.hpp ../src/CELLS/cell/AcousticDrums.inc $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) -O3 $(INC) -I../src/CELLS/runtime -I$(AD) -o $@ $< $(AD)/AcousticDrum.cpp ../src/CELLS/runtime/Cell.cpp sections_empty.o -lpthread
DRUMS_SRC = ../src/DRUMS/DrumSynth.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumPresets.cpp ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/BLAST/BlastDrum.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp $(SYNTH_UNITS) ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp ../src/MIXER/Effects.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/MIXER/COMP/Compressor.cpp ../src/AUDIO/LevelMeter.cpp
test_drum_cells: test_drum_cells.cpp $(AD)/AcousticDrum.cpp $(DRUMS_SRC) ../src/DRUMS/DrumSynth.hpp ../src/CELLS/SynthCell.hpp chipemu.a drumcells/rackattack drumcells/blast drumcells/weirddrums drumcells/geonkick drumcells/nijimonbell drumcells/meshdrum drumcells/acousticdrum
	$(PROGRAM) $(CXXFLAGS) $(INC) $(CHIP_INC) -I$(NB)/upstream -I$(AD) -o $@ test_drum_cells.cpp $(AD)/AcousticDrum.cpp $(DRUMS_SRC) $(NB)/upstream/dsp/CowbellEngine.cpp $(NB)/upstream/dsp/CowbellVoice.cpp chipemu.a -lpthread

# parameter locks: this program is its own cell
test_locks: test_locks.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp ../src/CELLS/cell/Lock.hpp ../src/DRUMS/ParamLock.hpp ../src/SAMPLER/CcLocks.hpp ../src/CELLS/CellHost.hpp
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../src/CELLS/runtime -o $@ test_locks.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp -lpthread

test_cell: test_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp stardust_lpd_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/STARDUST_LPD -o $@ test_cell.cpp ../src/CELLS/CellHost.cpp -lpthread

# the tuner: its ear on the bench, and as its cell
TUNER_DEPS = ../src/MIXER/TUNER/Detector.cpp ../src/MIXER/TUNER/Detector.hpp
tuner_test: ../src/MIXER/TUNER/main.cpp $(TUNER_DEPS) ../src/MIXER/TUNER/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_tu.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/TUNER/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/TUNER/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/TUNER -o $@ ../src/MIXER/TUNER/main.cpp ../src/MIXER/TUNER/Detector.cpp ../src/CELLS/runtime/Cell.cpp sections_tu.o -lpthread
test_tuner: test_tuner.cpp $(TUNER_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tuner_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/MIXER/TUNER -o $@ test_tuner.cpp ../src/MIXER/TUNER/Detector.cpp ../src/CELLS/CellHost.cpp -lpthread

# the three distortion pedals, against upstream's own renders and as their cell
OPENRIG_SRC = ../src/MIXER/OPENRIG/Pedals.cpp ../src/MIXER/OPENRIG/Dsp.cpp
OPENRIG_DEPS = $(OPENRIG_SRC) ../src/MIXER/OPENRIG/Pedals.hpp ../src/MIXER/OPENRIG/Dsp.hpp
openrig_test: ../src/MIXER/OPENRIG/main.cpp $(OPENRIG_DEPS) $(CELL_DEPS) sections_rack_openrig.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/OPENRIG -o $@ ../src/MIXER/OPENRIG/main.cpp $(OPENRIG_SRC) ../src/CELLS/runtime/Cell.cpp sections_rack_openrig.o -lpthread
test_openrig: test_openrig.cpp openrig_golden.inc $(OPENRIG_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp openrig_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/MIXER/OPENRIG -o $@ test_openrig.cpp $(OPENRIG_SRC) ../src/CELLS/CellHost.cpp -lpthread

# the SHER filterbank: upstream's C, its presets through the cell's unit and through the engine alone
SHER_INC = -I../src/MIXER/SHER/upstream
SHER_DEPS = ../src/MIXER/SHER/main.cpp sher_dsp.o ../src/MIXER/SHER/upstream/sher_dsp.h
sher_dsp.o: $(wildcard ../src/MIXER/SHER/upstream/*)
	$(CC) -c -O2 -w -o $@ ../src/MIXER/SHER/upstream/sher_dsp.c
sher_test: $(SHER_DEPS) ../src/MIXER/SHER/panel.lua $(RACK_LUA) ../src/MIXER/SHER/presets.lua ../src/MIXER/SHER/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_sh.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/SHER/panel.lua)"' -DCELL_UI_LUA_DATA='"$(abspath ../src/MIXER/SHER/presets.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/SHER/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime $(SHER_INC) -o $@ ../src/MIXER/SHER/main.cpp sher_dsp.o ../src/CELLS/runtime/Cell.cpp sections_sh.o -lpthread -lm
test_sher: test_sher.cpp $(SHER_DEPS) ../src/MIXER/SHER/presets.lua ../src/CELLS/runtime/Cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp sher_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/CELLS/runtime $(SHER_INC) -o $@ test_sher.cpp sher_dsp.o ../src/CELLS/runtime/Cell.cpp ../src/CELLS/CellHost.cpp -lpthread -lm

# the RESONATOR: Rings, built as upstream builds it (TEST, its printfs shimmed out), as its cell
RINGS = ../src/MIXER/RESONATOR/upstream
RINGS_SRC = $(RINGS)/rings/dsp/fm_voice.cc $(RINGS)/rings/dsp/part.cc $(RINGS)/rings/dsp/resonator.cc $(RINGS)/rings/dsp/string.cc \
            $(RINGS)/rings/dsp/string_synth_part.cc $(RINGS)/rings/resources.cc $(RINGS)/stmlib/dsp/units.cc $(RINGS)/stmlib/dsp/atan.cc \
            $(RINGS)/stmlib/utils/random.cc $(RINGS)/mb/mb_resample.cpp
rings.a: $(RINGS_SRC)
	mkdir -p rings.o.d && for f in $(RINGS_SRC); do $(CXX) -c -O2 -w -std=c++17 -DTEST -include $(RINGS)/mb/mb_shim.h -I$(RINGS) -I$(RINGS)/mb -o rings.o.d/$$(basename $$f).o $$f || exit 1; done
	ar rcs $@ rings.o.d/*.o
resonator_test: ../src/MIXER/RESONATOR/main.cpp rings.a ../src/MIXER/RESONATOR/panel.lua $(RACK_LUA) ../src/MIXER/RESONATOR/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_rs.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/RESONATOR/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/RESONATOR/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -Wno-unused-parameter -DTEST -include $(RINGS)/mb/mb_shim.h -I../src -I../src/CELLS -I../src/CELLS/runtime -isystem $(RINGS) -isystem $(RINGS)/mb -o $@ ../src/MIXER/RESONATOR/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rs.o rings.a -lpthread
test_resonator: test_resonator.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp resonator_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_resonator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the COMB: NULL JSFX's engine run alone against its cell, preset by preset
comb_test: ../src/MIXER/COMB/main.cpp ../src/MIXER/COMB/upstream/CombFilterDSP.hpp ../src/MIXER/COMB/panel.lua $(RACK_LUA) ../src/MIXER/COMB/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_cb.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/COMB/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/COMB/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -I../src/MIXER/COMB/upstream -o $@ ../src/MIXER/COMB/main.cpp ../src/CELLS/runtime/Cell.cpp sections_cb.o -lpthread
# every insert's own presets, played
SOUND_CELLS = $(foreach c,tube2k2drive dingdong riot endless choruz fcomp pulteq openfilter filter eq comp drive plate stardust_lpd alienator vacmod tube2k2m drop grains tresonator glitch openrig tuner spring bbd delay ps101 comb resonator metasonix comp3630 bbe362,$(c)_test)
test_insert_sounds: test_insert_sounds.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp $(wildcard ../src/*/*/presets.txt) $(SOUND_CELLS)
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_insert_sounds.cpp ../src/CELLS/CellHost.cpp -lpthread

# the DELAY: its taps on the sample, its loop, its freeze, through the cell
delay_test: ../src/MIXER/DELAY/main.cpp ../src/MIXER/DELAY/Delay.hpp ../src/MIXER/DELAY/presets.txt $(CELL_DEPS) sections_rack_delay.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/DELAY/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_delay.o -lpthread
test_delay: test_delay.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp delay_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_delay.cpp ../src/CELLS/CellHost.cpp -lpthread
# RIOT and ENDLESS: the drum compressor and the sustainer, through their cells
riot_test: ../src/MIXER/RIOT/main.cpp ../src/MIXER/RIOT/Riot.hpp ../src/CELLS/cell/Halfband.hpp ../src/MIXER/RIOT/presets.txt $(CELL_DEPS) sections_rack_riot.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/RIOT/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_riot.o -lpthread
endless_test: ../src/MIXER/ENDLESS/main.cpp ../src/MIXER/ENDLESS/Endless.hpp ../src/CELLS/cell/Halfband.hpp ../src/MIXER/ENDLESS/presets.txt $(CELL_DEPS) sections_rack_endless.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/ENDLESS/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_endless.o -lpthread
choruz_test: ../src/MIXER/CHORUZ/main.cpp ../src/MIXER/CHORUZ/Choruz.hpp ../src/MIXER/CHORUZ/presets.txt $(CELL_DEPS) sections_rack_choruz.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/CHORUZ/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_choruz.o -lpthread
test_riot: test_riot.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp riot_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_riot.cpp ../src/CELLS/CellHost.cpp -lpthread
test_endless: test_endless.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp endless_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_endless.cpp ../src/CELLS/CellHost.cpp -lpthread
test_choruz: test_choruz.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp choruz_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_choruz.cpp ../src/CELLS/CellHost.cpp -lpthread
# 2K2DRIVE and DING DONG: the circuits on the bench, and through their cells
tube2k2drive_test: ../src/MIXER/TUBE2K2DRIVE/main.cpp ../src/MIXER/TUBE2K2DRIVE/Drive2k2.hpp ../src/CELLS/cell/Halfband.hpp ../src/MIXER/TUBE2K2DRIVE/presets.txt $(CELL_DEPS) sections_rack_tube2k2drive.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/TUBE2K2DRIVE/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_tube2k2drive.o -lpthread
dingdong_test: ../src/MIXER/DINGDONG/main.cpp ../src/MIXER/DINGDONG/Ring.hpp ../src/CELLS/cell/Halfband.hpp ../src/MIXER/DINGDONG/presets.txt $(CELL_DEPS) sections_rack_dingdong.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/DINGDONG/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_dingdong.o -lpthread
test_2k2drive: test_2k2drive.cpp CellRig.hpp ../src/MIXER/TUBE2K2DRIVE/Drive2k2.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tube2k2drive_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_2k2drive.cpp ../src/CELLS/CellHost.cpp -lpthread
test_dingdong: test_dingdong.cpp CellRig.hpp ../src/MIXER/DINGDONG/Ring.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp dingdong_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_dingdong.cpp ../src/CELLS/CellHost.cpp -lpthread
# FCOMP: FCompressor's engine, with its own flags; and the tool that writes the cell's tables from it
FC = ../src/MIXER/FCOMP
FC_SRC = $(wildcard $(FC)/upstream/fcdsp/*/*.cpp $(FC)/upstream/fcdsp/*/*/*.cpp $(FC)/upstream/fcdsp/*/*/*/*.cpp)
FC_FLAGS = -std=c++20 -ffp-contract=off -isystem $(FC)/upstream $(if $(filter x86_64,$(shell uname -m)),-mavx2 -mfma)
FC_OBJ = $(patsubst $(FC)/upstream/%.cpp,fcdspobj/%.o,$(FC_SRC))
fcdspobj/%.o: $(FC)/upstream/%.cpp
	@mkdir -p $(@D)
	$(CXX) -O3 -w $(FC_FLAGS) -fno-math-errno -fno-trapping-math -c -o $@ $<
fcdsp.a: $(FC_OBJ)
	rm -f $@ && $(AR) rcs $@ $^
fcomp_tables: $(FC)/tables.cpp $(FC)/Model.hpp $(wildcard $(FC)/upstream/factory/*.inc) fcdsp.a
	$(PROGRAM) $(CXXFLAGS) $(FC_FLAGS) -I$(FC) -o $@ $(FC)/tables.cpp fcdsp.a
fcomp_test: $(FC)/main.cpp $(FC)/Model.hpp $(FC)/panel.lua $(FC)/models.lua $(FC)/presets.txt $(RACK_LUA) $(CELL_DEPS) fcdsp.a
	$(CC) -c -o sections_fc.o $(RACK_DEFS) -DCELL_UI_LUA_DATA='"$(abspath $(FC)/models.lua)"' -DCELL_UI_LUA='"$(abspath $(FC)/panel.lua)"' -DCELL_PRESETS='"$(abspath $(FC)/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 $(FC_FLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ $(FC)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_fc.o fcdsp.a -lpthread
test_fcomp: test_fcomp.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp fcomp_test fcomp_tables
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_fcomp.cpp ../src/CELLS/CellHost.cpp -lpthread
# PULTEQ: the network's class is made by Faust, by hand (faust.sh)
PQ = ../src/MIXER/PULTEQ
pulteq_test: $(PQ)/main.cpp $(PQ)/Engine.hpp $(PQ)/Pultec.hpp $(PQ)/Faust.hpp ../src/CELLS/cell/Halfband.hpp $(PQ)/presets.txt $(CELL_DEPS) sections_rack_pulteq.o
	$(PROGRAM) $(CXXFLAGS) -std=c++20 -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ $(PQ)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_pulteq.o -lpthread
test_pulteq: test_pulteq.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp pulteq_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_pulteq.cpp ../src/CELLS/CellHost.cpp -lpthread
# OPENFILTER: OpenFilter's engine
OF = ../src/MIXER/OPENFILTER
OF_SRC = $(wildcard $(OF)/upstream/dsp/*.cpp $(OF)/upstream/dsp/*/*.cpp)
OF_HDR = $(wildcard $(OF)/upstream/dsp/*.h $(OF)/upstream/dsp/*/*.h)
OF_OBJ = $(patsubst $(OF)/upstream/%.cpp,ofdspobj/%.o,$(OF_SRC))
ofdspobj/%.o: $(OF)/upstream/%.cpp $(OF_HDR)
	@mkdir -p $(@D)
	$(CXX) -std=c++20 -O3 -w -fno-math-errno -fno-trapping-math -fcx-limited-range -c -o $@ $<
ofdsp.a: $(OF_OBJ)
	rm -f $@ && $(AR) rcs $@ $^
openfilter_test: $(OF)/main.cpp $(OF)/Picture.hpp $(OF)/presets.txt $(OF_HDR) $(CELL_DEPS) sections_rack_openfilter.o ofdsp.a
	$(PROGRAM) $(CXXFLAGS) -std=c++20 -O2 -isystem $(OF)/upstream -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ $(OF)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_openfilter.o ofdsp.a -lpthread
test_openfilter: test_openfilter.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp openfilter_test ofdsp.a
	$(PROGRAM) $(CXXFLAGS) -std=c++20 -O2 $(SAN) $(INC) -isystem $(OF)/upstream -o $@ test_openfilter.cpp ../src/CELLS/CellHost.cpp ofdsp.a -lpthread
ps101_test: ../src/MIXER/PS101/main.cpp $(CELL_DEPS) sections_rack_ps101.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -o $@ ../src/MIXER/PS101/main.cpp ../src/CELLS/runtime/Cell.cpp sections_rack_ps101.o -lpthread
test_ps101: test_ps101.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp ps101_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_ps101.cpp ../src/CELLS/CellHost.cpp -lpthread
# METASONIX: the four units' netlists solved by ms::Net, -O3 as the build has them
MS = ../src/MIXER/METASONIX
MS_SRC = $(MS)/main.cpp $(MS)/Net.cpp $(MS)/Boards.cpp
metasonix_test: $(MS_SRC) $(MS)/Net.hpp $(MS)/Boards.hpp $(MS)/Tubes.hpp $(MS)/panel.lua $(RACK_LUA) $(MS)/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_ms.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath $(MS)/panel.lua)"' -DCELL_PRESETS='"$(abspath $(MS)/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O3 -I../src -I../src/CELLS -I../src/CELLS/runtime -I$(MS) -o $@ $(MS_SRC) ../src/CELLS/runtime/Cell.cpp sections_ms.o -lpthread
test_metasonix: test_metasonix.cpp $(MS)/Tubes.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp metasonix_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I$(MS) -o $@ test_metasonix.cpp ../src/CELLS/CellHost.cpp -lpthread
# lemus's circuits, the 3630 and the BBE 362, each as its cell and alone
A3630 = ../src/MIXER/COMP3630/upstream
BBE362 = ../src/MIXER/BBE362/upstream
A3630_SRC = $(A3630)/a3630/core/unit.cpp $(A3630)/a3630/core/oversampler.cpp
BBE362_SRC = $(BBE362)/bbe362/core/unit.cpp $(BBE362)/bbe362/core/oversampler.cpp $(BBE362)/bbe362/core/xr1071.cpp
comp3630_test: ../src/MIXER/COMP3630/main.cpp $(A3630_SRC) $(wildcard $(A3630)/a3630/core/*.h) ../src/MIXER/COMP3630/panel.lua $(RACK_LUA) ../src/MIXER/COMP3630/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_a3.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/COMP3630/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/COMP3630/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -I$(A3630) -o $@ ../src/MIXER/COMP3630/main.cpp $(A3630_SRC) ../src/CELLS/runtime/Cell.cpp sections_a3.o -lpthread
bbe362_test: ../src/MIXER/BBE362/main.cpp $(BBE362_SRC) $(wildcard $(BBE362)/bbe362/core/*.h) ../src/MIXER/BBE362/panel.lua $(RACK_LUA) ../src/MIXER/BBE362/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_be.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../src/MIXER/BBE362/panel.lua)"' -DCELL_PRESETS='"$(abspath ../src/MIXER/BBE362/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../src/CELLS/runtime -I$(BBE362) -o $@ ../src/MIXER/BBE362/main.cpp $(BBE362_SRC) ../src/CELLS/runtime/Cell.cpp sections_be.o -lpthread
test_lemus: test_lemus.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp comp3630_test bbe362_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I$(A3630) -I$(BBE362) -o $@ test_lemus.cpp $(A3630_SRC) $(BBE362_SRC) ../src/CELLS/CellHost.cpp -lpthread
# lemus's QUADRAVERB PLUS: the unit's board running its firmware; the test has the cell in it, and looks into its memory
QV = ../src/MIXER/QUADRAVERB
QV_SRC = $(wildcard $(QV)/upstream/qv/core/*.cpp)
QV_FLAGS = -O2 -I../src/CELLS/runtime -I$(QV) -I$(QV)/upstream -DQUADRAVERB_ROM='"$(abspath $(QV_ROM))"'
QV_DEPS = $(QV)/main.cpp $(QV)/Controls.hpp $(QV)/Rom.S $(QV_SRC) $(wildcard $(QV)/upstream/qv/core/*.h) $(QV_ROM) $(CELL_DEPS)
quadraverb_test: $(QV_DEPS) $(QV)/panel.lua $(QV)/programs.lua $(QV)/presets.txt ../src/CELLS/runtime/neon.lua $(RACK_LUA)
	$(CC) -c -o sections_qv.o -DCELL_UI_LUA='"$(abspath $(QV)/panel.lua)"' $(RACK_DEFS) -DCELL_UI_LUA_DATA='"$(abspath $(QV)/programs.lua)"' -DCELL_PRESETS='"$(abspath $(QV)/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(CC) -c -o rom_qv.o -DQUADRAVERB_ROM='"$(abspath $(QV_ROM))"' $(QV)/Rom.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS $(QV_FLAGS) -o $@ $(QV)/main.cpp $(QV_SRC) ../src/CELLS/runtime/Cell.cpp sections_qv.o rom_qv.o -lpthread
test_quadraverb: test_quadraverb.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp quadraverb_test
	$(PROGRAM) $(CXXFLAGS) $(INC) $(QV_FLAGS) -o $@ test_quadraverb.cpp $(QV_SRC) ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_qv.o -lpthread
# LEX224: Cineol-X's engine; the test has the cell in it, beside the engine alone
LX = ../src/MIXER/LEX224
LX_FLAGS = -std=c++20 -O2 -w -ffp-contract=off -include cmath -I../src -I../src/CELLS -I../src/CELLS/runtime -I$(LX) -I$(LX)/upstream
LX_DEPS = $(LX)/main.cpp $(LX)/Describe.hpp $(LX)/Rom.S $(LX)/rom/lex224.bank $(LX)/rom/lex224xl.bank $(CELL_DEPS)
lex224_test: $(LX_DEPS) $(LX)/panel.lua $(LX)/pages.lua $(LX)/presets.txt $(RACK_LUA)
	$(CC) -c -o sections_lx.o -DCELL_UI_LUA='"$(abspath $(LX)/panel.lua)"' $(RACK_DEFS) -DCELL_UI_LUA_DATA='"$(abspath $(LX)/pages.lua)"' -DCELL_PRESETS='"$(abspath $(LX)/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(CC) -c -o rom_lx.o -DLEX224_BANK='"$(abspath $(LX)/rom/lex224.bank)"' -DLEX224_XL_BANK='"$(abspath $(LX)/rom/lex224xl.bank)"' $(LX)/Rom.S
	$(PROGRAM) $(CXXFLAGS) $(LX_FLAGS) -o $@ $(LX)/main.cpp $(LX)/upstream/native-hall/core/hall.cpp ../src/CELLS/runtime/Cell.cpp sections_lx.o rom_lx.o -lpthread
test_lex224: test_lex224.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp lex224_test
	$(PROGRAM) $(CXXFLAGS) $(INC) $(LX_FLAGS) -o $@ test_lex224.cpp $(LX)/upstream/native-hall/core/hall.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_lx.o -lpthread
# lemus's TR-707, its sound board alone
T7 = ../src/DRUMS/TR707
T7_SRC = $(wildcard $(T7)/upstream/tr707/core/*.cpp)
T7_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(T7) -I$(T7)/upstream -I$(T7)/upstream/tr707/core
T7_DEPS = $(T7)/main.cpp $(T7)/Describe.hpp $(T7)/Rom.S $(T7_SRC) $(wildcard $(T7)/upstream/tr707/core/*.h) $(T7_ROMS) $(CELL_DEPS)
tr707_test: $(T7_DEPS) $(T7)/panel.lua ../src/CELLS/runtime/neon.lua
	$(CC) -c -o rom_t7.o -Wa,-I$(abspath $(T7)/rom) $(T7)/Rom.S
	$(CC) -c -o sections_t7.o -DCELL_UI_LUA='"$(abspath $(T7)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(T7_FLAGS) -o $@ $(T7)/main.cpp $(T7_SRC) ../src/CELLS/runtime/Cell.cpp rom_t7.o sections_t7.o -lpthread
test_tr707: test_tr707.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp tr707_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(T7_FLAGS) -o $@ test_tr707.cpp $(T7_SRC) ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_t7.o sections_t7.o -lpthread
# lemus's HR-16:B and R-100, likewise
HR_SRC = $(wildcard ../src/DRUMS/HR16B/upstream/hr16/core/*.cpp)
KR_SRC = $(wildcard ../src/DRUMS/R100/upstream/r100/core/*.cpp)
BOARD_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime
BOARD_DEPS = ../src/CELLS/runtime/BoardPlayer.hpp ../src/CELLS/runtime/neon.lua $(CELL_DEPS)
hr16b_test: $(wildcard ../src/DRUMS/HR16B/*.*) $(HR_SRC) $(HR_ROMS) $(BOARD_DEPS)
r100_test: $(wildcard ../src/DRUMS/R100/*.*) $(KR_SRC) $(KR_ROMS) $(BOARD_DEPS)
hr16b_test r100_test: %_test:
	$(CC) -c -o rom_$*.o -Wa,-I$(abspath $(call cell,$*)/rom) $(call cell,$*)/Rom.S
	$(CC) -c -o sections_$*.o -DCELL_UI_LUA='"$(abspath $(call cell,$*)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(BOARD_FLAGS) -I$(call cell,$*) -I$(call cell,$*)/upstream -o $@ $(call cell,$*)/main.cpp $(wildcard $(call cell,$*)/upstream/*/core/*.cpp) ../src/CELLS/runtime/Cell.cpp rom_$*.o sections_$*.o -lpthread
test_hr16b test_r100: test_%: test_%.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp %_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(BOARD_FLAGS) -I$(call cell,$*) -I$(call cell,$*)/upstream -o $@ $< $(wildcard $(call cell,$*)/upstream/*/core/*.cpp) ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_$*.o sections_$*.o -lpthread
# MACHINA: the drum models of test_machina as the cell
MA_FLAGS = $(BOARD_FLAGS) -I../src/DRUMS/MACHINA -I../src/DRUMS/R100/upstream
MA_DEPS = $(wildcard ../src/DRUMS/MACHINA/*.*) ../src/DRUMS/R100/upstream/r100/core/resampler.h $(BOARD_DEPS)
machina_test: $(MA_DEPS)
	$(CC) -c -o sections_ma.o -DCELL_UI_LUA='"$(abspath ../src/DRUMS/MACHINA/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath ../src/DRUMS/MACHINA/kits.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(MA_FLAGS) -o $@ ../src/DRUMS/MACHINA/main.cpp ../src/CELLS/runtime/Cell.cpp sections_ma.o -lpthread
test_machina_cell: test_machina_cell.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp machina_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(MA_FLAGS) -o $@ test_machina_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp sections_ma.o -lpthread
# lemus's RY30: its voices written down first by its own firmware, which the test runs beside the cell
RY = ../src/DRUMS/RY30
RY_CORE = $(RY)/upstream/ry30/core
RY_UNIT = $(patsubst %,$(RY_CORE)/%.cpp,machine board tg analog hd6303y)
RY_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(RY) -I$(RY)/upstream
RY_DEPS = $(wildcard $(RY)/*.*) $(wildcard $(RY_CORE)/*) $(BOARD_DEPS)
ry30_capture: $(RY)/capture/capture.cpp $(RY)/Voices.hpp $(wildcard $(RY_CORE)/*)
	$(PROGRAM) -std=c++20 -O2 -w -I$(RY)/upstream -o $@ $(RY)/capture/capture.cpp $(RY_UNIT)
ry30_voices.bin: ry30_capture $(RY_ROMS)
	./ry30_capture $(RY_ROMS) $@
rom_ry30.o: ry30_voices.bin $(RY)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(RY)/rom) -Wa,-I$(CURDIR) $(RY)/Rom.S
ry30_test: $(RY_DEPS) rom_ry30.o
	$(CC) -c -o sections_ry30.o -DCELL_UI_LUA='"$(abspath $(RY)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(RY_FLAGS) -o $@ $(RY)/main.cpp $(RY_CORE)/tg.cpp $(RY_CORE)/analog.cpp ../src/CELLS/runtime/Cell.cpp rom_ry30.o sections_ry30.o -lpthread
test_ry30: test_ry30.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ry30_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(RY_FLAGS) -o $@ test_ry30.cpp $(RY_UNIT) ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_ry30.o sections_ry30.o -lpthread
# lemus's Korg M1: its battery RAM filled first by its own OS taking in the factory sounds
M1 = ../src/POLY/KORGM1
M1_CORE = $(M1)/upstream/korgm1/core
M1_OBJ = $(patsubst %,m1_obj/%.o,machine board tg vdf mde v50 nec/nec)
M1_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(M1) -isystem $(M1)/upstream
M1_DEPS = $(wildcard $(M1)/*.*) $(CELL_DEPS) m1_obj/m1.a rom_m1.o
m1_obj/%.o: $(M1_CORE)/%.cpp $(wildcard $(M1_CORE)/* $(M1_CORE)/nec/*)
	@mkdir -p $(@D)
	$(CXX) -std=c++20 -O3 -w -I$(M1)/upstream -c -o $@ $<
m1_obj/m1.a: $(M1_OBJ)
	ar rcs $@ $^
m1_capture: $(M1)/capture/capture.cpp $(M1_CORE)/preload.cpp m1_obj/m1.a
	$(CXX) -std=c++20 -O2 -w -I$(M1)/upstream -o $@ $(M1)/capture/capture.cpp $(M1_CORE)/preload.cpp m1_obj/m1.a
m1_ram.bin: m1_capture $(M1_ROMS)
	./m1_capture $(addprefix $(M1)/rom/,m1_ic32.bin m1_ic23.bin M1preld.syx) $@
rom_m1.o: m1_ram.bin $(M1)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(M1)/rom) -Wa,-I$(CURDIR) $(M1)/Rom.S
korgm1_test: $(M1_DEPS) ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_m1.o -DCELL_UI_LUA='"$(abspath $(M1)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(M1)/programs.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(M1_FLAGS) -I../src -I../src/CELLS -o $@ $(M1)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_m1.o rom_m1.o m1_obj/m1.a -lpthread
test_korgm1: test_korgm1.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp korgm1_test
	$(PROGRAM) $(CXXFLAGS) $(M1_FLAGS) $(INC) -o $@ test_korgm1.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_m1.o m1_obj/m1.a -lpthread
# lemus's Access Virus C, on dsp56300's DSP56300
VC = ../src/POLY/VIRUSC
VC_CORE = $(VC)/upstream/virusc/core
VC_SOURCES = $(shell find $(VC_CORE) -name '*.cpp')
VC_OBJ = $(patsubst $(VC_CORE)/%.cpp,vc_obj/%.o,$(VC_SOURCES))
VC_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(VC) -isystem $(VC)/upstream -isystem $(VC_CORE)/dsp56300 -isystem $(VC_CORE)/dsp56300/asmjit/src
vc_obj/%.o: $(VC_CORE)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -MMD -std=c++17 -O3 -w -DASMJIT_STATIC -DDSP56300_DEBUGGER=0 -fconstexpr-loop-limit=10000000 -I$(VC)/upstream -I$(VC_CORE)/dsp56300 -I$(VC_CORE)/dsp56300/asmjit/src -c -o $@ $<
-include $(VC_OBJ:.o=.d)
vc_obj/vc.a: $(VC_OBJ)
	ar rcs $@ $^
rom_vc.o: $(VC_ROM) $(VC)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(VC)/rom) $(VC)/Rom.S
virusc_test: $(wildcard $(VC)/*.*) $(CELL_DEPS) vc_obj/vc.a rom_vc.o ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_vc.o -DCELL_UI_LUA='"$(abspath $(VC)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(VC)/programs.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(VC_FLAGS) -I../src -I../src/CELLS -o $@ $(VC)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_vc.o rom_vc.o vc_obj/vc.a -lpthread
test_virusc: test_virusc.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp virusc_test
	$(PROGRAM) $(CXXFLAGS) $(VC_FLAGS) $(INC) -o $@ test_virusc.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_vc.o vc_obj/vc.a -lpthread
# the synthesizer of vacuum tubes, with its tubes' files in it
VALVE = ../src/POLY/VALVE
VALVE_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(VALVE) -I$(MS)
VALVE_DEPS = $(wildcard $(VALVE)/*.*) $(MS)/Tubes.hpp ../src/CELLS/runtime/Asleep.hpp
tubes_valve.o: $(wildcard $(VALVE)/tubes/*) $(VALVE)/Tubes.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(VALVE)/tubes) $(VALVE)/Tubes.S
valve_test: $(VALVE_DEPS) $(CELL_DEPS) tubes_valve.o ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_valve.o -DCELL_UI_LUA='"$(abspath $(VALVE)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(VALVE)/presets.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(VALVE_FLAGS) -I../src -I../src/CELLS -o $@ $(VALVE)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_valve.o tubes_valve.o -lpthread
test_valve: test_valve.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp valve_test
	$(PROGRAM) $(CXXFLAGS) $(VALVE_FLAGS) $(INC) -o $@ test_valve.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp tubes_valve.o -lpthread
# six voices of the Pro-One's board
P6 = ../src/POLY/PRO600
P6_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(P6)
P6_DEPS = $(wildcard $(P6)/*.*) ../src/CELLS/runtime/Asleep.hpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/ACID/PROONE/ProOneBoard.hpp ../src/ACID/PROONE/ProOneCircuit.hpp
pro600_test: $(P6_DEPS) $(CELL_DEPS) ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_p6.o -DCELL_UI_LUA='"$(abspath $(P6)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(P6)/presets.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(P6_FLAGS) -I../src -I../src/CELLS -o $@ $(P6)/main.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/CELLS/runtime/Cell.cpp sections_p6.o -lpthread
test_pro600: test_pro600.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp pro600_test
	$(PROGRAM) $(CXXFLAGS) $(P6_FLAGS) $(INC) -o $@ test_pro600.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp -lpthread
# the PPG Wave 2.3's own software on a 6809, and its voice boards
PPG = ../src/POLY/PPG
PPG_FLAGS = -std=c++20 -O2 -Wno-psabi -I../src/CELLS/runtime -I$(PPG)
PPG_DEPS = $(wildcard $(PPG)/*.*) ../src/CELLS/runtime/Asleep.hpp
rom_ppg.o: $(PPG_ROMS) $(PPG)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(PPG)/rom) $(PPG)/Rom.S
ppg_test: $(PPG_DEPS) $(CELL_DEPS) rom_ppg.o ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_ppg.o -DCELL_UI_LUA='"$(abspath $(PPG)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(PPG)/programs.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(PPG_FLAGS) -I../src -I../src/CELLS -o $@ $(PPG)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_ppg.o rom_ppg.o -lpthread
test_ppg: test_ppg.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ppg_test
	$(PROGRAM) $(CXXFLAGS) $(PPG_FLAGS) $(INC) -o $@ test_ppg.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_ppg.o -lpthread
# the DX7 on Dexed's engine
DX = ../src/POLY/DEXED
DX_SRC = $(wildcard $(DX)/upstream/source/*.cpp $(DX)/upstream/source/*/*.cpp $(DX)/upstream/source/*/*.cc)
DX_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(DX) -isystem $(DX)/upstream/source -isystem $(DX)/shims/include
DX_DEPS = $(wildcard $(DX)/*.* $(DX)/shims/*/*.* $(DX)/upstream/source/*.h $(DX)/upstream/source/*/*.h) ../src/CELLS/runtime/Asleep.hpp
dx_obj/engine.a: $(DX_SRC) $(DX_DEPS)
	mkdir -p dx_obj && cd dx_obj && $(CXX) -std=c++20 -O2 -w -I../$(DX)/upstream/source -I../$(DX)/shims/include -c $(addprefix ../,$(DX_SRC)) && $(AR) rcs engine.a *.o
	$(CC) -c -o dx_obj/voices.o -Wa,-I$(abspath $(DX)/voices) $(DX)/Voices.S
dexed_test: $(DX_DEPS) $(CELL_DEPS) dx_obj/engine.a ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_dx.o -DCELL_UI_LUA='"$(abspath $(DX)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(DX)/algorithms.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(DX_FLAGS) -I../src -I../src/CELLS -o $@ $(DX)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_dx.o dx_obj/voices.o dx_obj/engine.a -lpthread
test_dexed: test_dexed.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp dexed_test
	$(PROGRAM) $(CXXFLAGS) $(DX_FLAGS) $(INC) -o $@ test_dexed.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp dx_obj/voices.o dx_obj/engine.a -lpthread
# the 99€ page's rack
RK = ../src/99E/MODULAR
RK_FLAGS = -std=c++20 -O2 -I../src/CELLS/runtime -I$(RK) -isystem $(RK)/fv1/upstream
RK_FV1 = fv1_engine.o fv1_spinasm.o   # its Spin FV-1, as it came
fv1_%.o: $(RK)/fv1/upstream/%.cpp $(wildcard $(RK)/fv1/upstream/fv1/*)
	$(CXX) -std=c++20 -O2 -w -I$(RK)/fv1/upstream -c -o $@ $<
modular_test: $(wildcard $(RK)/*.* $(RK)/faust/*.* $(RK)/fv1/*.*) $(RK_FV1) $(CELL_DEPS) ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_md.o -DCELL_UI_LUA='"$(abspath $(RK)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(RK)/patches.lua)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(RK_FLAGS) -I../src -I../src/CELLS -o $@ $(RK)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_md.o $(RK_FV1) -lpthread -ldl
test_modular: test_modular.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(wildcard $(RK)/*.* $(RK)/faust/*.* $(RK)/fv1/*.*) modular_test
	$(PROGRAM) $(CXXFLAGS) $(RK_FLAGS) $(INC) -o $@ test_modular.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp $(RK_FV1) -lpthread -ldl
# gearmulator's JD-990, likewise; its effects chips interpreted, and the waves of whichever ROMs are here
JD = ../src/POLY/JD990
JD_SRC = $(shell find $(JD)/upstream -name '*.cpp' -not -path '*/asmjit/*' -not -name 'jit_x64_*')
JD_OBJ = $(patsubst $(JD)/upstream/%.cpp,jd_obj/%.o,$(JD_SRC))
JD_FLAGS = -std=c++20 -O2 -DCHIPS_FORCE_NO_JIT=1 $(addprefix -isystem $(JD)/upstream/,. ronaldo framework cpu cpu/dsp56300/source)
JD_WAVES =
ifneq ($(wildcard $(JD)/rom/jd990_wc.bin),)
JD_WAVES = $(addprefix $(JD)/rom/,jd990_wa.bin jd990_wb.bin jd990_wc.bin)
else ifneq ($(wildcard $(JD)/rom/roland_jd800_waverom3.bin),)
JD_WAVES = $(addprefix $(JD)/rom/,roland_jd800_waverom1.bin roland_jd800_waverom2.bin roland_jd800_waverom3.bin)
endif
JD_DEPS = $(JD)/main.cpp $(JD)/Controls.hpp $(JD)/Texts.hpp $(JD)/Describe.hpp $(JD)/Waves.hpp jd990.a rom_jd.o $(CELL_DEPS)
jd_obj/%.o: $(JD)/upstream/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(JD_FLAGS) -O3 -w -c -o $@ $<
jd990.a: $(JD_OBJ)
	ar rcs $@ $^
rom_jd.o: $(JD)/Rom.S $(JD_ROM) $(JD_WAVES)
	$(CC) -c -o $@ -DJD990_FIRMWARE='"$(abspath $(JD_ROM))"' $(if $(JD_WAVES),-DJD990_WAVES_A='"$(abspath $(word 1,$(JD_WAVES)))"' -DJD990_WAVES_B='"$(abspath $(word 2,$(JD_WAVES)))"' -DJD990_WAVES_C='"$(abspath $(word 3,$(JD_WAVES)))"') $<
jd990_test: $(JD_DEPS) $(JD)/panel.lua $(JD)/programs.lua $(JD)/presets.txt ../src/CELLS/runtime/neon.lua
	$(CC) -c -o sections_jd.o -DCELL_UI_LUA='"$(abspath $(JD)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../src/CELLS/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(JD)/programs.lua)"' -DCELL_PRESETS='"$(abspath $(JD)/presets.txt)"' ../src/CELLS/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(JD_FLAGS) -I../src -I../src/CELLS -I../src/CELLS/runtime -I$(JD) -o $@ $(JD)/main.cpp ../src/CELLS/runtime/Cell.cpp sections_jd.o rom_jd.o jd990.a -lpthread
test_jd990: test_jd990.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp jd990_test
	$(PROGRAM) $(CXXFLAGS) $(JD_FLAGS) $(INC) -I../src/CELLS/runtime -I$(JD) -o $@ test_jd990.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/runtime/Cell.cpp rom_jd.o jd990.a -lpthread
test_comb: test_comb.cpp ../src/MIXER/COMB/upstream/CombFilterDSP.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp comb_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../src/MIXER/COMB/upstream -o $@ test_comb.cpp ../src/CELLS/CellHost.cpp -lpthread

# the panels: the sections read back, the made panel, the Lua's hooks and drawing
CELLUI_SRC = ../src/CELLS/CellUi.cpp ../src/UI/Widgets/Typing.cpp ../src/CORE/Png.cpp ../libctrlr/src/ctrlr.cpp
CELLUI_INC = -DCTRLR_STATIC -I../libctrlr/include -isystem $(CHIP_TP)/json -isystem $(CHIP_TP)/lua
test_cellui: test_cellui.cpp machina_test valve_test pro600_test dexed_test modular_test $(CELLUI_SRC) ../src/CELLS/CellUi.hpp ../libctrlr/include/ctrlr/ctrlr.hpp lua.a stardust_lpd_test alienator_test tresonator_test glitch_test openrig_test sher_test tuner_test resonator_test comb_test delay_test riot_test endless_test choruz_test tube2k2drive_test dingdong_test fcomp_test pulteq_test openfilter_test ps101_test metasonix_test tube2k2m_test comp3630_test bbe362_test bbd_test filter_test spring_test stardust_rack_test drive_test vacmod_test drop_test grains_test eq_test comp_test plate_test $(if $(QV_ROM),quadraverb_test) $(if $(LX_BANKS),lex224_test) $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(PPG_HERE),ppg_test) $(if $(VC_ROM),virusc_test)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -I../src/CELLS/runtime -isystem ../src/99E/MODULAR/fv1/upstream -o $@ test_cellui.cpp $(CELLUI_SRC) ../src/CELLS/runtime/Cell.cpp lua.a -lpthread

# the rack finds the cell where the app would: cells/stardust_lpd (TWONK_CELLS=./cells)
CELLRACK_SRC = ../src/CELLS/CellRack.cpp ../src/CELLS/SynthCell.cpp $(SYNTH_UNITS) ../src/LOOP/LoopCell.cpp ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp ../src/AUDIO/LevelMeter.cpp ../src/CELLS/CellCatalog.cpp ../src/CELLS/CellHost.cpp ../src/CORE/Parameters.cpp ../src/MIXER/Effects.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/MIXER/COMP/Compressor.cpp $(CELLUI_SRC)
test_insert_presets: test_insert_presets.cpp ../src/MIXER/InsertPresets.cpp ../src/MIXER/InsertPresets.hpp $(CELLRACK_SRC) resonator_test comb_test filter_test glitch_test openrig_test delay_test riot_test endless_test choruz_test tube2k2drive_test dingdong_test fcomp_test pulteq_test openfilter_test sher_test spring_test bbd_test ps101_test metasonix_test comp3630_test bbe362_test $(if $(QV_ROM),quadraverb_test) $(if $(LX_BANKS),lex224_test) $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(PPG_HERE),ppg_test) $(if $(VC_ROM),virusc_test) lua.a
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -o $@ test_insert_presets.cpp ../src/MIXER/InsertPresets.cpp $(CELLRACK_SRC) lua.a -lpthread

test_cellrack: test_cellrack.cpp valve_test pro600_test dexed_test modular_test $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(PPG_HERE),ppg_test) $(if $(VC_ROM),virusc_test) $(CELLRACK_SRC) ../src/CELLS/CellMidi.hpp ../src/CELLS/CellRack.hpp ../src/CELLS/CellHost.hpp ../src/CELLS/CellUi.hpp ../src/CELLS/cell/Abi.hpp ../src/LOOP/LoopCell.hpp stardust_lpd_test alienator_test vacmod_test tube2k2m_test spring_test bbd_test drop_test grains_test tresonator_test glitch_test openrig_test sher_test tuner_test delay_test riot_test endless_test choruz_test tube2k2drive_test dingdong_test fcomp_test pulteq_test openfilter_test $(INSERT_CELLS) lua.a
	mkdir -p cells && cp stardust_lpd_test cells/stardust_lpd && cp alienator_test cells/alienator && cp vacmod_test cells/vacmod && cp tube2k2m_test cells/tube2k2m && cp spring_test cells/spring && cp bbd_test cells/bbd && cp drop_test cells/drop && cp grains_test cells/grains && cp tresonator_test cells/tresonator && cp glitch_test cells/glitch && cp openrig_test cells/openrig && cp sher_test cells/sher && cp tuner_test cells/tuner && cp delay_test cells/delay && cp riot_test cells/riot && cp endless_test cells/endless && cp choruz_test cells/choruz && cp fcomp_test cells/fcomp && cp pulteq_test cells/pulteq && cp openfilter_test cells/openfilter && cp tube2k2drive_test cells/tube2k2drive && cp dingdong_test cells/dingdong \
	    && cp filter_test cells/filter && cp eq_test cells/eq && cp comp_test cells/comp && cp drive_test cells/drive && cp plate_test cells/plate
	$(if $(JD_ROM),cp jd990_test cells/jd990,rm -f cells/jd990)
	$(if $(M1_HERE),cp korgm1_test cells/korgm1,rm -f cells/korgm1)
	$(if $(VC_ROM),cp virusc_test cells/virusc,rm -f cells/virusc)
	$(if $(PPG_HERE),cp ppg_test cells/ppg,rm -f cells/ppg)
	cp valve_test cells/valve
	cp pro600_test cells/pro600
	cp dexed_test cells/dexed
	cp modular_test cells/modular
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -o $@ test_cellrack.cpp $(CELLRACK_SRC) lua.a -lpthread

test_screens: test_screens.cpp ../src/UI/Screens.hpp ../src/UI/Backlight.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_screens.cpp
test_linkwatch: test_linkwatch.cpp ../src/CORE/LinkWatch.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_linkwatch.cpp
test_schaltwerk: test_schaltwerk.cpp ../src/NOTES/SCHALTWERK/Schaltwerk.cpp ../src/NOTES/SEQ1601/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp ../src/NOTES/SCHALTWERK/Schaltwerk.hpp ../src/NOTES/KeyTrigger.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem $(CHIP_TP)/json -o $@ test_schaltwerk.cpp ../src/NOTES/SCHALTWERK/Schaltwerk.cpp ../src/NOTES/SEQ1601/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp

test_additive: test_additive.cpp ../src/DRONE/Additive.cpp ../src/DRONE/Additive.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_additive.cpp ../src/DRONE/Additive.cpp

# needs libsndfile: run in the build container (../build.sh shell, or podman run ... make test_net)
test_net: test_net.cpp ../src/CORE/Sha256.cpp ../src/LOOP/LoopRecorder.cpp ../src/LOOP/LoopRecorder.hpp ../src/AUDIO/MasterTap.hpp ../src/CORE/Sha256.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_net.cpp ../src/CORE/Sha256.cpp ../src/LOOP/LoopRecorder.cpp -lsndfile -lpthread

bench_additive: test_additive.cpp ../src/DRONE/Additive.cpp ../src/DRONE/Additive.hpp
	$(PROGRAM) -O2 -std=c++17 $(INC) -o $@ test_additive.cpp ../src/DRONE/Additive.cpp

test_wasp: test_wasp.cpp ../src/ACID/WASP/Wasp.cpp ../src/NOTES/StepSeq.cpp ../src/ACID/WASP/Wasp.hpp ../src/NOTES/StepSeq.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_wasp.cpp ../src/ACID/WASP/Wasp.cpp ../src/NOTES/StepSeq.cpp

test_pif: test_pif.cpp ../src/ACID/PIF/Pif.cpp ../src/ACID/LAIKA/Laika.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/PIF/Pif.hpp ../src/ACID/LAIKA/Laika.hpp ../src/ACID/SovietParts.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_pif.cpp ../src/ACID/PIF/Pif.cpp ../src/ACID/LAIKA/Laika.cpp ../src/NOTES/StepSeq.cpp

test_lama: test_lama.cpp ../src/ACID/LAMA/Lama.cpp ../src/ACID/LAMA/Voices.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/LAMA/Lama.hpp ../src/ACID/SovietParts.hpp ../src/ACID/LAMA/Voices.hpp $(wildcard ../src/ACID/LAMA/voices/*.voice)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_lama.cpp ../src/ACID/LAMA/Lama.cpp ../src/ACID/LAMA/Voices.cpp ../src/NOTES/StepSeq.cpp

test_mangler: test_mangler.cpp ../src/ACID/MANGLER/Mangler.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/MANGLER/Mangler.hpp ../src/ACID/SovietParts.hpp mangler.a
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_mangler.cpp ../src/ACID/MANGLER/Mangler.cpp ../src/NOTES/StepSeq.cpp mangler.a
test_avr: test_avr.cpp $(AVR_DEPS) avr/timers.hex ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/SovietParts.hpp
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_avr.cpp ../src/ACID/AVR/Avr.cpp ../src/ACID/AVR/AvrCore.cpp ../src/NOTES/StepSeq.cpp -lpthread
test_lanaudio: test_lanaudio.cpp ../src/NETWORK/LanAudio.cpp ../src/NETWORK/LanAudio.hpp ../src/AUDIO/MasterTap.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_lanaudio.cpp ../src/NETWORK/LanAudio.cpp -lpthread
test_typing: test_typing.cpp ../src/UI/Widgets/Typing.cpp ../src/UI/Widgets/Typing.hpp ../src/MIDI/ComputerKeys.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_typing.cpp ../src/UI/Widgets/Typing.cpp
test_vcs3: test_vcs3.cpp ../src/ACID/VCS3/Vcs3.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/VCS3/Vcs3.hpp ../src/ACID/SovietParts.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_vcs3.cpp ../src/ACID/VCS3/Vcs3.cpp ../src/NOTES/StepSeq.cpp

test_mc202: test_mc202.cpp ../src/ACID/MC202/Mc202.cpp ../src/ACID/MC202/Mc202.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mc202.cpp ../src/ACID/MC202/Mc202.cpp

test_proone: test_proone.cpp ../src/CORE/Parameters.cpp ../src/ACID/PROONE/ProOneSession.hpp ../src/ACID/PROONE/ProOne.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/ACID/PROONE/ProOneBoard.hpp ../src/ACID/PROONE/ProOneCircuit.hpp ../src/NOTES/StepSeq.cpp ../src/MIXER/DRIVE/ToneBender.cpp ../src/ACID/PROONE/ProOne.hpp ../src/NOTES/StepSeq.hpp ../src/MIXER/DRIVE/ToneBender.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_proone.cpp ../src/CORE/Parameters.cpp ../src/ACID/PROONE/ProOne.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/NOTES/StepSeq.cpp ../src/MIXER/DRIVE/ToneBender.cpp

test_proone_board: test_proone_board.cpp ../src/ACID/PROONE/ProOneBoard.cpp ../src/ACID/PROONE/ProOneBoard.hpp ../src/ACID/PROONE/ProOneCircuit.hpp
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_proone_board.cpp ../src/ACID/PROONE/ProOneBoard.cpp

test_swarmatron: test_swarmatron.cpp ../src/DRONE/Swarmatron.cpp ../src/DRONE/Swarmatron.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_swarmatron.cpp ../src/DRONE/Swarmatron.cpp

test_drone: test_drone.cpp ../src/DRONE/Drone.cpp ../src/DRONE/Drone.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_drone.cpp ../src/DRONE/Drone.cpp

FX_SRC = ../src/MIXER/Effects.cpp ../src/MIXER/EQ/Equalizer.cpp ../src/MIXER/COMP/Compressor.cpp
test_mod: test_mod.cpp ../src/MOD/ModEngine.cpp ../src/MOD/ModEngine.hpp $(FX_SRC)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mod.cpp ../src/MOD/ModEngine.cpp $(FX_SRC)

test_mixer: test_mixer.cpp ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp ../src/MIXER/ChannelMixer.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mixer.cpp ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp

test_external: test_external.cpp ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp ../src/MIXER/ExternalDevices.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp ../src/MIXER/ChannelMixer.hpp ../src/MIXER/ExternalLoop.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_external.cpp ../src/MIXER/ChannelMixer.cpp ../src/MIXER/ExternalLoop.cpp ../src/MIXER/ExternalDevices.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp

test_effects: test_effects.cpp $(FX_SRC) ../src/MIXER/PLATE/Plate.cpp ../src/MIXER/Effects.hpp ../src/MIXER/PLATE/Plate.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/PLATE -o $@ test_effects.cpp $(FX_SRC) ../src/MIXER/PLATE/Plate.cpp

# The transport on the audio clock, with the 303 (Open303, built once without warnings) and the looper.
OPEN303 = $(wildcard ../third_party/open303/Source/DSPCode/*.cpp)
open303.a: $(OPEN303)
	mkdir -p open303obj
	cd open303obj && $(call each,$(abspath $(OPEN303)),$(CXX) -O2 -std=c++17 -w -include climits -include cstring,.cpp)
	ar rcs $@ open303obj/*.o

test_transport: test_transport.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp ../src/LOOP/Looper.cpp ../src/ACID/TB303/Tb303.cpp open303.a ../src/TRANSPORT/Clock.hpp ../src/TRANSPORT/TransportLine.hpp ../src/ACID/TB303/Tb303.hpp ../src/LOOP/Looper.hpp
	$(PROGRAM) $(CXXFLAGS) $(INC) -isystem ../third_party/open303/Source/DSPCode -o $@ test_transport.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp ../src/LOOP/Looper.cpp ../src/ACID/TB303/Tb303.cpp open303.a -lpthread

# The vacmod board's simulation: optimised and without sanitizers, so the cost it prints is near the real one.
test_vacmod: test_vacmod.cpp ../src/MIXER/VACMOD/VacMod.cpp ../src/MIXER/VACMOD/VacMod.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../src/MIXER/VACMOD -o $@ test_vacmod.cpp ../src/MIXER/VACMOD/VacMod.cpp
test_paths: test_paths.cpp ../src/CORE/InUse.cpp ../src/CORE/ParamPath.cpp ../src/CORE/Parameters.cpp ../src/CORE/InUse.hpp ../src/CORE/ParamPath.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_paths.cpp ../src/CORE/InUse.cpp ../src/CORE/ParamPath.cpp ../src/CORE/Parameters.cpp
test_modmatrix: test_modmatrix.cpp ../src/MOD/ModMatrix.cpp ../src/CORE/Parameters.cpp ../src/CONTROL/AdcCalibration.cpp ../src/SESSION/Prefs.cpp ../src/MOD/ModMatrix.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_modmatrix.cpp ../src/MOD/ModMatrix.cpp ../src/CORE/Parameters.cpp ../src/CONTROL/AdcCalibration.cpp ../src/SESSION/Prefs.cpp


test_looper: test_looper.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp ../src/LOOP/Looper.hpp ../src/LOOP/LoopFiles.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_looper.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp

# The chips: the emulations are third-party, built once with optimisation and no warnings;
# the drivers with the project's flags (the libraries' headers as system headers). No
# sanitizers, so the costs it prints are near the real ones.
CHIP_TP   = ../third_party
CHIP_INC  = -isystem $(CHIP_TP)/ymfm -isystem $(CHIP_TP)/residfp -isystem $(CHIP_TP)/gme -isystem $(CHIP_TP)/ayumi -isystem $(CHIP_TP)/e6809 -isystem $(CHIP_TP)/mame
CHIP_LIB  = $(wildcard $(CHIP_TP)/ymfm/*.cpp) $(wildcard $(CHIP_TP)/residfp/*.cpp) $(CHIP_TP)/residfp/version.cc \
            $(CHIP_TP)/residfp/resample/SincResampler.cpp \
            $(addprefix $(CHIP_TP)/mame/,sp0256.cpp votrax.cpp tms5220.cpp)             $(addprefix $(CHIP_TP)/gme/,Blip_Buffer.cpp Sms_Apu.cpp Nes_Apu.cpp Nes_Oscs.cpp Gb_Apu.cpp Gb_Oscs.cpp Sap_Apu.cpp Kss_Scc_Apu.cpp)
# the strip's GAME: its synth and its rules
test_arcade: test_arcade.cpp ../src/GAME/ArcadeSynth.cpp ../src/GAME/ArcadeGame.cpp ../src/GAME/ArcadeSynth.hpp ../src/GAME/ArcadeGame.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_arcade.cpp ../src/GAME/ArcadeSynth.cpp ../src/GAME/ArcadeGame.cpp

CHIP_SRC  = ../src/CHIP/Chip.cpp ../src/CHIP/ChipYamaha.cpp ../src/CHIP/ChipSid.cpp ../src/CHIP/ChipPsg.cpp ../src/CHIP/ChipCasio.cpp ../src/CHIP/ChipEsq1.cpp ../src/CHIP/ChipSpeech.cpp ../src/CHIP/ChipRack.cpp

chipemu.a: $(CHIP_LIB) $(CHIP_TP)/ayumi/ayumi.c $(CHIP_TP)/e6809/e6809.c
	mkdir -p chipobj
	cd chipobj && $(call each,$(abspath $(CHIP_LIB)),$(CXX) -O2 -std=c++17 -w -I$(abspath $(CHIP_TP)/residfp) -I$(abspath $(CHIP_TP)/gme) -I$(abspath $(CHIP_TP)/mame),)
	cd chipobj && $(CC) -O2 -w -c $(abspath $(CHIP_TP)/ayumi/ayumi.c) -o ayumi.o
	cd chipobj && $(CC) -O2 -w -c $(abspath $(CHIP_TP)/e6809/e6809.c) -o e6809.o
	ar rcs $@ chipobj/*.o

test_chip: test_chip.cpp $(CHIP_SRC) chipemu.a ../src/CHIP/Chip.hpp ../src/CHIP/ChipRack.hpp ../src/CHIP/ChipCommon.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) $(CHIP_INC) -o $@ test_chip.cpp $(CHIP_SRC) chipemu.a -lpthread

# The drum synth's BLAST model: the voice on its own chip (ymfm, from chipemu.a).
test_blast: test_blast.cpp ../src/DRUMS/BLAST/BlastDrum.cpp ../src/DRUMS/BLAST/BlastDrum.hpp chipemu.a
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) $(CHIP_INC) -o $@ test_blast.cpp ../src/DRUMS/BLAST/BlastDrum.cpp chipemu.a

RACK_SRC = ../src/DRUMS/RACKATTACK/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumPresets.cpp
test_rack: test_rack.cpp $(RACK_SRC) ../src/DRUMS/RACKATTACK/RackKits.inc ../src/DRUMS/RACKATTACK/RackBasic.inc ../src/DRUMS/RACKATTACK/RackDrum.hpp ../src/DRUMS/DrumSynth.hpp ../src/DRUMS/DrumModels.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -o $@ test_rack.cpp $(RACK_SRC)

# A drum hit over the MIDI ring (cell/Drum.hpp), and the drum cell runtime striking on its frame.
test_drumcell: test_drumcell.cpp ../src/CELLS/cell/Drum.hpp ../src/CELLS/runtime/Drum.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../src/CELLS/runtime -o $@ test_drumcell.cpp ../src/CELLS/runtime/Cell.cpp -lpthread

# The CTRLR page's device files: the loader, with nlohmann/json and Lua (built once, as C).
lua.a: $(wildcard $(CHIP_TP)/lua/*.c)
	mkdir -p luaobj
	cd luaobj && $(call each,$(abspath $(filter-out %/lua.c %/luac.c %/onelua.c,$(wildcard $(CHIP_TP)/lua/*.c))),$(CC) -O2 -w,.c)
	ar rcs $@ luaobj/*.o

test_ctrlr: test_ctrlr.cpp ../libctrlr/src/ctrlr.cpp ../libctrlr/include/ctrlr/ctrlr.hpp lua.a $(wildcard ../ctrlr6/*/*.json) prophet-vs-dump.txt
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -DCTRLR_STATIC -I../libctrlr/include -isystem $(CHIP_TP)/json -isystem $(CHIP_TP)/lua -o $@ test_ctrlr.cpp ../libctrlr/src/ctrlr.cpp lua.a

clean:
	rm -rf cells synthcells seqcells obj jd_obj
	rm -f stardust_rack_test sections_rack_*.o
	rm -rf fcdspobj fcdsp.a fcomp_tables fcomp_tables.out fcomp_test test_fcomp sections_fc.o pulteq_test test_pulteq ofdspobj ofdsp.a openfilter_test test_openfilter tube2k2drive_test dingdong_test test_2k2drive test_dingdong
	rm -f test_jd990 jd990_test jd990.a sections_jd.o rom_jd.o
	rm -f test_tr707 tr707_test sections_t7.o rom_t7.o
	rm -f test_hr16b hr16b_test sections_hr16b.o rom_hr16b.o test_r100 r100_test sections_r100.o rom_r100.o
	rm -rf m1_obj vc_obj
	rm -f test_valve valve_test sections_valve.o tubes_valve.o
	rm -f test_pro600 pro600_test sections_p6.o
	rm -f test_ppg ppg_test sections_ppg.o rom_ppg.o
	rm -f test_modular modular_test sections_md.o
	rm -rf test_dexed dexed_test sections_dx.o dx_obj
	rm -f test_virusc virusc_test sections_vc.o rom_vc.o
	rm -f test_korgm1 korgm1_test sections_m1.o rom_m1.o m1_capture m1_ram.bin
	rm -f test_ry30 ry30_test sections_ry30.o rom_ry30.o ry30_capture ry30_voices.bin
	rm -f test_quadraverb quadraverb_test sections_qv.o rom_qv.o
	rm -f test_lex224 lex224_test sections_lx.o rom_lx.o
	rm -f test_lemus comp3630_test bbe362_test sections_a3.o sections_be.o
	rm -f test_machina test_machina_cell machina_test sections_ma.o test_synth_cell test_drop drop_test test_grains grains_test test_tresonator tresonator_test sections_tr.o test_glitch glitch_test sections_gl.o test_openrig openrig_test sections_or.o test_sher sher_test sections_sh.o sher_dsp.o test_tuner tuner_test sections_tu.o
	rm -rf mangler.a manglerobj test_mangler test_avr test_typing test_lanaudio
	rm -f test_arcade test_clockin test_keyarp test_recorder test_keytrigger test_seqcell test_pads test_headphones test_thermal test_seqinputs test_mediawatch test_midihotplug test_midiclock test_liveplay test_rtmidi.o test_screens test_cell test_cellui test_cellrack stardust_lpd_test sections.o alienator_test sections_al.o test_alienator_cell vacmod_test sections_vm.o test_vacmod_cell tube2k2m_test sections_tb.o test_2k2m_cell spring_test sections_sp.o bbd_test sections_bb.o test_spring_cell test_bbd test_inserts_cell $(INSERT_CELLS) sections_empty.o test_blast test_rack test_drumcell test_drum_cells drumcells/* geonkick.a geonkickobj/*.o test_mididecode test_net test_drone test_swarmatron test_proone test_mc202 test_wasp test_pif test_lama test_vcs3 test_mangler test_avr test_typing test_polyseq test_ton4ble test_arrange test_additive bench_additive test_schaltwerk test_spring test_hive test_mod test_mixer test_transport open303.a open303obj/*.o test_vacmod test_ctrlr lua.a luaobj/*.o test_synth test_seq test_session test_presets test_linkwatch test_effects test_modmatrix test_looper test_chip chipemu.a chipobj/*.o

.PHONY: test build clean $(addprefix run-,$(TESTS))

# the 2K2M compressor on the bench (prints its measurements)
test_2k2m: test_2k2m.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../src/MIXER/TUBE2K2M -o $@ test_2k2m.cpp ../src/MIXER/TUBE2K2M/Tube2k2m.cpp

test_mididecode: test_mididecode.cpp ../src/MIDI/MidiDecoder.cpp ../src/MIDI/MidiMonitor.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mididecode.cpp ../src/MIDI/MidiDecoder.cpp

test_clockin: test_clockin.cpp ../src/TRANSPORT/ClockFollower.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp ../src/TRANSPORT/ClockFollower.hpp ../src/MIDI/MidiSync.hpp ../src/TRANSPORT/Transport.hpp ../src/TRANSPORT/Clock.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_clockin.cpp ../src/TRANSPORT/ClockFollower.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp

# the keyboards' arpeggiator
test_keyarp: test_keyarp.cpp ../src/NOTES/KeyArp.cpp ../src/NOTES/KeyArp.hpp ../src/TRANSPORT/TransportLine.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_keyarp.cpp ../src/NOTES/KeyArp.cpp

# the POLY page's four note sequencer
POLYSEQ_SRC = ../src/POLY/PolySeq.cpp ../src/NOTES/KeyArp.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ROLL/SynthPattern.cpp ../src/CORE/Parameters.cpp
test_polyseq: test_polyseq.cpp $(POLYSEQ_SRC) ../src/POLY/PolySeq.hpp ../src/NOTES/KeyArp.hpp ../src/NOTES/NoteRecorder.hpp ../src/TRANSPORT/TransportLine.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_polyseq.cpp $(POLYSEQ_SRC)

# the song of the ARRANGE page: its tracks played along the transport, the cycle, what it holds back, sounds, curves, the session
test_arrange: test_arrange.cpp ../src/ARRANGE/Arrange.cpp ../src/ARRANGE/Arrange.hpp ../src/TON4BLE/Ton4ble.cpp ../src/TON4BLE/Ton4ble.hpp $(POLYSEQ_SRC)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_arrange.cpp ../src/ARRANGE/Arrange.cpp ../src/TON4BLE/Ton4ble.cpp $(POLYSEQ_SRC)

# the clips of the TON4BLE page: launched, followed, held back, recorded as songs
test_ton4ble: test_ton4ble.cpp ../src/TON4BLE/Ton4ble.cpp ../src/TON4BLE/Ton4ble.hpp $(POLYSEQ_SRC) ../src/POLY/PolySeq.hpp ../src/NOTES/KeyArp.hpp ../src/TRANSPORT/TransportLine.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_ton4ble.cpp ../src/TON4BLE/Ton4ble.cpp $(POLYSEQ_SRC)

# the X/Y pad's three points, their take, and their names on the ROUTES page
test_xypad: test_xypad.cpp ../src/MOD/XyPad.cpp ../src/MOD/ModMatrix.cpp ../src/CORE/Parameters.cpp ../src/CONTROL/AdcCalibration.cpp ../src/SESSION/Prefs.cpp ../src/MOD/XyPad.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_xypad.cpp ../src/MOD/XyPad.cpp ../src/MOD/ModMatrix.cpp ../src/CORE/Parameters.cpp ../src/CONTROL/AdcCalibration.cpp ../src/SESSION/Prefs.cpp

# the Bluetooth controllers' controls
test_pads: test_pads.cpp ../src/CONTROL/PadNode.cpp ../src/CONTROL/BtPads.cpp ../src/CONTROL/PadNode.hpp ../src/CONTROL/BtPads.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_pads.cpp ../src/CONTROL/PadNode.cpp ../src/CONTROL/BtPads.cpp

# the Bluetooth headphones: who they are, when they are gone after, and (with TWONK_TEST_PCM and
# TWONK_TEST_CAPTURE, a snd-aloop pair) the sound that comes out
test_headphones: test_headphones.cpp ../src/AUDIO/BtHeadphones.cpp ../src/CONTROL/Bluetooth.cpp ../src/AUDIO/BtHeadphones.hpp ../src/CONTROL/Bluetooth.hpp ../src/AUDIO/Asrc.hpp ../src/AUDIO/MasterTap.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(shell pkg-config --cflags dbus-1) -o $@ test_headphones.cpp ../src/AUDIO/BtHeadphones.cpp ../src/CONTROL/Bluetooth.cpp -lasound -ldbus-1 -lpthread

# the thermal camera's picture as levels, the small display's characters, the Prophet's status
test_thermal: test_thermal.cpp ../src/CONTROL/QwiicDevices.cpp ../src/CONFIG/SystemStats.cpp ../src/CONTROL/QwiicDevices.hpp ../src/DRONE/ThermalPartials.hpp ../src/CONFIG/DeviceStatus.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_thermal.cpp ../src/CONTROL/QwiicDevices.cpp ../src/CONFIG/SystemStats.cpp

test_mediawatch: test_mediawatch.cpp ../src/CORE/MediaWatch.cpp ../src/SAMPLER/SamplePacks.cpp ../src/SESSION/SessionStore.cpp ../src/CORE/MediaWatch.hpp ../src/SAMPLER/SamplePacks.hpp ../src/SESSION/SessionStore.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mediawatch.cpp ../src/CORE/MediaWatch.cpp ../src/SAMPLER/SamplePacks.cpp ../src/SESSION/SessionStore.cpp

# The MIDI clock and devices plugged in and out, against ALSA's real sequencer: they need libasound and
# /dev/snd/seq, so they are not among TESTS. "make test-midi" on a machine with both, or from brain/:
#   podman run --rm --userns=keep-id --group-add keep-groups --device /dev/snd/seq -v "$$PWD":/src:Z \
#          -w /src/test twonk-core-build make test-midi
MIDI_SRC = ../src/MIDI/MidiHub.cpp ../src/SESSION/Prefs.cpp ../src/MIDI/MidiPortWatch.cpp
MIDI_HDR = ../src/MIDI/MidiHub.hpp ../src/MIDI/MidiPortWatch.hpp ../src/MIDI/MidiNames.hpp
MIDI_INC = -D__LINUX_ALSA__ -I../third_party/rtmidi
test_rtmidi.o: ../third_party/rtmidi/RtMidi.cpp
	$(CXX) -O1 -std=c++17 -w $(MIDI_INC) -c -o $@ $<
test_midihotplug test_midiclock: %: %.cpp $(MIDI_SRC) $(MIDI_HDR) test_rtmidi.o
	$(CXX) $(CXXFLAGS) $(INC) $(MIDI_INC) -o $@ $< $(MIDI_SRC) test_rtmidi.o -lasound -lpthread
.PHONY: test-midi
test_seqinputs: test_seqinputs.cpp ../src/MIDI/SeqInputs.cpp ../src/MIDI/MidiClockIn.cpp ../src/TRANSPORT/ClockFollower.cpp ../src/MIDI/SeqInputs.hpp ../src/MIDI/MidiClockIn.hpp ../src/TRANSPORT/ClockFollower.hpp
	$(CXX) $(CXXFLAGS) $(INC) -o $@ test_seqinputs.cpp ../src/MIDI/SeqInputs.cpp ../src/MIDI/MidiClockIn.cpp ../src/TRANSPORT/ClockFollower.cpp -lasound -lpthread
test_liveplay: test_liveplay.cpp $(MIDI_SRC) $(MIDI_HDR) ../src/MIDI/LivePlay.cpp ../src/MIDI/LiveKeys.cpp ../src/MIDI/SeqInputs.cpp ../src/MIDI/MidiThru.cpp ../src/MIDI/LivePlay.hpp ../src/MIDI/MidiThru.hpp test_rtmidi.o
	$(CXX) $(CXXFLAGS) $(INC) $(MIDI_INC) -isystem ../third_party/imgui -o $@ $< $(MIDI_SRC) ../src/MIDI/LivePlay.cpp ../src/MIDI/LiveKeys.cpp ../src/MIDI/SeqInputs.cpp ../src/MIDI/MidiThru.cpp test_rtmidi.o -lasound -lpthread
test-midi: test_midihotplug test_midiclock test_seqinputs test_liveplay
	./test_liveplay
	./test_seqinputs
	./test_midiclock
	./test_midihotplug

test_spring: test_spring.cpp ../src/MIXER/SPRING/Spring.cpp ../src/MIXER/SPRING/Spring.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../src/MIXER/SPRING -o $@ test_spring.cpp ../src/MIXER/SPRING/Spring.cpp

# the bucket brigade on the bench
test_bbd: test_bbd.cpp ../src/MIXER/BBD/BucketBrigade.cpp ../src/MIXER/BBD/BucketBrigade.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/BBD -o $@ test_bbd.cpp ../src/MIXER/BBD/BucketBrigade.cpp

test_hive: test_hive.cpp ../src/NOTES/HIVE/Hive.cpp ../src/NOTES/HIVE/Hive.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_hive.cpp ../src/NOTES/HIVE/Hive.cpp

test_alienator: test_alienator.cpp ../src/MIXER/ALIENATOR/Alienator.cpp ../src/MIXER/ALIENATOR/Alienator.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../src/MIXER/ALIENATOR -o $@ test_alienator.cpp ../src/MIXER/ALIENATOR/Alienator.cpp

# notes recorded into the sequencers from a MIDI controller
test_recorder: test_recorder.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ROLL/SynthPattern.cpp ../src/CORE/Parameters.cpp ../src/NOTES/NoteRecorder.hpp ../src/NOTES/StepSeq.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_recorder.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ROLL/SynthPattern.cpp ../src/CORE/Parameters.cpp

# the drums tuned by a Machinedrum
test_machina: test_machina.cpp $(wildcard ../src/DRUMS/MACHINA/*.hpp)
	$(PROGRAM) -O2 -g -std=c++20 -Wall -Wextra -Werror $(SAN) $(INC) -I../src/DRUMS/MACHINA -o $@ test_machina.cpp

# What plays the manual's sound examples (../tools/sounds/sounds.py): the brain's instruments from a written score. The cells
# are the desktop build's: TWONK_CELLS=../build/host/cells.
RENDER_SRC = $(sort $(DRUMS_SRC) $(AD)/AcousticDrum.cpp $(CHIP_SRC) ../src/ACID/MC202/Mc202.cpp ../src/ACID/TB303/Tb303.cpp ../src/DRONE/Additive.cpp ../src/DRONE/Drone.cpp ../src/DRONE/Swarmatron.cpp)
render_jacks.o: ../tools/sounds/jacks.cpp $(wildcard $(RK)/*.*)
	$(CXX) $(RK_FLAGS) $(INC) -c -o $@ $<
render_sounds: ../tools/sounds/render.cpp $(RENDER_SRC) $(LAMA_VOICES) render_jacks.o $(RK_FV1) chipemu.a open303.a
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra $(INC) $(CHIP_INC) -isystem ../third_party/open303/Source/DSPCode -I$(NB)/upstream -I$(AD) -o $@ $< $(RENDER_SRC) $(NB)/upstream/dsp/CowbellEngine.cpp $(NB)/upstream/dsp/CowbellVoice.cpp render_jacks.o $(RK_FV1) chipemu.a open303.a -lpthread -ldl
