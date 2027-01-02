TWONK: what the brain plays from. Put files in, copy them out.

DX7      Cartridges for DEXED on the POLY page: .syx files, 32 voices or one.
         Seen within a few seconds, no restart.

FV-1     Programs for the FV-1 module of the 99 rack: .spn (SpinASM), .bin, .hex.
         Seen within a few seconds, under EFFECT > YOUR OWN. Saving one again
         changes it while it plays.

AVR      Programs for the AVR on the ACID page: .hex files for an Arduino Uno or
         Nano (the one without "with_bootloader"). Seen within two seconds, in the
         list under its program's name. Saving one again restarts the chip with it.

CELLS    The brain's instruments and effects, a program each: leave those alone, an
         update writes them again. Yours is the folder in it called 99E:

         CELLS/99E/<name>/ is a module of the 99 rack: processor.dsp in Faust,
         panel.lua if it has a face of its own, and any files the two want. The
         brain compiles it when it is in the rack, under + MODULE > FROM A FOLDER,
         and again whenever a file changes; what is wrong with it is then in
         compiler.log. CELLS/99E-examples has some to copy and change.

LOOPS    .wav files here, or one folder down, are in the lists of the LOOPER and the SLICER.
         racks/ has the looper's saved racks, a folder each: the loops as .wav,
         and rack.txt, which says how they belong together.

SLICER   The slicer's kit as it is now: its sample and kit.json with the slices.
         The brain writes it again after every change and reads it only as it
         starts: copy it away to keep it.

LOOPS and SLICER are on the brain's USB drive, and missing while that is unplugged.
This text's own folder takes no files: put them into the six folders.
