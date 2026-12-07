# Stage-0 Final Verification — Optimized Execution Plan

**Project:** ROMEO System B / NG-Medium / LEON3  
**Purpose:** minimum practical hardware campaign that still provides the evidence needed for the Stage-0 thesis results.  
**Execution platform:** NG-Medium DevKit with `all_SPI_LED_test.nxb`, external SDRAM, software EEPROM, FRAM1 and FRAM2.

> This document is an execution checklist. Explanations are intentionally short.  
> Keep the full terminal logs. Take screenshots only where explicitly requested.

---

# 0. Final campaign rules

## 0.1 Use this FPGA bitstream

```text
all_SPI_LED_test.nxb
```

Required detected system:

```text
mctrl0:
  32-bit SDRAM @ 0x40000000
  APB @ 0x80000900

spim0:
  registers @ 0xFFF01000
  memory window @ 0x00000000

gpio0:
  APB @ 0x80000700
```

## 0.2 Do not use GRMON `-u`

Start GRMON with:

```bash
./grmon -uart /dev/ttyUSB0
```

Do not use:

```bash
./grmon -uart /dev/ttyUSB0 -u
```

during PROM/MKPROM2 testing.

## 0.3 Final Stage-0 ROM must use the working MKPROM2 configuration

The final Stage-0 build must include:

```text
-spimeas
-nofix-sdram
```

The relevant platform options are:

```text
-leon3
-freq 25
-memc 0x80000900
-nosram
-sdram 32
-trp 0
-baud 38580
-stack 0x41fffff0
-msoft-float
-spimeas
-nofix-sdram
```

`-nomsg` may remain if it is already part of the frozen build.

## 0.4 Important memory locations

```text
Stage-0 PROM       EEPROM 0x00000000
golden slot 0      EEPROM 0x00010000
golden slot 1      EEPROM 0x00014000

normal slot 2      FRAM1  0x00000000
normal slot 3      FRAM2  0x00000000

metadata A         FRAM1  0x000FE000
metadata B         FRAM1  0x000FE100

application SDRAM          0x40000000
Stage-0 SDRAM              0x41FF0000
```

## 0.5 State values

```text
0 = EMPTY
1 = PENDING
2 = CONFIRMED
3 = SUSPECT
4 = INVALID
```

Failure reasons:

```text
0 = NONE
1 = META_INVALID
2 = IMAGE_BAD_HEADER
3 = IMAGE_BAD_CRC
4 = UNCONFIRMED_BOOT
5 = STORAGE_IO
```

---

# 1. Evidence folder

Create a folder on the machine where the evidence will be collected:

```bash
mkdir -p evidence
```

Recommended filenames:

```text
evidence/
  00_environment.txt
  01_eeprom_programming.txt
  02_fram_clear.txt
  T01_golden_recovery.txt
  T02_bad_header.txt
  T03_bad_crc_fallback_slot3.txt
  T04_candidate_priority.txt
  T05_metadata_persistence.txt
  T06_metadata_copy_selection.txt
  T07_trial_confirmation.txt
  T08_autonomous_powercycle.txt
  T09_no_confirmation_retry.txt
  T10_runtime_failure.txt
  T11_storage_io_rollback.txt
```

If the Linux `script` utility is available, start each test session with:

```bash
script -f evidence/<TEST_NAME>.txt
```

Then launch GRMON:

```bash
./grmon -uart /dev/ttyUSB0
```

At the end:

```text
grmon4> exit
```

and then:

```bash
exit
```

to close `script`.

If `script` is not available, copy/paste the complete terminal output into the corresponding `.txt` file.

---

# 2. One-time artifact freeze

Do this once before the formal campaign.

## What is being tested

Reproducibility of the exact binaries used for the thesis.

## Build

On the build laptop:

```bash
make_ALL_slots
make_stage0
```

Confirm that the Stage-0 MKPROM2 command contains:

```text
-spimeas -nofix-sdram
```

Build/preserve these packaged images:

```text
slot0.bin
slot1.bin
slot2.bin
slot3.bin
slot2_no_confirm.bin
slot2_runtime_fail.bin
slot2_bad_header.bin
slot2_bad_crc.bin
stage_0_bootloader.rom
stage_0_bootloader.elf
```

Save hashes:

```bash
sha256sum \
  stage_0_bootloader.rom \
  stage_0_bootloader.elf \
  slot0.bin \
  slot1.bin \
  slot2.bin \
  slot3.bin \
  slot2_no_confirm.bin \
  slot2_runtime_fail.bin \
  slot2_bad_header.bin \
  slot2_bad_crc.bin \
  | tee campaign_sha256.txt
```

Save tool versions:

```bash
sparc-rtems-gcc --version > sparc_rtems_gcc_version.txt
/opt/mkprom2/mkprom2 -v > mkprom2_version.txt 2>&1
```

