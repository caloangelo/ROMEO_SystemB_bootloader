#ifndef BOOT_POLICY_H
#define BOOT_POLICY_H

#include <stdint.h>
#include "boot_public.h"

enum {
    SUSPECT_BOOT_LIMIT = 2u
};

uint32_t select_boot_slot(const boot_metadata_t *md,
                          const int slot_valid[BOOT_SLOT_COUNT]);

void prepare_metadata_for_slot_boot(boot_metadata_t *md,
                                    uint32_t slot_index);


uint32_t select_golden_fallback_slot(const int slot_valid[BOOT_SLOT_COUNT]);

#endif /* BOOT_POLICY_H */