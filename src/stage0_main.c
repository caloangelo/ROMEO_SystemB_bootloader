#include <stdint.h>
#include "boot_layout.h"
#include "boot_metadata.h"
#include "boot_image.h"
#include "boot_policy.h"

static void boot_hang(void)
{
    while (1) {
    }
}


void stage0_main(void)
{
    boot_metadata_t md;
    boot_metadata_t tmp_md;
    boot_metadata_t prelaunch_md;

    uint32_t active_meta_slot;
    uint32_t tmp_active_meta_slot;

    int metadata_ok;
    int metadata_dirty;
    int slot_valid[BOOT_SLOT_COUNT];
    uint32_t slot_img_fail_reason[BOOT_SLOT_COUNT];
    uint32_t i;
    uint32_t boot_slot;
    uint32_t golden_slot;

    uint32_t launch_fail_reason;

    active_meta_slot = META_SLOT_NONE;

    metadata_ok = load_active_metadata(&md, &active_meta_slot);
    if (!metadata_ok) {
        make_default_metadata(&md);
        (void)persist_metadata(&md, &active_meta_slot);
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        slot_img_fail_reason[i] = IMG_FAIL_NONE;
        slot_valid[i] = validate_image_slot(i, &slot_img_fail_reason[i]);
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
        (void)persist_metadata(&md, &active_meta_slot);
    }

    boot_slot = select_boot_slot(&md, slot_valid);

    while (boot_slot != BOOT_SLOT_NONE) {

        prelaunch_md = md;

        tmp_md = md;
        tmp_active_meta_slot = active_meta_slot;

        prepare_metadata_for_slot_boot(&tmp_md, boot_slot);

        if (persist_metadata(&tmp_md, &tmp_active_meta_slot)) {
            md = tmp_md;
            active_meta_slot = tmp_active_meta_slot;
        } else {
            /*
            * Do not boot a normal image if its boot attempt was not recorded.
            * Try golden instead.
            */
            if (g_boot_slots[boot_slot].role == SLOT_ROLE_NORMAL) {
                golden_slot = select_golden_fallback_slot(slot_valid);

                if (golden_slot == BOOT_SLOT_NONE) {
                    boot_hang();
                }

                boot_slot = golden_slot;
                continue;
            }
        }

        launch_fail_reason = IMG_FAIL_NONE;

        if (!boot_image_from_slot(boot_slot, &launch_fail_reason)) {
            /*
            * The slot passed the earlier validation scan, but failed during the
            * final launch phase. Remove it from current candidates and try golden.
            */
            slot_valid[boot_slot] = 0;

            if (launch_fail_reason == IMG_FAIL_STORAGE_IO) {
                uint32_t rollback_gen_cnt;
                /*
                * The pre-boot metadata update may already have been persisted.
                * Roll back the semantic state, but keep the latest generation base
                * so the rollback persist becomes strictly newer than the failed
                * pre-boot metadata copy.
                */
                rollback_gen_cnt = md.generation_counter;

                md = prelaunch_md;
                md.generation_counter = rollback_gen_cnt;
            }

            metadata_dirty = apply_slot_validation_result(&md,
                                                        boot_slot,
                                                        0,
                                                        launch_fail_reason);

            if (metadata_dirty != 0) {
                (void)persist_metadata(&md, &active_meta_slot);
            }

            golden_slot = select_golden_fallback_slot(slot_valid);

            if (golden_slot == BOOT_SLOT_NONE) {
                boot_hang();
            }

            boot_slot = golden_slot;
            continue;
        }

        /*
        * If boot_image_from_slot() returns success, something unexpected happened,
        * because successful image launch should not return to Stage-0.
        */
        boot_hang();
    }

    boot_hang();
}