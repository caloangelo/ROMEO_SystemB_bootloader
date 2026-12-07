ENTRY(_start)

MEMORY
{
  ram (rwx) : ORIGIN = 0x40000000, LENGTH = 0x01FF0000
}

__app_ram_start = ORIGIN(ram);
__app_ram_end   = ORIGIN(ram) + LENGTH(ram);

__stack_size  = 0x00001000;          /* 4 KiB reserved test-image stack */
__stack_top   = __app_ram_end - 0x10;
__stack_limit = __stack_top - __stack_size;

SECTIONS
{
  . = ORIGIN(ram);

  .text : {
    . = ALIGN(4);
    KEEP(*(.text.start))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
  } > ram

  .data : {
    . = ALIGN(4);
    *(.data*)
    . = ALIGN(4);
  } > ram

  .bss (NOLOAD) : {
    . = ALIGN(4);
    __bss_start = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    __bss_end = .;
  } > ram

  . = ALIGN(4);
  __sw_image_end = .;

  ASSERT(__sw_image_end <= __stack_limit, "Software image overlaps reserved stack")

  /DISCARD/ : {
    *(.comment*)
    *(.note*)
    *(.eh_frame*)
  }
}