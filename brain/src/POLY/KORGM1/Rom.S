/* The unit's ROMs, and its battery RAM with the factory sounds in it, which the build made (rom/README.md, capture/). */
    .section .rodata
    .balign 16
    .globl m1_os_even
m1_os_even:
    .incbin "m1_ic32.bin"
    .globl m1_os_odd
m1_os_odd:
    .incbin "m1_ic23.bin"
    .globl m1_tables
m1_tables:
    .incbin "m1_ic30.bin"
    .globl m1_ram
m1_ram:
    .incbin "m1_ram.bin"
    .globl m1_waves
m1_waves:
    .incbin "m1_ic36.bin"
    .incbin "m1_ic37.bin"
    .incbin "m1_ic38.bin"
    .incbin "m1_ic39.bin"
    .incbin "m1_ic40.bin"
    .incbin "m1_ic41.bin"
    .incbin "m1_ic42.bin"
    .incbin "m1_ic43.bin"
    .section .note.GNU-stack,"",%progbits
