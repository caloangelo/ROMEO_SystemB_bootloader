# ROMEO System-B — Stage-0 Bootloader

Bare-metal bootloader developed for the DataHub+ digital electronics of the ROMEO Langmuir Probe Instrument (LPI), as part of Angelo Calò's Master's thesis in Space Engineering at KTH Royal Institute of Technology.

The implementation targets a LEON3/SPARC V8 soft-core processor on the NanoXplore NG-Medium FPGA. It supports autonomous startup, multi-image boot selection, CRC-32 integrity verification, persistent mirrored metadata, trial-image confirmation and deterministic fallback and recovery. The bootloader and its recovery mechanisms were exercised on the NG-Medium development kit with an external FRAM extension board.

This repository includes the bootloader itself, the supporting development and hardware-verification tools, and archived test evidence. **`Bootloader_DHPlus/` is the primary source directory.** The other directories are support infrastructure or historical material, not additional production bootloader implementations.

## Repository structure

```text
.
├── README.md
├── CITATION.cff
├── LICENSE

├── Bootloader_DHPlus/             # Main bootloader and demonstration images
│   ├── stage_0/
│   │   ├── inc/                   # Public ABI and internal headers
│   │   ├── src/                   # Stage-0 C modules and assembly startup
│   │   ├── info/                  # Architecture, code flow and lab notes
│   │   └── stage_0_link.ld
│   ├── sw_img_0.c ... sw_img_3.c   # Slot-specific test applications
│   ├── sw_img_start.S
│   ├── sw_img_links.ld

├── fram_helpers_source/           # FRAM access and metadata test programs
├── sync_folder/                   # Local Windows staging area (recreate as needed)
├── WSL_Linux_mypc/                # Linux-side build environment and scripts
│   ├── fram_helpers_sh/
│   ├── make_slot2_variants/
│   ├── make_ALL_slots.sh
│   ├── make_stage0.sh
│   ├── bashrc_backup.txt
│   ├── sync/                      # Local Linux-side staging area
│   ├── out_dump/                  # Intermediate build files
│   ├── out_test/                  # Deployable test artifacts
│   ├── mkprom_dump/               # Generated PROM assembly listings
│   └── thesis_evidence/           # Frozen build artifacts and records
├── tests_bootloader/              # Development history and verification evidence
│   ├── LED_test/
│   ├── stage_0_test/
│   ├── boot_test/
│   ├── stage_0_noFRAM/
│   ├── fram_test_WRRD/
│   ├── fram_both_test/
│   ├── memory_dump/
│   └── final_test_campaign/
└── ssh_connection.bat            # Windows Terminal / remote lab session launcher
```

Local working directories may be absent from a fresh clone because Git does not track empty directories. Machine-specific configuration and generated files should not be treated as source dependencies.

## 1. `Bootloader_DHPlus/` — main implementation

This directory contains the Stage-0 firmware and the four bare-metal demonstration applications. Stage-0 selects and verifies a software image from EEPROM or FRAM, loads it into SDRAM and transfers execution to it. Golden slots 0 and 1 provide fallback images; normal slots 2 and 3 are used for update and recovery testing. The demonstration applications expose boot confirmation and runtime-failure reporting behavior, with an LED indication of execution. They are test payloads, not the final LPI application firmware.

| Path | Purpose |
| --- | --- |
| `stage_0/src/` | Boot orchestration, image validation/loading, boot policy, mirrored metadata, CRC, memory helpers and EEPROM/FRAM/SPIMCTRL access. Also contains the assembly startup and cache synchronization placeholder. |
| `stage_0/inc/` | Internal interfaces and data definitions, including `boot_public.h`, the shared image/metadata ABI. |
| `stage_0/stage_0_link.ld` | Stage-0 runtime memory placement. |
| `sw_img_0.c`–`sw_img_3.c` | Demonstration payloads compiled for the respective logical slots. |
| `sw_img_start.S`, `sw_img_links.ld` | Shared startup and linker script for the demonstration applications. |
| `.vscode/` | Local editor configuration; not part of the firmware build. |

