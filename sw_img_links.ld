ENTRY(_start)

MEMORY
{
  ram (rwx) : ORIGIN = 0x40000000, LENGTH = 0x01FF0000
}

__stack_top = ORIGIN(ram) + LENGTH(ram) - 0x10;

SECTIONS
{
  . = ORIGIN(ram);

  .text : {
    KEEP(*(.text.start))
    *(.text*)
    *(.rodata*)
  } > ram

  .data : {
    *(.data*)
  } > ram

  .bss : {
    __bss_start = .;
    *(.bss*)
    *(COMMON)
    __bss_end = .;
  } > ram
}