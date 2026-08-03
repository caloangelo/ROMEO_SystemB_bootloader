#ifndef BOOT_IMAGE_H
#define BOOT_IMAGE_H

#include <stdint.h>

/* Image-validation result codes used internally by Stage-0. */
enum {
    IMG_FAIL_NONE       = 0,
    IMG_FAIL_BAD_HEADER = 1,
    IMG_FAIL_BAD_CRC    = 2,
    IMG_FAIL_STORAGE_IO = 3

};

int validate_image_slot(uint32_t slot_index,
                        uint32_t *out_img_fail_reason);

int boot_image_from_slot(uint32_t slot_index, uint32_t *out_img_fail_reason);

#endif /* BOOT_IMAGE_H */