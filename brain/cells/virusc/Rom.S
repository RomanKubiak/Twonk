/* The unit's flash: its firmware and its factory programs (rom/README.md). */
    .section .rodata
    .balign 16
    .globl virus_c_rom
virus_c_rom:
    .incbin "virus_c.bin"
    .section .note.GNU-stack,"",%progbits
