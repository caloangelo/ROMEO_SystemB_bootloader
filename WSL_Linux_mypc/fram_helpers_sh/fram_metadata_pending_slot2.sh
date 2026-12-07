#!/bin/bash
set -e

mkdir -p out_dump out_test

# Startup code
sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S \
  -o out_dump/fram_metadata_pending_slot2_start.o

# Metadata test variant
sparc-rtems-gcc -c -std=gnu99 -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles -Wall -Wextra \
  -I sync/inc \
  sync/test_variants/fram_metadata_pending_slot2.c \
  -o out_dump/fram_metadata_pending_slot2.o

# boot_layout.c provides g_boot_slots and the current slot descriptors
sparc-rtems-gcc -c -std=gnu99 -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles -Wall -Wextra \
  -I sync/inc \
  sync/src/boot_layout.c \
  -o out_dump/boot_layout_metadata_pending_slot2.o

# Link helper at 0x41000000
sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_metadata_pending_slot2_start.o \
  out_dump/fram_metadata_pending_slot2.o \
  out_dump/boot_layout_metadata_pending_slot2.o \
  -o out_test/fram_metadata_pending_slot2.elf

echo "Generated: out_test/fram_metadata_pending_slot2.elf"
