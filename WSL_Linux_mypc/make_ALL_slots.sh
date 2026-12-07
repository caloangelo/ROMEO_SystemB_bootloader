#!/bin/bash
set -euo pipefail

rm -rf out_dump
mkdir -p out_dump
mkdir -p out_test

COMMON_STARTUP="sync/sw_img_start.S"
COMMON_LINKER="sync/sw_img_links.ld"

if [ ! -f "$COMMON_STARTUP" ]; then
    echo "ERROR: missing $COMMON_STARTUP"
    echo "You can create it by copying sw_img_1_start.S:"
    echo "  cp sync/sw_img_1_start.S sync/sw_img_start.S"
    exit 1
fi

if [ ! -f "$COMMON_LINKER" ]; then
    echo "ERROR: missing $COMMON_LINKER"
    echo "You can create it by copying sw_img_1_links.ld:"
    echo "  cp sync/sw_img_1_links.ld sync/sw_img_links.ld"
    exit 1
fi

echo "[1/4] Building common startup..."
sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  "$COMMON_STARTUP" -o out_dump/sw_img_start.o

for SRC in sync/sw_img_*.c; do
    NAME="$(basename "$SRC" .c)"
    NUM="${NAME#sw_img_}"

    if ! [[ "$NUM" =~ ^[0-9]+$ ]]; then
        echo "Skipping $SRC because it does not match sw_img_<number>.c"
        continue
    fi

    SLOT_ID="$NUM"

    echo "============================================================"
    echo "Building $NAME for boot slot $SLOT_ID"
    echo "============================================================"

    echo "[2/4] Compiling C payload..."
    sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
      -nostdlib -nostartfiles -I sync -I sync/inc \
      -DTHIS_IMAGE_SLOT=${SLOT_ID}u \
      "$SRC" -o "out_dump/${NAME}.o"

    echo "[3/4] Linking ELF..."
    sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
      -Wl,-e,_start \
      -T "$COMMON_LINKER" \
      out_dump/sw_img_start.o "out_dump/${NAME}.o" \
      -o "out_dump/${NAME}.elf"

    echo "[4/4] Converting ELF to raw binary..."
    sparc-rtems-objcopy -O binary \
      "out_dump/${NAME}.elf" \
      "out_dump/${NAME}.bin"

    echo "Building slot image..."
    python3 - "$NAME" "$SLOT_ID" <<'PY'
import struct
import zlib
import sys
from pathlib import Path

name = sys.argv[1]
slot_id = int(sys.argv[2])

IMAGE_MAGIC = 0x494D4731
HEADER_VERSION = 1
APP_LOAD_ADDR = 0x40000000

payload_path = Path(f"out_dump/{name}.bin")
payload = payload_path.read_bytes()
payload_crc32 = zlib.crc32(payload) & 0xFFFFFFFF

header = struct.pack(
    ">8I",
    IMAGE_MAGIC,
    HEADER_VERSION,
    len(payload),
    APP_LOAD_ADDR,
    APP_LOAD_ADDR,
    payload_crc32,
    0,
    0
)

out_path = Path(f"out_test/slot{slot_id}.bin")
out_path.write_bytes(header + payload)

print(f"image        : {name}")
print(f"boot slot    : {slot_id}")
print(f"header bytes : {len(header)}")
print(f"payload bytes: {len(payload)}")
print(f"payload crc32: 0x{payload_crc32:08X}")
print(f"total bytes  : {len(header) + len(payload)}")
print(f"output       : {out_path}")
PY

done

echo "============================================================"
echo "Finished building all software images."
echo "============================================================"
