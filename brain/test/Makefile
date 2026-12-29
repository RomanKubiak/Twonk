# Host tests for the parts that need no window and no audio device. OdysseyLink
# is replaced by a recording stub with the same header, so SynthPlayer is tested
# exactly as it is built.
#
#   make                   build and run them all, in parallel (make JOBS=4: four at a time)
#   make run-test_looper   build and run one; alone, so the costs some print are the real ones
#   make clean
CXXFLAGS ?= -O1 -g -std=c++17 -Wall -Wextra -Werror
SAN       = -fsanitize=address,undefined
INC       = -I../src -I../src/CELLS -I../../limbs/odyssey/include -I.

TESTS = test_locks test_xypad test_clockin test_keyarp test_recorder test_keytrigger test_seqcell test_pads test_headphones test_thermal test_mediawatch test_insert_presets test_external test_groove test_blast test_rack test_drumcell test_drum_cells test_synth test_seq test_session test_presets test_linkwatch test_effects \
        test_modmatrix test_paths test_looper test_chip test_ctrlr test_vacmod test_transport test_mixer test_mod \
        test_drone test_swarmatron test_proone test_proone_board test_mc202 test_wasp test_pif test_lama test_polyseq test_additive test_schaltwerk \
        test_2k2m test_spring test_hive test_alienator test_mididecode test_videofx test_cell test_cellui \
        test_cellrack test_alienator_cell test_vacmod_cell test_2k2m_cell test_spring_cell test_bbd \
        test_inserts_cell test_screens test_synth_cell test_roll test_drop test_grains test_tresonator test_glitch test_openrig test_sher test_tuner test_resonator test_comb test_delay test_riot test_endless test_insert_sounds test_slicer test_ps101 test_filter test_metasonix test_lemus test_arcade test_machina test_machina_cell

