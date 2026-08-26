 # ROMEO System-B Bootloader Code Flow

This document describes the functional logic of the current Stage-0 bootloader code.  
It is not a replacement for the main `README.md`: the README explains the global architecture, memory layout, build flow, and image format. This file instead focuses on how the code behaves once it is running.

The code can be understood as three cooperating layers:

1. **Storage / SPIMCTRL interface**  
   Low-level access to EEPROM, FRAM1, FRAM2, and mirrored metadata. Stage-0 uses the split `storage.c`, `eeprom.c`, `fram.c`, and `spimctrl.c` layers.

2. **Software-image confirmation and runtime-failure reporting**  
   Logic executed by the loaded software image to confirm itself or mark itself as suspect.

3. **Main Stage-0 OTA decision flow**  
   Metadata loading, image validation, state normalization, slot selection, fallback, payload copy, and jump.

The test software image does not reuse Stage-0 source modules. It has its own minimal FRAM/metadata code and shares only the public ABI definitions from `boot_public.h`.

---

## 1. FRAM / storage interface

### 1.1 Purpose of this layer

The bootloader does not treat all non-volatile memories in the same way.

At the functional level, the storage interface hides this difference from the rest of the boot code:

- EEPROM is used as a directly readable memory-mapped source.
- FRAM1 and FRAM2 are accessed through explicit SPI transactions.
- Metadata is stored in FRAM and updated through the same FRAM write path.
- Higher-level code asks for bytes from a logical storage target and does not need to manually handle every SPI transaction.

This abstraction is important because image validation, metadata loading, payload copying, and CRC calculation all need the same basic operation: **read N bytes from a selected storage device**.

---

### 1.2 Storage read decision flow

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%


flowchart TD
    A[Read request: storage, address, length] --> B{Length is zero?}
    B -- yes --> Z[Return success]
    B -- no --> C{Buffer pointer valid?}
    C -- no --> X[Return failure]
    C -- yes --> D{Requested range inside device/window?}

    D -- no --> X
    D -- yes --> E{Storage type}

    E -- EEPROM --> F[Exit SPIMCTRL user mode]
    F --> G[Read bytes through memory-mapped SPI window]
    G --> H{Read completed?}
    H -- yes --> Z
    H -- no --> X

    E -- FRAM1 / FRAM2 --> I[Convert storage type to SPIMCTRL device-select bits]
    I --> J{Device-select valid?}
    J -- no --> X
    J -- yes --> K[Enter SPIMCTRL user mode with CS high]
    K --> L[Assert CS low]
    L --> M[Send FRAM READ opcode]
    M --> N[Send 24-bit FRAM internal address]
    N --> O[Transmit dummy bytes to generate SPI clock]
    O --> P[Collect received bytes from RX register]
    P --> Q[Deassert CS high]
    Q --> R[Exit SPIMCTRL user mode]
    R --> S{Transaction completed?}
    S -- yes --> Z
    S -- no --> X

    E -- unsupported --> X
```

The key point is that EEPROM and FRAM reads are intentionally different:

- **EEPROM read:** the bootloader leaves SPIMCTRL user mode and reads byte-by-byte from the mapped SPI memory window.
- **FRAM read:** the bootloader explicitly drives the SPI command sequence: select device, send `READ`, send address, clock data out with dummy bytes, then exit the transaction.

From the caller's point of view, both paths return a buffer filled with bytes.
The storage layer rejects invalid ranges before starting the transaction. This is important because FRAM commands use 24-bit internal addresses; an unchecked out-of-range address could otherwise produce unintended device accesses or wrapping behavior. The bootloader treats such access as a failed storage operation, not as a corrupted image.

---

### 1.3 FRAM write decision flow

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%


flowchart TD
    A[Write request: storage, address, data, length] --> B{Length is zero?}
    B -- yes --> Z[Return success]
    B -- no --> C{Buffer pointer valid?}
    C -- no --> X[Return failure]
    C -- yes --> D{Requested range inside FRAM device?}

    D -- no --> X
    D -- yes --> E{Storage type}

    E -- FRAM1 / FRAM2 --> F[Convert storage type to device-select bits]
    F --> G{Device-select valid?}
    G -- no --> X
    G -- yes --> H[Enter user mode with CS high]
    H --> I[Assert CS low]
    I --> J[Send WREN opcode]
    J --> K[Deassert CS high]
    K --> L[Assert CS low again]
    L --> M[Send WRITE opcode]
    M --> N[Send 24-bit FRAM internal address]
    N --> O[Send data bytes]
    O --> P[Deassert CS high]
    P --> Q[Exit user mode]
    Q --> R{Transaction completed?}
    R -- yes --> Z
    R -- no --> X

    E -- EEPROM --> Y[EEPROM write intentionally unsupported]
    Y --> X

    E -- unsupported --> X
```

