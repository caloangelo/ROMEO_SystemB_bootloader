#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

uint32_t crc32_update_raw(uint32_t crc,
                          const uint8_t *data,
                          uint32_t nbytes);

uint32_t crc32_ieee(const uint8_t *data,
                    uint32_t nbytes);

#endif /* CRC32_H */