# ROMEO System-B Bootloader

Stage-0 bootloader prototype for the ROMEO System-B NG-Medium / LEON3 platform.

The project targets a LEON3/SPARC V8 softcore running on a NanoXplore NG-Medium FPGA design. The current bootloader is a bare-metal Stage-0 implementation with image-slot selection, CRC validation, metadata mirroring, golden-image fallback, and SPI EEPROM / SPI FRAM storage support.

The current development flow uses Impulse for the NG-Medium FPGA design, GRMON4 for LEON3 debug and memory inspection, `mkprom2` for creating the Stage-0 PROM image, and the `sparc-rtems` toolchain for bare-metal builds.


---

## Goals

The bootloader is designed to support an OTA-style firmware update model with:

- two golden fallback images stored in EEPROM;
- two normal/update images stored in external SPI FRAM devices;
- per-slot metadata describing image state and boot health;
- CRC-32 validation before booting an image;
- confirmation logic for newly installed images;
- fallback to a valid golden image when normal images are invalid or unsafe;
- runtime-failure tracking through a `SUSPECT` state.

---

## Target platform

The project is tied to the current NG-Medium / LEON3 hardware integration.

Observed platform characteristics from GRMON:

- CPU: LEON3 SPARC V8
- Debug monitor: GRMON4
- System frequency: 25 MHz
- SDRAM: 32 MB mapped at `0x40000000`
- Generic UART: APB `0x80000100`
- GPIO: APB `0x80000700`
- SPIMCTRL registers: AHB `0xFFF01000 - 0xFFF01100`
- SPIMCTRL memory-mapped SPI window: `0x00000000 - 0x00100000`

The FPGA configuration is currently handled through the lab JTAG/Impulse flow. Software images are tested and inspected through GRMON.

---

## Storage model

The bootloader uses four logical image slots.

| Slot | Role | Storage | Base address | Notes |
|---:|---|---|---:|---|
| 0 | Golden | EEPROM | `0x00010000` | fallback image |
| 1 | Golden | EEPROM | `0x00014000` | fallback image |
| 2 | Normal | FRAM1 | `0x00000000` | update image |
| 3 | Normal | FRAM2 | `0x00000000` | update image |

`BOOT_SLOT2_BASE` and `BOOT_SLOT3_BASE` are both `0x00000000` because they refer to two different FRAM devices, not to the same CPU address space.

Metadata is stored in FRAM1:

| Metadata copy | Storage | FRAM internal address | Size reserved |
|---|---|---:|---:|
| A | FRAM1 | `0x000FE000` | 256 B |
| B | FRAM1 | `0x000FE100` | 256 B |

EEPROM reads are performed through the SPIMCTRL memory-mapped AHB window. FRAM reads and writes are performed as explicit SPI transactions using SPIMCTRL user mode.

---

## Runtime memory map

The current linker scripts assume 32 MB of SDRAM at `0x40000000`.

| Region | Address range | Size | Purpose |
|---|---:|---:|---|
| Application execution area | `0x40000000 - 0x41FEFFFF` | `0x01FF0000` | selected software image payload |
| Stage-0 runtime area | `0x41FF0000 - 0x41FFFFFF` | `0x00010000` | Stage-0 code/data/bss/stack |

Stack tops:

- Stage-0 stack top: `0x41FFFFF0`
- Software image stack top: `0x41FEFFF0`

---

## Source layout

| File | Purpose |
|---|---|
| `boot_layout.h` | Shared memory map, image header format, metadata format, slot descriptors, slot states, fail reasons. |
| `stage_0_start.S` | Stage-0 startup code: sets stack pointer, clears `.bss`, calls `stage0_main()`, then hangs if it returns. |
| `stage_0_link.ld` | Links Stage-0 into the top 64 KB of SDRAM at `0x41FF0000`. |
| `stage_0_bootloader.c` | Main Stage-0 implementation: storage access, image validation, metadata handling, slot selection, image loading and jump. |
| `sw_img_start.S` | Test/software-image startup code: sets stack pointer, clears `.bss`, calls `main()`, then hangs if it returns. |
| `sw_img_links.ld` | Links the software image at `0x40000000`, inside the application execution area. |
| `sw_img_0.c` | Test application image: slot-specific self-confirmation, runtime-failure reporting hook, GPIO/LED blink loop. |
| `info.txt` | Lab/design notes, measured sizes, memory-map notes, CRC notes, and explanatory comments. See “Relationship with `info.txt`”. |
| `grmon_info_REG.txt` | GRMON evidence for the current hardware memory map and SPIMCTRL register map. |

