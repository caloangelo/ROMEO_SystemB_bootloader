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

typedef void (*entry_fn_t)(void);

enum {
    IMG_FAIL_NONE       = 0,
    IMG_FAIL_BAD_HEADER = 1,
    IMG_FAIL_BAD_CRC    = 2
};

enum {
    META_SLOT_NONE = 0,
    META_SLOT_A    = 1,
    META_SLOT_B    = 2
};

enum {
    SUSPECT_BOOT_LIMIT = 2u
};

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

static const image_header_t *get_image_header(uint32_t image_base_addr)
{
    return (const image_header_t *)(uintptr_t)image_base_addr;
}

static const uint8_t *get_image_payload(uint32_t image_base_addr)
{
    return (const uint8_t *)(uintptr_t)(image_base_addr + sizeof(image_header_t));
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

static int image_header_is_valid(const image_header_t *hdr)
{
    if (hdr->magic != IMAGE_MAGIC) {
        return 0;
    }

    if (hdr->header_version != IMAGE_HEADER_VERSION) {
        return 0;
    }

    if ((hdr->image_size_bytes == 0u) ||
        (hdr->image_size_bytes > EXEC_RAM_MAX_SIZE)) {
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

static int validate_image_at(uint32_t image_base_addr, uint32_t *out_img_fail_reason)
{
    const image_header_t *hdr;
    const uint8_t *payload;
    uint32_t computed_crc;

    hdr = get_image_header(image_base_addr);

    if (!image_header_is_valid(hdr)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    payload = get_image_payload(image_base_addr);
    computed_crc = crc32_ieee(payload, hdr->image_size_bytes);

    if (computed_crc != hdr->payload_crc32) {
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

static uint32_t map_img_fail_reason(uint32_t img_fail_reason)
{
    if (img_fail_reason == IMG_FAIL_BAD_HEADER) {
        return FAIL_REASON_IMAGE_BAD_HEADER;
    }

    if (img_fail_reason == IMG_FAIL_BAD_CRC) {
        return FAIL_REASON_IMAGE_BAD_CRC;
    }

    return FAIL_REASON_NONE;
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

static void make_default_metadata(boot_metadata_t *md)
{
    uint32_t i;

    md->magic              = META_MAGIC;
    md->version            = META_VERSION;
    md->generation_counter = 0u;
    md->crc32              = 0u;

    md->last_booted_slot   = BOOT_SLOT_NONE;
    md->reserved0          = 0u;
    md->reserved1          = 0u;
    md->reserved2          = 0u;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        md->slot[i].state               = SLOT_STATE_INVALID;
        md->slot[i].tries_remaining     = 0u;
        md->slot[i].boot_in_progress    = 0u;
        md->slot[i].last_fail_reason    = FAIL_REASON_META_INVALID;
        md->slot[i].runtime_reset_count = 0u;
        md->slot[i].runtime_fail_reason = 0u;
    }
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

static int recover_from_incomplete_boot_slot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if ((sm->state == SLOT_STATE_PENDING) &&
        (sm->boot_in_progress != 0u) &&
        (md->last_booted_slot == slot_index)) {

        sm->boot_in_progress = 0u;
        sm->last_fail_reason = FAIL_REASON_UNCONFIRMED_BOOT;

        if (sm->tries_remaining == 0u) {
            sm->state = SLOT_STATE_INVALID;
        }

        return 1;
    }

    if (sm->boot_in_progress != 0u) {
        sm->boot_in_progress = 0u;
        return 1;
    }

    return 0;
}

/*
Properties "boot_in_progress" and "tries_remaining" == 0 is indicating a slot that won't be booted again
The same slot can't logically have the state set to PENDING
*/
static int normalize_slot_state(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if ((sm->state == SLOT_STATE_PENDING) &&
        (sm->boot_in_progress == 0u) &&
        (sm->tries_remaining == 0u)) {

        sm->state               = SLOT_STATE_INVALID;
        sm->last_fail_reason    = FAIL_REASON_UNCONFIRMED_BOOT;
        sm->runtime_reset_count = 0u;
        sm->runtime_fail_reason = 0u;
        return 1;
    }

    if ((sm->state == SLOT_STATE_SUSPECT) &&
        (sm->runtime_reset_count >= SUSPECT_BOOT_LIMIT)) {

        sm->state            = SLOT_STATE_INVALID;
        sm->tries_remaining  = 0u;
        sm->boot_in_progress = 0u;

        if (sm->last_fail_reason == FAIL_REASON_NONE) {
            sm->last_fail_reason = FAIL_REASON_UNCONFIRMED_BOOT;
        }

        return 1;
    }

    return 0;
}

static int apply_slot_validation_result(boot_metadata_t *md,
                                        uint32_t slot_index,
                                        int image_valid,
                                        uint32_t image_fail_reason)
{
    boot_slot_metadata_t *sm;
    uint32_t slot_role;
    uint32_t new_state;
    uint32_t new_tries_remaining;
    uint32_t new_boot_in_progress;
    uint32_t new_fail_reason;
    uint32_t new_runtime_reset_count;
    uint32_t new_runtime_fail_reason;

    sm = &md->slot[slot_index];
    slot_role = g_boot_slots[slot_index].role;

    if (image_valid != 0) {
        if (slot_role == SLOT_ROLE_GOLDEN) {
            new_state               = SLOT_STATE_CONFIRMED;
            new_tries_remaining     = 0u;
            new_boot_in_progress    = 0u;
            new_fail_reason         = FAIL_REASON_NONE;
            new_runtime_reset_count = 0u;
            new_runtime_fail_reason = 0u;

            if ((sm->state != new_state) ||
                (sm->tries_remaining != new_tries_remaining) ||
                (sm->boot_in_progress != new_boot_in_progress) ||
                (sm->last_fail_reason != new_fail_reason) ||
                (sm->runtime_reset_count != new_runtime_reset_count) ||
                (sm->runtime_fail_reason != new_runtime_fail_reason)) {

                sm->state               = new_state;
                sm->tries_remaining     = new_tries_remaining;
                sm->boot_in_progress    = new_boot_in_progress;
                sm->last_fail_reason    = new_fail_reason;
                sm->runtime_reset_count = new_runtime_reset_count;
                sm->runtime_fail_reason = new_runtime_fail_reason;
                return 1;
            }
        }

        return 0;
    }

    new_fail_reason = map_img_fail_reason(image_fail_reason);
    new_state = SLOT_STATE_INVALID;
    new_tries_remaining = 0u;
    new_boot_in_progress = 0u;
    new_runtime_reset_count = 0u;
    new_runtime_fail_reason = 0u;

    if ((sm->state != new_state) ||
        (sm->tries_remaining != new_tries_remaining) ||
        (sm->boot_in_progress != new_boot_in_progress) ||
        (sm->last_fail_reason != new_fail_reason) ||
        (sm->runtime_reset_count != new_runtime_reset_count) ||
        (sm->runtime_fail_reason != new_runtime_fail_reason)) {

        sm->state               = new_state;
        sm->tries_remaining     = new_tries_remaining;
        sm->boot_in_progress    = new_boot_in_progress;
        sm->last_fail_reason    = new_fail_reason;
        sm->runtime_reset_count = new_runtime_reset_count;
        sm->runtime_fail_reason = new_runtime_fail_reason;
        return 1;
    }

    return 0;
}

static int normalize_multiple_pending_normals(boot_metadata_t *md)
{
    uint32_t i;
    uint32_t pending_count;
    int slots_changed;

    pending_count = 0u;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_NORMAL) &&
            (md->slot[i].state == SLOT_STATE_PENDING)) {
            pending_count += 1u;
        }
    }

    if (pending_count <= 1u) {
        return 0;
    }

    slots_changed = 0;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_NORMAL) &&
            (md->slot[i].state == SLOT_STATE_PENDING)) {

            md->slot[i].state               = SLOT_STATE_INVALID;
            md->slot[i].tries_remaining     = 0u;
            md->slot[i].boot_in_progress    = 0u;
            md->slot[i].last_fail_reason    = FAIL_REASON_META_INVALID;
            md->slot[i].runtime_reset_count = 0u;
            md->slot[i].runtime_fail_reason = 0u;
            slots_changed = 1;
        }
    }

    return slots_changed;
}