The write path is mainly used for metadata updates. Stage-0 is not currently designed to rewrite the EEPROM from inside the bootloader. This is intentional: golden images live in EEPROM, while update state and normal image metadata are maintained in FRAM.
FRAM metadata writes fail cleanly if the address range is outside the device, if the storage ID is invalid, or if a SPIMCTRL timeout occurs. The caller decides whether that failure is recoverable. Stage-0 never silently clamps or wraps writes.

---

### 1.4 Byte transfer model

The SPIMCTRL interface is used in a polling style with timeout protection:

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart LR
    A[Clear DONE flag] --> B[Write one byte to TX register]
    B --> C[Wait until DONE is set or timeout]
    C --> D[Wait until BUSY is clear or timeout]
    D --> E[Read low byte from RX register]
```



This is repeated for every command byte, address byte, payload byte, or dummy byte.

For a write transaction, the returned RX byte is ignored.  
For a read transaction, transmitted bytes after the address are dummy bytes, and the useful data comes back from the RX register.

If a Stage-0 SPIMCTRL wait times out, the transfer returns failure. Higher-level FRAM read/write code then deasserts chip select, exits user mode where possible, and propagates failure upward instead of blocking forever.

---

### 1.5 Metadata mirror flow

Metadata is stored as two copies: copy A and copy B.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Read metadata copy A] --> C{A valid?}
    B[Read metadata copy B] --> D{B valid?}

    C --> E{Validity combination}
    D --> E

    E -- A and B valid --> F{Generation A >= Generation B?}
    F -- yes --> G[Use A as active]
    F -- no --> H[Use B as active]

    E -- only A valid --> G
    E -- only B valid --> H
    E -- none valid --> I[Create default metadata]

    G --> J[Runtime uses selected metadata]
    H --> J
    I --> K[Persist default metadata]
    K --> J
```

A metadata copy is considered valid only if:

- the metadata magic is correct;
- the metadata version is correct;
- `last_booted_slot` is either `BOOT_SLOT_NONE` or a real slot index;
- every slot has valid state fields;
- the stored metadata CRC matches the computed metadata CRC.

When metadata is written back, the code writes to the opposite copy:

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Need to persist metadata] --> B{Current active copy}
    B -- A --> C[Write new generation to copy B]
    B -- B --> D[Write new generation to copy A]
    B -- none --> E[Write first valid generation to copy A]

    C --> F[Increment generation counter]
    D --> F
    E --> F
    F --> G[Recompute metadata CRC]
    G --> H[Write complete metadata structure to FRAM]
    H --> I[Mark written copy as active]
