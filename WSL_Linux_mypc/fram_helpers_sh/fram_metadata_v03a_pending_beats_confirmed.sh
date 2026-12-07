#!/bin/bash
set -euo pipefail

mkdir -p out_dump out_test

echo "[1/4] Compiling helper startup..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S \
  -o out_dump/fram_metadata_v03a_start.o

echo "[2/4] Compiling V-03A metadata helper..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -I sync -I sync/inc \
  sync/test_variants/fram_metadata_v03a_pending_beats_confirmed.c \
  -o out_dump/fram_metadata_v03a_pending_beats_confirmed.o

echo "[3/4] Compiling boot layout..."

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -I sync -I sync/inc \
  sync/src/boot_layout.c \
  -o out_dump/boot_layout_v03a.o

echo "[4/4] Linking..."

sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_metadata_v03a_start.o \
  out_dump/fram_metadata_v03a_pending_beats_confirmed.o \
  out_dump/boot_layout_v03a.o \
  -o out_test/fram_metadata_v03a_pending_beats_confirmed.elf

echo "Done."
echo "Output: out_test/fram_metadata_v03a_pending_beats_confirmed.elf"