---

## Image format

Each bootable software slot begins with a 32-byte image header:

```c
typedef struct {
    uint32_t magic;
    uint32_t header_version;
    uint32_t image_size_bytes;
    uint32_t load_addr;
    uint32_t entry_addr;
    uint32_t payload_crc32;
    uint32_t image_version;
    uint32_t reserved;
} image_header_t;
```

Required values:

- `magic = 0x494D4731` (`"IMG1"`)
- `header_version = 1`
- `image_size_bytes > 0`
- `image_size_bytes <= EXEC_RAM_MAX_SIZE`
- `load_addr = 0x40000000`
- `entry_addr = 0x40000000`
- `payload_crc32 = CRC-32 of the raw payload bytes only`

The payload starts immediately after the 32-byte header and is copied to `EXEC_RAM_BASE` before execution.

---

## CRC

The bootloader uses CRC-32 / IEEE 802.3 for both image payload validation and metadata validation.

Parameters:

- Width: 32 bits
- Polynomial: `0x04C11DB7`
- Reflected implementation polynomial: `0xEDB88320`
- Initial value: `0xFFFFFFFF`
- Final XOR: `0xFFFFFFFF`
- RefIn: true
- RefOut: true

For software images, the CRC is computed only over the payload bytes, not over the image header.

For metadata, the CRC is computed over the complete `boot_metadata_t` structure with the `crc32` field temporarily set to zero.

---

## Metadata model

Metadata is stored as two mirrored copies, A and B. The bootloader validates both copies, chooses the valid copy with the highest generation counter, and writes updates to the opposite copy. This gives a simple ping-pong update policy and allows recovery when one metadata copy is corrupted or incomplete.

```c
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t generation_counter;
    uint32_t crc32;

    uint32_t last_booted_slot;
    uint32_t reserved0;
    uint32_t reserved1;
    uint32_t reserved2;

    boot_slot_metadata_t slot[BOOT_SLOT_COUNT];
} boot_metadata_t;
```

Each slot has independent health metadata:

```c
typedef struct {
    uint32_t state;
    uint32_t tries_remaining;
    uint32_t boot_in_progress;
    uint32_t last_fail_reason;
    uint32_t runtime_reset_count;
    uint32_t runtime_fail_reason;
} boot_slot_metadata_t;
```

Slot states:

| State | Meaning |
|---|---|
| `EMPTY` | No usable image is expected in this slot. |
| `PENDING` | Newly installed normal image; must confirm itself after boot. |
| `CONFIRMED` | Image has booted successfully and confirmed itself. |
| `SUSPECT` | Image was previously confirmed but later reported a runtime failure. |
| `INVALID` | Slot must not be selected unless repaired/reinitialized. |

---

## Stage-0 boot flow

At boot, `stage0_main()` performs the following sequence:

1. Load metadata copy A and B from FRAM.
2. Select the valid metadata copy with the highest generation counter.
3. If both metadata copies are invalid, create default metadata and persist it.
4. Validate every image slot by checking header fields and payload CRC.
5. Recover from incomplete pending boots by clearing `boot_in_progress` and updating fail reasons.
6. Normalize impossible or unsafe states, such as pending slots with no tries remaining.
7. Invalidate slots whose image header or payload CRC is bad.
8. Reject the case where multiple normal slots are simultaneously marked `PENDING`.
9. Select the best boot candidate.
10. Persist metadata before jumping to the selected image.
11. Copy the selected payload to `0x40000000`.
12. Jump to the image entry address.

Boot priority:

