#include <stdint.h>
#include "boot_layout.h"
void *memcpy(void *dst, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--) {
        *d++ = *s++;
    }

    return dst;
}

#define GRGPIO_BASE 0x80000700u

/*
 * This binary is tied to one exact boot slot.
 * Change to 3u if this image is meant for normal slot 1.
 *
 * Slot map currently assumed:
 *   0 = golden 0
 *   1 = golden 1
 *   2 = normal 0
 *   3 = normal 1
 */
#define THIS_IMAGE_SLOT 2u

volatile uint32_t * const gpioregs = (volatile uint32_t *)GRGPIO_BASE;

/* must be placed in .bss and start at zero */
static volatile uint32_t bss_probe;

enum {
    META_SLOT_NONE = 0,
    META_SLOT_A    = 1,
    META_SLOT_B    = 2
};

enum {
    RUNTIME_FAIL_NONE = 0,
    RUNTIME_FAIL_TEST = 1
};

static void delay(volatile uint32_t count)
{
    while (count--) {
        __asm__ volatile ("nop");
    }
}

static void copy_bytes(const uint8_t *src, uint8_t *dst, uint32_t nbytes)
{
    while (nbytes--) {
        *dst++ = *src++;
    }
}

static void write_bytes_to_addr(uint32_t dst_addr, const uint8_t *src, uint32_t nbytes)
{
    uint8_t *dst = (uint8_t *)(uintptr_t)dst_addr;
    copy_bytes(src, dst, nbytes);
}

