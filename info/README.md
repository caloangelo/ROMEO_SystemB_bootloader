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
Slot capacity is checked before CRC/copy. Golden slots are currently limited to `0x4000 - sizeof(image_header_t)` bytes each. Normal slot 2 is limited by the FRAM1 metadata area starting at `0x000FE000`; normal slot 3 can use the FRAM2 device area minus the image header.

Metadata is stored in FRAM1:

| Metadata copy | Storage | FRAM internal address | Size reserved |
|---|---|---:|---:|
| A | FRAM1 | `0x000FE000` | 256 B |
| B | FRAM1 | `0x000FE100` | 256 B |

EEPROM reads are performed through the SPIMCTRL memory-mapped AHB window. FRAM reads and writes are performed as explicit SPI transactions using SPIMCTRL user mode.

Low-level storage access is range-checked before the hardware transaction is attempted. FRAM accesses are limited to the 1 MiB FRAM device address space, and EEPROM mapped reads are limited to the 1 MiB SPIMCTRL mapped SPI window. Out-of-range accesses fail cleanly instead of wrapping, clamping, or touching unintended addresses.

A storage transaction failure is not treated as proof of image corruption. If a header read, payload CRC read, or final payload copy fails because storage access failed, the slot is removed from the current boot candidate set for this Stage-0 run, but its metadata state is not permanently changed to `INVALID` only for that reason.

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
| `inc/boot_public.h` | Public ABI shared by Stage-0 and software images: image header, metadata format, slot IDs, states, fail reasons, metadata addresses. |
| `inc/boot_layout.h`, `src/boot_layout.c` | Stage-0-private physical slot layout, storage IDs, slot descriptors, and metadata copy descriptors. |
| `src/stage_0_start.S` | Stage-0 startup: sets stack, clears `.bss`, calls the Stage-0 main function, then hangs if it returns. |
| `src/stage0_main.c` | Top-level Stage-0 boot sequence: metadata load/recovery, slot validation, policy selection, metadata persist, and image launch. |
| `src/boot_metadata.c` | Metadata validation, CRC, mirrored-copy selection, ping-pong persistence, state normalization, pending-boot recovery. |
| `src/boot_policy.c` | Boot-candidate selection and metadata preparation before booting a selected slot. |
| `src/boot_image.c` | Image-header validation, payload CRC validation, payload copy to RAM, and final jump to entry address. |
| `src/storage.c` | Generic storage dispatch layer for EEPROM, FRAM1, and FRAM2. |
| `src/eeprom.c` | EEPROM read access through the SPIMCTRL memory-mapped SPI window. EEPROM writes are unsupported. |
| `src/fram.c`, `src/spimctrl.c` | Explicit SPIMCTRL user-mode transactions for FRAM reads/writes. |
| `src/boot_cache.c` | Placeholder for LEON3 cache synchronization before jumping to the loaded image. |
| `src/crc32.c`, `src/boot_mem.c` | Freestanding CRC-32 and minimal memory helper code. |
| `sw_img_start.S`, `sw_img_links.ld`, `sw_img_0.c` | Test software image startup, linker script, self-confirmation logic, runtime-failure hook, and LED blink loop. |
| `stage_0_link.ld` | Links Stage-0 into the top 64 KiB of SDRAM. |
| `info/` | Lab notes and historical design notes. Source files and linker scripts are authoritative when notes differ. |

`boot_public.h` is the only boot header intended to be shared with future application images. `boot_layout.h` is Stage-0-private and should not be included by RTEMS/application-side code unless strictly necessary.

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

Slot fail reasons:

| Fail reason | Meaning |
|---|---|
| `FAIL_REASON_NONE` | No recorded failure. |
| `FAIL_REASON_META_INVALID` | Metadata was invalid or had to be regenerated/repaired. |
| `FAIL_REASON_IMAGE_BAD_HEADER` | The image header was successfully read, but its contents were structurally invalid. |
| `FAIL_REASON_IMAGE_BAD_CRC` | The payload was successfully read, but the computed CRC did not match the header CRC. |
| `FAIL_REASON_UNCONFIRMED_BOOT` | A pending image was launched but did not confirm itself before the next Stage-0 run. |
| `FAIL_REASON_STORAGE_IO` | A storage read/write transaction failed. This is not treated as proof that the stored image contents are corrupt. |