```

This means an interrupted metadata update should not destroy both copies at once. On the next boot, Stage-0 can still select the newest valid copy.

---

## 2. Software-image confirmation and runtime-failure reporting

### 2.1 Responsibility split

Stage-0 and the loaded software image have different responsibilities.

**Stage-0 responsibility:**

- decide which image to boot;
- mark a normal `PENDING` image as being under trial;
- decrement its remaining trial count;
- persist this information before jumping to the image.

**Software image responsibility:**

- prove that it actually reached its own runtime code;
- confirm only its own slot;
- report later runtime failures if it detects that it is unhealthy.

If the software image cannot read or write metadata because the FRAM/SPIMCTRL transaction fails, it must not confirm itself. The safe behavior is to continue running without modifying metadata; on the next reset, Stage-0 will still treat the image as unconfirmed.
This separation is important. Stage-0 can verify that an image is structurally valid, but it cannot know whether the application is healthy after launch. The confirmation step gives the application a chance to say: “I booted successfully far enough to be trusted.”

---

### 2.2 Pending image confirmation flow

A normal image is expected to confirm itself only when it was launched as a trial boot.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Software image starts] --> B[Initialize its runtime environment]
    B --> C[Load active metadata from FRAM]
    C --> D{Metadata valid?}
    D -- no --> X[Do not modify metadata]
    D -- yes --> E[Read last_booted_slot]

    E --> F{last_booted_slot equals THIS_IMAGE_SLOT?}
    F -- no --> X
    F -- yes --> G{Slot state is PENDING?}
    G -- no --> X
    G -- yes --> H{boot_in_progress is set?}
    H -- no --> X
    H -- yes --> I[Confirm this image]

    I --> J[Set slot state to CONFIRMED]
    J --> K[Clear tries_remaining]
    K --> L[Clear boot_in_progress]
    L --> M[Clear fail reason]
    M --> N[Reset runtime-failure counters]
    N --> O[Persist metadata to the opposite metadata copy]
    O --> P[Continue normal application execution]

    X --> P
```

The slot-specific check prevents a software image built for one slot from accidentally confirming another slot. For example, a binary built with `THIS_IMAGE_SLOT = 2` will only confirm slot 2 if Stage-0 also recorded slot 2 as the last booted slot.

This is useful because slots 2 and 3 may contain different update images, and the confirmation must be tied to the exact slot that was selected by Stage-0.

If metadata loading, metadata validation, or metadata persistence fails during self-confirmation, the image leaves metadata unchanged and continues normal execution. This prevents a partial or failed FRAM transaction from falsely confirming the image.

---

### 2.3 What happens if a pending image does not confirm

A failed pending boot is detected on the next Stage-0 run, not while the failed image is still executing.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



sequenceDiagram
    participant S0 as Stage-0
    participant MD as Metadata
    participant APP as Pending image

    S0->>MD: Select PENDING image
    S0->>MD: Decrement tries_remaining
    S0->>MD: Set boot_in_progress = 1
    S0->>MD: Persist metadata
    S0->>APP: Jump to image

    alt Image confirms
        APP->>MD: Set state = CONFIRMED
        APP->>MD: Clear boot_in_progress
        APP->>MD: Persist metadata
    else Image crashes, hangs, or resets before confirmation
        APP--xMD: No confirmation written
        S0->>MD: On next boot, detect old boot_in_progress
        S0->>MD: Clear boot_in_progress
        S0->>MD: Set last_fail_reason = UNCONFIRMED_BOOT
        S0->>MD: Invalidate if no tries remain
    end
```

With the current trial model, the number of pending attempts is controlled by `tries_remaining`. A pending image is allowed to be retried while it still has tries left. If it reaches zero without successful confirmation, it is normalized to `INVALID` and removed from the boot candidates.

---

### 2.4 Runtime failure reporting flow

A confirmed image can later decide that it is no longer healthy. In that case, the software image can call the runtime-failure reporting hook.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Application detects runtime failure] --> B[Load active metadata]
    B --> C{Metadata valid?}
    C -- no --> X[Do not modify metadata]
    C -- yes --> D[Read last_booted_slot]

    D --> E{last_booted_slot equals THIS_IMAGE_SLOT?}
    E -- no --> X
    E -- yes --> F{Slot state is CONFIRMED or SUSPECT?}
    F -- no --> X
    F -- yes --> G[Set state to SUSPECT]
    G --> H[Clear boot_in_progress]
    H --> I[Store runtime_fail_reason]
    I --> J[Persist metadata]
    J --> K[Application may stop, reset, or continue depending on test policy]

    X --> K
```

