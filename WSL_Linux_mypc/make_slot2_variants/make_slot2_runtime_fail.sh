#!/bin/bash
set -euo pipefail

mkdir -p out_dump out_test

SRC="sync/test_variants/sw_img_2_runtime_fail.c"
STARTUP="sync/sw_img_start.S"
LINKER="sync/sw_img_links.ld"

OBJ_START="out_dump/sw_img_2_runtime_fail_start.o"
OBJ_C="out_dump/sw_img_2_runtime_fail.o"
ELF="out_dump/sw_img_2_runtime_fail.elf"
PAYLOAD="out_dump/sw_img_2_runtime_fail.bin"
OUTPUT="out_test/slot2_runtime_fail.bin"

echo "[1/4] Building startup..."
sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  "$STARTUP" -o "$OBJ_START"

echo "[2/4] Compiling slot-2 runtime-failure image..."
sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  -I sync -I sync/inc \
  -DTHIS_IMAGE_SLOT=2u \
  "$SRC" -o "$OBJ_C"

echo "[3/4] Linking..."
sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T "$LINKER" \
  "$OBJ_START" "$OBJ_C" \
  -o "$ELF"

sparc-rtems-objcopy -O binary "$ELF" "$PAYLOAD"

echo "[4/4] Creating bootloader slot image..."
python3 - "$PAYLOAD" "$OUTPUT" <<'PY'
import struct
import sys
import zlib
from pathlib import Path

payload_path = Path(sys.argv[1])
output_path = Path(sys.argv[2])

IMAGE_MAGIC = 0x494D4731
HEADER_VERSION = 1
APP_LOAD_ADDR = 0x40000000

payload = payload_path.read_bytes()
crc = zlib.crc32(payload) & 0xFFFFFFFF

header = struct.pack(
    ">8I",
    IMAGE_MAGIC,
    HEADER_VERSION,
    len(payload),
    APP_LOAD_ADDR,
    APP_LOAD_ADDR,
    crc,
    0,
    0
)

output_path.write_bytes(header + payload)

print(f"payload bytes : {len(payload)}")
print(f"payload crc32 : 0x{crc:08X}")
print(f"total bytes   : {len(header) + len(payload)}")
print(f"output        : {output_path}")
PY

echo "Done."
