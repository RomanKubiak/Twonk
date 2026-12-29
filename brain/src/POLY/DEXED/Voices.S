/* the 1056 voices that come with Dexed, packed as a cartridge has them (upstream/VERSION.txt) */
    .section .rodata
    .global dexed_voices
dexed_voices:
    .incbin "builtin.bin"
    .section .note.GNU-stack, "", %progbits