Save Stage-0 ELF/PROM information:

```bash
sparc-rtems-objdump -h stage_0_bootloader.rom > stage0_rom_sections.txt
sparc-rtems-objdump -h stage_0_bootloader.elf > stage0_elf_sections.txt
sparc-rtems-nm -n stage_0_bootloader.elf > stage0_nm.txt
```

Check the Stage-0 PROM extent:

```bash
cat stage0_rom_sections.txt
```

Expected:

```text
highest Stage-0 programmed address < 0x00010000
```

### Save for thesis

Save:

```text
campaign_sha256.txt
sparc_rtems_gcc_version.txt
mkprom2_version.txt
stage0_rom_sections.txt
stage0_elf_sections.txt
stage0_nm.txt
```

**Screenshot:** build output showing the final MKPROM2 command with `-spimeas -nofix-sdram`.

---

# 3. One-time FPGA configuration check

## What is being tested

Correct autonomous FPGA configuration baseline.

Program/validate the configuration EEPROM:

```bash
nxbase2_cli -c "board spi flash program all_SPI_LED_test.nxb"
nxbase2_cli -c "board spi flash validate all_SPI_LED_test.nxb"
```

Check configuration mode:

```bash
nxbase2_cli -s
```

Then:

```text
NxBase2> board get mode
```

Expected:

```text
Master SPI
```

Exit NxBase2.

### Save for thesis

**Screenshot:** terminal showing:

```text
board get mode
Master SPI
```

and successful SPI-flash validation of:

```text
all_SPI_LED_test.nxb
```

---

# 4. One-time GRMON hardware baseline

Start:

```bash
./grmon -uart /dev/ttyUSB0
```

Run:

```text
info sys
info mkprom2
```

Expected important lines:

```text
32-bit sdram: 1 * 32 Mbyte @ 0x40000000
mctrl0 APB: 80000900 - 80000a00
spim0 registers: fff01000 - fff01100
spim0 memory: 00000000 - 00100000
gpio0 APB: 80000700 - 80000800
```

### Save for thesis

Save complete `info sys` and `info mkprom2` output.

**Screenshot:** one terminal screenshot containing `mctrl0` + `spim0`.

---

# 5. One-time EEPROM programming

Do this once. Do not erase the EEPROM between normal functional tests.

Configure the software EEPROM in the current GRMON session:

```text
spim flash set -new pagesize 512 adrbytes 3 wren 0x06 wrdi 0x04 rdsr 0x05 wrsr 0x01 read 0x03 fast_read 0x0b pp 0x0a se 0x20 be 0xc7 1 sectors {1024 4096} dummy true name "Papera ST M95P32"
```

Erase:

```text
spim flash erase all
```

Program golden0:

```text
spim flash load -binary slot0.bin 0x00010000
spim flash verify -binary slot0.bin 0x00010000
```

Program golden1:

```text
spim flash load -binary slot1.bin 0x00014000
spim flash verify -binary slot1.bin 0x00014000
```

Program Stage-0:

```text
spim flash load stage_0_bootloader.rom
spim flash verify stage_0_bootloader.rom
```

### Expected

All three verify commands complete without errors.

### Save for thesis

Save the complete programming/verification output.

**Screenshot:** successful Stage-0 verify + golden0/golden1 verify results.

---

# 6. Common helper: metadata inspection

Use this every time the plan says **READ METADATA**.

```text
load fram_metadata_reader.elf
run
```

Wait until the helper reaches its loop, then:

```text
Ctrl+C
```

Read:

```text
mem g_error_flags 4
mem g_reader_state 4
mem g_meta_a_valid 4
mem g_meta_b_valid 4
mem g_active_copy 4
mem g_active_generation_counter 4
mem g_active_last_booted_slot 4

mem g_slot0_state 4
mem g_slot1_state 4
mem g_slot2_state 4
mem g_slot3_state 4

mem g_slot2_tries_remaining 4
mem g_slot2_boot_in_progress 4
mem g_slot2_last_fail_reason 4
mem g_slot2_runtime_reset_count 4
mem g_slot2_runtime_fail_reason 4

mem g_slot3_tries_remaining 4
mem g_slot3_boot_in_progress 4
mem g_slot3_last_fail_reason 4
mem g_slot3_runtime_reset_count 4
mem g_slot3_runtime_fail_reason 4
```

Normal successful reader execution:

```text
g_error_flags  = 00000000
g_reader_state = aaaaaaaa
```

Exception: before a test intentionally starting with **both metadata copies invalid**, the reader may report no valid active metadata. That is expected.

---

# 7. Common helper: program slot 2

To program an image into FRAM1 slot2:

```text
bload <IMAGE>.bin 0x40000000
load fram_slot2_writer.elf
run
```

Wait for completion and interrupt:

```text
Ctrl+C
```

Read:

