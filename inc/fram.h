#ifndef FRAM_H
#define FRAM_H

#include <stdint.h>

int fram_read_bytes(uint32_t ds,
                    uint32_t addr,
                    uint8_t *data,
                    uint32_t len);

int fram_write_bytes(uint32_t ds,
                     uint32_t addr,
                     const uint8_t *data,
                     uint32_t len);

#endif /* FRAM_H */