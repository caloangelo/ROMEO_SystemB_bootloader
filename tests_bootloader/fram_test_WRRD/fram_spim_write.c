#include <stdint.h>

#define SPIMCTRL_BASE      0xFFF01000u

/* DEVICE SELECT CODES*/
#define SPIM_DS_EEPROM     0u
#define SPIM_DS_FRAM1      1u
#define SPIM_DS_FRAM2      2u
#define SPIM_DS_UNUSED     3u

/* Choose target = FRAM1 */
#define SPIM_TARGET_DS     SPIM_DS_FRAM1
#define FRAM_TARGET_ADDR   0x00000100u   /* FRAM internal address */
#define READBACK_BUF_SIZE  128u


/* SPIM REGISTERS */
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

/* FRAM OP CODES */
#define FRAM_CMD_WREN       0x06u
#define FRAM_CMD_WRDI       0x04u
#define FRAM_CMD_RDSR       0x05u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u




volatile uint32_t g_test_state;
volatile uint32_t g_initial_ctrl;
volatile uint32_t g_final_ctrl;
volatile uint32_t g_initial_stat;
volatile uint32_t g_final_stat;
volatile uint32_t g_message_length;
volatile uint32_t g_compare_ok;
volatile uint32_t g_first_read_word;
volatile uint32_t g_readback_length;
volatile uint32_t g_error_flags;
volatile uint8_t g_readback[READBACK_BUF_SIZE];


/* Error flags */
#define ERR_MESSAGE_TOO_LONG    (1u << 0)


/* helpers */

static uint32_t spim_build_ctrl(uint32_t ds, int user_mode, int cs_high)
{
    uint32_t v;

    /*
     * Preserve EAS as configured by hardware/boot environment.
     * EAS = alternate scaler state.
     */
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
    /*
     * DONE is usually write-one-to-clear.
     * Writing 1 to DONE clears the DONE flag.
     */
    SPIM_REG_STAT = SPIM_STAT_DONE;
}

static void spim_wait_done(void)
{
    while ((SPIM_REG_STAT & SPIM_STAT_DONE) == 0u) {
        /* wait */
    }
}

static void spim_wait_not_busy(void)
{
    while ((SPIM_REG_STAT & SPIM_STAT_BUSY) != 0u) {
        /* wait */
    }
}

static void spim_user_select_cs(uint32_t ds, int cs_high)
{
    SPIM_REG_CTRL = spim_build_ctrl(ds, 1, cs_high);
}

static void spim_user_exit(void)
{
    /*
     * USRC = 0 exits user mode.
     * According to the VHDL, leaving user mode also forces chip select high.
     * Preserve only EAS.
     */
    SPIM_REG_CTRL = (SPIM_REG_CTRL & SPIM_CTRL_EAS);
}

static uint8_t spim_transfer_byte(uint8_t tx)
{
    spim_clear_done();

    SPIM_REG_TX = (uint32_t)tx;

    spim_wait_done();
    spim_wait_not_busy();

    return (uint8_t)(SPIM_REG_RX & 0xFFu);
}

static void fram_begin(void)
{
    /* CS low: select FRAM */
    spim_user_select_cs(SPIM_TARGET_DS, 0);
}

static void fram_end(void)
{
    /* CS high: end SPI transaction */
    spim_user_select_cs(SPIM_TARGET_DS, 1);
}

static void fram_write_enable(void)
{
    fram_begin();
    (void)spim_transfer_byte(FRAM_CMD_WREN);
    fram_end();
}

static void fram_send_24bit_addr(uint32_t addr)
{
    (void)spim_transfer_byte((uint8_t)((addr >> 16) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)((addr >> 8) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)(addr & 0xFFu));
}

static void fram_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
    fram_write_enable();

    fram_begin();

    (void)spim_transfer_byte(FRAM_CMD_WRITE);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        (void)spim_transfer_byte(*data);
        ++data;
        --len;
    }

    fram_end();
}

static void fram_read_bytes(uint32_t addr, volatile uint8_t *data, uint32_t len)
{
    fram_begin();

    (void)spim_transfer_byte(FRAM_CMD_READ);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        /*
         * During SPI read, the master must still transmit dummy bytes
         * to generate SCLK. The received byte is the useful FRAM data.
         */
        *data = spim_transfer_byte(0x00u);
        ++data;
        --len;
    }

    fram_end();
}




/* test app */

static uint32_t cstring_length(const char *s)
{
    uint32_t n = 0u;

    while (s[n] != '\0') {
        ++n;
    }

    return n;
}

static int compare_readback_with_message(volatile const uint8_t *rb,
                                         const uint8_t *msg,
                                         uint32_t len)
{
    while (len != 0u) {
        if (*rb != *msg) {
            return 0;
        }

        ++rb;
        ++msg;
        --len;
    }

    return 1;
}

static uint32_t make_first_word_from_readback(void)
{
    return (((uint32_t)g_readback[0] << 24) |
            ((uint32_t)g_readback[1] << 16) |
            ((uint32_t)g_readback[2] << 8)  |
            ((uint32_t)g_readback[3]));
}

int main(void)
{
    static const char test_message[] =
        "Hello FRAM from LEON3 bare-metal test. "
        "This uses the real SPIMCTRL register map.";

    uint32_t len;
    uint32_t i;

    g_test_state      = 0x11111111u;
    g_error_flags     = 0u;
    g_compare_ok      = 0u;
    g_first_read_word = 0u;
    g_readback_length = 0u;

    g_initial_ctrl = SPIM_REG_CTRL;
    g_initial_stat = SPIM_REG_STAT;

    /* Clear readback buffer before the test */
    for (i = 0u; i < READBACK_BUF_SIZE; ++i) {
        g_readback[i] = 0u;
    }

    /*
     * Enter user mode with selected device but CS high.
     * This selects the target device internally, but does not start
     * an SPI transaction yet.
     */
    spim_user_select_cs(SPIM_TARGET_DS, 1);

    g_test_state = 0x22222222u;

    len = cstring_length(test_message) + 1u; /* include final '\0' */
    g_message_length = len;

    if (len > READBACK_BUF_SIZE) {
        g_error_flags |= ERR_MESSAGE_TOO_LONG;
        g_test_state = 0xEEEE0001u;

        spim_user_exit();

        while (1) {
            __asm__ volatile ("nop");
        }
    }

    /*
     * Write message to FRAM.
     */
    g_test_state = 0x33333333u;
    fram_write_bytes(FRAM_TARGET_ADDR, (const uint8_t *)test_message, len);

    g_test_state = 0x44444444u;
    fram_read_bytes(FRAM_TARGET_ADDR, g_readback, len);

    g_readback_length = len;

    g_test_state = 0x55555555u;
    g_compare_ok = (uint32_t)compare_readback_with_message(
        g_readback,
        (const uint8_t *)test_message,
        len
    );

    g_first_read_word = make_first_word_from_readback();

    g_final_ctrl = SPIM_REG_CTRL;
    g_final_stat = SPIM_REG_STAT;

    spim_user_exit();

    g_test_state = 0xAAAAAAAAu; /* done */

    while (1) {
        __asm__ volatile ("nop");
    }
}