The runtime-failure report does not immediately make the image invalid. It moves the slot into the `SUSPECT` state. Stage-0 then controls how many additional suspect boots are allowed.
If the runtime-failure report cannot be persisted, Stage-0 will not see the `SUSPECT` transition on the next boot. Runtime-failure reporting is therefore useful only when the metadata write succeeds.

---

### 2.5 Suspect image behavior

`SUSPECT` is an intermediate state between `CONFIRMED` and `INVALID`.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



stateDiagram-v2
    [*] --> CONFIRMED: image confirms successfully
    CONFIRMED --> SUSPECT: runtime failure reported
    SUSPECT --> SUSPECT: Stage-0 retries while below suspect boot limit
    SUSPECT --> INVALID: suspect boot limit reached
    INVALID --> [*]: no longer selected as normal candidate
```

The current logic increments the suspect runtime-reset counter each time Stage-0 prepares a `SUSPECT` slot for boot. Once the counter reaches the suspect boot limit, Stage-0 normalizes the slot to `INVALID` before it can keep being selected forever.

Functionally, this gives a previously good image a small recovery window after a runtime failure, but prevents an unstable image from becoming a permanent boot loop.

---

## 3. Main Stage-0 OTA code with fallbacks

### 3.1 Stage-0 startup context

Before the C bootloader logic runs, the startup assembly performs only the minimum required setup:

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[CPU starts Stage-0 image] --> B[Set Stage-0 stack pointer]
    B --> C[Clear .bss]
    C --> D[Call Stage-0 main logic]
    D --> E{Stage-0 main returns?}
    E -- yes --> F[Hang forever]
    E -- no --> G[Control has jumped to selected image]
```

After this point, the code flow is controlled by the Stage-0 logic.

---

### 3.2 Full Stage-0 decision flow

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%


flowchart TD
    A[Stage-0 main starts] --> B[Load metadata copy A and B]
    B --> C{At least one valid metadata copy?}

    C -- no --> D[Create default metadata]
    D --> E[Persist default metadata]
    E --> F[Validate all image slots]

    C -- yes --> F

    F --> G[For each slot: read header and validate header fields]
    G --> H[For each slot: compute payload CRC]
    H --> I[Record valid / invalid result and failure reason]

    I --> J[Recover incomplete pending boots]
    J --> K[Normalize unsafe slot states]
    K --> L[Apply image-validation results]
    L --> M[Reject multiple simultaneous normal PENDING slots]

    M --> N{Did metadata change?}
    N -- yes --> O[Persist repaired metadata]
    N -- no --> P[Select boot candidate]
    O --> P

    P --> Q{Candidate exists?}
    Q -- no --> Z[Hang forever]
    Q -- yes --> R[Save rollback metadata copy]
    R --> S[Prepare temporary pre-boot metadata]
    S --> T{Persist temporary pre-boot metadata succeeds?}

    T -- no, selected slot is normal --> GF{Valid golden fallback exists?}
    GF -- no --> Z
    GF -- yes --> P2[Select golden fallback and retry loop]

    T -- no, selected slot is golden --> U[Attempt final launch anyway]
    T -- yes --> U[Attempt final launch]

    P2 --> R

    U --> V{Final launch succeeds?}
    V -- yes --> W[Control passed to image; should not return]
    V -- no --> X[Remove failed slot from current candidates]
    X --> Y{Failure was storage I/O?}
    Y -- yes --> RB[Rollback semantic prelaunch bookkeeping]
    Y -- no --> AR[Record structural image failure]
    RB --> PF[Persist failure metadata if changed]
    AR --> PF
    PF --> GF2{Valid golden fallback exists?}
    GF2 -- yes --> P2
    GF2 -- no --> Z

    W --> RET{Image returns unexpectedly?}
    RET -- yes --> Z
