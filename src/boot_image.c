#include <stdint.h>
#include "boot_image.h"
#include "boot_layout.h"
#include "storage.h"
#include "crc32.h"
#include "boot_cache.h"

#define CRC_STORAGE_CHUNK_SIZE 256u

typedef void (*entry_fn_t)(void);


static uint8_t g_crc_storage_buf[CRC_STORAGE_CHUNK_SIZE];

static int image_header_is_valid(const image_header_t *hdr, uint32_t max_payload_size_bytes)
{
    if (hdr->magic != IMAGE_MAGIC) {
        return 0;
    }


    if ((hdr->image_size_bytes == 0u) ||
        (hdr->image_size_bytes > EXEC_RAM_MAX_SIZE) ||
        (hdr->image_size_bytes > max_payload_size_bytes)) {
        return 0;
    }

    if (hdr->load_addr != EXEC_RAM_BASE) {
        return 0;
    }

    if (hdr->entry_addr != EXEC_RAM_BASE) {
        return 0;
    }

    return 1;
}

static int crc32_storage(uint32_t storage,
                         uint32_t addr,
                         uint32_t nbytes,
                         uint32_t *out_crc)
{
    uint32_t crc;
    uint32_t offset;
    uint32_t remaining;
    uint32_t chunk;

    crc = 0xFFFFFFFFu;
    offset = 0u;
    remaining = nbytes;

    while (remaining != 0u) {
        chunk = remaining;

        if (chunk > CRC_STORAGE_CHUNK_SIZE) {
            chunk = CRC_STORAGE_CHUNK_SIZE;
        }

        if (!storage_read_bytes(storage,
                                addr + offset,
                                g_crc_storage_buf,
                                chunk)) {
            return 0;
        }

        crc = crc32_update_raw(crc, g_crc_storage_buf, chunk);

        offset += chunk;
        remaining -= chunk;
    }

    *out_crc = crc ^ 0xFFFFFFFFu;

    return 1;
}

int validate_image_slot(uint32_t slot_index, uint32_t *out_img_fail_reason)
{
    const boot_slot_desc_t *slot;
    image_header_t hdr;
    uint32_t payload_addr;
    uint32_t computed_crc;

    if (slot_index >= BOOT_SLOT_COUNT) {
    if (out_img_fail_reason != 0) {
        *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
    }
    return 0;
    }
    slot = &g_boot_slots[slot_index];

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr,
                            (uint8_t *)&hdr,
                            (uint32_t)sizeof(image_header_t))) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_STORAGE_IO;
        }
        return 0;
    }

    if (!image_header_is_valid(&hdr, slot->max_payload_size_bytes)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    payload_addr = slot->base_addr + (uint32_t)sizeof(image_header_t);

    if (!crc32_storage(slot->storage,
                       payload_addr,
                       hdr.image_size_bytes,
                       &computed_crc)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_STORAGE_IO;
        }
        return 0;
    }

    if (computed_crc != hdr.payload_crc32) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_CRC;
        }
        return 0;
    }

    if (out_img_fail_reason != 0) {
        *out_img_fail_reason = IMG_FAIL_NONE;
    }

    return 1;
}

int boot_image_from_slot(uint32_t slot_index, uint32_t *out_img_fail_reason)
{
    if (out_img_fail_reason != 0) {
        *out_img_fail_reason = IMG_FAIL_NONE;
    }

    const boot_slot_desc_t *slot;
    image_header_t hdr;
    uint8_t *dst;
    uint32_t copied_crc;

    if (slot_index >= BOOT_SLOT_COUNT) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    slot = &g_boot_slots[slot_index];

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr,
                            (uint8_t *)&hdr,
                            (uint32_t)sizeof(image_header_t))) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_STORAGE_IO;
        }
        return 0;
    } 

    if (!image_header_is_valid(&hdr, slot->max_payload_size_bytes)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    dst = (uint8_t *)(uintptr_t)hdr.load_addr;

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr + (uint32_t)sizeof(image_header_t),
                            dst,
                            hdr.image_size_bytes)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_STORAGE_IO;
        }
        return 0;
    }

    /*
    * Final safety check: verify the actual RAM payload that will be executed.
    * validate_image_slot() already checked the storage image earlier, but this
    * confirms that the final copied image is still consistent before handoff.
    */
    copied_crc = crc32_ieee(dst, hdr.image_size_bytes);

    if (copied_crc != hdr.payload_crc32) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_CRC;
        }
        return 0;
    }

    boot_cache_sync_before_jump(); //TODO
    ((entry_fn_t)(uintptr_t)hdr.entry_addr)();

    while (1) {
    }
}
