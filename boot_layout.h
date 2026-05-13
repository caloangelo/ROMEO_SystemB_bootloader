#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>


/*
 * BOOT MEMORY MAP
 *
 * EEPROM
 * ------
 * 0x00000000 - ...          Stage-0 ROM image
 * 0x00010000 - ...          Golden image slot 0
 * 0x00014000 - ...          Golden image slot 1
 *
 * FRAM1
 * -----
 * 0x00000000 - ...          Normal image slot 2
 * 0x00010000 - 0x000100FF   Metadata copy A
 * 0x00010100 - 0x000101FF   Metadata copy B
 *
 * FRAM2
 * -----
 * 0x00000000 - ...          Normal image slot 3
 *
 * Notes:
 * - Golden images are stored in EEPROM.
 * - Normal image slot 2 is stored in FRAM1.
 * - Normal image slot 3 is stored in FRAM2.
 * - Both metadata copies are stored in FRAM1.
 * - For EEPROM slots, base_addr is a CPU-visible memory-mapped address.
 * - For FRAM slots, base_addr is an internal FRAM address used by the SPI protocol.
 */


/* Stage-0 boot image */
#define EEPROM_STAGE0_BASE      0x00000000u


#define BOOT_SLOT_COUNT         4u


/* EEPROM image slots */
#define BOOT_SLOT0_BASE         0x00010000u
#define BOOT_SLOT1_BASE         0x00014000u
/* FRAM image slots: internal FRAM addresses */
#define BOOT_SLOT2_BASE         0x00000000u
#define BOOT_SLOT3_BASE         0x00000000u


/* Metadata A/B copies: internal FRAM1 addresses */
#define FRAM_META_A_BASE        0x00010000u
#define FRAM_META_B_BASE        0x00010100u

/* SDRAM */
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
    BOOT_STORAGE_EEPROM = 0,
    BOOT_STORAGE_FRAM1  = 1,
    BOOT_STORAGE_FRAM2  = 2
};

enum {
    SLOT_STATE_EMPTY     = 0,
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
    uint32_t storage;
} boot_slot_desc_t;


typedef struct {
    uint32_t base_addr;
    uint32_t storage;
} boot_metadata_desc_t;


static const boot_slot_desc_t g_boot_slots[BOOT_SLOT_COUNT] = {
    { BOOT_SLOT0_BASE, SLOT_ROLE_GOLDEN, BOOT_STORAGE_EEPROM },
    { BOOT_SLOT1_BASE, SLOT_ROLE_GOLDEN, BOOT_STORAGE_EEPROM },
    { BOOT_SLOT2_BASE, SLOT_ROLE_NORMAL, BOOT_STORAGE_FRAM1  },
    { BOOT_SLOT3_BASE, SLOT_ROLE_NORMAL, BOOT_STORAGE_FRAM2  }
};


static const boot_metadata_desc_t g_boot_metadata_a = {
    FRAM_META_A_BASE,
    BOOT_STORAGE_FRAM1
};

static const boot_metadata_desc_t g_boot_metadata_b = {
    FRAM_META_B_BASE,
    BOOT_STORAGE_FRAM1
};


#endif /* BOOT_LAYOUT_H */