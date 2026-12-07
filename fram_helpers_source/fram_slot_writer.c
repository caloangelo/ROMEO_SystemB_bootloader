#include <stdint.h>
#ifndef FRAM_WRITER_SOURCE_ADDR
#define FRAM_WRITER_SOURCE_ADDR 0x40000000u
#endif

#ifndef FRAM_WRITER_TARGET_ADDR
#define FRAM_WRITER_TARGET_ADDR 0x00000000u
#endif

#ifndef FRAM_WRITER_TARGET_DS
#define FRAM_WRITER_TARGET_DS 1u
#endif

#ifndef FRAM_WRITER_LENGTH
#error "Define FRAM_WRITER_LENGTH at compile time"
#endif

#define SPIMCTRL_BASE      0xFFF01000u

#define SPIM_DS_EEPROM     0u
#define SPIM_DS_FRAM1      1u
#define SPIM_DS_FRAM2      2u
#define SPIM_DS_UNUSED     3u

#define FRAM_SIZE_BYTES    0x00100000u
#define FRAM1_META_START   0x000FE000u

#define WRITE_CHUNK_SIZE   256u
#define READ_CHUNK_SIZE    256u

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

#define FRAM_CMD_WREN       0x06u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u

#define ERR_INVALID_DS          (1u << 0)
#define ERR_LENGTH_ZERO         (1u << 1)
#define ERR_FRAM_OVERFLOW       (1u << 2)
#define ERR_FRAM1_METADATA_HIT  (1u << 3)
#define ERR_VERIFY_MISMATCH     (1u << 4)

volatile uint32_t g_writer_state;
volatile uint32_t g_error_flags;

volatile uint32_t g_source_addr;
volatile uint32_t g_target_addr;
volatile uint32_t g_target_ds;
volatile uint32_t g_length;

volatile uint32_t g_bytes_written;
volatile uint32_t g_bytes_verified;

volatile uint32_t g_verify_ok;
volatile uint32_t g_mismatch_offset;
volatile uint32_t g_expected_byte;
volatile uint32_t g_actual_byte;

volatile uint32_t g_first_source_word;
volatile uint32_t g_first_read_word;

static uint8_t g_read_buf[READ_CHUNK_SIZE];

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

static void spim_wait_done(void)
{
    while ((SPIM_REG_STAT & SPIM_STAT_DONE) == 0u) {
    }
}

static void spim_wait_not_busy(void)
{
    while ((SPIM_REG_STAT & SPIM_STAT_BUSY) != 0u) {
    }
}

static void spim_user_select_cs(uint32_t ds, int cs_high)
{
    SPIM_REG_CTRL = spim_build_ctrl(ds, 1, cs_high);
}

static void spim_user_exit(void)
{
    spim_wait_not_busy();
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

static void fram_begin(uint32_t ds)
{
    spim_user_select_cs(ds, 0);
}

static void fram_end(uint32_t ds)
{
    spim_user_select_cs(ds, 1);
}

static void fram_write_enable(uint32_t ds)
{
    fram_begin(ds);
    (void)spim_transfer_byte(FRAM_CMD_WREN);
    fram_end(ds);
}

static void fram_send_24bit_addr(uint32_t addr)
{
    (void)spim_transfer_byte((uint8_t)((addr >> 16) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)((addr >> 8) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)(addr & 0xFFu));
}

static void fram_write_chunk(uint32_t ds,
                             uint32_t addr,
                             volatile const uint8_t *src,
                             uint32_t len)
{
    fram_write_enable(ds);

    fram_begin(ds);

    (void)spim_transfer_byte(FRAM_CMD_WRITE);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        (void)spim_transfer_byte(*src);
        ++src;
        --len;
    }

    fram_end(ds);
}

static void fram_read_chunk(uint32_t ds,
                            uint32_t addr,
                            uint8_t *dst,
                            uint32_t len)
{
    fram_begin(ds);

    (void)spim_transfer_byte(FRAM_CMD_READ);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        *dst = spim_transfer_byte(0x00u);
        ++dst;
        --len;
    }

    fram_end(ds);
}

static uint32_t make_word_from_bytes(volatile const uint8_t *p)
{
    return (((uint32_t)p[0] << 24) |
            ((uint32_t)p[1] << 16) |
            ((uint32_t)p[2] << 8)  |
            ((uint32_t)p[3]));
}

