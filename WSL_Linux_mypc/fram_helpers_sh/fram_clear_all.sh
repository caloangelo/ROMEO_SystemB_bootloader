#!/bin/bash
set -euo pipefail

PROJECT_DIR="sync"
OUT_DIR="out_dump"
OUT_TEST_DIR="out_test"

mkdir -p "$OUT_DIR" "$OUT_TEST_DIR"

echo "[1/5] Compiling startup"

sparc-rtems-gcc -c \
  -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  "$PROJECT_DIR/fram_slot_writer_start.S" \
  -o "$OUT_DIR/fram_clear_all_start.o"


echo "[2/5] Compiling FRAM clear helper"

sparc-rtems-gcc -c \
  -std=gnu99 \
  -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -Wall -Wextra \
  -I "$PROJECT_DIR/inc" \
  "$PROJECT_DIR/test_variants/fram_clear_all.c" \
  -o "$OUT_DIR/fram_clear_all.o"


echo "[3/5] Compiling FRAM driver"

sparc-rtems-gcc -c \
  -std=gnu99 \
  -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -Wall -Wextra \
  -I "$PROJECT_DIR/inc" \
  "$PROJECT_DIR/src/fram.c" \
  -o "$OUT_DIR/fram_clear_all_fram.o"


echo "[4/5] Compiling SPIMCTRL driver"

sparc-rtems-gcc -c \
  -std=gnu99 \
  -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -Wall -Wextra \
  -I "$PROJECT_DIR/inc" \
  "$PROJECT_DIR/src/spimctrl.c" \
  -o "$OUT_DIR/fram_clear_all_spimctrl.o"


echo "[5/5] Linking"

sparc-rtems-gcc \
  -msoft-float \
  -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T "$PROJECT_DIR/fram_slot_writer_link.ld" \
  "$OUT_DIR/fram_clear_all_start.o" \
  "$OUT_DIR/fram_clear_all.o" \
  "$OUT_DIR/fram_clear_all_fram.o" \
  "$OUT_DIR/fram_clear_all_spimctrl.o" \
  -o "$OUT_TEST_DIR/fram_clear_all.elf"

echo
echo "Done:"
echo "$OUT_TEST_DIR/fram_clear_all.elf"
