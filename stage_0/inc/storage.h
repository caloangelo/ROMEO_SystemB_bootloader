#ifndef STORAGE_H
#define STORAGE_H

#include <stdint.h>

int storage_read_bytes(uint32_t storage,
                       uint32_t addr,
                       uint8_t *data,
                       uint32_t len);

int storage_write_bytes(uint32_t storage,
                        uint32_t addr,
                        const uint8_t *data,
                        uint32_t len);

#endif /* STORAGE_H */