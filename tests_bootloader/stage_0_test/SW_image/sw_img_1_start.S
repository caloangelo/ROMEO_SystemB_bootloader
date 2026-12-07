.section .text.start
.global _start
.extern main
.extern __stack_top

_start:
    sethi %hi(__stack_top), %sp
    or    %sp, %lo(__stack_top), %sp
    call  main
    nop

1:
    ba 1b
    nop