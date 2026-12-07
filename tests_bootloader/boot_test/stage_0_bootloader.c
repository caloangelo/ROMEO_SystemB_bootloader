#include <stdint.h>

#define SLOT0_BASE_ADDR       0x00010000u
#define APP_LOAD_ADDR         0x40000000u
#define APP_MAX_SIZE_BYTES    (112u * 1024u) /* 112KB */

#define IMAGE_MAGIC           0x494D4731u   /* "IMG1" */
#define IMAGE_HEADER_VERSION  0x00000001u

typedef struct {
    uint32_t magic;
    uint32_t header_version;
    uint32_t image_size_bytes;
    uint32_t load_addr;
    uint32_t entry_addr;
    uint32_t payload_crc32;
    uint32_t reserved1;
    uint32_t reserved2;
} image_header_t;

typedef void (*entry_fn_t)(void);

static void copy_bytes(const uint8_t *src, uint8_t *dst, uint32_t nbytes)
{
    while (nbytes--) {
        *dst++ = *src++;
    }
}

static uint32_t crc32_ieee(const uint8_t *data, uint32_t nbytes)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < nbytes; ++i) {
        crc ^= (uint32_t)data[i];

        for (j = 0; j < 8u; ++j) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

static int header_is_valid(const image_header_t *hdr)
{
    if (hdr->magic != IMAGE_MAGIC) {
        return 0;
    }

    if (hdr->header_version != IMAGE_HEADER_VERSION) {
        return 0;
    }

    if (hdr->image_size_bytes == 0u || hdr->image_size_bytes > APP_MAX_SIZE_BYTES) {
        return 0;
    }

    if (hdr->load_addr != APP_LOAD_ADDR) {
        return 0;
    }

    if (hdr->entry_addr != APP_LOAD_ADDR) {
        return 0;
    }

    return 1;
}

void stage0_main(void)
{
    const image_header_t *hdr = (const image_header_t *)SLOT0_BASE_ADDR;
    const uint8_t *src = (const uint8_t *)(SLOT0_BASE_ADDR + sizeof(image_header_t));
    uint8_t *dst = (uint8_t *)(uintptr_t)hdr->load_addr;
    uint32_t computed_crc;

    if (!header_is_valid(hdr)) {
        while (1) {
            /* invalid image header */
        }
    }

    computed_crc = crc32_ieee(src, hdr->image_size_bytes);

    if (computed_crc != hdr->payload_crc32) {
        while (1) {
            /* payload CRC mismatch */
        }
    }

    copy_bytes(src, dst, hdr->image_size_bytes);

    ((entry_fn_t)(uintptr_t)hdr->entry_addr)();

    while (1) {
        /* should never return */
    }
}