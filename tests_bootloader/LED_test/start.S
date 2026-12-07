.section .text
.global _start
_start:
    sethi %hi(0x4001fff0), %sp
    or    %sp, %lo(0x4001fff0), %sp
    call  main
    nop

1:
    ba 1b
    nop