### Technical documentation

For the implementation details, use the existing documentation rather than this repository overview:

- [Bootloader technical README](Bootloader_DHPlus/stage_0/info/README.md) — target platform, storage and runtime memory maps, image format, metadata model, boot policy, build notes and limitations.
- [Bootloader code flow](Bootloader_DHPlus/stage_0/info/BOOTLOADER_CODE_FLOW.md) — storage access, metadata persistence, image confirmation, runtime-failure handling and fallback decision flows.
- [FRAM test quick guide](Bootloader_DHPlus/stage_0/info/bootloader_fram_test_quick_guide.txt) — practical hardware-verification notes.
- [Development notes](Bootloader_DHPlus/stage_0/info/info.txt) — memory usage, implementation observations and historical explanations. The current source and linker scripts take precedence over older notes.

## 2. `fram_helpers_source/` — hardware-verification utilities

Standalone bare-metal programs for interacting with the FRAM devices on the development kit's extension board through the FPGA's SPI controller. These utilities are separate from Stage-0 and are used with GRMON to prepare and inspect non-volatile storage during verification.

- `fram_slot_writer.c` and its startup/linker files: build slot-specific programming helpers to transfer a prepared image from SDRAM to FRAM and verify the written data.
- `fram_metadata_reader.c`: inspect metadata copies, their validity, generation counters and per-slot state through debug-visible variables.
- `fram_metadata_*.c`: initialize or construct controlled metadata scenarios for boot-policy, mirrored-copy selection, retry, fallback and storage-error tests. The named variants correspond to specific test preconditions.
- `helper_comands.txt`, `info_fram_loader.txt`, `info_metadata_reader.txt`: lab commands, usage notes and expected diagnostic variables.

The helper source files are cross-compiled using the scripts in `WSL_Linux_mypc/fram_helpers_sh/`. The resulting ELF files are run on the target processor during hardware tests, not as Linux applications.

## 3. Development workflow — Windows, WSL and the laboratory target

The original setup separates source editing on Windows, cross-compilation in Windows Subsystem for Linux (WSL), and programming/debugging on the laboratory development kit.

```text
Main firmware sources + verification-helper sources
                         |
                         v
             Windows: sync_folder/
                         |
                  rsync (one-way)
                         v
                WSL: ~/sync/
                         |
             SPARC cross-build scripts
                         v
          ~/out_dump/ + ~/out_test/
                         |
          Transfer required test artifacts
                         v
          Laboratory host / GRMON4 / DevKit
```

The staging folders are disposable working copies; they are not the authoritative source tree. The laboratory transfer is environment-specific and is not automated by a complete deployment script in this snapshot.

### 3.1. Reconstructing `sync_folder/`

`sync_folder/` was originally a convenient Windows-side desktop folder used to collect sources in the layout expected by the Linux build scripts. It can be recreated locally and should not contain the only copy of any source file.

The required layout is intentionally flatter than the main firmware directory:

```text
sync_folder/
├── inc/                          # From Bootloader_DHPlus/stage_0/inc/
├── src/                          # From Bootloader_DHPlus/stage_0/src/
├── info/                         # From Bootloader_DHPlus/stage_0/info/ (optional)
├── stage_0_link.ld                # From Bootloader_DHPlus/stage_0/
├── sw_img_0.c ... sw_img_3.c       # From Bootloader_DHPlus/
├── sw_img_start.S
├── sw_img_links.ld
├── fram_slot_writer.c            # From fram_helpers_source/
├── fram_slot_writer_start.S
├── fram_slot_writer_link.ld
├── fram_metadata_reader.c        # From fram_helpers_source/
└── test_variants/
    ├── fram_metadata_*.c         # Metadata setup/scenario helpers
    ├── sw_img_2_no_confirm.c     # Dedicated test payload
    └── sw_img_2_runtime_fail.c   # Dedicated test payload
```

