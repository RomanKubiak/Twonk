/* What the two units' firmware made of their programs (bank.sh, rom/README.md): each a header of 20 bytes,
   then a structure read where it lies. */
    .section .rodata
    .balign 16
    .skip 12
    .globl lex224_bank
lex224_bank:
    .incbin LEX224_BANK
    .balign 16
    .skip 12
    .globl lex224_xl_bank
lex224_xl_bank:
    .incbin LEX224_XL_BANK
    .section .note.GNU-stack,"",%progbits