static int configuration_is_valid(void)
{
    uint32_t end_addr;

    if (!fram_ds_is_valid(FRAM_WRITER_TARGET_DS)) {
        g_error_flags |= ERR_INVALID_DS;
        return 0;
    }

    if (FRAM_WRITER_LENGTH == 0u) {
        g_error_flags |= ERR_LENGTH_ZERO;
        return 0;
    }

    end_addr = FRAM_WRITER_TARGET_ADDR + FRAM_WRITER_LENGTH;

    if ((end_addr < FRAM_WRITER_TARGET_ADDR) ||
        (end_addr > FRAM_SIZE_BYTES)) {
        g_error_flags |= ERR_FRAM_OVERFLOW;
        return 0;
    }

    if ((FRAM_WRITER_TARGET_DS == SPIM_DS_FRAM1) &&
        (end_addr > FRAM1_META_START)) {
        g_error_flags |= ERR_FRAM1_METADATA_HIT;
        return 0;
    }

    return 1;
}

static void write_image_to_fram(void)
{
    volatile const uint8_t *src;
    uint32_t remaining;
    uint32_t offset;
    uint32_t chunk;

    src = (volatile const uint8_t *)(uintptr_t)FRAM_WRITER_SOURCE_ADDR;
    remaining = FRAM_WRITER_LENGTH;
    offset = 0u;

    while (remaining != 0u) {
        chunk = remaining;

        if (chunk > WRITE_CHUNK_SIZE) {
            chunk = WRITE_CHUNK_SIZE;
        }

        fram_write_chunk(FRAM_WRITER_TARGET_DS,
                         FRAM_WRITER_TARGET_ADDR + offset,
                         src + offset,
                         chunk);

        offset += chunk;
        remaining -= chunk;

        g_bytes_written = offset;
    }
}

static int verify_image_from_fram(void)
{
    volatile const uint8_t *src;
    uint32_t remaining;
    uint32_t offset;
    uint32_t chunk;
    uint32_t i;

    src = (volatile const uint8_t *)(uintptr_t)FRAM_WRITER_SOURCE_ADDR;
    remaining = FRAM_WRITER_LENGTH;
    offset = 0u;

    while (remaining != 0u) {
        chunk = remaining;

        if (chunk > READ_CHUNK_SIZE) {
            chunk = READ_CHUNK_SIZE;
        }

        fram_read_chunk(FRAM_WRITER_TARGET_DS,
                        FRAM_WRITER_TARGET_ADDR + offset,
                        g_read_buf,
                        chunk);

        for (i = 0u; i < chunk; ++i) {
            if (g_read_buf[i] != src[offset + i]) {
                g_error_flags |= ERR_VERIFY_MISMATCH;
                g_mismatch_offset = offset + i;
                g_expected_byte = (uint32_t)src[offset + i];
                g_actual_byte = (uint32_t)g_read_buf[i];
                return 0;
            }
        }

        offset += chunk;
        remaining -= chunk;

        g_bytes_verified = offset;
    }

    return 1;
}

int main(void)
{
    volatile const uint8_t *src;

    g_writer_state = 0x11111111u;
    g_error_flags = 0u;

    g_source_addr = FRAM_WRITER_SOURCE_ADDR;
    g_target_addr = FRAM_WRITER_TARGET_ADDR;
    g_target_ds = FRAM_WRITER_TARGET_DS;
    g_length = FRAM_WRITER_LENGTH;

    g_bytes_written = 0u;
    g_bytes_verified = 0u;
    g_verify_ok = 0u;
    g_mismatch_offset = 0xFFFFFFFFu;
    g_expected_byte = 0u;
    g_actual_byte = 0u;

    src = (volatile const uint8_t *)(uintptr_t)FRAM_WRITER_SOURCE_ADDR;
    g_first_source_word = make_word_from_bytes(src);

    if (!configuration_is_valid()) {
        g_writer_state = 0xEEEE0001u;
        spim_user_exit();
        while (1) {
        }
    }

    g_writer_state = 0x22222222u;
    write_image_to_fram();

    g_writer_state = 0x33333333u;
    g_verify_ok = (uint32_t)verify_image_from_fram();

    fram_read_chunk(FRAM_WRITER_TARGET_DS,
                    FRAM_WRITER_TARGET_ADDR,
                    g_read_buf,
                    4u);

    g_first_read_word = make_word_from_bytes(g_read_buf);

    if (g_verify_ok == 1u) {
        g_writer_state = 0xAAAAAAAAu;
    } else {
        g_writer_state = 0xEEEE0002u;
    }

    spim_user_exit();

    while (1) {
    }

    return 0;
}