```text
mem g_writer_state 4
mem g_error_flags 4
mem g_verify_ok 4
mem g_bytes_written 4
mem g_bytes_verified 4
mem g_first_source_word 4
mem g_first_read_word 4
```

Expected:

```text
g_writer_state      = aaaaaaaa
g_error_flags       = 00000000
g_verify_ok          = 00000001
g_first_source_word = 494d4731
g_first_read_word   = 494d4731
```

---

# 8. Common helper: program slot 3

To program an image into FRAM2 slot3:

```text
bload <IMAGE>.bin 0x40000000
load fram_slot3_writer.elf
run
```

Then:

```text
Ctrl+C
```

Read:

```text
mem g_writer_state 4
mem g_error_flags 4
mem g_verify_ok 4
mem g_bytes_written 4
mem g_bytes_verified 4
mem g_first_source_word 4
mem g_first_read_word 4
```

Expected:

```text
g_writer_state      = aaaaaaaa
g_error_flags       = 00000000
g_verify_ok          = 00000001
g_first_source_word = 494d4731
g_first_read_word   = 494d4731
```

---

# 9. TEST 00 — Clear and verify both FRAMs

**Coverage:** FRAM write/read smoke + clean campaign baseline.

## What is being tested

Both FRAM devices can be completely written and read back.

## Procedure

```text
load fram_clear_all.elf
run
```

Wait for completion, then interrupt:

```text
Ctrl+C
```

Read:

```text
mem g_clear_state 4
mem g_error_flags 4
mem g_total_bytes_written 4
mem g_total_bytes_verified 4
```

Expected:

```text
g_clear_state          = aaaaaaaa
g_error_flags          = 00000000
g_total_bytes_written  = 00200000
g_total_bytes_verified = 00200000
```

This means 2 MiB total were written and read back.

## Save

Save full terminal output as:

```text
02_fram_clear.txt
```

**Screenshot:** the four values above.

Do not clear the FRAMs again unless a later test preparation fails.

---

# 10. TEST 01 — Clean golden boot + metadata recovery + valid-image loading

**Combined coverage:** V-01 + V-04B + V-08F.

## What is being tested

With empty/invalid FRAM metadata and no normal image, Stage-0 reconstructs metadata, validates golden0, copies it to SDRAM and boots it.

## Initial condition

Immediately after TEST 00:

```text
FRAM1 = FF
FRAM2 = FF
golden0 = valid
golden1 = valid
```

## Pre-test metadata evidence

Run **READ METADATA**.

Expected:

```text
both metadata copies invalid / no active metadata
```

Save that output.

## Boot

```text
run 0
```

Expected:

```text
golden0 application executes
LED blinks
```

After clearly observing the LED:

```text
Ctrl+C
```

The PC should be in the application SDRAM region:

```text
0x40000000 ...
```

Read:

```text
reg pc
```

Verify the loaded raw payload if `sw_img_0.bin` is available:

```text
verify -binary sw_img_0.bin 0x40000000
```

Expected:

```text
verified without errors
```

## Post-test metadata

Run **READ METADATA**.

Expected key result:

```text
g_active_last_booted_slot = 00000000
```

For the completely clean baseline, the observed generation is expected to be consistent with metadata reconstruction/validation/pre-launch persistence. Record the actual value; do not hard-code it in the thesis.

## Save

Save:

```text
T01_golden_recovery.txt
```

**Screenshots:**
1. LED blinking / board photo.
2. `verify -binary sw_img_0.bin 0x40000000` success.
3. Post-test metadata showing:
   ```text
   g_active_last_booted_slot = 00000000
   ```

---

# 11. TEST 02 — Bad image header

**Coverage:** V-02A.

## What is being tested

An image with an invalid header is rejected and golden0 is used.

## Program bad-header slot2 image

Use **Common helper: program slot 2** with:

```text
slot2_bad_header.bin
```

## Prepare metadata

Load the helper that creates slot2 as PENDING:

```text
load fram_metadata_pending_slot2.elf
run
```

Wait for completion:

```text
Ctrl+C
```

Run **READ METADATA** and save the pre-state.

Expected pre-state:

```text
slot2 = PENDING
tries = 2
boot_in_progress = 0
```

## Boot

```text
run 0
```

Expected:

```text
slot2 rejected
golden0 executes
LED blinks
```

Interrupt:

```text
Ctrl+C
```

## Post-test metadata

Run **READ METADATA**.

Expected:

```text
slot2_state            = 4
slot2_last_fail_reason = 2
last_booted_slot       = 0
```

## Save

Save:

```text
T02_bad_header.txt
```

**Screenshot:** post-test metadata containing the three expected values above.

---

# 12. TEST 03 — Bad CRC + fallback to second normal image

**Combined coverage:** V-02B + V-04A.

## What is being tested

