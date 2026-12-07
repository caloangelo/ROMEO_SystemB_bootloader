#!/bin/bash
set -euo pipefail

INPUT="out_test/slot2.bin"
OUTPUT="out_test/slot2_bad_header.bin"

if [ ! -f "$INPUT" ]; then
    echo "ERROR: input image not found: $INPUT"
    echo "Run make_ALL_slots first."
    exit 1
fi

cp "$INPUT" "$OUTPUT"

python3 - <<'PY'
from pathlib import Path

p = Path("out_test/slot2_bad_header.bin")
b = bytearray(p.read_bytes())

if len(b) < 32:
    raise SystemExit("ERROR: packaged image is smaller than the 32-byte header")

old_magic = bytes(b[0:4])

# Corrupt IMAGE_MAGIC only.
b[0:4] = b"\x00\x00\x00\x00"

p.write_bytes(b)

print(f"Original magic : {old_magic.hex()}")
print(f"Corrupted magic: {bytes(b[0:4]).hex()}")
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
echo "Bad-header image: $OUTPUT"