Only structural image failures, such as invalid header contents or payload CRC mismatch, cause the slot to be marked `INVALID`. Storage I/O failures prevent the slot from being used in the current boot attempt, but do not permanently invalidate the slot by themselves.

---

## Stage-0 boot flow

At boot, `stage0_main()` performs the following sequence:

1. Load metadata copy A and B from FRAM.
2. Select the valid metadata copy with the highest generation counter.
3. If both metadata copies are invalid, create default metadata and persist it.
4. Validate every image slot by reading the image header and computing the payload CRC.
5. Distinguish structural image failures from storage I/O failures:
   - invalid header contents are reported as bad header;
   - payload CRC mismatch is reported as bad CRC;
   - failed storage transactions are reported as storage I/O failures.
6. Recover from incomplete pending boots by clearing `boot_in_progress` and updating fail reasons.
7. Normalize impossible or unsafe states, such as pending slots with no tries remaining or suspect slots above the retry limit.
8. Invalidate slots whose image header contents or payload CRC are structurally bad.
9. Do not permanently invalidate a slot only because of a storage I/O failure; instead, remove it from the current boot candidate set.
10. Reject the case where multiple normal slots are simultaneously marked `PENDING`.
11. Select the best boot candidate.
12. Prepare metadata for the selected boot: decrement pending tries, set `boot_in_progress` for pending normal images, update suspect counters when needed, and update `last_booted_slot`.
13. Persist metadata before launching. If a normal-image boot attempt cannot be recorded, Stage-0 falls back to a valid golden image instead of booting the unrecorded normal attempt.
14. Re-read the selected image header before the final transfer.
15. Copy the selected payload to `0x40000000`.
16. Recompute CRC over the copied RAM payload.
17. Run the pre-jump cache-sync hook.
18. Jump to the image entry address.
19. If the final header read, payload copy, or RAM CRC check fails before the jump, return failure to `stage0_main()` and try a valid golden fallback if available.


Boot priority:

1. valid normal `PENDING` image;
2. valid normal `CONFIRMED` image;
3. valid normal `SUSPECT` image below the suspect boot limit;
4. valid golden image;
5. hang if no valid image exists.

### Final launch failure behavior

Image validation is performed before candidate selection, but Stage-0 still re-checks the image during the final launch path. This protects against failures that occur between the first validation pass and the final payload copy.

If `boot_image_from_slot()` fails before jumping to the image, it returns failure to `stage0_main()` instead of hanging immediately. Stage-0 then removes that slot from the current candidate set and tries a valid golden fallback if one exists.

If the failure was caused by storage I/O, Stage-0 rolls back the semantic prelaunch bookkeeping for that slot, while preserving metadata-generation ordering so the rollback metadata copy is newer than the failed prelaunch copy.

If no valid fallback remains, Stage-0 hangs intentionally rather than jumping to unknown or partially copied code.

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
Current limitation: unexpected resets of already `CONFIRMED` images are not detected unless the running image explicitly reports a runtime failure. `boot_in_progress` is currently used for `PENDING` confirmation attempts, not as a watchdog marker for every confirmed-image boot.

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
Stage-0 SPIMCTRL transfers use timeout-based waits and return failure instead of blocking forever. The test image metadata-confirmation path should follow the same rule, so a failed FRAM transaction prevents confirmation but does not intentionally hang the application.

---

## Build notes

This code is freestanding bare-metal code. It should be built without the standard C runtime or startup files.

Typical compiler/linker properties:

- target toolchain: `sparc-rtems-*`
- C dialect: build as C99/GNU99, preferably with `-std=gnu99`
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


- The current `RUNTIME_FAIL_TEST` path is present but commented in the LED-blink test loop.

- `boot_cache_sync_before_jump()` is currently a placeholder. Final LEON3 handoff should flush/clean D-cache as needed and invalidate I-cache before jumping to copied RAM code.
- Confirmed-image unexpected resets are not automatically detected unless the application explicitly calls `report_runtime_failure()`.
- If both normal slots are `CONFIRMED`, the current policy selects the first valid confirmed normal slot in slot order.
- The test application is slot-specific through `THIS_IMAGE_SLOT`; build separate images with the correct value through the compiler for each normal slot. 