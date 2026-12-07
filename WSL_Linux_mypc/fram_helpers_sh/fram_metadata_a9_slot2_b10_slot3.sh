#!/bin/bash
set -euo pipefail

mkdir -p out_dump out_test

echo "[1/4] Compiling helper startup..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S \
  -o out_dump/fram_metadata_a9_slot2_b10_slot3_start.o

echo "[2/4] Compiling metadata helper..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -I sync -I sync/inc \
  sync/test_variants/fram_metadata_a9_slot2_b10_slot3.c \
  -o out_dump/fram_metadata_a9_slot2_b10_slot3.o

echo "[3/4] Compiling boot layout..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -I sync -I sync/inc \
  sync/src/boot_layout.c \
  -o out_dump/boot_layout_a9_slot2_b10_slot3.o

echo "[4/4] Linking..."

sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_metadata_a9_slot2_b10_slot3_start.o \
  out_dump/fram_metadata_a9_slot2_b10_slot3.o \
  out_dump/boot_layout_a9_slot2_b10_slot3.o \
  -o out_test/fram_metadata_a9_slot2_b10_slot3.elf

echo "Done."
echo "Output: out_test/fram_metadata_a9_slot2_b10_slot3.elf"
