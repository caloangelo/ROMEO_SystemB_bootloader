ENTRY(_start)

MEMORY
{
  stage0_ram (rwx) : ORIGIN = 0x41FF0000, LENGTH = 0x00010000
}

__stack_top = ORIGIN(stage0_ram) + LENGTH(stage0_ram) - 16;

SECTIONS
{
  . = ORIGIN(stage0_ram);

  .text : {
    KEEP(*(.text.start))
    *(.text*)
    *(.rodata*)
  } > stage0_ram

  .data : {
    *(.data*)
  } > stage0_ram

  .bss (NOLOAD) : {
    __bss_start = .;
    *(.bss*)
    *(COMMON)
    __bss_end = .;
  } > stage0_ram

  /DISCARD/ : {
    *(.comment*)
    *(.note*)
    *(.eh_frame*)
  }
}