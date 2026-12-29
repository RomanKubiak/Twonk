/* The machine's sound ROM, put into the program at build time (rom/README.md). */
    .section .rodata
    .balign 16
    .globl hr16b_sound
hr16b_sound:
    .incbin "hr16b_u16.bin"
    .incbin "hr16b_u15.bin"
    .section .note.GNU-stack,"",%progbits