A preferred PENDING image with a valid header but corrupted payload CRC is rejected, and the next valid normal image is selected instead of immediately using golden.

## Program slot2 bad CRC

Use **Common helper: program slot 2** with:

```text
slot2_bad_crc.bin
```

## Program valid slot3

Use **Common helper: program slot 3** with:

```text
slot3.bin
```

## Prepare metadata

```text
load fram_metadata_v04a_pending2_confirmed3.elf
run
```

Then:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
slot2 = PENDING
slot3 = CONFIRMED
```

## Boot

```text
run 0
```

Expected:

```text
slot2 rejected because of payload CRC
slot3 selected and executed
```

Interrupt after the application is running:

```text
Ctrl+C
```

## Post-test metadata

Run **READ METADATA**.

Expected:

```text
slot2_state            = 4
slot2_last_fail_reason = 3
last_booted_slot       = 3
```

## Save

Save:

```text
T03_bad_crc_fallback_slot3.txt
```

**Screenshot:** post-test metadata showing bad CRC on slot2 and `last_booted_slot = 3`.

---

# 13. Restore both valid normal images

Do this once before the policy tests.

## Slot2

Use **Common helper: program slot 2** with:

```text
slot2.bin
```

## Slot3

Slot3 should already contain `slot3.bin` from TEST 03. Reprogram only if its writer verification was not preserved.

---

# 14. TEST 04 — Candidate selection priority

**Coverage:** V-03A/B/C/D/E.

Only metadata changes between these cases. Keep valid slot2 and slot3 images in FRAM.

Save all five cases into:

```text
T04_candidate_priority.txt
```

---

## TEST 04A — PENDING beats CONFIRMED

### Prepare

```text
load fram_metadata_v03a_pending_beats_confirmed.elf
run
Ctrl+C
```

Run **READ METADATA** and save pre-state.

### Boot

```text
run 0
```

After application execution:

```text
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
last_booted_slot = 3
```

**Screenshot:** post-test `last_booted_slot = 3`.

---

## TEST 04B — CONFIRMED beats SUSPECT

### Prepare

```text
load fram_metadata_v03b_confirmed_beats_suspect.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
last_booted_slot = 3
```

No screenshot required if the full terminal log is preserved.

---

## TEST 04C — SUSPECT beats golden

### Prepare

```text
load fram_metadata_v03c_suspect_beats_golden.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
last_booted_slot = 2
slot2 remains SUSPECT during this boot
```

No screenshot required if log is preserved.

---

## TEST 04D — Equal CONFIRMED normals select lower slot index

### Prepare

```text
load fram_metadata_v03d_equal_confirmed.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
last_booted_slot = 2
```

No screenshot required if log is preserved.

---

## TEST 04E — Golden ordering

### Prepare

```text
load fram_metadata_v03e_golden_selection.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
last_booted_slot = 0
```

**Screenshot:** one compact terminal area summarizing the final outputs of 04A–04E, or create a small results table later from the logs.

---

# 15. TEST 05 — Mirrored metadata persistence

**Coverage:** V-05A/B.

## What is being tested

Stage-0 writes metadata updates to the opposite copy and increments the generation.

Save both cases into:

```text
T05_metadata_persistence.txt
```

---

## TEST 05A — A initially active

### Prepare

```text
load fram_metadata_a10_b9_confirmed_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
A valid generation 10
B valid generation 9
active copy = A
slot2 = CONFIRMED
```

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
active copy = B
generation  = 11
last_booted_slot = 2
```

**Screenshot:** pre- and post-generation/copy values.

---

## TEST 05B — B initially active

### Prepare

```text
load fram_metadata_a9_b10_confirmed_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
A generation 9
B generation 10
active copy = B
```

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
active copy = A
generation  = 11
last_booted_slot = 2
```

**Screenshot:** post-generation/copy values.

---

# 16. TEST 06 — Metadata A/B selection and recovery

**Coverage:** V-08A/B/C/D/E/G.  
V-08F was already covered by TEST 01.

> Some local helper filenames may differ slightly. If so, substitute the ELF corresponding to the exact initial state written below.

Save all cases into:

```text
T06_metadata_copy_selection.txt
```

---

## TEST 06A — A newer than B

### Initial state

```text
A: generation 10, slot2 CONFIRMED
B: generation 9,  slot3 CONFIRMED
```

### Prepare

```text
load fram_metadata_a10_slot2_b9_slot3.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
A chosen as source
last_booted_slot = 2
```

---

## TEST 06B — B newer than A

### Initial state

```text
A: generation 9,  slot2 CONFIRMED
B: generation 10, slot3 CONFIRMED
```

### Prepare

```text
load fram_metadata_a9_slot2_b10_slot3.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
B chosen as source
last_booted_slot = 3
```

---

## TEST 06C — Equal generation prefers A

### Initial state

```text
A: generation 10, slot2 CONFIRMED
B: generation 10, slot3 CONFIRMED
```

### Prepare

```text
load fram_metadata_equal_gen_a_slot2_b_slot3.elf
run
Ctrl+C
```

Run **READ METADATA**.

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
A selected
last_booted_slot = 2
```