1. valid normal `PENDING` image;
2. valid normal `CONFIRMED` image;
3. valid normal `SUSPECT` image below the suspect boot limit;
4. valid golden image;
5. hang if no valid image exists.

---

## Confirmation and runtime-failure logic

Normal slots require confirmation. Golden slots do not.

When Stage-0 selects a normal `PENDING` slot:

- `tries_remaining` is decremented;
- `boot_in_progress` is set;
- `last_booted_slot` is updated;
- metadata is persisted before the image is launched.

The software image is responsible for confirming itself. In `sw_img_0.c`, the image reads metadata and confirms only if:

- `last_booted_slot` matches `THIS_IMAGE_SLOT`;
- the matching slot is still `PENDING`;
- `boot_in_progress` is set.

On successful confirmation, the application sets its slot to `CONFIRMED`, clears `boot_in_progress`, clears the fail reason, and resets runtime-failure counters.

A confirmed image can later report a runtime failure through:

```c
report_runtime_failure(runtime_fail_reason);
```

This marks the slot as `SUSPECT`. Stage-0 tracks repeated suspect boots using `runtime_reset_count`; once the suspect boot limit is reached, the slot is normalized to `INVALID`.

---

## SPIMCTRL / FRAM access

The current SPIMCTRL setup uses the following chip-select mapping:

| DS bits | Target |
|---:|---|
| `00` | EEPROM |
| `01` | FRAM1 |
| `10` | FRAM2 |
| `11` | unused |

Relevant FRAM opcodes used by the code:

| Opcode | Meaning |
|---:|---|
| `0x06` | WREN |
| `0x02` | WRITE |
| `0x03` | READ |

FRAM writes are implemented as:

1. assert chip select;
2. send `WREN`;
3. deassert chip select;
4. assert chip select again;
5. send `WRITE`;
6. send 24-bit address;
7. send data bytes;
8. deassert chip select.

FRAM reads are implemented as:

1. assert chip select;
2. send `READ`;
3. send 24-bit address;
4. transmit dummy bytes to generate clock cycles;
5. collect received data bytes from the RX register;
6. deassert chip select.

Stage-0 can read from EEPROM and FRAM, but EEPROM writes from Stage-0 are intentionally not implemented.

---

## Build notes

This code is freestanding bare-metal code. It should be built without the standard C runtime or startup files.

Typical compiler/linker properties:

- target toolchain: `sparc-rtems-*`
- soft-float build: `-msoft-float`
- freestanding build: `-ffreestanding -fno-builtin`
- no standard runtime: `-nostdlib -nostartfiles`
- explicit entry point: `_start`
- Stage-0 linker script: `stage_0_link.ld`
- software-image linker script: `sw_img_links.ld`

The Stage-0 ELF is then wrapped into a PROM image using `mkprom2`. The PROM image contains the mkprom2 initialization/loader code plus the compressed Stage-0 RAM application.

The exact build commands may depend on the local lab scripts used to generate:

- the Stage-0 ROM image;
- the raw slot payload;
- the 32-byte image header;
- the final slot binary placed in EEPROM or FRAM.

Generated binaries, dumps, and GRMON output files should normally not be committed unless they are intentionally kept as test evidence.


---

## Relationship with `info.txt`

`info.txt` should not be copied entirely into this README.

The README should contain only the stable, project-facing description: architecture, memory map, image format, metadata format, boot flow, and usage expectations.

`info.txt` should remain as a lab/design note containing:

- detailed explanations written during development;
- measured object sizes;
- temporary test observations;
- explanatory notes about linker sections and assembly startup;
- references used while validating FRAM and SPIMCTRL behavior.

Some parts of `info.txt` are historical notes and may become stale when linker scripts or memory maps change. When values differ, the source code and linker scripts are the authority.

---

## Current limitations / TODO

- Stage-0 does not write firmware images to EEPROM.
- The test application is slot-specific through `THIS_IMAGE_SLOT`; build separate images with the correct value for each normal slot.
- The current `RUNTIME_FAIL_TEST` path is present but commented in the LED-blink test loop.
