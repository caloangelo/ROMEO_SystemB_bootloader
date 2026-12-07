#include <stdint.h>
#include "boot_layout.h"

void *memcpy(void *dst, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--) {
        *d++ = *s++;
    }

    return dst;
}

#define META_A_CONFIRMED_SLOT 2u
#define META_B_CONFIRMED_SLOT 3u
#define TEST_GENERATION       10u

#define SPIMCTRL_BASE      0xFFF01000u

#define SPIM_DS_FRAM1      1u

#define METADATA_FRAM_DS   SPIM_DS_FRAM1

#define SPIM_REG_CTRL_OFF   0x04u
#define SPIM_REG_STAT_OFF   0x08u
#define SPIM_REG_RX_OFF     0x0Cu
#define SPIM_REG_TX_OFF     0x10u

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define SPIM_REG_CTRL   REG32(SPIMCTRL_BASE + SPIM_REG_CTRL_OFF)
#define SPIM_REG_STAT   REG32(SPIMCTRL_BASE + SPIM_REG_STAT_OFF)
#define SPIM_REG_RX     REG32(SPIMCTRL_BASE + SPIM_REG_RX_OFF)
#define SPIM_REG_TX     REG32(SPIMCTRL_BASE + SPIM_REG_TX_OFF)

#define SPIM_CTRL_USRC      (1u << 0)
#define SPIM_CTRL_EAS       (1u << 2)
#define SPIM_CTRL_CSN       (1u << 3)
#define SPIM_CTRL_DS_SHIFT  5u

#define SPIM_STAT_DONE      (1u << 0)
#define SPIM_STAT_BUSY      (1u << 1)

#define FRAM_CMD_WREN       0x06u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u

#define ERR_BAD_SLOT_A              (1u << 0)
#define ERR_BAD_SLOT_B              (1u << 1)
#define ERR_A_UNEXPECTEDLY_VALID    (1u << 2)
#define ERR_B_INVALID               (1u << 3)

volatile uint32_t g_meta_writer_state;
volatile uint32_t g_meta_error_flags;

volatile uint32_t g_meta_a_confirmed_slot;
volatile uint32_t g_meta_b_confirmed_slot;

volatile uint32_t g_metadata_size;
volatile uint32_t g_meta_a_base;
volatile uint32_t g_meta_b_base;

volatile uint32_t g_meta_a_valid;
volatile uint32_t g_meta_b_valid;

volatile uint32_t g_meta_a_crc;
volatile uint32_t g_meta_b_crc;

volatile uint32_t g_meta_a_generation;
volatile uint32_t g_meta_b_generation;

volatile uint32_t g_first_word_a;
volatile uint32_t g_first_word_b;

static boot_metadata_t g_md_a;
static boot_metadata_t g_md_b;
static boot_metadata_t g_readback_a;
static boot_metadata_t g_readback_b;