static uint32_t crc32_ieee(const uint8_t *data, uint32_t nbytes)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < nbytes; ++i) {
        crc ^= (uint32_t)data[i];

        for (j = 0u; j < 8u; ++j) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

static const boot_metadata_t *get_metadata_ptr(uint32_t meta_base_addr)
{
    return (const boot_metadata_t *)(uintptr_t)meta_base_addr;
}

static uint32_t compute_metadata_crc(const boot_metadata_t *md)
{
    boot_metadata_t temp;

    memcpy(&temp, md, (unsigned int)sizeof(boot_metadata_t));
    temp.crc32 = 0u;

    return crc32_ieee((const uint8_t *)&temp, (uint32_t)sizeof(boot_metadata_t));
}

static void finalize_metadata_crc(boot_metadata_t *md)
{
    md->crc32 = 0u;
    md->crc32 = compute_metadata_crc(md);
}

static int slot_metadata_fields_are_valid(const boot_slot_metadata_t *sm)
{
    if ((sm->state != SLOT_STATE_EMPTY) &&
        (sm->state != SLOT_STATE_PENDING) &&
        (sm->state != SLOT_STATE_CONFIRMED) &&
        (sm->state != SLOT_STATE_SUSPECT) &&
        (sm->state != SLOT_STATE_INVALID)) {
        return 0;
    }

    if (sm->boot_in_progress > 1u) {
        return 0;
    }

    if (sm->tries_remaining > BOOT_TRIES_INITIAL) {
        return 0;
    }

    if ((sm->last_fail_reason != FAIL_REASON_NONE) &&
        (sm->last_fail_reason != FAIL_REASON_META_INVALID) &&
        (sm->last_fail_reason != FAIL_REASON_IMAGE_BAD_HEADER) &&
        (sm->last_fail_reason != FAIL_REASON_IMAGE_BAD_CRC) &&
        (sm->last_fail_reason != FAIL_REASON_UNCONFIRMED_BOOT)) {
        return 0;
    }

    return 1;
}

static int metadata_fields_are_valid(const boot_metadata_t *md)
{
    uint32_t i;

    if (md->magic != META_MAGIC) {
        return 0;
    }

    if (md->version != META_VERSION) {
        return 0;
    }

    if ((md->last_booted_slot != BOOT_SLOT_NONE) &&
        (md->last_booted_slot >= BOOT_SLOT_COUNT)) {
        return 0;
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (!slot_metadata_fields_are_valid(&md->slot[i])) {
            return 0;
        }
    }

    return 1;
}

static int metadata_is_valid(const boot_metadata_t *md)
{
    uint32_t expected_crc;

    if (!metadata_fields_are_valid(md)) {
        return 0;
    }

    expected_crc = compute_metadata_crc(md);

    if (expected_crc != md->crc32) {
        return 0;
    }

    return 1;
}

static int load_active_metadata(boot_metadata_t *out_md, uint32_t *out_active_slot)
{
    const boot_metadata_t *md_a;
    const boot_metadata_t *md_b;
    int a_valid;
    int b_valid;

    md_a = get_metadata_ptr(FRAM_META_A_BASE);
    md_b = get_metadata_ptr(FRAM_META_B_BASE);

    a_valid = metadata_is_valid(md_a);
    b_valid = metadata_is_valid(md_b);

    if (a_valid && b_valid) {
        if (md_a->generation_counter >= md_b->generation_counter) {
            memcpy(out_md, md_a, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_A;
        } else {
            memcpy(out_md, md_b, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_B;
        }
        return 1;
    }

    if (a_valid) {
        memcpy(out_md, md_a, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_A;
        return 1;
    }

    if (b_valid) {
        memcpy(out_md, md_b, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_B;
        return 1;
    }

    *out_active_slot = META_SLOT_NONE;
    return 0;
}

static void persist_metadata(boot_metadata_t *md, uint32_t *io_active_slot)
{
    uint32_t dst_slot;
    uint32_t dst_addr;

    if (*io_active_slot == META_SLOT_A) {
        dst_slot = META_SLOT_B;
    } else {
        dst_slot = META_SLOT_A;
    }

    md->generation_counter += 1u;
    finalize_metadata_crc(md);

    if (dst_slot == META_SLOT_A) {
        dst_addr = FRAM_META_A_BASE;
    } else {
        dst_addr = FRAM_META_B_BASE;
    }

    write_bytes_to_addr(dst_addr,
                        (const uint8_t *)md,
                        (uint32_t)sizeof(boot_metadata_t));

    *io_active_slot = dst_slot;
}

static int img_boot_slots_matching(uint32_t booted_slot)
{
    if (booted_slot != THIS_IMAGE_SLOT) {
        return 0;
    }

    if (booted_slot >= BOOT_SLOT_COUNT) {
        return 0;
    }

    return 1;
}

static void confirm_this_image_if_needed(void)
{
    boot_metadata_t md;
    uint32_t active_slot;
    uint32_t booted_slot;
    int metadata_ok;

    active_slot = META_SLOT_NONE;
    metadata_ok = load_active_metadata(&md, &active_slot);
    if (!metadata_ok) {
        return;
    }

    booted_slot = md.last_booted_slot;

    /*
     * Slot-specific check:
     * this binary confirms itself only if stage-0 says it was booted
     * from the exact slot it belongs to.
     */
    if (!img_boot_slots_matching(booted_slot)) {
        return;
    }

    /*
     * Confirm only if stage-0 launched this slot as a pending/trial boot.
     */
    if (md.slot[booted_slot].state != SLOT_STATE_PENDING) {
        return;
    }

    if (md.slot[booted_slot].boot_in_progress == 0u) {
        return;
    }

    md.slot[booted_slot].state               = SLOT_STATE_CONFIRMED;
    md.slot[booted_slot].tries_remaining     = 0u;
    md.slot[booted_slot].boot_in_progress    = 0u;
    md.slot[booted_slot].last_fail_reason    = FAIL_REASON_NONE;
    md.slot[booted_slot].runtime_reset_count = 0u;
    md.slot[booted_slot].runtime_fail_reason = RUNTIME_FAIL_NONE;

    persist_metadata(&md, &active_slot);
}

static void report_runtime_failure(uint32_t runtime_fail_reason)
{
    boot_metadata_t md;
    uint32_t active_slot;
    uint32_t booted_slot;
    int metadata_ok;

    active_slot = META_SLOT_NONE;
    metadata_ok = load_active_metadata(&md, &active_slot);
    if (!metadata_ok) {
        return;
    }

    booted_slot = md.last_booted_slot;

    if (!img_boot_slots_matching(booted_slot)) {
        return;
    }

    if ((md.slot[booted_slot].state != SLOT_STATE_CONFIRMED) &&
        (md.slot[booted_slot].state != SLOT_STATE_SUSPECT)) {
        return;
    }

    md.slot[booted_slot].state               = SLOT_STATE_SUSPECT;
    md.slot[booted_slot].boot_in_progress    = 0u;
    md.slot[booted_slot].runtime_fail_reason = runtime_fail_reason;

    persist_metadata(&md, &active_slot);
}

int main(void)
{
    const uint32_t LED5_BIT = 1u << 0;

    /* gpio bit 0 as output */
    gpioregs[2] = LED5_BIT;

    /* if .bss was NOT cleared, show a different behavior */
    if (bss_probe != 0u) {
        while (1) {
            gpioregs[1] = LED5_BIT;   /* steady ON = startup problem */
        }
    }

    confirm_this_image_if_needed();

    while (1) {
        gpioregs[1] = LED5_BIT;  /* high */
        delay(4000000);
        gpioregs[1] = 0;         /* low */
        delay(4000000);

        /*
         * report_runtime_failure(RUNTIME_FAIL_TEST);
         * while (1) { }
         */
    }
}