

#include <stdint.h>
#include "crc32.h"  


uint32_t crc32_update_raw(uint32_t crc, const uint8_t *data, uint32_t nbytes)
{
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

    return crc;
}

uint32_t crc32_ieee(const uint8_t *data, uint32_t nbytes)
{
    return crc32_update_raw(0xFFFFFFFFu, data, nbytes) ^ 0xFFFFFFFFu;
}
