#include "boot_layout.h"

const boot_slot_desc_t g_boot_slots[BOOT_SLOT_COUNT] = {
    {
        BOOT_SLOT0_BASE,
        SLOT_ROLE_GOLDEN,
        BOOT_STORAGE_EEPROM,
        BOOT_SLOT0_MAX_PAYLOAD_BYTES
    },
    {
        BOOT_SLOT1_BASE,
        SLOT_ROLE_GOLDEN,
        BOOT_STORAGE_EEPROM,
        BOOT_SLOT1_MAX_PAYLOAD_BYTES
    },
    {
        BOOT_SLOT2_BASE,
        SLOT_ROLE_NORMAL,
        BOOT_STORAGE_FRAM1,
        BOOT_SLOT2_MAX_PAYLOAD_BYTES
    },
    {
        BOOT_SLOT3_BASE,
        SLOT_ROLE_NORMAL,
        BOOT_STORAGE_FRAM2,
        BOOT_SLOT3_MAX_PAYLOAD_BYTES
    }
};

const boot_metadata_desc_t g_boot_metadata_a = {
    FRAM_META_A_BASE,
    BOOT_STORAGE_FRAM1
};

const boot_metadata_desc_t g_boot_metadata_b = {
    FRAM_META_B_BASE,
    BOOT_STORAGE_FRAM1
};