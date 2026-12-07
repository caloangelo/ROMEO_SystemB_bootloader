sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles \
  sync/fram_slot_writer_start.S -o out_dump/fram_metadata_reader_start.o

sparc-rtems-gcc -c -msoft-float -Os -ffreestanding -fno-builtin \
  -nostdlib -nostartfiles -I sync -I sync/inc\
  sync/fram_metadata_reader.c -o out_dump/fram_metadata_reader.o

sparc-rtems-gcc -msoft-float -nostdlib -nostartfiles \
  -Wl,-e,_start \
  -T sync/fram_slot_writer_link.ld \
  out_dump/fram_metadata_reader_start.o \
  out_dump/fram_metadata_reader.o \
  -o out_test/fram_metadata_reader.elf
