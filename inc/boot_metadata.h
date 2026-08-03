#ifndef BOOT_METADATA_H
#define BOOT_METADATA_H

#include <stdint.h>
#include "boot_public.h"

enum {
    META_SLOT_NONE = 0,
    META_SLOT_A    = 1,
    META_SLOT_B    = 2
};

void make_default_metadata(boot_metadata_t *md);

int load_active_metadata(boot_metadata_t *out_md,
                         uint32_t *out_active_slot);

int persist_metadata(boot_metadata_t *md,
                     uint32_t *io_active_slot);

int recover_from_incomplete_boot_slot(boot_metadata_t *md,
                                      uint32_t slot_index);

int normalize_slot_state(boot_metadata_t *md,
                         uint32_t slot_index);

int apply_slot_validation_result(boot_metadata_t *md,
                                 uint32_t slot_index,
                                 int image_valid,
                                 uint32_t image_fail_reason);

int normalize_multiple_pending_normals(boot_metadata_t *md);

#endif /* BOOT_METADATA_H */