**Screenshot:** pre-state showing equal generation + post `last_booted_slot = 2`.

---

## TEST 06D — A invalid, B valid

### Prepare

```text
load fram_metadata_a_invalid_b_slot3.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
A invalid
B valid
```

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
B selected
last_booted_slot = 3
```

---

## TEST 06E — A valid, B invalid

### Prepare

```text
load fram_metadata_a_slot2_b_invalid.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
A valid
B invalid
```

### Boot

```text
run 0
Ctrl+C
```

Run **READ METADATA**.

### Expected

```text
A selected
last_booted_slot = 2
```

---

## TEST 06F — Multiple PENDING normals

### Prepare

```text
load fram_metadata_multiple_pending.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
slot2 = PENDING
slot3 = PENDING
```

### Boot

```text
run 0
```

Expected:

```text
both ambiguous PENDING normals invalidated
golden0 executes
```

Interrupt:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state            = INVALID
slot3_state            = INVALID
slot2_last_fail_reason = META_INVALID
slot3_last_fail_reason = META_INVALID
last_booted_slot       = 0
```

**Screenshot:** post-test values above.

---

# 17. TEST 07 — PENDING trial successfully confirms

**Coverage:** V-06A.

## What is being tested

Normal trial path:

```text
PENDING -> CONFIRMED
```

## Ensure normal slot2 contains the normal confirming image

Use **Common helper: program slot 2** with:

```text
slot2.bin
```

## Prepare metadata

```text
load fram_metadata_pending_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Save the initial:

```text
generation N
slot2_state = PENDING
tries = 2
boot_in_progress = 0
```

## Boot

```text
run 0
```

Allow the application to execute long enough to run its confirmation function and enter the LED loop.

Expected:

```text
LED application runs
```

Interrupt:

```text
Ctrl+C
```

## Post-test metadata

Run **READ METADATA**.

Expected:

```text
slot2_state            = CONFIRMED
slot2_tries_remaining  = 0
slot2_boot_in_progress = 0
slot2_last_fail_reason = NONE
last_booted_slot       = 2
generation             = N + 2
```

The two persists are:

```text
Stage-0 pre-launch
application confirmation
```

## Save

Save:

```text
T07_trial_confirmation.txt
```

**Screenshot:** pre- and post-state showing `PENDING -> CONFIRMED` and `N -> N+2`.

---

# 18. TEST 08 — Autonomous cold power-cycle boot

**Coverage:** V-09.

**Run this immediately after TEST 07.**  
This avoids preparing another CONFIRMED slot2 state.

## What is being tested

Complete autonomous startup without GRMON initiating execution:

```text
power-on
-> FPGA configuration EEPROM
-> FPGA configuration
-> LEON3
-> Stage-0 software EEPROM
-> SDRAM initialization
-> slot2
-> application
```

## Pre-power evidence

Run **READ METADATA** once.

Expected:

```text
slot2 = CONFIRMED
last_booted_slot = 2
```

Exit GRMON:

```text
exit
```

Do not issue another `run`.

## Record video

Start recording the board with a phone/camera.

Perform a complete manual power cycle:

1. Physically unplug the board supply connector.
2. Wait until the board LEDs are fully off.
3. Wait a few seconds.
4. Physically plug the supply connector back in.
5. Do not use GRMON or JTAG.
6. Observe FPGA configuration LEDs.
7. Wait for the application LED to blink.

Expected:

```text
FPGA configures automatically in Master SPI mode
Stage-0 starts autonomously
slot2 application LED blinks
```

Stop the video only after application execution is clear.

## Post-power metadata

Only after the LED is already blinking, reconnect GRMON:

```bash
./grmon -uart /dev/ttyUSB0
```

Run **READ METADATA**.

Expected:

```text
last_booted_slot = 2
slot2 = CONFIRMED
```

Generation should have advanced once for the confirmed-slot pre-launch persist. Record the actual before/after generation.

## Save

Save:

```text
T08_autonomous_powercycle.txt
```

**Mandatory thesis evidence:**
1. Short video showing physical unplug -> plug -> automatic application LED.
2. Screenshot of the pre-power CONFIRMED metadata.
3. Screenshot of the post-power metadata showing `last_booted_slot = 2`.
4. Screenshot already collected earlier showing `board get mode = Master SPI`.

---

# 19. TEST 09 — Trial image does not confirm

**Coverage:** V-06B.

## What is being tested

A PENDING image gets exactly two trial launches. If neither confirms, it becomes INVALID and Stage-0 falls back to golden.

## Program no-confirm slot2 image

Use **Common helper: program slot 2** with:

```text
slot2_no_confirm.bin
```

## Prepare PENDING metadata

```text
load fram_metadata_pending_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2 = PENDING
tries = 2
boot_in_progress = 0
```

---

## Attempt 1

```text
run 0
```

Allow the no-confirm image to execute.

Interrupt:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state            = PENDING
slot2_tries_remaining  = 1
slot2_boot_in_progress = 1
last_booted_slot       = 2
```

