ENTRY(_start)

MEMORY
{
  ram (rwx) : ORIGIN = 0x40000000, LENGTH = 128K
}

SECTIONS
{
  . = ORIGIN(ram);

  .text : {
    *(.text.start)
    *(.text*)
    *(.rodata*)
  } > ram

  .data : {
    *(.data*)
  } > ram

  .bss : {
    *(.bss*)
    *(COMMON)
  } > ram
}
