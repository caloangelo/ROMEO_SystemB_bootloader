#!/bin/bash
set -euo pipefail

SRC_DIR="sync"
INC_DIR="sync/inc"
OUT_DIR="out_dump"
DUMP_DIR="mkprom_dump"
OUT_TEST_DIR="out_test"

STARTUP="$SRC_DIR/src/stage_0_start.S"
LINKER="$SRC_DIR/stage_0_link.ld"

ELF="$OUT_DIR/stage_0_bootloader.elf"
ROM="$OUT_TEST_DIR/stage_0_bootloader.rom"

MKPROM="/opt/mkprom2/mkprom2"

mkdir -p "$OUT_DIR" "$OUT_TEST_DIR"

COMMON_CFLAGS=(
  -msoft-float
  -Os
  -ffreestanding
  -fno-builtin
  -nostdlib
  -nostartfiles
  -I "$INC_DIR"
)

SOURCES=(
  stage0_main
  boot_layout
  boot_mem
  boot_metadata
  boot_policy
  boot_image
  boot_cache
  crc32
  storage
  eeprom
  fram
  spimctrl
)

echo "[1/6] Compiling Stage-0 C modules..."

for NAME in "${SOURCES[@]}"; do
    echo "  $NAME.c"

    sparc-rtems-gcc -c \
      "${COMMON_CFLAGS[@]}" \
      "$SRC_DIR/src/$NAME.c" \
      -o "$OUT_DIR/$NAME.o"
done

echo "[2/6] Compiling Stage-0 startup..."

sparc-rtems-gcc -c \
  -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  "$STARTUP" \
  -o "$OUT_DIR/stage_0_start.o"

echo "[3/6] Linking Stage-0 ELF..."

sparc-rtems-gcc \
  -msoft-float \
  -nostdlib \
  -nostartfiles \
  -Wl,-e,_start \
  -T "$LINKER" \
  "$OUT_DIR/stage_0_start.o" \
  "$OUT_DIR/stage0_main.o" \
  "$OUT_DIR/boot_layout.o" \
  "$OUT_DIR/boot_mem.o" \
  "$OUT_DIR/boot_metadata.o" \
  "$OUT_DIR/boot_policy.o" \
  "$OUT_DIR/boot_image.o" \
  "$OUT_DIR/boot_cache.o" \
  "$OUT_DIR/crc32.o" \
  "$OUT_DIR/storage.o" \
  "$OUT_DIR/eeprom.o" \
  "$OUT_DIR/fram.o" \
  "$OUT_DIR/spimctrl.o" \
  -o "$ELF"

echo "[4/6] Building Stage-0 ROM with mkprom2..."

"$MKPROM" -v -dump \
  -ccprefix sparc-rtems \
  -leon3 \
  -freq 25 \
  -memc 0x80000900 \
  -nosram \
  -sdram 32 \
  -trp 0 \
  -baud 38580 \
  -stack 0x41fffff0 \
  -msoft-float \
  -spimeas \
  -nofix-sdram \
  -nomsg \
  "$ELF" \
  -o "$ROM"

echo "[5/6] Collecting mkprom dump files..."

rm -rf "$DUMP_DIR"
mkdir -p "$DUMP_DIR"

if [ -f dump.s ]; then
    mv dump.s "$DUMP_DIR/dump.s"
fi

if [ -f xdump.s ]; then
    mv xdump.s "$DUMP_DIR/xdump.s"
fi

echo "[6/6] Done"

echo "ELF : $ELF"
echo "ROM : $ROM"
echo "Dump: $DUMP_DIR"
