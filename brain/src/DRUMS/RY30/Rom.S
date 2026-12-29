/* The unit's wave ROMs, and the table the build made of its program ROM (rom/README.md, capture/). */
    .section .rodata
    .balign 16
    .globl ry30_wave
ry30_wave:
    .incbin "ry30_xj293a0.bin"
    .incbin "ry30_xj294b0.bin"
    .balign 16
    .globl ry30_voices
ry30_voices:
    .incbin "ry30_voices.bin"
    .section .note.GNU-stack,"",%progbits