```

The important idea is that Stage-0 does not jump directly after finding a valid image. It first repairs and normalizes metadata, then prepares and persists the boot-attempt state, and only then performs the final payload transfer.

Stage-0 must not boot a normal image if the normal boot attempt could not be recorded in metadata. In that case, it falls back to a valid golden image. For golden fallback, the metadata write is useful but not mandatory because golden images do not require confirmation.

The final launch path can still fail after the earlier validation pass. For example, the final header read, final payload copy, or RAM CRC check may fail. In that case, `boot_image_from_slot()` returns failure to `stage0_main()`. Stage-0 removes that slot from the current candidate set and tries a valid golden fallback if available.

If the launch failure is a storage I/O failure, Stage-0 does not treat it as proof of image corruption. It rolls back the semantic prelaunch changes for that slot, records `FAIL_REASON_STORAGE_IO` if possible, and preserves metadata generation ordering so the rollback copy wins over the failed prelaunch copy.

---

### 3.3 Image validation flow

Every slot is validated independently before candidate selection.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%


flowchart TD
    A[Validate one slot] --> B[Read image header from slot storage]
    B --> C{Read succeeded?}
    C -- no --> SIO[Validation failed: storage I/O]
    C -- yes --> D{Header fields valid?}
    D -- no --> BH[Validation failed: bad header]
    D -- yes --> E[Locate payload immediately after header]
    E --> F[Read payload in chunks]
    F --> G{All payload reads succeeded?}
    G -- no --> SIO
    G -- yes --> H[Update CRC over payload bytes]
    H --> I{Computed CRC equals header CRC?}
    I -- no --> BC[Validation failed: bad CRC]
    I -- yes --> Z[Slot image is structurally valid]
```

Header validation checks whether the image looks executable for this system. CRC validation checks whether the payload stored after the header is still exactly the payload that was packaged.

The validation result distinguishes two different classes of failure:

1. **Structural image failure:** the header was read but its contents are invalid, or the payload was read but the CRC does not match. These failures prove that the stored image is not usable and the slot can be marked `INVALID`.
2. **Storage I/O failure:** the bootloader could not complete a storage transaction. This prevents the slot from being used in the current boot attempt, but it does not prove that the stored image contents are corrupt.

This distinction prevents a transient SPIMCTRL/FRAM/EEPROM access problem from permanently invalidating an otherwise valid slot.
---

### 3.4 Metadata repair and normalization flow

After image validation, Stage-0 cleans up metadata before selecting a candidate.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[For each slot] --> B{Was boot_in_progress left set?}
    B -- yes, pending and last_booted_slot matches --> C[Mark as unconfirmed boot]
    C --> D{Zero tries remaining?}
    D -- yes --> E[Set slot INVALID]
    D -- no --> F[Allow future retry]

    B -- yes, but not matching active pending case --> G[Clear stale boot_in_progress]
    B -- no --> H[Check next normalization rule]
    F --> H
    E --> H
    G --> H

    H --> I{PENDING with no tries remaining?}
    I -- yes --> J[Set INVALID and mark unconfirmed]
    I -- no --> K[Check suspect rule]

    J --> K
    K --> L{SUSPECT and runtime counter at limit?}
    L -- yes --> M[Set INVALID]
    L -- no --> N[Keep current state]

    M --> O[Apply image validation result]
    N --> O
    O --> P{Image validation result?}
    P -- bad header or bad CRC --> Q[Set slot INVALID and store image fail reason]
    P -- storage I/O failure --> T[Keep slot state; record STORAGE_IO reason only]
    P -- valid golden slot --> R[Force golden slot to CONFIRMED]
    P -- valid normal slot --> S[Keep normal state]
