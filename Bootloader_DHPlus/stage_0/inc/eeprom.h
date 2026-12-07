#ifndef EEPROM_H
#define EEPROM_H

#include <stdint.h>

int eeprom_read_bytes(uint32_t addr,
                      uint8_t *data,
                      uint32_t len);

int eeprom_write_bytes(uint32_t addr,
                       const uint8_t *data,
                       uint32_t len);

#endif /* EEPROM_H */