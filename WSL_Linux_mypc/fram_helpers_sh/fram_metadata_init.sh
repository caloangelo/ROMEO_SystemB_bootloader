sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S -o out_dump/fram_metadata_pending_slot2_start.o

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles -I sync \
  sync/fram_metadata_pending_slot2.c -o out_dump/fram_metadata_pending_slot2.o

sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_metadata_pending_slot2.o \
  out_dump/fram_metadata_pending_slot2.o \
  -o out_test/fram_metadata_pending_slot2.elf
