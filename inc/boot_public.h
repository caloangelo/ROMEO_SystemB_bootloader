#ifndef BOOT_PUBLIC_H
#define BOOT_PUBLIC_H

#include <stdint.h>

/*
 * Public boot ABI shared between:
 *
 *   - Stage-0 bootloader
 *   - test software images
 *   - future real RTEMS application images
 *
 * This file must contain only stable definitions that both sides must agree on:
 * image header format, metadata format, slot IDs, slot states, fail reasons,
 * and metadata copy locations.
 *
 * Do not put Stage-0-private slot descriptors or global layout objects here.
*/



#define EXEC_RAM_BASE           0x40000000u
#define EXEC_RAM_MAX_SIZE       0x01FF0000u

#define IMAGE_MAGIC             0x494D4731u   /* "IMG1" */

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

/*
 * If image_header_t grows beyond the reserved copy size, the build must fail.
 * Compiler check:
*/
typedef char image_header_size_check[
    (sizeof(image_header_t) == 32u) ? 1 : -1
];

#define META_MAGIC              0x4D455441u   /* "META" */
#define META_VERSION            0x00000002u

#define BOOT_SLOT_COUNT         4u
#define BOOT_SLOT_NONE          0xFFFFFFFFu

#define BOOT_SLOT_GOLDEN0       0u
#define BOOT_SLOT_GOLDEN1       1u
#define BOOT_SLOT_NORMAL0       2u
#define BOOT_SLOT_NORMAL1       3u

#define BOOT_TRIES_INITIAL      2u

#define FRAM_META_A_BASE        0x000FE000u
#define FRAM_META_B_BASE        0x000FE100u
#define BOOT_METADATA_COPY_SIZE 256u

/* Slot states. Preserve these numeric values: they are stored in FRAM. */
#define SLOT_STATE_EMPTY        0u
#define SLOT_STATE_PENDING      1u
#define SLOT_STATE_CONFIRMED    2u
#define SLOT_STATE_SUSPECT      3u
#define SLOT_STATE_INVALID      4u

/* image failure reasons stored in metadata. */
#define FAIL_REASON_NONE                0u
#define FAIL_REASON_META_INVALID        1u
#define FAIL_REASON_IMAGE_BAD_HEADER    2u
#define FAIL_REASON_IMAGE_BAD_CRC       3u
#define FAIL_REASON_UNCONFIRMED_BOOT    4u
#define FAIL_REASON_STORAGE_IO          5u

/* Runtime failure reasons reported by the launched image. */
#define RUNTIME_FAIL_NONE       0u
#define RUNTIME_FAIL_TEST       1u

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

/*
 * Metadata copies are stored in fixed-size reserved FRAM areas.
 * If boot_metadata_t grows beyond the reserved copy size, the build must fail.
 * Compiler check:
*/
typedef char boot_metadata_copy_size_check[
    (sizeof(boot_metadata_t) <= BOOT_METADATA_COPY_SIZE) ? 1 : -1
];


#endif /* BOOT_PUBLIC_H */