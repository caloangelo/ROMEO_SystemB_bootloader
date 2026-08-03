#include <stdint.h>
#include "boot_metadata.h"
#include "boot_layout.h"
#include "boot_mem.h"
#include "crc32.h"
#include "storage.h"
#include "boot_image.h"
#include "boot_policy.h"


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



static uint32_t map_img_fail_reason(uint32_t img_fail_reason)
{
    if (img_fail_reason == IMG_FAIL_BAD_HEADER) {
        return FAIL_REASON_IMAGE_BAD_HEADER;
    }

    if (img_fail_reason == IMG_FAIL_BAD_CRC) {
        return FAIL_REASON_IMAGE_BAD_CRC;
    }

    if (img_fail_reason == IMG_FAIL_STORAGE_IO) {
        return FAIL_REASON_STORAGE_IO;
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
        (sm->last_fail_reason != FAIL_REASON_UNCONFIRMED_BOOT) &&
        (sm->last_fail_reason != FAIL_REASON_STORAGE_IO)) {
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

static int read_metadata_copy(const boot_metadata_desc_t *desc,
                              boot_metadata_t *out_md)
{
    if (!storage_read_bytes(desc->storage,
                            desc->base_addr,
                            (uint8_t *)out_md,
                            (uint32_t)sizeof(boot_metadata_t))) {
        return 0;
    }

    return metadata_is_valid(out_md);
}

void make_default_metadata(boot_metadata_t *md)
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

int load_active_metadata(boot_metadata_t *out_md, uint32_t *out_active_slot)
{
    boot_metadata_t md_a;
    boot_metadata_t md_b;
    int a_valid;
    int b_valid;

    a_valid = read_metadata_copy(&g_boot_metadata_a, &md_a);
    b_valid = read_metadata_copy(&g_boot_metadata_b, &md_b);

    if (a_valid && b_valid) {
        if (md_a.generation_counter >= md_b.generation_counter) {
            memcpy(out_md, &md_a, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_A;
        } else {
            memcpy(out_md, &md_b, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_B;
        }
        return 1;
    }

    if (a_valid) {
        memcpy(out_md, &md_a, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_A;
        return 1;
    }

    if (b_valid) {
        memcpy(out_md, &md_b, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_B;
        return 1;
    }

    *out_active_slot = META_SLOT_NONE;
    return 0;
}

int persist_metadata(boot_metadata_t *md, uint32_t *io_active_slot)
{
    boot_metadata_t write_md;
    uint32_t dst_slot;
    const boot_metadata_desc_t *dst_desc;

    if (*io_active_slot == META_SLOT_A) {
        dst_slot = META_SLOT_B;
        dst_desc = &g_boot_metadata_b;
    } else {
        dst_slot = META_SLOT_A;
        dst_desc = &g_boot_metadata_a;
    }


    /*
    * Prepare the metadata update in a local copy.
    * The caller's metadata must not be modified unless the FRAM write succeeds.
    */

    write_md = *md;

    write_md.generation_counter += 1u;
    finalize_metadata_crc(&write_md);

    if (!storage_write_bytes(dst_desc->storage,
                             dst_desc->base_addr,
                             (const uint8_t *)&write_md,
                             (uint32_t)sizeof(boot_metadata_t))) {
        return 0;
    }

    // FRAM write succeded. Accept new md state locally
    *md = write_md;

    *io_active_slot = dst_slot;

    return 1;
}

int recover_from_incomplete_boot_slot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;
    if ((md == 0) || (slot_index >= BOOT_SLOT_COUNT)) {
        return 0;
    }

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
int normalize_slot_state(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    if ((md == 0) || (slot_index >= BOOT_SLOT_COUNT)) {
        return 0;
    }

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

int apply_slot_validation_result(boot_metadata_t *md,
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

    if ((md == 0) || (slot_index >= BOOT_SLOT_COUNT)) {
        return 0;
    }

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

    if (sm->state == SLOT_STATE_EMPTY) {
    return 0;
    }

    new_fail_reason = map_img_fail_reason(image_fail_reason);

    if (new_fail_reason == FAIL_REASON_STORAGE_IO) {

        /*
        * Storage I/O failure means the slot cannot be trusted for this boot,
        * but it does not prove that the stored image is corrupt.
        *
        * Therefore:
        * - do not change state to INVALID;
        * - do not destroy tries_remaining;
        * - do not clear runtime history;
        * - only record the reason and clear boot_in_progress.
        */
        if ((sm->last_fail_reason != new_fail_reason) ||
            (sm->boot_in_progress != 0u)) {

            sm->last_fail_reason = new_fail_reason;
            sm->boot_in_progress = 0u;
            return 1;
        }

        return 0;
    }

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

int normalize_multiple_pending_normals(boot_metadata_t *md)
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
