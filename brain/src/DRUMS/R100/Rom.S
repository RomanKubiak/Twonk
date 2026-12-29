/* The machine's sound ROM, put into the program at build time (rom/README.md). */
    .section .rodata
    .balign 16
    .globl r100_sound
r100_sound:
    .incbin "r100_u24.bin"
    .section .note.GNU-stack,"",%progbits