```

This phase is where the bootloader prevents unsafe metadata from influencing the boot decision.

Key behaviors:

- A pending image that reset before confirmation is treated as an incomplete trial boot.
- A pending image with no tries left is invalidated.
- A suspect image that has already been retried enough times is invalidated.
- A slot with a structurally bad image header or bad payload CRC is invalidated regardless of its previous state.
- A slot with a storage I/O failure is not permanently invalidated only for that reason; it is removed from the current boot candidate set by `stage0_main()`.
- A valid golden slot is forced into a known safe metadata state.
- A valid normal slot keeps its existing state, because a normal image should not become trusted only because its CRC is correct.

That last point is important: structural validity is necessary, but it is not the same as OTA acceptance.

---

### 3.5 Multiple pending normal slots

The current design rejects the case where more than one normal image is simultaneously marked `PENDING`.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Count normal slots in PENDING state] --> B{Pending count <= 1?}
    B -- yes --> C[No conflict]
    B -- no --> D[Invalidate every normal PENDING slot]
    D --> E[Set fail reason to metadata invalid]
    E --> F[Persist repaired metadata]
```

This is conservative. It avoids guessing which update should win if metadata says that two independent update slots are both in trial state. The bootloader chooses safety over ambiguity.

---

### 3.6 Boot candidate selection priority

Candidate selection is deliberately ordered.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Start candidate selection] --> B{Valid normal PENDING exists?}
    B -- yes --> BP[Select first matching PENDING normal slot]
    B -- no --> C{Valid normal CONFIRMED exists?}
    C -- yes --> BC[Select first matching CONFIRMED normal slot]
    C -- no --> D{Valid normal SUSPECT below retry limit exists?}
    D -- yes --> BS[Select first matching SUSPECT normal slot]
    D -- no --> E{Valid golden image exists?}
    E -- yes --> BG[Select first valid golden slot]
    E -- no --> H[No candidate: hang]
```

The priority order is:

1. valid normal `PENDING` image;
2. valid normal `CONFIRMED` image;
3. valid normal `SUSPECT` image still below the suspect boot limit;
4. valid golden image;
5. no image: hang.

Within the same priority class, the code scans slots in slot-index order. In the current slot map, this means normal slot 2 is considered before normal slot 3.

---

### 3.7 Pre-boot metadata preparation

Before jumping to the selected image, Stage-0 updates metadata to record the boot attempt.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Selected boot slot] --> B{Slot role is normal?}

    B -- no, golden --> C[Clear boot_in_progress]
    C --> H[Set last_booted_slot]

    B -- yes --> D{Slot state is PENDING?}
    D -- yes --> E[Decrement tries_remaining]
    E --> F[Set boot_in_progress = 1]
    D -- no --> G[Clear boot_in_progress]
    F --> I{Slot state is SUSPECT?}
    G --> I

    I -- yes --> J[Increment runtime_reset_count]
    I -- no --> K[Leave runtime counter unchanged]

    J --> L[Clear last_fail_reason]
    K --> L
    L --> H
    H --> M[Persist metadata]
    M --> N[Boot image]
```

This phase is what makes the next reset meaningful. If a pending image never confirms, Stage-0 will see `boot_in_progress = 1` on the next boot and will know that the previous attempt did not complete successfully.

For suspect images, the counter is incremented before launching the image. This allows Stage-0 to eventually stop retrying an image that repeatedly reports runtime failures.

For `CONFIRMED` normal images, `boot_in_progress` is currently cleared before launch. Therefore unexpected resets of confirmed images are not automatically detected. A confirmed image becomes `SUSPECT` only if it explicitly calls `report_runtime_failure()`.

---

### 3.8 Payload loading and jump

Once the metadata has been persisted, Stage-0 performs the final boot transfer.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%


flowchart TD
    A[Boot selected slot] --> B[Read image header from selected storage]
    B --> C{Read succeeded?}
    C -- no --> X[Return launch failure: storage I/O]
    C -- yes --> D{Header fields still valid?}
    D -- no --> Y[Return launch failure: bad header]
    D -- yes --> E[Use header load address as destination]
    E --> F[Read payload bytes from storage into RAM]
    F --> G{Payload read succeeded?}
    G -- no --> X
    G -- yes --> H[Compute CRC over copied RAM payload]
    H --> I{RAM CRC equals header CRC?}
    I -- no --> Z[Return launch failure: bad CRC]
    I -- yes --> J[Run cache-sync hook]
    J --> K[Jump to image entry address]
    K --> L{Image returns?}
    L -- yes --> M[Hang forever]
    L -- no --> N[Application continues]
