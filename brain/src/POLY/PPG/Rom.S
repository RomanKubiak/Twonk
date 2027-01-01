/* The unit's six EPROMs as its processor sees them from 4000 on, and the factory sounds (rom/README.md). */
    .section .rodata
    .balign 16
    .globl ppg_rom
ppg_rom:
    .incbin "w23_64.bin"
    .incbin "w23_66.bin"
    .incbin "w23_68.bin"
    .incbin "w23_6a.bin"
    .incbin "w23_6c.bin"
    .incbin "w23_6e0.bin"
    .globl ppg_sounds
ppg_sounds:
    .incbin "w23fact.syx"
    .section .note.GNU-stack,"",%progbits
