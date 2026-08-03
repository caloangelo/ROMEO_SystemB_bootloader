#include <stdint.h>
#include "spimctrl.h"

#define SPIMCTRL_BASE      0xFFF01000u

#define SPIM_REG_CONF_OFF   0x00u
#define SPIM_REG_CTRL_OFF   0x04u
#define SPIM_REG_STAT_OFF   0x08u
#define SPIM_REG_RX_OFF     0x0Cu
#define SPIM_REG_TX_OFF     0x10u
#define SPIM_REG_CTRL2_OFF  0x1Cu

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define SPIM_REG_CONF   REG32(SPIMCTRL_BASE + SPIM_REG_CONF_OFF)
#define SPIM_REG_CTRL   REG32(SPIMCTRL_BASE + SPIM_REG_CTRL_OFF)
#define SPIM_REG_STAT   REG32(SPIMCTRL_BASE + SPIM_REG_STAT_OFF)
#define SPIM_REG_RX     REG32(SPIMCTRL_BASE + SPIM_REG_RX_OFF)
#define SPIM_REG_TX     REG32(SPIMCTRL_BASE + SPIM_REG_TX_OFF)
#define SPIM_REG_CTRL2  REG32(SPIMCTRL_BASE + SPIM_REG_CTRL2_OFF)

#define SPIM_CTRL_USRC      (1u << 0)
#define SPIM_CTRL_IEN       (1u << 1)
#define SPIM_CTRL_EAS       (1u << 2)
#define SPIM_CTRL_CSN       (1u << 3)
#define SPIM_CTRL_RST       (1u << 4)
#define SPIM_CTRL_DS_SHIFT  5u
#define SPIM_CTRL_DS_MASK   (3u << SPIM_CTRL_DS_SHIFT)

#define SPIM_STAT_DONE      (1u << 0)
#define SPIM_STAT_BUSY      (1u << 1)

/*
 * Timeout for SPIMCTRL polling loops.
 *
 * This value is intentionally large for a 25 MHz LEON3 prototype.
*/
#define SPIM_TIMEOUT_LOOPS  1000000u

static uint32_t spim_build_ctrl(uint32_t ds, int user_mode, int cs_high)
{
    uint32_t v;

    v = SPIM_REG_CTRL & SPIM_CTRL_EAS;

    v |= ((ds & 0x3u) << SPIM_CTRL_DS_SHIFT);

    if (user_mode) {
        v |= SPIM_CTRL_USRC;
    }

    if (cs_high) {
        v |= SPIM_CTRL_CSN;
    }

    return v;
}

static void spim_clear_done(void)
{
    SPIM_REG_STAT = SPIM_STAT_DONE;
}

static int spim_wait_done(void)
{
    uint32_t timeout;

    timeout = SPIM_TIMEOUT_LOOPS;

    while ((SPIM_REG_STAT & SPIM_STAT_DONE) == 0u) {
        if (timeout == 0u) {
            return 0;
        }

        --timeout;
    }

    return 1;
}

static int spim_wait_not_busy(void)
{
    uint32_t timeout;

    timeout = SPIM_TIMEOUT_LOOPS;

    while ((SPIM_REG_STAT & SPIM_STAT_BUSY) != 0u) {
        if (timeout == 0u) {
            return 0;
        }

        --timeout;
    }

    return 1;
}

void spim_user_select_cs(uint32_t ds, int cs_high)
{
    SPIM_REG_CTRL = spim_build_ctrl(ds, 1, cs_high);
}

int spim_user_exit(void)
{
    int ok;
    ok = spim_wait_not_busy();
    SPIM_REG_CTRL = (SPIM_REG_CTRL & SPIM_CTRL_EAS);
    return ok;
}

int spim_transfer_byte(uint8_t tx, uint8_t *out_rx)
{
    uint8_t dummy_rx;

    if (out_rx == 0) {
        out_rx = &dummy_rx;
    }

    spim_clear_done();

    SPIM_REG_TX = (uint32_t)tx;

    if (!spim_wait_done()) {
        return 0;
    }

    if (!spim_wait_not_busy()) {
        return 0;
    }

    *out_rx = (uint8_t)(SPIM_REG_RX & 0xFFu);

    return 1;
}