static uint32_t crc32_ieee(const uint8_t *data, uint32_t nbytes)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < nbytes; ++i) {
        crc ^= (uint32_t)data[i];

        for (j = 0u; j < 8u; ++j) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

static uint32_t compute_metadata_crc(const boot_metadata_t *md)
{
    boot_metadata_t temp;

    memcpy(&temp, md, (unsigned int)sizeof(boot_metadata_t));
    temp.crc32 = 0u;

    return crc32_ieee((const uint8_t *)&temp,
                      (uint32_t)sizeof(boot_metadata_t));
}

static void finalize_metadata_crc(boot_metadata_t *md)
{
    md->crc32 = 0u;
    md->crc32 = compute_metadata_crc(md);
}

static int slot_metadata_fields_are_valid(const boot_slot_metadata_t *sm)
{
    if ((sm->state != SLOT_STATE_EMPTY) &&
        (sm->state != SLOT_STATE_PENDING) &&
        (sm->state != SLOT_STATE_CONFIRMED) &&
        (sm->state != SLOT_STATE_SUSPECT) &&
        (sm->state != SLOT_STATE_INVALID)) {
        return 0;
    }

    if (sm->boot_in_progress > 1u) {
        return 0;
    }

    if (sm->tries_remaining > BOOT_TRIES_INITIAL) {
        return 0;
    }

    if ((sm->last_fail_reason != FAIL_REASON_NONE) &&
        (sm->last_fail_reason != FAIL_REASON_META_INVALID) &&
        (sm->last_fail_reason != FAIL_REASON_IMAGE_BAD_HEADER) &&
        (sm->last_fail_reason != FAIL_REASON_IMAGE_BAD_CRC) &&
        (sm->last_fail_reason != FAIL_REASON_UNCONFIRMED_BOOT) &&
        (sm->last_fail_reason != FAIL_REASON_STORAGE_IO)) {
        return 0;
    }

    return 1;
}

static int metadata_fields_are_valid(const boot_metadata_t *md)
{
    uint32_t i;

    if (md->magic != META_MAGIC) {
        return 0;
    }

    if (md->version != META_VERSION) {
        return 0;
    }

    if ((md->last_booted_slot != BOOT_SLOT_NONE) &&
        (md->last_booted_slot >= BOOT_SLOT_COUNT)) {
        return 0;
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (!slot_metadata_fields_are_valid(&md->slot[i])) {
            return 0;
        }
    }

    return 1;
}

static int metadata_is_valid(const boot_metadata_t *md)
{
    uint32_t expected_crc;

    if (!metadata_fields_are_valid(md)) {
        return 0;
    }

    expected_crc = compute_metadata_crc(md);

    if (expected_crc != md->crc32) {
        return 0;
    }

    return 1;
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

static void fram_begin(void)
{
    spim_user_select_cs(METADATA_FRAM_DS, 0);
}

static void fram_end(void)
{
    spim_user_select_cs(METADATA_FRAM_DS, 1);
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

static void fram_write_bytes(uint32_t addr,
                             const uint8_t *src,
                             uint32_t len)
{
    spim_user_select_cs(METADATA_FRAM_DS, 1);

    fram_write_enable();

    fram_begin();

    (void)spim_transfer_byte(FRAM_CMD_WRITE);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        (void)spim_transfer_byte(*src);
        ++src;
        --len;
    }

    fram_end();
    spim_user_exit();
}

static void fram_read_bytes(uint32_t addr,
                            uint8_t *dst,
                            uint32_t len)
{
    spim_user_select_cs(METADATA_FRAM_DS, 1);

    fram_begin();

    (void)spim_transfer_byte(FRAM_CMD_READ);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        *dst = spim_transfer_byte(0x00u);
        ++dst;
        --len;
    }

    fram_end();
    spim_user_exit();
}

static uint32_t first_word(const boot_metadata_t *md)
{
    const uint8_t *p;

    p = (const uint8_t *)md;

    return (((uint32_t)p[0] << 24) |
            ((uint32_t)p[1] << 16) |
            ((uint32_t)p[2] << 8) |
            ((uint32_t)p[3]));
}

static void make_metadata_with_confirmed_slot(boot_metadata_t *md,
                                              uint32_t confirmed_slot,
                                              uint32_t generation)
{
    uint32_t i;

    md->magic              = META_MAGIC;
    md->version            = META_VERSION;
    md->generation_counter = generation;
    md->crc32              = 0u;

    md->last_booted_slot = BOOT_SLOT_NONE;
    md->reserved0 = 0u;
    md->reserved1 = 0u;
    md->reserved2 = 0u;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        md->slot[i].state               = SLOT_STATE_INVALID;
        md->slot[i].tries_remaining     = 0u;
        md->slot[i].boot_in_progress    = 0u;
        md->slot[i].last_fail_reason    = FAIL_REASON_META_INVALID;
        md->slot[i].runtime_reset_count = 0u;
        md->slot[i].runtime_fail_reason = RUNTIME_FAIL_NONE;
    }

    md->slot[confirmed_slot].state =
        SLOT_STATE_CONFIRMED;

    md->slot[confirmed_slot].tries_remaining =
        0u;

    md->slot[confirmed_slot].boot_in_progress =
        0u;

    md->slot[confirmed_slot].last_fail_reason =
        FAIL_REASON_NONE;

    md->slot[confirmed_slot].runtime_reset_count =
        0u;

    md->slot[confirmed_slot].runtime_fail_reason =
        RUNTIME_FAIL_NONE;

    finalize_metadata_crc(md);
}

