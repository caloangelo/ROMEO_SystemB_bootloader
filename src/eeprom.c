#include <stdint.h>
#include "eeprom.h"
#include "spimctrl.h"
#include "boot_layout.h"


static int eeprom_range_is_valid(uint32_t addr,
                                 uint32_t len,
                                 uint32_t device_size)
{
    if (len == 0u) {
        return 1;
    }

    if (addr >= device_size) {
        return 0;
    }

    if (len > (device_size - addr)) {
        return 0;
    }

    return 1;
}


int eeprom_read_bytes(uint32_t addr, uint8_t *data, uint32_t len)
{
    
    volatile const uint8_t *src;

    if (!eeprom_range_is_valid(addr, len, EEPROM_MAPPED_SIZE_BYTES)) {
        return 0;
    }

    if (!spim_user_exit()) {
        return 0;
    }
    
    if ((data == 0) && (len != 0u)) {
        return 0;
    }

    src = (volatile const uint8_t *)(uintptr_t)addr;

    while (len != 0u) {
        *data = *src;
        ++data;
        ++src;
        --len;
    }

    return 1;
}

int eeprom_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
    
    // unimplemented --> Stage0 not supposed to write on EEPROM
    (void)addr;
    (void)data;
    (void)len;

    spim_user_exit();

    return 0;
}