Copy the metadata scenario sources from `fram_helpers_source/` into `test_variants/`, excluding `fram_metadata_reader.c`, which belongs at the staging root. Preserve the two dedicated application variants separately in the test source archive before clearing the Windows staging folder, and copy them back when preparing the full test campaign.

The archived script set also includes a FRAM-clear helper build that expects `test_variants/fram_clear_all.c`; that source is not present in the supplied snapshot. Some older helper scripts expect different source locations and need reconciliation before use. The main Stage-0 and standard slot-image builds do not depend on these additional test sources.

### 3.2. Synchronizing into WSL

The contents of `WSL_Linux_mypc/` represent the files originally maintained under the Linux user's home directory (`/home/angelo` in the original environment). Place or copy the build scripts and their supporting directories into the WSL home directory, keeping `sync/`, `out_dump/` and `out_test/` at the same level. Review existing files rather than overwriting an unrelated home-directory configuration.

The original `bashrc_backup.txt` defines a `sync` alias using `rsync`. Adapt the Windows path to the actual location of the desktop staging folder. For example, in WSL:

```bash
mkdir -p "$HOME/sync" "$HOME/out_dump" "$HOME/out_test"
WIN_SYNC="/mnt/c/Users/<windows-user>/Desktop/<project>/sync_folder"

# Preview before mirroring.
rsync -avn --delete "$WIN_SYNC/" "$HOME/sync/"

# Apply only after confirming the source and preview.
rsync -av --delete "$WIN_SYNC/" "$HOME/sync/"
```

The trailing slash copies the **contents** of `sync_folder/` into `~/sync/`. The `--delete` option makes the destination a mirror: files removed from the Windows staging folder are also removed from the Linux staging folder. Never point it at the home directory or run it against an empty source while expecting existing destination files to survive.

A separate `sync.sh` is not included in this snapshot; the alias in `bashrc_backup.txt` records the same synchronization approach. The commands above can be used directly or placed in a local script.

### 3.3. `WSL_Linux_mypc/` — cross-build tools

The scripts assume that they are launched from the Linux working directory containing `sync/` (originally the home directory), not from their individual script subdirectories. They require the SPARC cross-toolchain (`sparc-rtems-gcc`, `sparc-rtems-objcopy`), `mkprom2`, Python 3 and standard shell utilities. The original toolchain paths are recorded in `bashrc_backup.txt`; `make_stage0.sh` also uses an absolute `mkprom2` path. Adapt these paths for a new installation.

| Script or directory | Role |
| --- | --- |
| `make_ALL_slots.sh` | Compiles and links the four demonstration applications, converts their ELFs to raw payloads and packages each payload with its image header and CRC-32 into `out_test/slot0.bin` through `slot3.bin`. |
| `make_stage0.sh` | Compiles and links Stage-0, then uses `mkprom2` to generate the bootable PROM image. Keeps the ELF in `out_dump/` and the ROM in `out_test/`. |
| `make_slot2_variants/` | Builds the no-confirmation and runtime-failure payloads, or derives deliberately invalid-header and invalid-CRC images from the standard slot-2 binary. |
| `fram_helpers_sh/` | Cross-builds standalone FRAM programming and metadata scenario/inspection helpers for use in GRMON. |
| `out_dump/` | Intermediate object files, ELFs and raw payloads. The standard slot build clears this directory before compiling. |
| `out_test/` | Final packaged slot binaries, the Stage-0 ROM and hardware-test helper ELFs. |
| `mkprom_dump/` | Assembly listings generated during PROM creation; regenerated by the Stage-0 build. |
| `bashrc_backup.txt` | Reference for the original environment variables and shell aliases. Some aliases refer to older or unbundled scripts; selectively adapt rather than replacing `.bashrc`. |
| `thesis_evidence/` | Archived final build artifacts, SHA-256 checksums, toolchain versions, ELF/ROM section listings, symbol map and reproduction notes. |

