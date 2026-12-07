#ifndef SPIMCTRL_H
#define SPIMCTRL_H

#include <stdint.h>

#define SPIM_DS_EEPROM  0u
#define SPIM_DS_FRAM1   1u
#define SPIM_DS_FRAM2   2u
#define SPIM_DS_UNUSED  3u

void spim_user_select_cs(uint32_t ds, int cs_high);
int spim_user_exit(void);
int spim_transfer_byte(uint8_t tx, uint8_t *out_rx);

#endif /* SPIMCTRL_H */