static int confirmed_slot_is_valid(uint32_t slot)
{
    if (slot >= BOOT_SLOT_COUNT) {
        return 0;
    }

    if (g_boot_slots[slot].role != SLOT_ROLE_NORMAL) {
        return 0;
    }

    return 1;
}

int main(void)
{
    g_meta_writer_state = 0x11111111u;
    g_meta_error_flags = 0u;

    g_meta_a_confirmed_slot = META_A_CONFIRMED_SLOT;
    g_meta_b_confirmed_slot = META_B_CONFIRMED_SLOT;

    g_metadata_size = (uint32_t)sizeof(boot_metadata_t);

    g_meta_a_base = FRAM_META_A_BASE;
    g_meta_b_base = FRAM_META_B_BASE;

    g_meta_a_valid = 0u;
    g_meta_b_valid = 0u;

    g_meta_a_crc = 0u;
    g_meta_b_crc = 0u;

    g_meta_a_generation = 0u;
    g_meta_b_generation = 0u;

    g_first_word_a = 0u;
    g_first_word_b = 0u;

    if (!confirmed_slot_is_valid(META_A_CONFIRMED_SLOT)) {
        g_meta_error_flags |= ERR_BAD_SLOT_A;
        g_meta_writer_state = 0xEEEE0001u;

        spim_user_exit();

        while (1) {
        }
    }

    if (!confirmed_slot_is_valid(META_B_CONFIRMED_SLOT)) {
        g_meta_error_flags |= ERR_BAD_SLOT_B;
        g_meta_writer_state = 0xEEEE0002u;

        spim_user_exit();

        while (1) {
        }
    }

    g_meta_writer_state = 0x22222222u;

    make_metadata_with_confirmed_slot(&g_md_a,
                                      META_A_CONFIRMED_SLOT,
                                      TEST_GENERATION);

    make_metadata_with_confirmed_slot(&g_md_b,
                                      META_B_CONFIRMED_SLOT,
                                      TEST_GENERATION);

    /*
     * Deliberately corrupt metadata A CRC after generating a valid copy.
     * B remains fully valid.
     */
    g_md_a.crc32 ^= 0x00000001u;

    g_meta_a_crc = g_md_a.crc32;
    g_meta_b_crc = g_md_b.crc32;

    g_meta_a_generation = g_md_a.generation_counter;
    g_meta_b_generation = g_md_b.generation_counter;

    g_meta_writer_state = 0x33333333u;

    fram_write_bytes(FRAM_META_A_BASE,
                     (const uint8_t *)&g_md_a,
                     (uint32_t)sizeof(boot_metadata_t));

    fram_write_bytes(FRAM_META_B_BASE,
                     (const uint8_t *)&g_md_b,
                     (uint32_t)sizeof(boot_metadata_t));

    g_meta_writer_state = 0x44444444u;

    fram_read_bytes(FRAM_META_A_BASE,
                    (uint8_t *)&g_readback_a,
                    (uint32_t)sizeof(boot_metadata_t));

    fram_read_bytes(FRAM_META_B_BASE,
                    (uint8_t *)&g_readback_b,
                    (uint32_t)sizeof(boot_metadata_t));

    g_first_word_a = first_word(&g_readback_a);
    g_first_word_b = first_word(&g_readback_b);

    g_meta_a_valid =
        (uint32_t)metadata_is_valid(&g_readback_a);

    g_meta_b_valid =
        (uint32_t)metadata_is_valid(&g_readback_b);

    /*
     * Success for this helper means:
     * A must be invalid and B must be valid.
     */
    if (g_meta_a_valid != 0u) {
        g_meta_error_flags |= ERR_A_UNEXPECTEDLY_VALID;
    }

    if (g_meta_b_valid == 0u) {
        g_meta_error_flags |= ERR_B_INVALID;
    }

    if ((g_meta_a_valid == 0u) &&
        (g_meta_b_valid == 1u)) {
        g_meta_writer_state = 0xAAAAAAAAu;
    } else {
        g_meta_writer_state = 0xEEEE0003u;
    }

    spim_user_exit();

    while (1) {
    }

    return 0;
}