Save output.

---

## Attempt 2

Start Stage-0 again:

```text
run 0
```

Allow slot2 to execute again.

Interrupt:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state            = PENDING
slot2_tries_remaining  = 0
slot2_boot_in_progress = 1
last_booted_slot       = 2
```

Save output.

---

## Recovery boot

Start Stage-0 a third time:

```text
run 0
```

Expected:

```text
previous unconfirmed attempt recovered
slot2 becomes INVALID
golden0 executes
LED blinks
```

Interrupt:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state            = INVALID
slot2_last_fail_reason = UNCONFIRMED_BOOT
slot2_boot_in_progress = 0
last_booted_slot       = 0
```

## Save

Save:

```text
T09_no_confirmation_retry.txt
```

**Screenshot:** one screenshot for each of the three metadata states:
1. tries = 1, in-progress = 1
2. tries = 0, in-progress = 1
3. INVALID, reason = UNCONFIRMED_BOOT, golden slot0 selected

---

# 20. TEST 10 — Runtime failure and SUSPECT retry limit

**Coverage:** V-07.

## What is being tested

The explicit runtime-failure path:

```text
CONFIRMED
-> SUSPECT
-> suspect boot count 1
-> suspect boot count 2
-> INVALID
-> golden fallback
```

## Program runtime-failure slot2 image

Use **Common helper: program slot 2** with:

```text
slot2_runtime_fail.bin
```

## Prepare CONFIRMED slot2 metadata

Use the existing helper that produces a clean confirmed slot2 state:

```text
load fram_metadata_confirmed_slot2.elf
run
Ctrl+C
```

If your local helper has a slightly different basename, use the helper whose state is:

```text
slot2 = CONFIRMED
runtime_reset_count = 0
runtime_fail_reason = 0
slot3 = INVALID
```

Run **READ METADATA** and save the pre-state.

---

## Runtime failure — first execution

```text
run 0
```

Allow the test application to call:

```text
report_runtime_failure(RUNTIME_FAIL_TEST)
```

Then interrupt if required:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state              = SUSPECT
slot2_runtime_reset_count = 0
slot2_runtime_fail_reason = 1
```

---

## SUSPECT boot 1

```text
run 0
```

Interrupt after execution:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state               = SUSPECT
slot2_runtime_reset_count = 1
slot2_runtime_fail_reason = 1
last_booted_slot          = 2
```

---

## SUSPECT boot 2

```text
run 0
```

Interrupt after execution:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state               = SUSPECT
slot2_runtime_reset_count = 2
slot2_runtime_fail_reason = 1
last_booted_slot          = 2
```

---

## Limit-reached normalization boot

```text
run 0
```

Expected:

```text
slot2 normalized to INVALID
golden0 selected
LED blinks
```

Interrupt:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
slot2_state      = INVALID
last_booted_slot = 0
```

## Save

Save:

```text
T10_runtime_failure.txt
```

**Screenshot:** preferably one composite/set of four screenshots showing the sequence:

```text
CONFIRMED -> SUSPECT(0) -> SUSPECT(1) -> SUSPECT(2) -> INVALID
```

---

# 21. TEST 11 — Launch-phase storage-I/O failure rollback

**Coverage:** V-10.

Run this last because it deliberately alters Stage-0's in-memory slot descriptor while booting.

## What is being tested

A normal image:

1. passes initial validation;
2. is selected;
3. gets its pre-launch metadata persisted;
4. then suffers a storage-I/O failure during final image loading.

Expected:

```text
normal slot is not permanently marked structurally corrupt
STORAGE_IO is recorded
golden fallback is attempted
metadata rollback/persistence remains consistent
```

---

## 21.1 Calculate the final slot2 storage-field address

On the build laptop:

```bash
grep ' g_boot_slots$' stage0_nm.txt
```

Suppose the returned address is:

```text
<G_BOOT_SLOTS>
```

`boot_slot_desc_t` is 16 bytes and slot2 starts at:

```text
G_BOOT_SLOTS + 0x20
```

Its `storage` field is at offset `+0x08`, therefore:

```text
slot2 storage field = G_BOOT_SLOTS + 0x28
```

Calculate and write down:

```text
<G_PLUS_0x28>
```

Save this calculation in:

```text
T11_storage_io_rollback.txt
```

---

## 21.2 Restore valid slot2 image

Use **Common helper: program slot 2** with:

```text
slot2.bin
```

---

