#include <stdint.h>
#include "fram.h"
#include "spimctrl.h"
#include "boot_layout.h"

#define FRAM_CMD_WREN       0x06u
#define FRAM_CMD_WRDI       0x04u
#define FRAM_CMD_RDSR       0x05u
#define FRAM_CMD_WRSR       0x01u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u


static int storage_range_is_valid(uint32_t addr,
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

static int fram_ds_is_valid(uint32_t ds)
{
    if (ds == SPIM_DS_FRAM1) {
        return 1;
    }

    if (ds == SPIM_DS_FRAM2) {
        return 1;
    }

    return 0;
}

static void fram_begin(uint32_t ds)
{
    spim_user_select_cs(ds, 0);
}

static void fram_end(uint32_t ds)
{
    spim_user_select_cs(ds, 1);
}

static int fram_write_enable(uint32_t ds)
{
    fram_begin(ds);

    if (!spim_transfer_byte(FRAM_CMD_WREN, 0)) {
        fram_end(ds);
        (void)spim_user_exit();
        return 0;
    }

    fram_end(ds);

    return 1;
}

static int fram_send_24bit_addr(uint32_t addr)
{
    if (!spim_transfer_byte((uint8_t)((addr >> 16) & 0xFFu), 0)) {
        return 0;
    }

    if (!spim_transfer_byte((uint8_t)((addr >> 8) & 0xFFu), 0)) {
        return 0;
    }

    if (!spim_transfer_byte((uint8_t)(addr & 0xFFu), 0)) {
        return 0;
    }

    return 1;
}


int fram_read_bytes(uint32_t ds,
                           uint32_t addr,
                           uint8_t *data,
                           uint32_t len)
{

    if ((data == 0) && (len != 0u)) {
        return 0;
    }

    if (!storage_range_is_valid(addr, len, FRAM_DEVICE_SIZE_BYTES)) {
        return 0;
    }

    if (!fram_ds_is_valid(ds)) {
        spim_user_exit();
        return 0;
    }

    spim_user_select_cs(ds, 1);

    fram_begin(ds);

    if (!spim_transfer_byte(FRAM_CMD_READ, 0)) {
        fram_end(ds);
        (void)spim_user_exit();
        return 0;
    }

    if (!fram_send_24bit_addr(addr)) {
        fram_end(ds);
        (void)spim_user_exit();
        return 0;
    }


    while (len != 0u) {
        if (!spim_transfer_byte(0x00u, data)) {
            fram_end(ds);
            (void)spim_user_exit();
            return 0;
        }

        ++data;
        --len;
    }

    fram_end(ds);

    if (!spim_user_exit()) {
        return 0;
    }

    return 1;

}



int fram_write_bytes(uint32_t ds,
                     uint32_t addr,
                     const uint8_t *data,
                     uint32_t len)
{

    if ((data == 0) && (len != 0u)) {
        return 0;
    }

    if (!storage_range_is_valid(addr, len, FRAM_DEVICE_SIZE_BYTES)) {
        return 0;
    }

    if (!fram_ds_is_valid(ds)) {
        (void)spim_user_exit();
        return 0;
    }

    spim_user_select_cs(ds, 1);

    if (!fram_write_enable(ds)) {
        return 0;
    }

    fram_begin(ds);

    if (!spim_transfer_byte(FRAM_CMD_WRITE, 0)) {
        fram_end(ds);
        (void)spim_user_exit();
        return 0;
    }

    if (!fram_send_24bit_addr(addr)) {
        fram_end(ds);
        (void)spim_user_exit();
        return 0;
    }

    while (len != 0u) {
        if (!spim_transfer_byte(*data, 0)) {
            fram_end(ds);
            (void)spim_user_exit();
            return 0;
        }

        ++data;
        --len;
    }

    fram_end(ds);

    if (!spim_user_exit()) {
        return 0;
    }

    return 1;
}