# These need a ROM that is not in the repository (cells/ROMS.md): left out without it.
LX_BANKS = $(and $(wildcard ../cells/lex224/upstream/native-hall/desktop/runtime.hpp),$(wildcard ../cells/lex224/rom/lex224.bank),$(wildcard ../cells/lex224/rom/lex224xl.bank))
ifneq ($(LX_BANKS),)
TESTS += test_lex224
else
$(warning test_lex224 is left out: it needs the submodule brain/cells/lex224/upstream, and the ROMs' banks: brain/cells/lex224/bank.sh)
endif
QV_ROM = $(wildcard ../cells/quadraverb/rom/qvv203.bin)
ifneq ($(QV_ROM),)
TESTS += test_quadraverb
else
$(warning test_quadraverb is left out: it needs brain/cells/quadraverb/rom/qvv203.bin, see brain/cells/ROMS.md)
endif
JD_ROM = $(wildcard ../cells/jd990/rom/jd990_v105.bin)
ifneq ($(JD_ROM),)
TESTS += test_jd990
else
$(warning test_jd990 is left out: it needs brain/cells/jd990/rom/jd990_v105.bin, see brain/cells/ROMS.md)
endif
T7_ROMS = $(wildcard $(patsubst %,../cells/tr707/rom/tr707_%.bin,ic34 ic35 ic19 ic22))
ifeq ($(words $(T7_ROMS)),4)
TESTS += test_tr707
else
$(warning test_tr707 is left out: it needs the four sample ROMs in brain/cells/tr707/rom, see brain/cells/ROMS.md)
endif
HR_ROMS = $(wildcard ../cells/hr16b/rom/hr16b_u16.bin ../cells/hr16b/rom/hr16b_u15.bin)
ifeq ($(words $(HR_ROMS)),2)
TESTS += test_hr16b
else
$(warning test_hr16b is left out: it needs the two sample ROMs in brain/cells/hr16b/rom, see brain/cells/ROMS.md)
endif
KR_ROMS = $(wildcard ../cells/r100/rom/r100_u24.bin)
ifneq ($(KR_ROMS),)
TESTS += test_r100
else
$(warning test_r100 is left out: it needs brain/cells/r100/rom/r100_u24.bin, see brain/cells/ROMS.md)
endif
M1_ROMS = $(addprefix ../cells/korgm1/rom/,m1_ic32.bin m1_ic23.bin m1_ic30.bin $(patsubst %,m1_ic%.bin,36 37 38 39 40 41 42 43) M1preld.syx)
M1_HERE = $(if $(filter 12,$(words $(wildcard $(M1_ROMS)))),yes)
ifeq ($(M1_HERE),yes)
TESTS += test_korgm1
else
$(warning test_korgm1 is left out: it needs the twelve files in brain/cells/korgm1/rom, see brain/cells/ROMS.md)
endif
VC_ROM = $(wildcard ../cells/virusc/rom/virus_c.bin)
TESTS += test_valve test_pro600 test_modular test_dexed
ifneq ($(VC_ROM),)
TESTS += test_virusc
else
$(warning test_virusc is left out: it needs brain/cells/virusc/rom/virus_c.bin, see brain/cells/ROMS.md)
endif
RY_ROMS = $(patsubst %,../cells/ry30/rom/ry30_%.bin,prog xj293a0 xj294b0)
ifeq ($(words $(wildcard $(RY_ROMS))),3)
TESTS += test_ry30
else
$(warning test_ry30 is left out: it needs the three ROMs in brain/cells/ry30/rom, see brain/cells/ROMS.md)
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
SESSION_SRC = ../src/MOD/ModMatrix.cpp ../src/SESSION/Session.cpp ../src/NOTES/KeyArp.cpp ../src/POLY/PolySeq.cpp ../src/ROLL/NoteLinks.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ACID/Tb303Bank.cpp ../src/ACID/Mc202.cpp ../src/NOTES/Seq1601.cpp ../src/DRUMS/Sequencer.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp ../src/CORE/Parameters.cpp \
              ../src/SAMPLER/SamplePacks.cpp ../src/VJ/VideoControl.cpp ../src/MOD/ModSources.cpp \
              ../src/VJ/OscSender.cpp ../src/CTRLR/SynthPatches.cpp ../src/ROLL/SynthPattern.cpp \
              ../src/ROLL/SynthPlayer.cpp ../src/MOD/XyPad.cpp

test_session: test_session.cpp link_stub.cpp $(SESSION_SRC) $(wildcard ../src/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_session.cpp link_stub.cpp $(SESSION_SRC)

test_videofx: test_videofx.cpp link_stub.cpp $(SESSION_SRC) $(wildcard ../src/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../third_party/imgui -o $@ test_videofx.cpp link_stub.cpp $(SESSION_SRC)

test_groove: test_groove.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp ../src/DRUMS/Groove.hpp ../src/DRUMS/Track.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_groove.cpp ../src/DRUMS/Groove.cpp ../src/DRUMS/Track.cpp

# the piano roll's tools, what its notes hold and the sounds they start
ROLL_SRC = ../src/ROLL/RollTools.cpp ../src/ROLL/SynthPattern.cpp ../src/DRUMS/Groove.cpp ../src/ROLL/NoteLinks.cpp ../src/ROLL/NoteSampler.cpp ../src/CORE/Parameters.cpp
test_roll: test_roll.cpp $(ROLL_SRC) ../src/ROLL/RollTools.hpp ../src/ROLL/SynthPattern.hpp ../src/ROLL/NoteLinks.hpp ../src/ROLL/NoteSampler.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_roll.cpp $(ROLL_SRC)

test_seq: test_seq.cpp link_stub.cpp ../src/NOTES/NoteRoutes.cpp ../src/NOTES/Seq1601.cpp ../src/CTRLR/SynthPatches.cpp \
          ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp $(wildcard ../src/*/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_seq.cpp link_stub.cpp ../src/NOTES/NoteRoutes.cpp ../src/NOTES/Seq1601.cpp \
	    ../src/CTRLR/SynthPatches.cpp ../src/ROLL/SynthPattern.cpp ../src/ROLL/SynthPlayer.cpp

test_presets: test_presets.cpp link_stub.cpp ../src/CTRLR/SynthPresets.cpp ../src/CTRLR/SynthPatches.cpp \
              $(wildcard ../src/*/Synth*.hpp) $(wildcard ../../limbs/odyssey/include/*.hpp)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_presets.cpp link_stub.cpp ../src/CTRLR/SynthPresets.cpp ../src/CTRLR/SynthPatches.cpp
# the cell IPC: stardust_lpd built as a plain program next to the test, which starts it; its
# panel carried in its sections as the app's build does (cells/runtime/Sections.S)
# a rack cell's panel (twonk_cell's RACK): the two kits in front of its panel.lua, and its presets if it has some
RACK_LUA = ../cells/runtime/neon.lua ../cells/runtime/rack.lua
RACK_DEFS = -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_RACK='"$(abspath ../cells/runtime/rack.lua)"'
sections_rack_%.o: ../cells/%/panel.lua $(RACK_LUA) ../cells/runtime/Sections.S
	$(CC) -c -o $@ $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath $<)"' $(if $(wildcard ../cells/$*/presets.txt),-DCELL_PRESETS='"$(abspath ../cells/$*/presets.txt)"') ../cells/runtime/Sections.S
# stardust_lpd_test carries the JSON panel it had until it got a rack strip: the panels' JSON is tested with it
SD_PANEL = panels/stardust.json panels/stardust.lua
stardust_lpd_test: ../cells/stardust_lpd/main.cpp ../cells/stardust_lpd/StardustCore.h ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp $(SD_PANEL)
	$(CC) -c -o sections.o -DCELL_UI_JSON='"$(abspath panels/stardust.json)"' -DCELL_UI_LUA='"$(abspath panels/stardust.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/stardust_lpd -o $@ ../cells/stardust_lpd/main.cpp ../cells/runtime/Cell.cpp sections.o -lpthread

# ... and with the panel it has now
stardust_rack_test: ../cells/stardust_lpd/main.cpp ../cells/stardust_lpd/StardustCore.h ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../src/CELLS/cell/Abi.hpp sections_rack_stardust_lpd.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/stardust_lpd -o $@ ../cells/stardust_lpd/main.cpp ../cells/runtime/Cell.cpp sections_rack_stardust_lpd.o -lpthread

# the ALIENATOR cell, built as a plain program next to its test as stardust_lpd is
alienator_test: ../cells/alienator/main.cpp ../cells/alienator/Alienator.cpp ../cells/alienator/Alienator.hpp ../cells/alienator/panel.lua $(RACK_LUA) ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp
	$(CC) -c -o sections_al.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/alienator/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/alienator/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/alienator -o $@ ../cells/alienator/main.cpp ../cells/alienator/Alienator.cpp ../cells/runtime/Cell.cpp sections_al.o -lpthread

test_alienator_cell: test_alienator_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp alienator_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/alienator -o $@ test_alienator_cell.cpp ../cells/alienator/Alienator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the vacmod cell
vacmod_test: ../cells/vacmod/main.cpp ../cells/vacmod/VacMod.cpp ../cells/vacmod/VacMod.hpp ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_vacmod.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/vacmod -o $@ ../cells/vacmod/main.cpp ../cells/vacmod/VacMod.cpp ../cells/runtime/Cell.cpp sections_rack_vacmod.o -lpthread

test_vacmod_cell: test_vacmod_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp vacmod_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/vacmod -o $@ test_vacmod_cell.cpp ../cells/vacmod/VacMod.cpp ../src/CELLS/CellHost.cpp -lpthread

# the 2K2M cell: its front in Lua
tube2k2m_test: ../cells/tube2k2m/main.cpp ../cells/tube2k2m/Tube2k2m.cpp ../cells/tube2k2m/Tube2k2m.hpp ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_tube2k2m.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/tube2k2m -o $@ ../cells/tube2k2m/main.cpp ../cells/tube2k2m/Tube2k2m.cpp ../cells/runtime/Cell.cpp sections_rack_tube2k2m.o -lpthread

test_2k2m_cell: test_2k2m_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tube2k2m_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/tube2k2m -o $@ test_2k2m_cell.cpp ../cells/tube2k2m/Tube2k2m.cpp ../src/CELLS/CellHost.cpp -lpthread

# the spring and bbd cells
spring_test: ../cells/spring/main.cpp ../cells/spring/Spring.cpp ../cells/spring/Spring.hpp ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_spring.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/spring -o $@ ../cells/spring/main.cpp ../cells/spring/Spring.cpp ../cells/runtime/Cell.cpp sections_rack_spring.o -lpthread

bbd_test: ../cells/bbd/main.cpp ../cells/bbd/BucketBrigade.cpp ../cells/bbd/BucketBrigade.hpp ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp sections_rack_bbd.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/bbd -o $@ ../cells/bbd/main.cpp ../cells/bbd/BucketBrigade.cpp ../cells/runtime/Cell.cpp sections_rack_bbd.o -lpthread

test_spring_cell: test_spring_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp spring_test bbd_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/spring -I../cells/bbd -o $@ test_spring_cell.cpp ../cells/spring/Spring.cpp ../cells/bbd/BucketBrigade.cpp ../src/CELLS/CellHost.cpp -lpthread

CELL_DEPS = ../cells/runtime/Cell.cpp ../cells/runtime/Cell.hpp ../cells/runtime/Hit.hpp ../cells/runtime/Sections.S ../src/CELLS/cell/Abi.hpp
# the drop-tune shifter, on the bench and as its cell
drop_test: ../cells/drop/main.cpp ../cells/drop/DropShifter.cpp ../cells/drop/DropShifter.hpp $(CELL_DEPS) sections_rack_drop.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/drop -o $@ ../cells/drop/main.cpp ../cells/drop/DropShifter.cpp ../cells/runtime/Cell.cpp sections_rack_drop.o -lpthread
test_drop: test_drop.cpp ../cells/drop/DropShifter.cpp ../cells/drop/DropShifter.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp drop_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/drop -o $@ test_drop.cpp ../cells/drop/DropShifter.cpp ../src/CELLS/CellHost.cpp -lpthread

# the granulator, on the bench and as its cell
grains_test: ../cells/grains/main.cpp ../cells/grains/Granulator.cpp ../cells/grains/Granulator.hpp $(CELL_DEPS) sections_rack_grains.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/grains -o $@ ../cells/grains/main.cpp ../cells/grains/Granulator.cpp ../cells/runtime/Cell.cpp sections_rack_grains.o -lpthread
test_grains: test_grains.cpp ../cells/grains/Granulator.cpp ../cells/grains/Granulator.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp grains_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/grains -o $@ test_grains.cpp ../cells/grains/Granulator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the two ladders and delays, on the bench and as their cell
tresonator_test: ../cells/tresonator/main.cpp ../cells/tresonator/Resonator.cpp ../cells/tresonator/Resonator.hpp ../cells/runtime/Limiter.hpp ../cells/tresonator/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_tr.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/tresonator/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/tresonator/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/tresonator -o $@ ../cells/tresonator/main.cpp ../cells/tresonator/Resonator.cpp ../cells/runtime/Cell.cpp sections_tr.o -lpthread
test_tresonator: test_tresonator.cpp ../cells/tresonator/Resonator.cpp ../cells/tresonator/Resonator.hpp ../cells/runtime/Limiter.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tresonator_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/runtime -I../cells/tresonator -o $@ test_tresonator.cpp ../cells/tresonator/Resonator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the glitch sequencer, on the bench and as its cell; some of its effects are other cells' engines
GLITCH_SRC = ../cells/glitch/Glitcher.cpp ../cells/alienator/Alienator.cpp ../cells/bbd/BucketBrigade.cpp ../cells/spring/Spring.cpp \
             ../cells/drop/DropShifter.cpp ../src/AUDIO/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp
GLITCH_INC = -I../cells/glitch -I../cells/alienator -I../cells/bbd -I../cells/spring -I../cells/drop -I../../limbs/odyssey/include
GLITCH_DEPS = $(GLITCH_SRC) ../cells/glitch/Glitcher.hpp ../cells/alienator/Alienator.hpp ../cells/bbd/BucketBrigade.hpp ../cells/spring/Spring.hpp ../cells/drop/DropShifter.hpp ../src/AUDIO/ToneBender.hpp
glitch_test: ../cells/glitch/main.cpp $(GLITCH_DEPS) ../cells/glitch/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_gl.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/glitch/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/glitch/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime $(GLITCH_INC) -o $@ ../cells/glitch/main.cpp $(GLITCH_SRC) ../cells/runtime/Cell.cpp sections_gl.o -lpthread
test_glitch: test_glitch.cpp $(GLITCH_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp glitch_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) $(GLITCH_INC) -o $@ test_glitch.cpp $(GLITCH_SRC) ../src/CELLS/CellHost.cpp -lpthread

# the core's old inserts: the FILTER and the DRIVE with their panels, the others none. The EQ and the compressor are the channel
# strip's sources, the drive the odyssey board's models and the Pro-One's Tone Bender
INSERT_CELLS = filter_test eq_test comp_test drive_test plate_test
sections_empty.o: ../cells/runtime/Sections.S
	$(CC) -c -o $@ ../cells/runtime/Sections.S
FILTER_SRC = ../cells/filter/main.cpp ../cells/filter/LadderFilter.cpp ../cells/filter/VaFilter.cpp
FILTER_DEPS = $(FILTER_SRC) ../cells/filter/LadderFilter.hpp ../cells/filter/VaFilter.hpp ../cells/filter/Polivoks.hpp ../cells/filter/Acid.hpp
filter_test: $(FILTER_DEPS) $(CELL_DEPS) open303.a sections_rack_filter.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -I../cells/filter -isystem ../third_party/open303/Source/DSPCode -o $@ $(FILTER_SRC) ../cells/runtime/Cell.cpp sections_rack_filter.o open303.a -lpthread
test_filter: test_filter.cpp ../cells/filter/Polivoks.hpp ../cells/filter/Acid.hpp open303.a ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp filter_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/filter -isystem ../third_party/open303/Source/DSPCode -o $@ test_filter.cpp ../src/CELLS/CellHost.cpp open303.a -lpthread
eq_test: ../cells/eq/main.cpp ../src/AUDIO/Equalizer.cpp ../src/AUDIO/Equalizer.hpp $(CELL_DEPS) sections_rack_eq.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/eq/main.cpp ../src/AUDIO/Equalizer.cpp ../cells/runtime/Cell.cpp sections_rack_eq.o -lpthread
comp_test: ../cells/comp/main.cpp ../src/AUDIO/Compressor.cpp ../src/AUDIO/Compressor.hpp $(CELL_DEPS) sections_rack_comp.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/comp/main.cpp ../src/AUDIO/Compressor.cpp ../cells/runtime/Cell.cpp sections_rack_comp.o -lpthread
drive_test: ../cells/drive/main.cpp ../src/AUDIO/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../src/AUDIO/ToneBender.hpp $(CELL_DEPS) sections_rack_drive.o
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -o $@ ../cells/drive/main.cpp ../src/AUDIO/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../cells/runtime/Cell.cpp sections_rack_drive.o -lpthread
plate_test: ../cells/plate/main.cpp ../cells/plate/Plate.cpp ../cells/plate/Plate.hpp $(CELL_DEPS) sections_rack_plate.o
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/plate -o $@ ../cells/plate/main.cpp ../cells/plate/Plate.cpp ../cells/runtime/Cell.cpp sections_rack_plate.o -lpthread

INSERTS_UNITS = ../cells/filter/LadderFilter.cpp ../src/AUDIO/Equalizer.cpp ../src/AUDIO/Compressor.cpp ../src/AUDIO/ToneBender.cpp ../../limbs/odyssey/src/Drive.cpp ../cells/plate/Plate.cpp
test_inserts_cell: test_inserts_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp $(INSERTS_UNITS) $(INSERT_CELLS)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/filter -I../cells/plate -o $@ test_inserts_cell.cpp $(INSERTS_UNITS) ../src/CELLS/CellHost.cpp -lpthread

# the ACID page's synths as cells, and the core's stand-ins for them
SYNTH_UNITS = ../src/ACID/ProOne.cpp ../src/ACID/ProOneBoard.cpp ../src/ACID/Wasp.cpp ../src/ACID/Pif.cpp ../src/ACID/Laika.cpp ../src/ACID/Lama.cpp ../src/NOTES/StepSeq.cpp ../src/AUDIO/ToneBender.cpp
synthcells/%: ../cells/%/main.cpp ../cells/runtime/Instrument.hpp ../src/CELLS/cell/Instrument.hpp $(SYNTH_UNITS) $(CELL_DEPS) sections_empty.o
	mkdir -p synthcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -o $@ $< $(SYNTH_UNITS) ../cells/runtime/Cell.cpp sections_empty.o -lpthread
test_synth_cell: test_synth_cell.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/SynthCell.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(SYNTH_UNITS) synthcells/proone synthcells/wasp synthcells/pif synthcells/laika synthcells/lama
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_synth_cell.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp $(SYNTH_UNITS) -lpthread

# the LOOP page's SLICER: its kit, and its cell playing it
slicercells/slicer: ../cells/slicer/main.cpp ../src/CELLS/cell/Slicer.hpp ../src/CELLS/cell/Instrument.hpp $(CELL_DEPS) sections_empty.o
	mkdir -p slicercells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -o $@ $< ../cells/runtime/Cell.cpp sections_empty.o -lpthread
test_slicer: test_slicer.cpp ../src/LOOP/Slicer.cpp ../src/LOOP/Slicer.hpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp $(SYNTH_UNITS) slicercells/slicer
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_slicer.cpp ../src/LOOP/Slicer.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp ../src/LOOP/Looper.cpp ../src/LOOP/LoopFiles.cpp $(SYNTH_UNITS) -lpthread

# the NOTES page's sequencers: from the keyboard, from the recorder, and as cells
SEQ_UNITS = ../src/NOTES/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp ../src/NOTES/Schaltwerk.cpp ../src/NOTES/HivePlayer.cpp ../src/NOTES/Hive.cpp ../src/NOTES/DarkTime.cpp ../src/NOTES/StepSeq.cpp ../src/CORE/Parameters.cpp
SEQ_HEADERS = $(addprefix ../src/,$(addprefix NOTES/,Seq1601.hpp KeyTrigger.hpp Schaltwerk.hpp HivePlayer.hpp Hive.hpp DarkTime.hpp) CORE/Few.hpp)
seqcells/%: ../cells/%/main.cpp ../cells/runtime/SeqProcessor.hpp ../src/CELLS/cell/Sequencer.hpp $(SEQ_UNITS) $(SEQ_HEADERS) $(CELL_DEPS) sections_empty.o
	mkdir -p seqcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -isystem ../third_party/json -o $@ $< $(SEQ_UNITS) ../cells/runtime/Cell.cpp sections_empty.o -lpthread
test_seqcell: test_seqcell.cpp ../src/NOTES/SeqCell.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(SEQ_UNITS) seqcells/seq1601 seqcells/schaltwerk seqcells/hive seqcells/darktime
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_seqcell.cpp ../src/CELLS/CellHost.cpp $(SEQ_UNITS) -lpthread
test_keytrigger: test_keytrigger.cpp ../src/NOTES/SeqRecord.cpp ../src/NOTES/NoteRecorder.cpp ../src/ROLL/SynthPattern.cpp ../src/NOTES/SeqRecord.hpp ../src/NOTES/NoteRecorder.hpp $(SEQ_UNITS) $(SEQ_HEADERS)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem ../third_party/json -o $@ test_keytrigger.cpp ../src/NOTES/SeqRecord.cpp ../src/NOTES/NoteRecorder.cpp ../src/ROLL/SynthPattern.cpp $(SEQ_UNITS)

# the DRUMSYNTH models as cells, and the core's DrumSynth driving them
GEONKICK_C = $(wildcard ../cells/geonkick/upstream/*.c)
GEONKICK_INC = -DGEONKICK_SINGLE -I../cells/geonkick -I../cells/geonkick/upstream -I../cells/geonkick/upstream/quamplex_dsp_tools
geonkick.a: $(GEONKICK_C)
	mkdir -p geonkickobj
	cd geonkickobj && for f in $(abspath $(GEONKICK_C)); do $(CC) -O2 -w -DGEONKICK_SINGLE $(addprefix -I,$(abspath ../cells/geonkick/upstream ../cells/geonkick/upstream/quamplex_dsp_tools)) -c $$f || exit 1; done
	ar rcs $@ geonkickobj/*.o
DRUM_CELL_DEPS = ../cells/runtime/Drum.hpp ../src/CELLS/cell/Drum.hpp $(CELL_DEPS) sections_empty.o
drumcells/rackattack: ../cells/rackattack/main.cpp ../src/DRUMS/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumModels.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -o $@ $< ../src/DRUMS/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../cells/runtime/Cell.cpp sections_empty.o -lpthread
drumcells/blast: ../cells/blast/main.cpp ../src/DRUMS/BlastDrum.cpp ../src/DRUMS/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumModels.hpp chipemu.a $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) $(CHIP_INC) -I../cells/runtime -o $@ $< ../src/DRUMS/BlastDrum.cpp ../src/DRUMS/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../cells/runtime/Cell.cpp sections_empty.o chipemu.a -lpthread
drumcells/weirddrums: ../cells/weirddrums/main.cpp ../cells/weirddrums/WeirdDrums.cpp ../cells/weirddrums/WeirdDrums.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -I../cells/weirddrums -o $@ $< ../cells/weirddrums/WeirdDrums.cpp ../cells/runtime/Cell.cpp sections_empty.o -lpthread
drumcells/geonkick: ../cells/geonkick/main.cpp ../cells/geonkick/Geonkick.cpp ../cells/geonkick/Geonkick.hpp geonkick.a $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) $(GEONKICK_INC) -I../cells/runtime -o $@ $< ../cells/geonkick/Geonkick.cpp ../cells/runtime/Cell.cpp sections_empty.o geonkick.a -lpthread -lm
NB = ../cells/nijimonbell
drumcells/nijimonbell: $(NB)/main.cpp $(NB)/NijimonBell.cpp $(NB)/NijimonBell.hpp $(wildcard $(NB)/upstream/dsp/*) $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -I$(NB) -I$(NB)/upstream -o $@ $< $(NB)/NijimonBell.cpp $(NB)/upstream/dsp/CowbellEngine.cpp $(NB)/upstream/dsp/CowbellVoice.cpp ../cells/runtime/Cell.cpp sections_empty.o -lpthread
MD = ../cells/meshdrum
drumcells/meshdrum: $(MD)/main.cpp $(MD)/MeshDrum.cpp $(MD)/MeshDrum.hpp ../src/CELLS/cell/MeshBodies.hpp $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) -O3 $(INC) -I../cells/runtime -I$(MD) -o $@ $< $(MD)/MeshDrum.cpp ../cells/runtime/Cell.cpp sections_empty.o -lpthread
AD = ../cells/acousticdrum
drumcells/acousticdrum: $(AD)/main.cpp $(AD)/AcousticDrum.cpp $(AD)/AcousticDrum.hpp ../src/CELLS/cell/AcousticDrums.hpp ../src/CELLS/cell/AcousticDrums.inc $(DRUM_CELL_DEPS)
	mkdir -p drumcells
	$(PROGRAM) $(CXXFLAGS) -O3 $(INC) -I../cells/runtime -I$(AD) -o $@ $< $(AD)/AcousticDrum.cpp ../cells/runtime/Cell.cpp sections_empty.o -lpthread
DRUMS_SRC = ../src/DRUMS/DrumSynth.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumPresets.cpp ../src/DRUMS/RackDrum.cpp ../src/DRUMS/BlastDrum.cpp ../src/CELLS/SynthCell.cpp ../src/CELLS/CellHost.cpp $(SYNTH_UNITS) ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp ../src/AUDIO/Effects.cpp ../src/AUDIO/Equalizer.cpp ../src/AUDIO/Compressor.cpp ../src/AUDIO/LevelMeter.cpp
test_drum_cells: test_drum_cells.cpp $(AD)/AcousticDrum.cpp $(DRUMS_SRC) ../src/DRUMS/DrumSynth.hpp ../src/CELLS/SynthCell.hpp chipemu.a drumcells/rackattack drumcells/blast drumcells/weirddrums drumcells/geonkick drumcells/nijimonbell drumcells/meshdrum drumcells/acousticdrum
	$(PROGRAM) $(CXXFLAGS) $(INC) $(CHIP_INC) -I$(NB)/upstream -I$(AD) -o $@ test_drum_cells.cpp $(AD)/AcousticDrum.cpp $(DRUMS_SRC) $(NB)/upstream/dsp/CowbellEngine.cpp $(NB)/upstream/dsp/CowbellVoice.cpp chipemu.a -lpthread

# parameter locks: this program is its own cell
test_locks: test_locks.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp ../src/CELLS/cell/Lock.hpp ../src/DRUMS/ParamLock.hpp ../src/SAMPLER/CcLocks.hpp ../src/CELLS/CellHost.hpp
	$(PROGRAM) $(CXXFLAGS) $(INC) -I../cells/runtime -o $@ test_locks.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp -lpthread

test_cell: test_cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp stardust_lpd_test
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/stardust_lpd -o $@ test_cell.cpp ../src/CELLS/CellHost.cpp -lpthread

# the tuner: its ear on the bench, and as its cell
TUNER_DEPS = ../cells/tuner/Detector.cpp ../cells/tuner/Detector.hpp
tuner_test: ../cells/tuner/main.cpp $(TUNER_DEPS) ../cells/tuner/panel.lua $(RACK_LUA) $(CELL_DEPS)
	$(CC) -c -o sections_tu.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/tuner/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/tuner/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime -I../cells/tuner -o $@ ../cells/tuner/main.cpp ../cells/tuner/Detector.cpp ../cells/runtime/Cell.cpp sections_tu.o -lpthread
test_tuner: test_tuner.cpp $(TUNER_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp tuner_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/tuner -o $@ test_tuner.cpp ../cells/tuner/Detector.cpp ../src/CELLS/CellHost.cpp -lpthread

# the three distortion pedals, against upstream's own renders and as their cell
OPENRIG_SRC = ../cells/openrig/Pedals.cpp ../cells/openrig/Dsp.cpp
OPENRIG_DEPS = $(OPENRIG_SRC) ../cells/openrig/Pedals.hpp ../cells/openrig/Dsp.hpp
openrig_test: ../cells/openrig/main.cpp $(OPENRIG_DEPS) $(CELL_DEPS) sections_rack_openrig.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -I../cells/openrig -o $@ ../cells/openrig/main.cpp $(OPENRIG_SRC) ../cells/runtime/Cell.cpp sections_rack_openrig.o -lpthread
test_openrig: test_openrig.cpp openrig_golden.inc $(OPENRIG_DEPS) ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp openrig_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/openrig -o $@ test_openrig.cpp $(OPENRIG_SRC) ../src/CELLS/CellHost.cpp -lpthread

# the SHER filterbank: upstream's C, its presets through the cell's unit and through the engine alone
SHER_INC = -I../cells/sher/upstream
SHER_DEPS = ../cells/sher/main.cpp sher_dsp.o ../cells/sher/upstream/sher_dsp.h
sher_dsp.o: $(wildcard ../cells/sher/upstream/*)
	$(CC) -c -O2 -w -o $@ ../cells/sher/upstream/sher_dsp.c
sher_test: $(SHER_DEPS) ../cells/sher/panel.lua $(RACK_LUA) ../cells/sher/presets.lua ../cells/sher/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_sh.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/sher/panel.lua)"' -DCELL_UI_LUA_DATA='"$(abspath ../cells/sher/presets.lua)"' -DCELL_PRESETS='"$(abspath ../cells/sher/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS -I../cells/runtime $(SHER_INC) -o $@ ../cells/sher/main.cpp sher_dsp.o ../cells/runtime/Cell.cpp sections_sh.o -lpthread -lm
test_sher: test_sher.cpp $(SHER_DEPS) ../cells/sher/presets.lua ../cells/runtime/Cell.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp sher_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/runtime $(SHER_INC) -o $@ test_sher.cpp sher_dsp.o ../cells/runtime/Cell.cpp ../src/CELLS/CellHost.cpp -lpthread -lm

# the RESONATOR: Rings, built as upstream builds it (TEST, its printfs shimmed out), as its cell
RINGS = ../cells/resonator/upstream
RINGS_SRC = $(RINGS)/rings/dsp/fm_voice.cc $(RINGS)/rings/dsp/part.cc $(RINGS)/rings/dsp/resonator.cc $(RINGS)/rings/dsp/string.cc \
            $(RINGS)/rings/dsp/string_synth_part.cc $(RINGS)/rings/resources.cc $(RINGS)/stmlib/dsp/units.cc $(RINGS)/stmlib/dsp/atan.cc \
            $(RINGS)/stmlib/utils/random.cc $(RINGS)/mb/mb_resample.cpp
rings.a: $(RINGS_SRC)
	mkdir -p rings.o.d && for f in $(RINGS_SRC); do $(CXX) -c -O2 -w -std=c++17 -DTEST -include $(RINGS)/mb/mb_shim.h -I$(RINGS) -I$(RINGS)/mb -o rings.o.d/$$(basename $$f).o $$f || exit 1; done
	ar rcs $@ rings.o.d/*.o
resonator_test: ../cells/resonator/main.cpp rings.a ../cells/resonator/panel.lua $(RACK_LUA) ../cells/resonator/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_rs.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/resonator/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/resonator/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -Wno-unused-parameter -DTEST -include $(RINGS)/mb/mb_shim.h -I../src -I../src/CELLS -I../cells/runtime -isystem $(RINGS) -isystem $(RINGS)/mb -o $@ ../cells/resonator/main.cpp ../cells/runtime/Cell.cpp sections_rs.o rings.a -lpthread
test_resonator: test_resonator.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp resonator_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_resonator.cpp ../src/CELLS/CellHost.cpp -lpthread

# the COMB: NULL JSFX's engine run alone against its cell, preset by preset
comb_test: ../cells/comb/main.cpp ../cells/comb/upstream/CombFilterDSP.hpp ../cells/comb/panel.lua $(RACK_LUA) ../cells/comb/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_cb.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/comb/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/comb/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -I../cells/comb/upstream -o $@ ../cells/comb/main.cpp ../cells/runtime/Cell.cpp sections_cb.o -lpthread
# every insert's own presets, played
SOUND_CELLS = $(foreach c,riot endless filter eq comp drive plate stardust_lpd alienator vacmod tube2k2m drop grains tresonator glitch openrig tuner spring bbd delay ps101 comb resonator metasonix comp3630 bbe362,$(c)_test)
test_insert_sounds: test_insert_sounds.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp $(wildcard ../cells/*/presets.txt) $(SOUND_CELLS)
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_insert_sounds.cpp ../src/CELLS/CellHost.cpp -lpthread

# the DELAY: its taps on the sample, its loop, its freeze, through the cell
delay_test: ../cells/delay/main.cpp ../cells/delay/Delay.hpp ../cells/delay/presets.txt $(CELL_DEPS) sections_rack_delay.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/delay/main.cpp ../cells/runtime/Cell.cpp sections_rack_delay.o -lpthread
test_delay: test_delay.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp delay_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_delay.cpp ../src/CELLS/CellHost.cpp -lpthread
# RIOT and ENDLESS: the drum compressor and the sustainer, through their cells
riot_test: ../cells/riot/main.cpp ../cells/riot/Riot.hpp ../src/CELLS/cell/Halfband.hpp ../cells/riot/presets.txt $(CELL_DEPS) sections_rack_riot.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/riot/main.cpp ../cells/runtime/Cell.cpp sections_rack_riot.o -lpthread
endless_test: ../cells/endless/main.cpp ../cells/endless/Endless.hpp ../src/CELLS/cell/Halfband.hpp ../cells/endless/presets.txt $(CELL_DEPS) sections_rack_endless.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/endless/main.cpp ../cells/runtime/Cell.cpp sections_rack_endless.o -lpthread
test_riot: test_riot.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp riot_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_riot.cpp ../src/CELLS/CellHost.cpp -lpthread
test_endless: test_endless.cpp CellRig.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp endless_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_endless.cpp ../src/CELLS/CellHost.cpp -lpthread
ps101_test: ../cells/ps101/main.cpp $(CELL_DEPS) sections_rack_ps101.o
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -o $@ ../cells/ps101/main.cpp ../cells/runtime/Cell.cpp sections_rack_ps101.o -lpthread
test_ps101: test_ps101.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp ps101_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_ps101.cpp ../src/CELLS/CellHost.cpp -lpthread
# METASONIX: the four units' netlists solved by ms::Net, -O3 as the build has them
MS = ../cells/metasonix
MS_SRC = $(MS)/main.cpp $(MS)/Net.cpp $(MS)/Boards.cpp
metasonix_test: $(MS_SRC) $(MS)/Net.hpp $(MS)/Boards.hpp $(MS)/Tubes.hpp $(MS)/panel.lua $(RACK_LUA) $(MS)/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_ms.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath $(MS)/panel.lua)"' -DCELL_PRESETS='"$(abspath $(MS)/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O3 -I../src -I../src/CELLS -I../cells/runtime -I$(MS) -o $@ $(MS_SRC) ../cells/runtime/Cell.cpp sections_ms.o -lpthread
test_metasonix: test_metasonix.cpp $(MS)/Tubes.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp metasonix_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I$(MS) -o $@ test_metasonix.cpp ../src/CELLS/CellHost.cpp -lpthread
# lemus's circuits, the 3630 and the BBE 362, each as its cell and alone
A3630 = ../cells/comp3630/upstream
BBE362 = ../cells/bbe362/upstream
A3630_SRC = $(A3630)/a3630/core/unit.cpp $(A3630)/a3630/core/oversampler.cpp
BBE362_SRC = $(BBE362)/bbe362/core/unit.cpp $(BBE362)/bbe362/core/oversampler.cpp $(BBE362)/bbe362/core/xr1071.cpp
comp3630_test: ../cells/comp3630/main.cpp $(A3630_SRC) $(wildcard $(A3630)/a3630/core/*.h) ../cells/comp3630/panel.lua $(RACK_LUA) ../cells/comp3630/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_a3.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/comp3630/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/comp3630/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -I$(A3630) -o $@ ../cells/comp3630/main.cpp $(A3630_SRC) ../cells/runtime/Cell.cpp sections_a3.o -lpthread
bbe362_test: ../cells/bbe362/main.cpp $(BBE362_SRC) $(wildcard $(BBE362)/bbe362/core/*.h) ../cells/bbe362/panel.lua $(RACK_LUA) ../cells/bbe362/presets.txt $(CELL_DEPS)
	$(CC) -c -o sections_be.o $(RACK_DEFS) -DCELL_UI_LUA='"$(abspath ../cells/bbe362/panel.lua)"' -DCELL_PRESETS='"$(abspath ../cells/bbe362/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -O2 -I../src -I../src/CELLS -I../cells/runtime -I$(BBE362) -o $@ ../cells/bbe362/main.cpp $(BBE362_SRC) ../cells/runtime/Cell.cpp sections_be.o -lpthread
test_lemus: test_lemus.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp comp3630_test bbe362_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I$(A3630) -I$(BBE362) -o $@ test_lemus.cpp $(A3630_SRC) $(BBE362_SRC) ../src/CELLS/CellHost.cpp -lpthread
# lemus's QUADRAVERB PLUS: the unit's board running its firmware; the test has the cell in it, and looks into its memory
QV = ../cells/quadraverb
QV_SRC = $(wildcard $(QV)/upstream/qv/core/*.cpp)
QV_FLAGS = -O2 -I../cells/runtime -I$(QV) -I$(QV)/upstream -DQUADRAVERB_ROM='"$(abspath $(QV_ROM))"'
QV_DEPS = $(QV)/main.cpp $(QV)/Controls.hpp $(QV)/Rom.S $(QV_SRC) $(wildcard $(QV)/upstream/qv/core/*.h) $(QV_ROM) $(CELL_DEPS)
quadraverb_test: $(QV_DEPS) $(QV)/panel.lua $(QV)/programs.lua $(QV)/presets.txt ../cells/runtime/neon.lua $(RACK_LUA)
	$(CC) -c -o sections_qv.o -DCELL_UI_LUA='"$(abspath $(QV)/panel.lua)"' $(RACK_DEFS) -DCELL_UI_LUA_DATA='"$(abspath $(QV)/programs.lua)"' -DCELL_PRESETS='"$(abspath $(QV)/presets.txt)"' ../cells/runtime/Sections.S
	$(CC) -c -o rom_qv.o -DQUADRAVERB_ROM='"$(abspath $(QV_ROM))"' $(QV)/Rom.S
	$(PROGRAM) $(CXXFLAGS) -I../src -I../src/CELLS $(QV_FLAGS) -o $@ $(QV)/main.cpp $(QV_SRC) ../cells/runtime/Cell.cpp sections_qv.o rom_qv.o -lpthread
test_quadraverb: test_quadraverb.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp quadraverb_test
	$(PROGRAM) $(CXXFLAGS) $(INC) $(QV_FLAGS) -o $@ test_quadraverb.cpp $(QV_SRC) ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_qv.o -lpthread
# LEX224: Cineol-X's engine; the test has the cell in it, beside the engine alone
LX = ../cells/lex224
LX_FLAGS = -std=c++20 -O2 -w -ffp-contract=off -include cmath -I../src -I../src/CELLS -I../cells/runtime -I$(LX) -I$(LX)/upstream
LX_DEPS = $(LX)/main.cpp $(LX)/Describe.hpp $(LX)/Rom.S $(LX)/rom/lex224.bank $(LX)/rom/lex224xl.bank $(CELL_DEPS)
lex224_test: $(LX_DEPS) $(LX)/panel.lua $(LX)/pages.lua $(LX)/presets.txt $(RACK_LUA)
	$(CC) -c -o sections_lx.o -DCELL_UI_LUA='"$(abspath $(LX)/panel.lua)"' $(RACK_DEFS) -DCELL_UI_LUA_DATA='"$(abspath $(LX)/pages.lua)"' -DCELL_PRESETS='"$(abspath $(LX)/presets.txt)"' ../cells/runtime/Sections.S
	$(CC) -c -o rom_lx.o -DLEX224_BANK='"$(abspath $(LX)/rom/lex224.bank)"' -DLEX224_XL_BANK='"$(abspath $(LX)/rom/lex224xl.bank)"' $(LX)/Rom.S
	$(PROGRAM) $(CXXFLAGS) $(LX_FLAGS) -o $@ $(LX)/main.cpp $(LX)/upstream/native-hall/core/hall.cpp ../cells/runtime/Cell.cpp sections_lx.o rom_lx.o -lpthread
test_lex224: test_lex224.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp lex224_test
	$(PROGRAM) $(CXXFLAGS) $(INC) $(LX_FLAGS) -o $@ test_lex224.cpp $(LX)/upstream/native-hall/core/hall.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_lx.o -lpthread
# lemus's TR-707, its sound board alone
T7 = ../cells/tr707
T7_SRC = $(wildcard $(T7)/upstream/tr707/core/*.cpp)
T7_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(T7) -I$(T7)/upstream -I$(T7)/upstream/tr707/core
T7_DEPS = $(T7)/main.cpp $(T7)/Describe.hpp $(T7)/Rom.S $(T7_SRC) $(wildcard $(T7)/upstream/tr707/core/*.h) $(T7_ROMS) $(CELL_DEPS)
tr707_test: $(T7_DEPS) $(T7)/panel.lua ../cells/runtime/neon.lua
	$(CC) -c -o rom_t7.o -Wa,-I$(abspath $(T7)/rom) $(T7)/Rom.S
	$(CC) -c -o sections_t7.o -DCELL_UI_LUA='"$(abspath $(T7)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(T7_FLAGS) -o $@ $(T7)/main.cpp $(T7_SRC) ../cells/runtime/Cell.cpp rom_t7.o sections_t7.o -lpthread
test_tr707: test_tr707.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp tr707_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(T7_FLAGS) -o $@ test_tr707.cpp $(T7_SRC) ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_t7.o sections_t7.o -lpthread
# lemus's HR-16:B and R-100, likewise
HR_SRC = $(wildcard ../cells/hr16b/upstream/hr16/core/*.cpp)
KR_SRC = $(wildcard ../cells/r100/upstream/r100/core/*.cpp)
BOARD_FLAGS = -std=c++20 -O2 -I../cells/runtime
BOARD_DEPS = ../cells/runtime/BoardPlayer.hpp ../cells/runtime/neon.lua $(CELL_DEPS)
hr16b_test: $(wildcard ../cells/hr16b/*.*) $(HR_SRC) $(HR_ROMS) $(BOARD_DEPS)
r100_test: $(wildcard ../cells/r100/*.*) $(KR_SRC) $(KR_ROMS) $(BOARD_DEPS)
hr16b_test r100_test: %_test:
	$(CC) -c -o rom_$*.o -Wa,-I$(abspath ../cells/$*/rom) ../cells/$*/Rom.S
	$(CC) -c -o sections_$*.o -DCELL_UI_LUA='"$(abspath ../cells/$*/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(BOARD_FLAGS) -I../cells/$* -I../cells/$*/upstream -o $@ ../cells/$*/main.cpp $(wildcard ../cells/$*/upstream/*/core/*.cpp) ../cells/runtime/Cell.cpp rom_$*.o sections_$*.o -lpthread
test_hr16b test_r100: test_%: test_%.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp %_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(BOARD_FLAGS) -I../cells/$* -I../cells/$*/upstream -o $@ $< $(wildcard ../cells/$*/upstream/*/core/*.cpp) ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_$*.o sections_$*.o -lpthread
# MACHINA: the drum models of test_machina as the cell
MA_FLAGS = $(BOARD_FLAGS) -I../cells/machina -I../cells/r100/upstream
MA_DEPS = $(wildcard ../cells/machina/*.*) ../cells/r100/upstream/r100/core/resampler.h $(BOARD_DEPS)
machina_test: $(MA_DEPS)
	$(CC) -c -o sections_ma.o -DCELL_UI_LUA='"$(abspath ../cells/machina/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(MA_FLAGS) -o $@ ../cells/machina/main.cpp ../cells/runtime/Cell.cpp sections_ma.o -lpthread
test_machina_cell: test_machina_cell.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp machina_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(MA_FLAGS) -o $@ test_machina_cell.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp sections_ma.o -lpthread
# lemus's RY30: its voices written down first by its own firmware, which the test runs beside the cell
RY = ../cells/ry30
RY_CORE = $(RY)/upstream/ry30/core
RY_UNIT = $(patsubst %,$(RY_CORE)/%.cpp,machine board tg analog hd6303y)
RY_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(RY) -I$(RY)/upstream
RY_DEPS = $(wildcard $(RY)/*.*) $(wildcard $(RY_CORE)/*) $(BOARD_DEPS)
ry30_capture: $(RY)/capture/capture.cpp $(RY)/Voices.hpp $(wildcard $(RY_CORE)/*)
	$(PROGRAM) -std=c++20 -O2 -w -I$(RY)/upstream -o $@ $(RY)/capture/capture.cpp $(RY_UNIT)
ry30_voices.bin: ry30_capture $(RY_ROMS)
	./ry30_capture $(RY_ROMS) $@
rom_ry30.o: ry30_voices.bin $(RY)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(RY)/rom) -Wa,-I$(CURDIR) $(RY)/Rom.S
ry30_test: $(RY_DEPS) rom_ry30.o
	$(CC) -c -o sections_ry30.o -DCELL_UI_LUA='"$(abspath $(RY)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) -w -I../src -I../src/CELLS $(RY_FLAGS) -o $@ $(RY)/main.cpp $(RY_CORE)/tg.cpp $(RY_CORE)/analog.cpp ../cells/runtime/Cell.cpp rom_ry30.o sections_ry30.o -lpthread
test_ry30: test_ry30.cpp BoardRig.hpp ../src/DRUMS/DrumMachines.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ry30_test
	$(PROGRAM) $(CXXFLAGS) -w $(INC) $(RY_FLAGS) -o $@ test_ry30.cpp $(RY_UNIT) ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_ry30.o sections_ry30.o -lpthread
# lemus's Korg M1: its battery RAM filled first by its own OS taking in the factory sounds
M1 = ../cells/korgm1
M1_CORE = $(M1)/upstream/korgm1/core
M1_OBJ = $(patsubst %,m1_obj/%.o,machine board tg vdf mde v50 nec/nec)
M1_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(M1) -isystem $(M1)/upstream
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
korgm1_test: $(M1_DEPS) ../cells/runtime/neon.lua
	$(CC) -c -o sections_m1.o -DCELL_UI_LUA='"$(abspath $(M1)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(M1)/programs.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(M1_FLAGS) -I../src -I../src/CELLS -o $@ $(M1)/main.cpp ../cells/runtime/Cell.cpp sections_m1.o rom_m1.o m1_obj/m1.a -lpthread
test_korgm1: test_korgm1.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp korgm1_test
	$(PROGRAM) $(CXXFLAGS) $(M1_FLAGS) $(INC) -o $@ test_korgm1.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_m1.o m1_obj/m1.a -lpthread
# lemus's Access Virus C, on dsp56300's DSP56300
VC = ../cells/virusc
VC_CORE = $(VC)/upstream/virusc/core
VC_SOURCES = $(shell find $(VC_CORE) -name '*.cpp')
VC_OBJ = $(patsubst $(VC_CORE)/%.cpp,vc_obj/%.o,$(VC_SOURCES))
VC_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(VC) -isystem $(VC)/upstream -isystem $(VC_CORE)/dsp56300 -isystem $(VC_CORE)/dsp56300/asmjit/src
vc_obj/%.o: $(VC_CORE)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -MMD -std=c++17 -O3 -w -DASMJIT_STATIC -DDSP56300_DEBUGGER=0 -fconstexpr-loop-limit=10000000 -I$(VC)/upstream -I$(VC_CORE)/dsp56300 -I$(VC_CORE)/dsp56300/asmjit/src -c -o $@ $<
-include $(VC_OBJ:.o=.d)
vc_obj/vc.a: $(VC_OBJ)
	ar rcs $@ $^
rom_vc.o: $(VC_ROM) $(VC)/Rom.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(VC)/rom) $(VC)/Rom.S
virusc_test: $(wildcard $(VC)/*.*) $(CELL_DEPS) vc_obj/vc.a rom_vc.o ../cells/runtime/neon.lua
	$(CC) -c -o sections_vc.o -DCELL_UI_LUA='"$(abspath $(VC)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(VC)/programs.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(VC_FLAGS) -I../src -I../src/CELLS -o $@ $(VC)/main.cpp ../cells/runtime/Cell.cpp sections_vc.o rom_vc.o vc_obj/vc.a -lpthread
test_virusc: test_virusc.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp virusc_test
	$(PROGRAM) $(CXXFLAGS) $(VC_FLAGS) $(INC) -o $@ test_virusc.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_vc.o vc_obj/vc.a -lpthread
# the synthesizer of vacuum tubes, with its tubes' files in it
VALVE = ../cells/valve
VALVE_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(VALVE) -I$(MS)
VALVE_DEPS = $(wildcard $(VALVE)/*.*) $(MS)/Tubes.hpp ../cells/runtime/Asleep.hpp
tubes_valve.o: $(wildcard $(VALVE)/tubes/*) $(VALVE)/Tubes.S
	$(CC) -c -o $@ -Wa,-I$(abspath $(VALVE)/tubes) $(VALVE)/Tubes.S
valve_test: $(VALVE_DEPS) $(CELL_DEPS) tubes_valve.o ../cells/runtime/neon.lua
	$(CC) -c -o sections_valve.o -DCELL_UI_LUA='"$(abspath $(VALVE)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(VALVE)/presets.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(VALVE_FLAGS) -I../src -I../src/CELLS -o $@ $(VALVE)/main.cpp ../cells/runtime/Cell.cpp sections_valve.o tubes_valve.o -lpthread
test_valve: test_valve.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp valve_test
	$(PROGRAM) $(CXXFLAGS) $(VALVE_FLAGS) $(INC) -o $@ test_valve.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp tubes_valve.o -lpthread
# six voices of the Pro-One's board
P6 = ../cells/pro600
P6_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(P6)
P6_DEPS = $(wildcard $(P6)/*.*) ../cells/runtime/Asleep.hpp ../src/ACID/ProOneBoard.cpp ../src/ACID/ProOneBoard.hpp ../src/ACID/ProOneCircuit.hpp
pro600_test: $(P6_DEPS) $(CELL_DEPS) ../cells/runtime/neon.lua
	$(CC) -c -o sections_p6.o -DCELL_UI_LUA='"$(abspath $(P6)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(P6)/presets.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(P6_FLAGS) -I../src -I../src/CELLS -o $@ $(P6)/main.cpp ../src/ACID/ProOneBoard.cpp ../cells/runtime/Cell.cpp sections_p6.o -lpthread
test_pro600: test_pro600.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp pro600_test
	$(PROGRAM) $(CXXFLAGS) $(P6_FLAGS) $(INC) -o $@ test_pro600.cpp ../src/ACID/ProOneBoard.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp -lpthread
# the DX7 on Dexed's engine
DX = ../cells/dexed
DX_SRC = $(wildcard $(DX)/upstream/source/*.cpp $(DX)/upstream/source/*/*.cpp $(DX)/upstream/source/*/*.cc)
DX_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(DX) -isystem $(DX)/upstream/source -isystem $(DX)/shims/include
DX_DEPS = $(wildcard $(DX)/*.* $(DX)/shims/*/*.* $(DX)/upstream/source/*.h $(DX)/upstream/source/*/*.h) ../cells/runtime/Asleep.hpp
dx_obj/engine.a: $(DX_SRC) $(DX_DEPS)
	mkdir -p dx_obj && cd dx_obj && $(CXX) -std=c++20 -O2 -w -I../$(DX)/upstream/source -I../$(DX)/shims/include -c $(addprefix ../,$(DX_SRC)) && $(AR) rcs engine.a *.o
	$(CC) -c -o dx_obj/voices.o -Wa,-I$(abspath $(DX)/voices) $(DX)/Voices.S
dexed_test: $(DX_DEPS) $(CELL_DEPS) dx_obj/engine.a ../cells/runtime/neon.lua
	$(CC) -c -o sections_dx.o -DCELL_UI_LUA='"$(abspath $(DX)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(DX)/algorithms.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(DX_FLAGS) -I../src -I../src/CELLS -o $@ $(DX)/main.cpp ../cells/runtime/Cell.cpp sections_dx.o dx_obj/voices.o dx_obj/engine.a -lpthread
test_dexed: test_dexed.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp dexed_test
	$(PROGRAM) $(CXXFLAGS) $(DX_FLAGS) $(INC) -o $@ test_dexed.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp dx_obj/voices.o dx_obj/engine.a -lpthread
# the 99€ page's rack
RK = ../cells/modular
RK_FLAGS = -std=c++20 -O2 -I../cells/runtime -I$(RK) -isystem $(RK)/fv1/upstream
RK_FV1 = fv1_engine.o fv1_spinasm.o   # its Spin FV-1, as it came
fv1_%.o: $(RK)/fv1/upstream/%.cpp $(wildcard $(RK)/fv1/upstream/fv1/*)
	$(CXX) -std=c++20 -O2 -w -I$(RK)/fv1/upstream -c -o $@ $<
modular_test: $(wildcard $(RK)/*.* $(RK)/faust/*.* $(RK)/fv1/*.*) $(RK_FV1) $(CELL_DEPS) ../cells/runtime/neon.lua
	$(CC) -c -o sections_md.o -DCELL_UI_LUA='"$(abspath $(RK)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(RK)/patches.lua)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(RK_FLAGS) -I../src -I../src/CELLS -o $@ $(RK)/main.cpp ../cells/runtime/Cell.cpp sections_md.o $(RK_FV1) -lpthread -ldl
test_modular: test_modular.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp $(wildcard $(RK)/*.* $(RK)/faust/*.* $(RK)/fv1/*.*) modular_test
	$(PROGRAM) $(CXXFLAGS) $(RK_FLAGS) $(INC) -o $@ test_modular.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp $(RK_FV1) -lpthread -ldl
# gearmulator's JD-990, likewise; its effects chips interpreted, and the waves of whichever ROMs are here
JD = ../cells/jd990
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
jd990_test: $(JD_DEPS) $(JD)/panel.lua $(JD)/programs.lua $(JD)/presets.txt ../cells/runtime/neon.lua
	$(CC) -c -o sections_jd.o -DCELL_UI_LUA='"$(abspath $(JD)/panel.lua)"' -DCELL_UI_LUA_LIB='"$(abspath ../cells/runtime/neon.lua)"' -DCELL_UI_LUA_DATA='"$(abspath $(JD)/programs.lua)"' -DCELL_PRESETS='"$(abspath $(JD)/presets.txt)"' ../cells/runtime/Sections.S
	$(PROGRAM) $(CXXFLAGS) $(JD_FLAGS) -I../src -I../src/CELLS -I../cells/runtime -I$(JD) -o $@ $(JD)/main.cpp ../cells/runtime/Cell.cpp sections_jd.o rom_jd.o jd990.a -lpthread
test_jd990: test_jd990.cpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp jd990_test
	$(PROGRAM) $(CXXFLAGS) $(JD_FLAGS) $(INC) -I../cells/runtime -I$(JD) -o $@ test_jd990.cpp ../src/CELLS/CellHost.cpp ../cells/runtime/Cell.cpp rom_jd.o jd990.a -lpthread
test_comb: test_comb.cpp ../cells/comb/upstream/CombFilterDSP.hpp ../src/CELLS/CellHost.cpp ../src/CELLS/CellHost.hpp ../src/CELLS/cell/Abi.hpp comb_test
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -I../cells/comb/upstream -o $@ test_comb.cpp ../src/CELLS/CellHost.cpp -lpthread

# the panels: the sections read back, the made panel, the Lua's hooks and drawing
CELLUI_SRC = ../src/CELLS/CellUi.cpp ../src/CORE/Png.cpp ../libctrlr/src/ctrlr.cpp
CELLUI_INC = -DCTRLR_STATIC -I../libctrlr/include -isystem $(CHIP_TP)/json -isystem $(CHIP_TP)/lua
test_cellui: test_cellui.cpp valve_test pro600_test dexed_test modular_test $(CELLUI_SRC) ../src/CELLS/CellUi.hpp ../libctrlr/include/ctrlr/ctrlr.hpp lua.a stardust_lpd_test alienator_test tresonator_test glitch_test openrig_test sher_test tuner_test resonator_test comb_test delay_test riot_test endless_test ps101_test metasonix_test tube2k2m_test comp3630_test bbe362_test bbd_test filter_test spring_test stardust_rack_test drive_test vacmod_test drop_test grains_test eq_test comp_test plate_test $(if $(QV_ROM),quadraverb_test) $(if $(LX_BANKS),lex224_test) $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(VC_ROM),virusc_test)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -I../cells/runtime -isystem ../cells/modular/fv1/upstream -o $@ test_cellui.cpp $(CELLUI_SRC) ../cells/runtime/Cell.cpp lua.a -lpthread

# the rack finds the cell where the app would: cells/stardust_lpd (TWONK_CELLS=./cells)
CELLRACK_SRC = ../src/CELLS/CellRack.cpp ../src/CELLS/SynthCell.cpp $(SYNTH_UNITS) ../src/LOOP/LoopCell.cpp ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp ../src/AUDIO/LevelMeter.cpp ../src/CELLS/CellCatalog.cpp ../src/CELLS/CellHost.cpp ../src/CORE/Parameters.cpp ../src/AUDIO/Effects.cpp ../src/AUDIO/Equalizer.cpp ../src/AUDIO/Compressor.cpp $(CELLUI_SRC)
test_insert_presets: test_insert_presets.cpp ../src/CELLS/InsertPresets.cpp ../src/CELLS/InsertPresets.hpp $(CELLRACK_SRC) resonator_test comb_test filter_test glitch_test openrig_test delay_test riot_test endless_test sher_test spring_test bbd_test ps101_test metasonix_test comp3630_test bbe362_test $(if $(QV_ROM),quadraverb_test) $(if $(LX_BANKS),lex224_test) $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(VC_ROM),virusc_test) lua.a
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -o $@ test_insert_presets.cpp ../src/CELLS/InsertPresets.cpp $(CELLRACK_SRC) lua.a -lpthread

test_cellrack: test_cellrack.cpp valve_test pro600_test dexed_test modular_test $(if $(JD_ROM),jd990_test) $(if $(M1_HERE),korgm1_test) $(if $(VC_ROM),virusc_test) $(CELLRACK_SRC) ../src/CELLS/CellMidi.hpp ../src/CELLS/CellRack.hpp ../src/CELLS/CellHost.hpp ../src/CELLS/CellUi.hpp ../src/CELLS/cell/Abi.hpp ../src/LOOP/LoopCell.hpp stardust_lpd_test alienator_test vacmod_test tube2k2m_test spring_test bbd_test drop_test grains_test tresonator_test glitch_test openrig_test sher_test tuner_test delay_test riot_test endless_test $(INSERT_CELLS) lua.a
	mkdir -p cells && cp stardust_lpd_test cells/stardust_lpd && cp alienator_test cells/alienator && cp vacmod_test cells/vacmod && cp tube2k2m_test cells/tube2k2m && cp spring_test cells/spring && cp bbd_test cells/bbd && cp drop_test cells/drop && cp grains_test cells/grains && cp tresonator_test cells/tresonator && cp glitch_test cells/glitch && cp openrig_test cells/openrig && cp sher_test cells/sher && cp tuner_test cells/tuner && cp delay_test cells/delay && cp riot_test cells/riot && cp endless_test cells/endless \
	    && cp filter_test cells/filter && cp eq_test cells/eq && cp comp_test cells/comp && cp drive_test cells/drive && cp plate_test cells/plate
	$(if $(JD_ROM),cp jd990_test cells/jd990,rm -f cells/jd990)
	$(if $(M1_HERE),cp korgm1_test cells/korgm1,rm -f cells/korgm1)
	$(if $(VC_ROM),cp virusc_test cells/virusc,rm -f cells/virusc)
	cp valve_test cells/valve
	cp pro600_test cells/pro600
	cp dexed_test cells/dexed
	cp modular_test cells/modular
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) $(CELLUI_INC) -o $@ test_cellrack.cpp $(CELLRACK_SRC) lua.a -lpthread

test_screens: test_screens.cpp ../src/UI/Screens.hpp ../src/UI/Backlight.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_screens.cpp
test_linkwatch: test_linkwatch.cpp ../src/CORE/LinkWatch.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_linkwatch.cpp
test_schaltwerk: test_schaltwerk.cpp ../src/NOTES/Schaltwerk.cpp ../src/NOTES/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp ../src/NOTES/Schaltwerk.hpp ../src/NOTES/KeyTrigger.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -isystem $(CHIP_TP)/json -o $@ test_schaltwerk.cpp ../src/NOTES/Schaltwerk.cpp ../src/NOTES/Seq1601.cpp ../src/NOTES/KeyTrigger.cpp

test_additive: test_additive.cpp ../src/DRONE/Additive.cpp ../src/DRONE/Additive.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_additive.cpp ../src/DRONE/Additive.cpp

# needs libsndfile: run in the build container (../build.sh shell, or podman run ... make test_net)
test_net: test_net.cpp ../src/CORE/Sha256.cpp ../src/LOOP/LoopRecorder.cpp ../src/LOOP/LoopRecorder.hpp ../src/AUDIO/MasterTap.hpp ../src/CORE/Sha256.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_net.cpp ../src/CORE/Sha256.cpp ../src/LOOP/LoopRecorder.cpp -lsndfile -lpthread

bench_additive: test_additive.cpp ../src/DRONE/Additive.cpp ../src/DRONE/Additive.hpp
	$(PROGRAM) -O2 -std=c++17 $(INC) -o $@ test_additive.cpp ../src/DRONE/Additive.cpp

test_wasp: test_wasp.cpp ../src/ACID/Wasp.cpp ../src/NOTES/StepSeq.cpp ../src/ACID/Wasp.hpp ../src/NOTES/StepSeq.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_wasp.cpp ../src/ACID/Wasp.cpp ../src/NOTES/StepSeq.cpp

test_pif: test_pif.cpp ../src/ACID/Pif.cpp ../src/ACID/Laika.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/Pif.hpp ../src/ACID/Laika.hpp ../src/ACID/SovietParts.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_pif.cpp ../src/ACID/Pif.cpp ../src/ACID/Laika.cpp ../src/NOTES/StepSeq.cpp

test_lama: test_lama.cpp ../src/ACID/Lama.cpp ../src/NOTES/StepSeq.cpp ../src/NOTES/StepSeq.hpp ../src/ACID/Lama.hpp ../src/ACID/SovietParts.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_lama.cpp ../src/ACID/Lama.cpp ../src/NOTES/StepSeq.cpp

test_mc202: test_mc202.cpp ../src/ACID/Mc202.cpp ../src/ACID/Mc202.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mc202.cpp ../src/ACID/Mc202.cpp

test_proone: test_proone.cpp ../src/CORE/Parameters.cpp ../src/ACID/ProOneSession.hpp ../src/ACID/ProOne.cpp ../src/ACID/ProOneBoard.cpp ../src/ACID/ProOneBoard.hpp ../src/ACID/ProOneCircuit.hpp ../src/NOTES/StepSeq.cpp ../src/AUDIO/ToneBender.cpp ../src/ACID/ProOne.hpp ../src/NOTES/StepSeq.hpp ../src/AUDIO/ToneBender.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_proone.cpp ../src/CORE/Parameters.cpp ../src/ACID/ProOne.cpp ../src/ACID/ProOneBoard.cpp ../src/NOTES/StepSeq.cpp ../src/AUDIO/ToneBender.cpp

test_proone_board: test_proone_board.cpp ../src/ACID/ProOneBoard.cpp ../src/ACID/ProOneBoard.hpp ../src/ACID/ProOneCircuit.hpp
	$(PROGRAM) $(CXXFLAGS) -O2 $(SAN) $(INC) -o $@ test_proone_board.cpp ../src/ACID/ProOneBoard.cpp

test_swarmatron: test_swarmatron.cpp ../src/DRONE/Swarmatron.cpp ../src/DRONE/Swarmatron.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_swarmatron.cpp ../src/DRONE/Swarmatron.cpp

test_drone: test_drone.cpp ../src/DRONE/Drone.cpp ../src/DRONE/Drone.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_drone.cpp ../src/DRONE/Drone.cpp

FX_SRC = ../src/AUDIO/Effects.cpp ../src/AUDIO/Equalizer.cpp ../src/AUDIO/Compressor.cpp
test_mod: test_mod.cpp ../src/MOD/ModEngine.cpp ../src/MOD/ModEngine.hpp $(FX_SRC)
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mod.cpp ../src/MOD/ModEngine.cpp $(FX_SRC)

test_mixer: test_mixer.cpp ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp ../src/MIX/ChannelMixer.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_mixer.cpp ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp

test_external: test_external.cpp ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp ../src/MIX/ExternalDevices.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp ../src/MIX/ChannelMixer.hpp ../src/MIX/ExternalLoop.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_external.cpp ../src/MIX/ChannelMixer.cpp ../src/MIX/ExternalLoop.cpp ../src/MIX/ExternalDevices.cpp $(FX_SRC) ../src/AUDIO/LevelMeter.cpp

test_effects: test_effects.cpp $(FX_SRC) ../cells/plate/Plate.cpp ../src/AUDIO/Effects.hpp ../cells/plate/Plate.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/plate -o $@ test_effects.cpp $(FX_SRC) ../cells/plate/Plate.cpp

# The transport on the audio clock, with the 303 (Open303, built once without warnings) and the looper.
OPEN303 = $(wildcard ../third_party/open303/Source/DSPCode/*.cpp)
open303.a: $(OPEN303)
	mkdir -p open303obj
	cd open303obj && $(call each,$(abspath $(OPEN303)),$(CXX) -O2 -std=c++17 -w -include climits -include cstring,.cpp)
	ar rcs $@ open303obj/*.o

test_transport: test_transport.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp ../src/LOOP/Looper.cpp ../src/ACID/Tb303.cpp open303.a ../src/TRANSPORT/Clock.hpp ../src/TRANSPORT/TransportLine.hpp ../src/ACID/Tb303.hpp ../src/LOOP/Looper.hpp
	$(PROGRAM) $(CXXFLAGS) $(INC) -isystem ../third_party/open303/Source/DSPCode -o $@ test_transport.cpp ../src/TRANSPORT/Clock.cpp ../src/TRANSPORT/Transport.cpp ../src/LOOP/Looper.cpp ../src/ACID/Tb303.cpp open303.a -lpthread

# The vacmod board's simulation: optimised and without sanitizers, so the cost it prints is near the real one.
test_vacmod: test_vacmod.cpp ../cells/vacmod/VacMod.cpp ../cells/vacmod/VacMod.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../cells/vacmod -o $@ test_vacmod.cpp ../cells/vacmod/VacMod.cpp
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
test_blast: test_blast.cpp ../src/DRUMS/BlastDrum.cpp ../src/DRUMS/BlastDrum.hpp chipemu.a
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) $(CHIP_INC) -o $@ test_blast.cpp ../src/DRUMS/BlastDrum.cpp chipemu.a

RACK_SRC = ../src/DRUMS/RackDrum.cpp ../src/DRUMS/DrumParams.cpp ../src/DRUMS/DrumPresets.cpp
test_rack: test_rack.cpp $(RACK_SRC) ../src/DRUMS/RackKits.inc ../src/DRUMS/RackBasic.inc ../src/DRUMS/RackDrum.hpp ../src/DRUMS/DrumSynth.hpp ../src/DRUMS/DrumModels.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -o $@ test_rack.cpp $(RACK_SRC)

# A drum hit over the MIDI ring (cell/Drum.hpp), and the drum cell runtime striking on its frame.
test_drumcell: test_drumcell.cpp ../src/CELLS/cell/Drum.hpp ../cells/runtime/Drum.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../cells/runtime -o $@ test_drumcell.cpp ../cells/runtime/Cell.cpp -lpthread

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
	rm -f test_jd990 jd990_test jd990.a sections_jd.o rom_jd.o
	rm -f test_tr707 tr707_test sections_t7.o rom_t7.o
	rm -f test_hr16b hr16b_test sections_hr16b.o rom_hr16b.o test_r100 r100_test sections_r100.o rom_r100.o
	rm -rf m1_obj vc_obj
	rm -f test_valve valve_test sections_valve.o tubes_valve.o
	rm -f test_pro600 pro600_test sections_p6.o
	rm -f test_modular modular_test sections_md.o
	rm -rf test_dexed dexed_test sections_dx.o dx_obj
	rm -f test_virusc virusc_test sections_vc.o rom_vc.o
	rm -f test_korgm1 korgm1_test sections_m1.o rom_m1.o m1_capture m1_ram.bin
	rm -f test_ry30 ry30_test sections_ry30.o rom_ry30.o ry30_capture ry30_voices.bin
	rm -f test_quadraverb quadraverb_test sections_qv.o rom_qv.o
	rm -f test_lex224 lex224_test sections_lx.o rom_lx.o
	rm -f test_lemus comp3630_test bbe362_test sections_a3.o sections_be.o
	rm -f test_machina test_machina_cell machina_test sections_ma.o test_synth_cell test_drop drop_test test_grains grains_test test_tresonator tresonator_test sections_tr.o test_glitch glitch_test sections_gl.o test_openrig openrig_test sections_or.o test_sher sher_test sections_sh.o sher_dsp.o test_tuner tuner_test sections_tu.o
	rm -f test_arcade test_clockin test_keyarp test_recorder test_keytrigger test_seqcell test_pads test_headphones test_thermal test_seqinputs test_mediawatch test_midihotplug test_midiclock test_liveplay test_rtmidi.o test_screens test_cell test_cellui test_cellrack stardust_lpd_test sections.o alienator_test sections_al.o test_alienator_cell vacmod_test sections_vm.o test_vacmod_cell tube2k2m_test sections_tb.o test_2k2m_cell spring_test sections_sp.o bbd_test sections_bb.o test_spring_cell test_bbd test_inserts_cell $(INSERT_CELLS) sections_empty.o test_blast test_rack test_drumcell test_drum_cells drumcells/* geonkick.a geonkickobj/*.o test_mididecode test_net test_drone test_swarmatron test_proone test_mc202 test_wasp test_pif test_lama test_polyseq test_additive bench_additive test_schaltwerk test_spring test_hive test_mod test_mixer test_transport open303.a open303obj/*.o test_vacmod test_ctrlr lua.a luaobj/*.o test_synth test_seq test_session test_presets test_linkwatch test_effects test_modmatrix test_looper test_chip chipemu.a chipobj/*.o

.PHONY: test build clean $(addprefix run-,$(TESTS))

# the 2K2M compressor on the bench (prints its measurements)
test_2k2m: test_2k2m.cpp ../cells/tube2k2m/Tube2k2m.cpp ../cells/tube2k2m/Tube2k2m.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../cells/tube2k2m -o $@ test_2k2m.cpp ../cells/tube2k2m/Tube2k2m.cpp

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

test_spring: test_spring.cpp ../cells/spring/Spring.cpp ../cells/spring/Spring.hpp
	$(PROGRAM) -O2 -g -std=c++17 -Wall -Wextra -Werror $(INC) -I../cells/spring -o $@ test_spring.cpp ../cells/spring/Spring.cpp

# the bucket brigade on the bench
test_bbd: test_bbd.cpp ../cells/bbd/BucketBrigade.cpp ../cells/bbd/BucketBrigade.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/bbd -o $@ test_bbd.cpp ../cells/bbd/BucketBrigade.cpp

test_hive: test_hive.cpp ../src/NOTES/Hive.cpp ../src/NOTES/Hive.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_hive.cpp ../src/NOTES/Hive.cpp

test_alienator: test_alienator.cpp ../cells/alienator/Alienator.cpp ../cells/alienator/Alienator.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -I../cells/alienator -o $@ test_alienator.cpp ../cells/alienator/Alienator.cpp

# notes recorded into the sequencers from a MIDI controller
test_recorder: test_recorder.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ROLL/SynthPattern.cpp ../src/CORE/Parameters.cpp ../src/NOTES/NoteRecorder.hpp ../src/NOTES/StepSeq.hpp
	$(PROGRAM) $(CXXFLAGS) $(SAN) $(INC) -o $@ test_recorder.cpp ../src/NOTES/NoteRecorder.cpp ../src/NOTES/StepSeq.cpp ../src/ROLL/SynthPattern.cpp ../src/CORE/Parameters.cpp

# the drums tuned by a Machinedrum
test_machina: test_machina.cpp $(wildcard ../cells/machina/*.hpp)
	$(PROGRAM) -O2 -g -std=c++20 -Wall -Wextra -Werror $(SAN) $(INC) -I../cells/machina -o $@ test_machina.cpp
