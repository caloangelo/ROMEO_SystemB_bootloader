#include <stdint.h>
#include "storage.h"
#include "boot_layout.h"
#include "spimctrl.h"
#include "fram.h"
#include "eeprom.h"


static uint32_t storage_to_spim_ds(uint32_t storage)
{
    if (storage == BOOT_STORAGE_FRAM1) {
        return SPIM_DS_FRAM1;
    }

    if (storage == BOOT_STORAGE_FRAM2) {
        return SPIM_DS_FRAM2;
    }

    return SPIM_DS_EEPROM;
}



int storage_read_bytes(uint32_t storage,
                              uint32_t addr,
                              uint8_t *data,
                              uint32_t len)
{
    if (len == 0u) {
        return 1;
    }

    if (storage == BOOT_STORAGE_EEPROM) {
        return eeprom_read_bytes(addr, data, len);
    }

    if ((storage == BOOT_STORAGE_FRAM1) ||
        (storage == BOOT_STORAGE_FRAM2)) {
        return fram_read_bytes(storage_to_spim_ds(storage), addr, data, len);
    }

    return 0;
}



int storage_write_bytes(uint32_t storage,
                               uint32_t addr,
                               const uint8_t *data,
                               uint32_t len)
{
    if (len == 0u) {
        return 1;
    }

    if ((storage == BOOT_STORAGE_FRAM1) ||
        (storage == BOOT_STORAGE_FRAM2)) {
        return fram_write_bytes(storage_to_spim_ds(storage), addr, data, len);
    }

    if (storage == BOOT_STORAGE_EEPROM) {
        return eeprom_write_bytes(addr, data, len);
    }

    return 0;
}