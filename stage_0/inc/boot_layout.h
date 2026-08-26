#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>
#include "boot_public.h"

/*
 * Stage-0-private physical boot layout.
 *
 * This file describes where Bootloader finds images and which storage device each
 * slot belongs to. Future RTEMS applications should normally NOT include this
 * file. They should include boot_public.h instead.
*/

/* boot image location in EEPROM / SPI memory map. */
#define EEPROM_STAGE0_BASE      0x00000000u

/* EEPROM golden image slots. */
#define BOOT_SLOT0_BASE         0x00010000u
#define BOOT_SLOT1_BASE         0x00014000u


//FRAM normal image slots.
// Both are 0x00000000 because they are internal addresses of two different FRAM devices.

#define BOOT_SLOT2_BASE         0x00000000u
#define BOOT_SLOT3_BASE         0x00000000u

// Slot roles used by Bootloader policy code.
#define SLOT_ROLE_GOLDEN        0u
#define SLOT_ROLE_NORMAL        1u

/*
 * Logical storage IDs used by Bootloader storage.c.
 *
 * Do not confuse these with SPIMCTRL device-select values.
 * SPIMCTRL DS values belong in spimctrl.h.
*/
#define BOOT_STORAGE_EEPROM     0u
#define BOOT_STORAGE_FRAM1      1u
#define BOOT_STORAGE_FRAM2      2u


/*
 * Physical slot capacity limits.
 *
 * These are Stage-0-private limits. They are used only to decide whether
 * the image already stored in a slot is plausible before Stage-0 reads,
 * CRC-checks, or copies its payload.
*/
#define EEPROM_GOLDEN_SLOT_SIZE_BYTES   0x00004000u
#define FRAM_DEVICE_SIZE_BYTES          0x00100000u
#define EEPROM_MAPPED_SIZE_BYTES        0x00100000u

#define FRAM1_IMAGE_AREA_SIZE_BYTES (FRAM_META_A_BASE - BOOT_SLOT2_BASE)

#define BOOT_SLOT0_MAX_PAYLOAD_BYTES (EEPROM_GOLDEN_SLOT_SIZE_BYTES - ((uint32_t)sizeof(image_header_t)))

#define BOOT_SLOT1_MAX_PAYLOAD_BYTES (EEPROM_GOLDEN_SLOT_SIZE_BYTES - ((uint32_t)sizeof(image_header_t)))

#define BOOT_SLOT2_MAX_PAYLOAD_BYTES (FRAM1_IMAGE_AREA_SIZE_BYTES - ((uint32_t)sizeof(image_header_t)))

#define BOOT_SLOT3_MAX_PAYLOAD_BYTES (FRAM_DEVICE_SIZE_BYTES - ((uint32_t)sizeof(image_header_t)))

typedef struct {
    uint32_t base_addr;
    uint32_t role;
    uint32_t storage;
    uint32_t max_payload_size_bytes;
} boot_slot_desc_t;


typedef struct {
    uint32_t base_addr;
    uint32_t storage;
} boot_metadata_desc_t;

extern const boot_slot_desc_t g_boot_slots[BOOT_SLOT_COUNT];
extern const boot_metadata_desc_t g_boot_metadata_a;
extern const boot_metadata_desc_t g_boot_metadata_b;

#endif /* BOOT_LAYOUT_H */