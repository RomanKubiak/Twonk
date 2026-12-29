/* The QuadraVerb Plus's firmware, v2.03, put into the program at build time (rom/README.md). */
    .section .rodata
    .balign 16
    .globl quadraverb_rom
quadraverb_rom:
    .incbin QUADRAVERB_ROM
    .globl quadraverb_rom_end
quadraverb_rom_end:
    .byte 0
    .section .note.GNU-stack,"",%progbits
