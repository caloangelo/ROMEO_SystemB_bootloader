SLOT_FILE=out_test/slot3.bin
SLOT_SIZE=$(stat -c%s "$SLOT_FILE")
echo "slot3.bin size = ${SLOT_SIZE} bytes"

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S -o out_dump/fram_slot_writer_start.o

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles -I sync \
  -DFRAM_WRITER_TARGET_DS=2u \
  -DFRAM_WRITER_TARGET_ADDR=0x00000000u \
  -DFRAM_WRITER_SOURCE_ADDR=0x40000000u \
  -DFRAM_WRITER_LENGTH=${SLOT_SIZE}u \
  sync/fram_slot_writer.c -o out_dump/fram_slot3_writer.o

sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_slot_writer_start.o \
  out_dump/fram_slot3_writer.o \
  -o out_test/fram_slot3_writer.elf
