#include <stdint.h>
#include "boot_policy.h"
#include "boot_layout.h"



static int slot_is_candidate(const boot_metadata_t *md,
                             uint32_t slot_index,
                             int image_valid,
                             uint32_t required_role,
                             uint32_t required_state)
{
    const boot_slot_metadata_t *sm;

    if ((md == 0) || (slot_index >= BOOT_SLOT_COUNT)) {
        return 0;
    }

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


static int slot_requires_confirmation(uint32_t slot_index)
{
    if (slot_index >= BOOT_SLOT_COUNT) {
        return 0;
    }

    if (g_boot_slots[slot_index].role == SLOT_ROLE_NORMAL) {
        return 1;
    }

    return 0;
}

uint32_t select_boot_slot(const boot_metadata_t *md,
                                 const int slot_valid[BOOT_SLOT_COUNT])
{
    if ((md == 0) || (slot_valid == 0)) {
    return BOOT_SLOT_NONE;
    }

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

void prepare_metadata_for_slot_boot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    if ((md == 0) || (slot_index >= BOOT_SLOT_COUNT)) {
    return;
    }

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

uint32_t select_golden_fallback_slot(const int slot_valid[BOOT_SLOT_COUNT])
{
    if (slot_valid == 0) {
        return BOOT_SLOT_NONE;
    }

    uint32_t i;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_GOLDEN) &&
            (slot_valid[i] != 0)) {
            return i;
        }
    }

    return BOOT_SLOT_NONE;
}