static int slot_is_candidate(const boot_metadata_t *md,
                             uint32_t slot_index,
                             int image_valid,
                             uint32_t required_role,
                             uint32_t required_state)
{
    const boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if (g_boot_slots[slot_index].role != required_role) {
        return 0;
    }

    if (image_valid == 0) {
        return 0;
    }

    if (sm->state != required_state) {
        return 0;
    }

    if ((required_state == SLOT_STATE_PENDING) &&
        ((sm->boot_in_progress != 0u) || (sm->tries_remaining == 0u))) {
        return 0;
    }

    if ((required_state == SLOT_STATE_SUSPECT) &&
        (sm->runtime_reset_count >= SUSPECT_BOOT_LIMIT)) {
        return 0;
    }

    return 1;
}

static uint32_t select_boot_slot(const boot_metadata_t *md,
                                 const int slot_valid[BOOT_SLOT_COUNT])
{
    uint32_t i;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_PENDING)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_CONFIRMED)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_SUSPECT)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_GOLDEN) &&
            (slot_valid[i] != 0)) {
            return i;
        }
    }

    return BOOT_SLOT_NONE;
}

static int slot_requires_confirmation(uint32_t slot_index)
{
    if (g_boot_slots[slot_index].role == SLOT_ROLE_NORMAL) {
        return 1;
    }

    return 0;
}

