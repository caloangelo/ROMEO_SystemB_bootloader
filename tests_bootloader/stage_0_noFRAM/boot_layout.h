#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>


/* EARLY TEST MEMORY MAP

 * EEPROM
 * ------
 * 0x00000000 - 0x00003FFF   Stage-0 ROM image           16 KB
 * 0x00010000 - 0x00013FFF   Golden image slot 0         16 KB
 * 0x00014000 - 0x00017FFF   Reserved slot 1             16 KB
 *
 * SRAM (128 KB total)
 * -------------------
 * 0x40000000 - 0x40011FFF   Application execution area  72 KB
 * 0x40012000 - 0x40015FFF   Normal image slot 2         16 KB
 * 0x40016000 - 0x40019FFF   Normal image slot 3         16 KB
 * 0x4001A000 - 0x4001A0FF   Metadata copy A            256 B
 * 0x4001A100 - 0x4001A1FF   Metadata copy B            256 B
 * 0x4001A200 - 0x4001BFFF   Scratch / reserved         7.5 KB
 * 0x4001C000 - 0x4001FFFF   Stage-0 runtime area       16 KB
 *
 * Notes:
 * - Stage-0 runtime area is intentionally left unchanged.
 * - Slot 1 is kept as a reserved placeholder so BOOT_SLOT_COUNT remains 4.
 * - For this temporary phase, normal images are stored in SRAM.
 * - Metadata A/B fake the future FRAM behavior inside SRAM.
 */


/* Stage-0 boot image */
#define EEPROM_STAGE0_BASE      0x00000000u

/* Metadata A/B copies */
#define FRAM_META_A_BASE        0x4001A000u
#define FRAM_META_B_BASE        0x4001A100u

#define BOOT_SLOT_COUNT         4u

#define BOOT_SLOT0_BASE         0x00010000u     /* golden 0, placeholder */
#define BOOT_SLOT1_BASE         0x00014000u     /* golden 1, placeholder */
#define BOOT_SLOT2_BASE         0x40012000u     /* normal 0, placeholder */
#define BOOT_SLOT3_BASE         0x40016000u     /* normal 1, placeholder */


#define EXEC_RAM_BASE           0x40000000u
#define EXEC_RAM_MAX_SIZE       (72u * 1024u)


#define IMAGE_MAGIC             0x494D4731u   /* "IMG1" */
#define IMAGE_HEADER_VERSION    0x00000001u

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


#define META_MAGIC              0x4D455441u   /* "META" */
#define META_VERSION            0x00000002u

#define BOOT_TRIES_INITIAL      2u

enum {
    BOOT_SLOT_NONE = 0xFFFFFFFFu
};

enum {
    SLOT_ROLE_GOLDEN = 0,
    SLOT_ROLE_NORMAL = 1
};

enum {
    SLOT_STATE_EMPTY     = 0, /* unused */
    SLOT_STATE_PENDING   = 1,
    SLOT_STATE_CONFIRMED = 2,
    SLOT_STATE_SUSPECT   = 3,
    SLOT_STATE_INVALID   = 4
};

enum {
    FAIL_REASON_NONE             = 0,
    FAIL_REASON_META_INVALID     = 1,
    FAIL_REASON_IMAGE_BAD_HEADER = 2,
    FAIL_REASON_IMAGE_BAD_CRC    = 3,
    FAIL_REASON_UNCONFIRMED_BOOT = 4
};

enum {
    RUNTIME_FAIL_TEST             = 1
};


typedef struct {
    uint32_t state;
    uint32_t tries_remaining;
    uint32_t boot_in_progress;
    uint32_t last_fail_reason;
    uint32_t runtime_reset_count;
    uint32_t runtime_fail_reason;
    
} boot_slot_metadata_t;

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


typedef struct {
    uint32_t base_addr;
    uint32_t role;
} boot_slot_desc_t;


static const boot_slot_desc_t g_boot_slots[BOOT_SLOT_COUNT] = {
    { BOOT_SLOT0_BASE, SLOT_ROLE_GOLDEN },
    { BOOT_SLOT1_BASE, SLOT_ROLE_GOLDEN },
    { BOOT_SLOT2_BASE, SLOT_ROLE_NORMAL },
    { BOOT_SLOT3_BASE, SLOT_ROLE_NORMAL }
};


#endif /* BOOT_LAYOUT_H */