```

The image was already CRC-validated earlier. During the final boot transfer, Stage-0 re-reads and re-checks the header, copies the payload to executable RAM, recomputes CRC over the copied RAM payload, calls the cache-sync hook, and then jumps to the image entry address.

Failures before the jump are recoverable at the Stage-0 policy level. `boot_image_from_slot()` returns failure and reports the failure reason. `stage0_main()` then removes that slot from the current candidate set and tries a valid golden fallback if one remains.

After the jump succeeds, Stage-0 does not expect to regain control. If the image entry function ever returns, Stage-0 hangs.

---

## 4. Combined state model

The slot states can be summarized as follows.

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    EMPTY[EMPTY<br/>No usable image expected]

    EMPTY -->|Updater installs a normal image<br/>and writes valid metadata| PENDING[PENDING<br/>New image waiting for confirmation]

    PENDING -->|Image boots successfully<br/>and self-confirms| CONFIRMED[CONFIRMED<br/>Trusted normal image]

    PENDING -->|Boot failed,<br/>tries still available| PENDING

    PENDING -->|No tries left<br/>or structural header/CRC validation fails| INVALID[INVALID<br/>Slot must not be selected]

    CONFIRMED -->|Application reports<br/>runtime failure| SUSPECT[SUSPECT<br/>Previously confirmed image<br/>with runtime-failure history]

    CONFIRMED -->|Stored image later has structural<br/>header/CRC validation failure| INVALID

    SUSPECT -->|Booted again below<br/>suspect retry limit| SUSPECT

    SUSPECT -->|Suspect retry limit reached<br/>or structural header/CRC validation fails| INVALID

    INVALID -->|External updater repairs/replaces<br/>image and metadata| PENDING
```

Golden images are special: they do not require the same confirmation cycle. If a golden image is structurally valid, Stage-0 can use it as a fallback even when normal images are unavailable, invalid, or unsafe.
A storage I/O failure is intentionally not shown as a permanent state transition to `INVALID`. It affects the current Stage-0 run by making the slot non-selectable for that boot attempt, but it does not prove that the image stored in the slot is corrupt.

---

## 5. Practical interpretation of the flow

### 5.1 Normal successful OTA update

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



sequenceDiagram
    participant UPD as External updater/test script
    participant MD as Metadata
    participant S0 as Stage-0
    participant APP as New image

    UPD->>MD: Mark one normal slot as PENDING with tries_remaining
    S0->>MD: Validate metadata and image
    S0->>MD: Set boot_in_progress, decrement tries
    S0->>APP: Boot pending image
    APP->>MD: Confirm matching slot
    APP->>MD: Set CONFIRMED and clear boot_in_progress
    S0->>APP: Future boots select confirmed normal image
```

Result: the update image becomes the preferred normal image.

---

### 5.2 Pending image fails before confirmation

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



sequenceDiagram
    participant S0 as Stage-0
    participant MD as Metadata
    participant APP as Pending image

    S0->>MD: Set boot_in_progress and boot pending image
    S0->>APP: Jump
    APP--xMD: Fails before confirmation
    S0->>MD: On next boot, detect unfinished trial
    alt tries remain
        S0->>MD: Clear boot_in_progress and retry later
    else no tries remain
        S0->>MD: Mark slot INVALID
        S0->>APP: Select another candidate or golden fallback
    end
```

Result: the bootloader avoids trusting an image that never proved it could run.

---

### 5.3 Confirmed image reports runtime failure

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



sequenceDiagram
    participant APP as Confirmed image
    participant MD as Metadata
    participant S0 as Stage-0

    APP->>MD: Report runtime failure
    APP->>MD: Slot becomes SUSPECT
    S0->>MD: Retry suspect image while counter is below limit
    alt image stabilizes externally
        APP->>MD: Could be restored by future policy/update
    else repeated suspect boots
        S0->>MD: Mark slot INVALID
        S0->>APP: Fall back to another valid slot
    end