For the standard builds, after staging the sources and configuring the toolchain:

```bash
cd "$HOME"
bash make_ALL_slots.sh
bash make_stage0.sh
```

Build the slots first because `make_ALL_slots.sh` clears `out_dump/`, where the Stage-0 ELF is also produced. The final verification artifacts are retained separately in the test archive. See the [build reproduction record](WSL_Linux_mypc/thesis_evidence/BUILD_REPRODUCTION.txt) for the recorded thesis configuration.

### 3.4. `ssh_connection.bat` — laboratory access

A Windows Terminal launcher for the original remote development setup. It opens SSH sessions through WSL with X11 forwarding to the laboratory development and GRMON environments, together with a separate local Ubuntu terminal. This provides access to the remote FPGA/debug tools and the PC connected to the NG-Medium development kit.

It is a convenience launcher, not a build or deployment dependency. Hostnames, usernames, working directories and the WSL distribution must be adapted to the user's authorized environment. Use placeholders in any public copy instead of exposing internal laboratory connection details.

## 4. `tests_bootloader/` — development history and verification archive

This directory preserves earlier experiments, source snapshots, binaries and observations that document the evolution of the bootloader. These are historical test materials and should not be used in place of `Bootloader_DHPlus/` for the current firmware build.

| Directory | Contents |
| --- | --- |
| `LED_test/` | Minimal LED-blink program with startup and linker files. |
| `stage_0_test/` | Early bootloader and sample software-image experiments, including source and compiled artifacts. |
| `boot_test/` | Early EEPROM-to-RAM boot prototype, test application and memory-layout notes. |
| `stage_0_noFRAM/` | Intermediate bootloader version using a development memory layout before the external FRAM integration. |
| `fram_test_WRRD/` | Single-device FRAM write/readback test and SPI-controller diagnostic notes. |
| `fram_both_test/` | Dual-device FRAM write/readback verification and related diagnostic notes. |
| `memory_dump/` | Historical memory listings and comparison files used during debugging. |
| `final_test_campaign/` | Frozen verification artifacts, execution plan and hardware-test logs. |

### Final verification campaign

```text
final_test_campaign/
├── Stage0_Final_Test_Execution_Plan.md
├── nv_mem_cfg.txt
├── stage0/        # Stage-0 ELF and PROM image used in the campaign
├── slots/         # Standard and dedicated failure-test slot binaries
├── fram_helpers/  # Compiled hardware-test helper ELFs
└── evidence/      # Recorded GRMON test sessions
```

The campaign covers FRAM access, golden recovery, invalid image headers and CRCs, candidate-selection priority, mirrored metadata persistence and selection, successful trial confirmation, autonomous power cycling, unconfirmed-image retries, runtime-failure handling and launch-phase storage-I/O rollback.

Start with the [final test execution plan](tests_bootloader/final_test_campaign/Stage0_Final_Test_Execution_Plan.md) and refer to the corresponding [recorded evidence](tests_bootloader/final_test_campaign/evidence/) and [frozen build evidence](WSL_Linux_mypc/thesis_evidence/). These are archived development-kit experiments, not a portable automated test suite or evidence of flight qualification.

## 5. Scope and attribution

The repository documents a Master's thesis prototype and its development-kit verification. It is not a complete flight-software distribution: final hardware/application integration, cache-maintenance completion and cryptographic secure-boot mechanisms are outside the demonstrated implementation. CRC-32 provides accidental-corruption detection, not authentication.

Developed by **Angelo Calò**, KTH Royal Institute of Technology, 2026, in the context of the ROMEO Langmuir Probe Instrument.

For usage permissions and citation information, see [LICENSE](LICENSE) and [CITATION.cff](CITATION.cff). Third-party software, hardware IP and tools are subject to their own licensing terms.