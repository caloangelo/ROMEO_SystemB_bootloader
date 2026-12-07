.section .text.start
.global _start
.extern main
.extern __stack_top
.extern __bss_start
.extern __bss_end

_start:
    ! set stack
    sethi %hi(__stack_top), %sp
    or    %sp, %lo(__stack_top), %sp

    ! clear .bss
    sethi %hi(__bss_start), %l0
    or    %l0, %lo(__bss_start), %l0
    sethi %hi(__bss_end), %l1
    or    %l1, %lo(__bss_end), %l1

bss_loop:
    cmp   %l0, %l1
    bge   bss_done
    nop
    st    %g0, [%l0]
    add   %l0, 4, %l0
    ba    bss_loop
    nop

bss_done:
    call  main
    nop

1:
    ba 1b
    nop
