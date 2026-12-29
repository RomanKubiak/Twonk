/* The JD-990's firmware, v1.05, and the ROMs its waves are in, put into the program at build time
 * (rom/README.md): its own three of two megabytes, the JD-800's three of one, or none. */
    .section .rodata
    .balign 16
    .globl jd990_firmware
jd990_firmware:
    .incbin JD990_FIRMWARE
    .globl jd990_firmware_end
jd990_firmware_end:
    .balign 16
    .globl jd990_waves
jd990_waves:
#ifdef JD990_WAVES_A
    .incbin JD990_WAVES_A
    .incbin JD990_WAVES_B
    .incbin JD990_WAVES_C
#endif
    .globl jd990_waves_end
jd990_waves_end:
    .byte 0
    .section .note.GNU-stack,"",%progbits
