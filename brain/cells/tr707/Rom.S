/* The TR-707's four sample ROMs, put into the program at build time (rom/README.md). */
    .section .rodata
    .balign 16
    .globl tr707_voices
tr707_voices:
    .incbin "tr707_ic34.bin"
    .incbin "tr707_ic35.bin"
    .globl tr707_crash
tr707_crash:
    .incbin "tr707_ic19.bin"
    .globl tr707_ride
tr707_ride:
    .incbin "tr707_ic22.bin"
    .globl tr707_end
tr707_end:
    .byte 0
    .section .note.GNU-stack,"",%progbits