static void prepare_metadata_for_slot_boot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if (slot_requires_confirmation(slot_index) != 0) {
        if (sm->state == SLOT_STATE_PENDING) {
            sm->tries_remaining -= 1u;
            sm->boot_in_progress = 1u;
        } else {
            sm->boot_in_progress = 0u;
        }

        if (sm->state == SLOT_STATE_SUSPECT) {
            sm->runtime_reset_count += 1u;
        }

        sm->last_fail_reason = FAIL_REASON_NONE;
    } else {
        sm->boot_in_progress = 0u;
    }

    md->last_booted_slot = slot_index;
}

static void boot_image_from_slot(uint32_t slot_index)
{
    uint32_t image_base_addr;
    const image_header_t *hdr;
    const uint8_t *src;
    uint8_t *dst;

    image_base_addr = g_boot_slots[slot_index].base_addr;

    hdr = get_image_header(image_base_addr);
    src = get_image_payload(image_base_addr);
    dst = (uint8_t *)(uintptr_t)hdr->load_addr;

    copy_bytes(src, dst, hdr->image_size_bytes);

    ((entry_fn_t)(uintptr_t)hdr->entry_addr)();

    while (1) {
        /* should never return */
    }
}

void stage0_main(void)
{
    boot_metadata_t md;
    uint32_t active_meta_slot;
    int metadata_ok;
    int metadata_dirty;
    int slot_valid[BOOT_SLOT_COUNT];
    uint32_t slot_img_fail_reason[BOOT_SLOT_COUNT];
    uint32_t i;
    uint32_t boot_slot;

    active_meta_slot = META_SLOT_NONE;

    metadata_ok = load_active_metadata(&md, &active_meta_slot);
    if (!metadata_ok) {
        make_default_metadata(&md);
        persist_metadata(&md, &active_meta_slot);
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        slot_img_fail_reason[i] = IMG_FAIL_NONE;
        slot_valid[i] = validate_image_at(g_boot_slots[i].base_addr,
                                          &slot_img_fail_reason[i]);
    }

    metadata_dirty = 0;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        metadata_dirty |= recover_from_incomplete_boot_slot(&md, i);
        metadata_dirty |= normalize_slot_state(&md, i);
        metadata_dirty |= apply_slot_validation_result(&md,
                                                       i,
                                                       slot_valid[i],
                                                       slot_img_fail_reason[i]);
    }

    metadata_dirty |= normalize_multiple_pending_normals(&md);

    if (metadata_dirty != 0) {
        persist_metadata(&md, &active_meta_slot);
    }

    boot_slot = select_boot_slot(&md, slot_valid);

    if (boot_slot != BOOT_SLOT_NONE) {
        prepare_metadata_for_slot_boot(&md, boot_slot);
        persist_metadata(&md, &active_meta_slot);
        boot_image_from_slot(boot_slot);
    }

    while (1) {
        /* no valid image available */
    }
}