#!/bin/bash
set -euo pipefail

INPUT="out_test/slot2.bin"
OUTPUT="out_test/slot2_bad_crc.bin"

if [ ! -f "$INPUT" ]; then
    echo "ERROR: input image not found: $INPUT"
    echo "Run make_ALL_slots first."
    exit 1
fi

cp "$INPUT" "$OUTPUT"

python3 - <<'PY'
from pathlib import Path

p = Path("out_test/slot2_bad_crc.bin")
b = bytearray(p.read_bytes())

HEADER_SIZE = 32

if len(b) <= HEADER_SIZE:
    raise SystemExit("ERROR: image contains no payload")

# Corrupt exactly one payload byte.
# The header, including the stored payload CRC, is left unchanged.
b[HEADER_SIZE] ^= 0x01

p.write_bytes(b)

print(f"Corrupted payload byte at offset 0x{HEADER_SIZE:02X}")
print(f"Output: {p}")
PY

echo
echo "SHA-256:"
sha256sum "$INPUT" "$OUTPUT"

echo
echo "Sizes:"
wc -c "$INPUT" "$OUTPUT"

echo
echo "Done."
echo "Bad-CRC image: $OUTPUT"
