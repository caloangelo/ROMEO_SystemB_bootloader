ENTRY(_start)

MEMORY
{
  stage0_ram (rwx) : ORIGIN = 0x41FF0000, LENGTH = 0x00010000
}

__stage0_ram_start = ORIGIN(stage0_ram);
__stage0_ram_end   = ORIGIN(stage0_ram) + LENGTH(stage0_ram);

__stack_size  = 0x00001000;          /* 4 KiB reserved Stage-0 stack */
__stack_top   = __stage0_ram_end - 16;
__stack_limit = __stack_top - __stack_size;

SECTIONS
{
  . = ORIGIN(stage0_ram);

  .text : {
    . = ALIGN(4);
    KEEP(*(.text.start))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
  } > stage0_ram

  .data : {
    . = ALIGN(4);
    *(.data*)
    . = ALIGN(4);
  } > stage0_ram

  .bss (NOLOAD) : {
    . = ALIGN(4);
    __bss_start = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    __bss_end = .;
  } > stage0_ram

  . = ALIGN(4);
  __stage0_image_end = .;

  ASSERT(__stage0_image_end <= __stack_limit, "Stage-0 image overlaps reserved stack")

  /DISCARD/ : {
    *(.comment*)
    *(.note*)
    *(.eh_frame*)
  }
}