## TEST 11A — A initially active

### Prepare metadata

```text
load fram_metadata_a10_b9_confirmed_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected pre-state:

```text
A generation 10
B generation 9
slot2 = CONFIRMED
```

### Load Stage-0 symbols only

```text
symbols load stage_0_bootloader.elf
```

Set a hardware breakpoint:

```text
bp hard boot_image_from_slot
```

Start Stage-0:

```text
run 0
```

Expected:

```text
hardware breakpoint hit at boot_image_from_slot
```

### Capture original slot2 storage descriptor

```text
mem <G_PLUS_0x28> 4
```

Expected original storage identifier:

```text
FRAM1 storage identifier
```

**Screenshot this value before modification.**

### Inject launch-phase storage failure

```text
wmem <G_PLUS_0x28> 0xffffffff
```

Confirm:

```text
mem <G_PLUS_0x28> 4
```

Continue from the breakpoint:

```text
cont
```

Expected:

```text
slot2 final load fails with STORAGE_IO
Stage-0 falls back to golden
golden LED application executes
```

Interrupt:

```text
Ctrl+C
```

### Read post-test metadata

Run **READ METADATA**.

Expected important results:

```text
last_booted_slot = 0
slot2_last_fail_reason = STORAGE_IO
slot2 not marked INVALID merely because of the storage transaction failure
slot2_boot_in_progress = 0
```

The expected metadata-copy/generation sequence for this orientation is:

```text
initial A gen10
pre-launch update -> B gen11
corrective rollback/failure update -> A gen12
```

Record the actual result.

### Save

Save complete terminal output and screenshots of:
1. breakpoint hit;
2. `mem <G_PLUS_0x28>` before patch;
3. patched value;
4. post-test metadata;
5. golden fallback LED.

---

## TEST 11B — B initially active

Repeat to prove the reverse metadata orientation.

### Prepare

```text
load fram_metadata_a9_b10_confirmed_slot2.elf
run
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
A gen9
B gen10
B active
```

Reload symbols/breakpoint if needed:

```text
symbols load stage_0_bootloader.elf
bp hard boot_image_from_slot
```

Run:

```text
run 0
```

At breakpoint:

```text
mem <G_PLUS_0x28> 4
wmem <G_PLUS_0x28> 0xffffffff
mem <G_PLUS_0x28> 4
cont
```

After fallback:

```text
Ctrl+C
```

Run **READ METADATA**.

Expected:

```text
last_booted_slot = 0
slot2_last_fail_reason = STORAGE_IO
slot2 not structurally INVALID because of the I/O failure
```

Expected copy sequence:

```text
initial B gen10
pre-launch update -> A gen11
corrective update -> B gen12
```

Save the complete output.

---

# 22. Final evidence checklist

Before leaving the laboratory, verify that you have all of the following.

## Environment / configuration

- [ ] `all_SPI_LED_test.nxb` program/validate output
- [ ] `board get mode = Master SPI`
- [ ] GRMON4 version in terminal log
- [ ] `info sys`
- [ ] `info mkprom2`
- [ ] Stage-0 build output showing `-spimeas -nofix-sdram`
- [ ] artifact SHA-256 manifest
- [ ] Stage-0 ROM section/size output
- [ ] EEPROM programming + verify logs

## Hardware / storage

- [ ] FRAM clear/write/read verification
- [ ] golden0 EEPROM verify
- [ ] golden1 EEPROM verify
- [ ] Stage-0 EEPROM verify

## Functional Stage-0 results

- [ ] TEST 01 clean metadata recovery + golden boot + SDRAM payload verify
- [ ] TEST 02 bad header rejection
- [ ] TEST 03 bad CRC rejection + slot3 fallback
- [ ] TEST 04A PENDING > CONFIRMED
- [ ] TEST 04B CONFIRMED > SUSPECT
- [ ] TEST 04C SUSPECT > golden
- [ ] TEST 04D deterministic equal-CONFIRMED ordering
- [ ] TEST 04E deterministic golden ordering
- [ ] TEST 05A metadata A -> B persistence
- [ ] TEST 05B metadata B -> A persistence
- [ ] TEST 06A newer A selection
- [ ] TEST 06B newer B selection
- [ ] TEST 06C equal generation -> A
- [ ] TEST 06D invalid A -> B
- [ ] TEST 06E invalid B -> A
- [ ] TEST 06F multiple PENDING recovery
- [ ] TEST 07 PENDING -> CONFIRMED
- [ ] TEST 08 autonomous manual power-cycle boot
- [ ] TEST 09 no-confirm retry exhaustion
- [ ] TEST 10 runtime failure / SUSPECT limit
- [ ] TEST 11A storage-I/O rollback, A initially active
- [ ] TEST 11B storage-I/O rollback, B initially active

---

# 23. Minimum screenshots/figures worth keeping for the thesis

Do not create a screenshot for every command. The raw logs carry the detailed evidence.

Keep these visual captures:

1. **Platform baseline**
   - `info sys` showing SDRAM + SPIMCTRL.

2. **Autonomous FPGA configuration**
   - `board get mode = Master SPI`.

3. **Final Stage-0 programming**
   - EEPROM verification success.

4. **Clean nominal boot**
   - LED blinking.
   - metadata showing `last_booted_slot = 0`.
   - SDRAM payload verification success.

5. **Integrity/fallback**
   - bad CRC case showing slot2 `INVALID`, reason `IMAGE_BAD_CRC`, and `last_booted_slot = 3`.

6. **Candidate selection**
   - use a thesis table generated from TEST 04 logs rather than five separate screenshots.

7. **Metadata persistence**
   - A->B and B->A generation/copy transitions.

8. **Trial confirmation**
   - PENDING -> CONFIRMED metadata transition.

9. **Autonomous startup**
   - short video or sequential photos of manual unplug/plug followed by LED startup.
   - post-power metadata showing slot2.

10. **No-confirm retry**
    - three metadata states showing tries 1, tries 0, then INVALID.

11. **Runtime failure**
    - state-sequence evidence showing SUSPECT counter progression and final INVALID.

12. **Storage-I/O rollback**
    - breakpoint + descriptor patch + final metadata showing `STORAGE_IO` and golden fallback.

---

# 24. Optimized coverage map

| Execution test | Verification covered |
|---|---|
| TEST 00 | FRAM hardware write/read smoke |
| TEST 01 | V-01 + V-04B + V-08F |
| TEST 02 | V-02A |
| TEST 03 | V-02B + V-04A |
| TEST 04 | V-03A/B/C/D/E |
| TEST 05 | V-05A/B |
| TEST 06 | V-08A/B/C/D/E/G |
| TEST 07 | V-06A |
| TEST 08 | V-09 |
| TEST 09 | V-06B |
| TEST 10 | V-07 |
| TEST 11 | V-10 |

This ordering minimizes EEPROM rewrites and FRAM image rewrites:

- Stage-0 and both golden images are programmed once.
- FRAMs are cleared only once at the start.
- TEST 01 uses that clean state directly.
- TEST 03 prepares valid slot3, which is then reused by the candidate/metadata tests.
- slot2 is restored to its normal image once before the policy tests.
- TEST 08 reuses the CONFIRMED slot2 state produced naturally by TEST 07.
- behavior-specific slot2 variants are programmed only when their dedicated test is reached.
- destructive/injected storage-I/O testing is left until the end.

---

# 25. End-of-campaign result table to fill

Fill this immediately after testing while the logs are fresh.

| Test | Expected | Observed | PASS/FAIL | Evidence filename |
|---|---|---|---|---|
| TEST 00 | both FRAMs write/read verify |  |  | `02_fram_clear.txt` |
| TEST 01 | golden0 boot / slot0 |  |  | `T01_golden_recovery.txt` |
| TEST 02 | bad header -> slot0 |  |  | `T02_bad_header.txt` |
| TEST 03 | bad CRC slot2 -> slot3 |  |  | `T03_bad_crc_fallback_slot3.txt` |
| TEST 04A | slot3 |  |  | `T04_candidate_priority.txt` |
| TEST 04B | slot3 |  |  | `T04_candidate_priority.txt` |
| TEST 04C | slot2 |  |  | `T04_candidate_priority.txt` |
| TEST 04D | slot2 |  |  | `T04_candidate_priority.txt` |
| TEST 04E | slot0 |  |  | `T04_candidate_priority.txt` |
| TEST 05A | A -> B, gen11 |  |  | `T05_metadata_persistence.txt` |
| TEST 05B | B -> A, gen11 |  |  | `T05_metadata_persistence.txt` |
| TEST 06A | newer A -> slot2 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 06B | newer B -> slot3 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 06C | equal -> A -> slot2 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 06D | A invalid -> slot3 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 06E | B invalid -> slot2 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 06F | multiple PENDING -> slot0 |  |  | `T06_metadata_copy_selection.txt` |
| TEST 07 | PENDING -> CONFIRMED |  |  | `T07_trial_confirmation.txt` |
| TEST 08 | autonomous slot2 after power cycle |  |  | `T08_autonomous_powercycle.txt` |
| TEST 09 | 2 trials -> INVALID -> slot0 |  |  | `T09_no_confirmation_retry.txt` |
| TEST 10 | CONFIRMED -> SUSPECT -> INVALID -> slot0 |  |  | `T10_runtime_failure.txt` |
| TEST 11A | STORAGE_IO rollback -> golden |  |  | `T11_storage_io_rollback.txt` |
| TEST 11B | STORAGE_IO rollback reverse copy |  |  | `T11_storage_io_rollback.txt` |