```

Result: a runtime failure does not immediately erase a previously confirmed image, but repeated failures prevent permanent reboot loops.
This flow covers cooperative runtime-failure reporting only. A confirmed image that resets or hangs without calling `report_runtime_failure()` will simply be selected again on the next boot, as long as its header and CRC remain valid.

---

### 5.4 All normal images unsafe

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart TD
    A[Normal PENDING unavailable or invalid] --> B[Normal CONFIRMED unavailable or invalid]
    B --> C[Normal SUSPECT unavailable or over limit]
    C --> D{Valid golden image exists?}
    D -- yes --> E[Boot golden image]
    D -- no --> F[Hang forever]
```

Result: the golden image is the final recovery path. If no valid golden exists either, Stage-0 intentionally stops instead of jumping to unknown code.

---

## 6. Current behavior summary

- Metadata is always validated before it is trusted.
- The newest valid metadata copy wins.
- If both metadata copies are invalid, Stage-0 creates a default metadata structure.
- Default metadata does not automatically trust normal images.
- Every image slot must pass header and payload CRC validation before it can be selected.
- Structural bad image validation, such as invalid header contents or payload CRC mismatch, overrides metadata trust and invalidates the slot.
- Storage I/O failure is not treated as proof of image corruption; the affected slot is removed from the current boot candidate set but is not permanently invalidated only for that reason.
- Only one normal slot may be pending at a time.
- Normal pending images must confirm themselves.
- Golden images do not need self-confirmation.
- Confirmed images can become suspect through runtime-failure reporting.
- Suspect images are retried only up to a fixed limit.
- If no normal image is safe, Stage-0 falls back to a valid golden image.
- If no valid image exists, Stage-0 hangs.


- Stage-0 SPIMCTRL transfers use timeout-based polling and propagate transfer failure upward.
- The test-image confirmation path should also use timeout-based FRAM access; failed metadata access prevents confirmation.
- Final launch failures before the image jump return to `stage0_main()` instead of hanging immediately.
- If final launch fails, Stage-0 tries a valid golden fallback if available.
- If final launch failed because of storage I/O, Stage-0 rolls back semantic prelaunch bookkeeping while keeping metadata generation ordering safe.
- The final handoff is the tested C-style function-pointer jump, not an assembly jump.
- `boot_cache_sync_before_jump()` is called before handoff but is currently a placeholder.
- Confirmed-image unexpected resets are not automatically detected unless the image reports a runtime failure.
- If both normal slots are `CONFIRMED`, slot-index order decides; normal slot 2 is considered before normal slot 3.

---

## 7. Mental model

A compact way to read the whole bootloader is:

```mermaid
 %%{init: {"theme": "base", "themeVariables": {"background": "#0d1117", "mainBkg": "#161b22", "secondBkg": "#30363d", "tertiaryColor": "#30363d", "primaryColor": "#161b22", "primaryBorderColor": "#c9d1d9", "primaryTextColor": "#f0f6fc", "secondaryColor": "#30363d", "secondaryBorderColor": "#c9d1d9", "secondaryTextColor": "#f0f6fc", "tertiaryBorderColor": "#c9d1d9", "tertiaryTextColor": "#f0f6fc", "lineColor": "#f0f6fc", "textColor": "#f0f6fc", "edgeLabelBackground": "#30363d", "fontFamily": "Arial"}} }%%



flowchart LR
    A[Storage layer] --> B[Metadata truth]
    B --> C[Image validation]
    C --> D[State repair]
    D --> E[Candidate selection]
    E --> F[Pre-boot metadata update]
    F --> G[Payload copy]
    G --> H[Cache-sync hook + function-pointer jump]
    H --> I[Image self-confirmation or runtime-failure report]
    I --> B
```

The bootloader is therefore not only a loader. It is a small state machine that continuously reconciles three sources of truth:

1. what metadata says about each slot;
2. whether the stored image is structurally valid;
3. whether the running application later confirms or reports failure.

The fallback behavior emerges from keeping those three checks consistent before every jump.
