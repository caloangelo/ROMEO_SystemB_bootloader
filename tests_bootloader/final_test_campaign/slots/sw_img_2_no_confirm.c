#include <stdint.h>
#include "boot_public.h"

void *memcpy(void *dst, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--) {
        *d++ = *s++;
    }

    return dst;
}

#define GRGPIO_BASE 0x80000700u

/*
 * This binary is tied to one exact boot slot.
 * Slot map currently assumed:
 *   0 = golden 0
 *   1 = golden 1
 *   2 = normal 0
 *   3 = normal 1
*/
#ifndef THIS_IMAGE_SLOT
#error "THIS_IMAGE_SLOT must be defined at compile time" 
#endif

#define SPIMCTRL_BASE      0xFFF01000u

#define SPIM_DS_EEPROM     0u
#define SPIM_DS_FRAM1      1u
#define SPIM_DS_FRAM2      2u
#define SPIM_DS_UNUSED     3u

#define METADATA_FRAM_DS   SPIM_DS_FRAM1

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
#define SPIM_TIMEOUT_LOOPS  1000000u

#define FRAM_CMD_WREN       0x06u
#define FRAM_CMD_WRDI       0x04u
#define FRAM_CMD_RDSR       0x05u
#define FRAM_CMD_WRSR       0x01u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u

volatile uint32_t * const gpioregs = (volatile uint32_t *)GRGPIO_BASE;

/* must be placed in .bss and start at zero */
static volatile uint32_t bss_probe;

static volatile uint32_t g_metadata_error;

void report_runtime_failure(uint32_t runtime_fail_reason);

enum {
    META_SLOT_NONE = 0,
    META_SLOT_A    = 1,
    META_SLOT_B    = 2
};

static void delay(volatile uint32_t count)
{
    while (count--) {
        __asm__ volatile ("nop");
    }
}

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

    return crc32_ieee((const uint8_t *)&temp, (uint32_t)sizeof(boot_metadata_t));
}

static void finalize_metadata_crc(boot_metadata_t *md)
{
    md->crc32 = 0u;
    md->crc32 = compute_metadata_crc(md);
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
static int spim_wait_done(void)
{
    uint32_t timeout = SPIM_TIMEOUT_LOOPS;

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
    uint32_t timeout = SPIM_TIMEOUT_LOOPS;

    while ((SPIM_REG_STAT & SPIM_STAT_BUSY) != 0u) {
        if (timeout == 0u) {
            return 0;
        }

        --timeout;
    }

    return 1;
}


static void spim_user_select_cs(uint32_t ds, int cs_high)
{
    SPIM_REG_CTRL = spim_build_ctrl(ds, 1, cs_high);
}
static int spim_user_exit(void)
{
    int ok;

    ok = spim_wait_not_busy();
    SPIM_REG_CTRL = (SPIM_REG_CTRL & SPIM_CTRL_EAS);

    return ok;
}
static int spim_transfer_byte(uint8_t tx, uint8_t *out_rx)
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

static void fram_begin(void)
{
    spim_user_select_cs(METADATA_FRAM_DS, 0);
}

static void fram_end(void)
{
    spim_user_select_cs(METADATA_FRAM_DS, 1);
}

static int fram_write_enable(void)
{
    fram_begin();

    if (!spim_transfer_byte(FRAM_CMD_WREN, 0)) {
        fram_end();
        (void)spim_user_exit();
        return 0;
    }

    fram_end();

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

static int fram_read_bytes(uint32_t addr, uint8_t *data, uint32_t len)
{
    if (len == 0u) {
        return 1;
    }

    spim_user_select_cs(METADATA_FRAM_DS, 1);

    fram_begin();

    if (!spim_transfer_byte(FRAM_CMD_READ, 0)) {
        fram_end();
        (void)spim_user_exit();
        return 0;
    }

    if (!fram_send_24bit_addr(addr)) {
        fram_end();
        (void)spim_user_exit();
        return 0;
    }

    while (len != 0u) {
        if (!spim_transfer_byte(0x00u, data)) {
            fram_end();
            (void)spim_user_exit();
            return 0;
        }

        ++data;
        --len;
    }

    fram_end();

    if (!spim_user_exit()) {
        return 0;
    }

    return 1;
}

static int fram_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
    if (len == 0u) {
        return 1;
    }

    spim_user_select_cs(METADATA_FRAM_DS, 1);

    if (!fram_write_enable()) {
        return 0;
    }

    fram_begin();

    if (!spim_transfer_byte(FRAM_CMD_WRITE, 0)) {
        fram_end();
        (void)spim_user_exit();
        return 0;
    }

    if (!fram_send_24bit_addr(addr)) {
        fram_end();
        (void)spim_user_exit();
        return 0;
    }

    while (len != 0u) {
        if (!spim_transfer_byte(*data, 0)) {
            fram_end();
            (void)spim_user_exit();
            return 0;
        }

        ++data;
        --len;
    }

    fram_end();

    if (!spim_user_exit()) {
        return 0;
    }

    return 1;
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

static int read_metadata_copy(uint32_t base_addr,
                              boot_metadata_t *out_md)
{
    if (!fram_read_bytes(base_addr,
                         (uint8_t *)out_md,
                         (uint32_t)sizeof(boot_metadata_t))) {
        return 0;
    }

    return metadata_is_valid(out_md);
}

static int load_active_metadata(boot_metadata_t *out_md, uint32_t *out_active_slot)
{
    boot_metadata_t md_a;
    boot_metadata_t md_b;
    int a_valid;
    int b_valid;

    a_valid = read_metadata_copy(FRAM_META_A_BASE, &md_a);
    b_valid = read_metadata_copy(FRAM_META_B_BASE, &md_b);

    if (a_valid && b_valid) {
        if (md_a.generation_counter >= md_b.generation_counter) {
            memcpy(out_md, &md_a, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_A;
        } else {
            memcpy(out_md, &md_b, (unsigned int)sizeof(boot_metadata_t));
            *out_active_slot = META_SLOT_B;
        }
        return 1;
    }

    if (a_valid) {
        memcpy(out_md, &md_a, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_A;
        return 1;
    }

    if (b_valid) {
        memcpy(out_md, &md_b, (unsigned int)sizeof(boot_metadata_t));
        *out_active_slot = META_SLOT_B;
        return 1;
    }

    *out_active_slot = META_SLOT_NONE;
    return 0;
}

static int persist_metadata(boot_metadata_t *md, uint32_t *io_active_slot)
{
    uint32_t dst_slot;
    uint32_t dst_addr;

    if (*io_active_slot == META_SLOT_A) {
        dst_slot = META_SLOT_B;
        dst_addr = FRAM_META_B_BASE;
    } else {
        dst_slot = META_SLOT_A;
        dst_addr = FRAM_META_A_BASE;
    }

    md->generation_counter += 1u;
    finalize_metadata_crc(md);

    if (!fram_write_bytes(dst_addr,
                          (const uint8_t *)md,
                          (uint32_t)sizeof(boot_metadata_t))) {
        g_metadata_error = 1u;
        return 0;
    }

    *io_active_slot = dst_slot;

    return 1;
}

static int img_boot_slots_matching(uint32_t booted_slot)
{
    if (booted_slot != THIS_IMAGE_SLOT) {
        return 0;
    }

    if (booted_slot >= BOOT_SLOT_COUNT) {
        return 0;
    }

    return 1;
}

static void confirm_this_image_if_needed(void)
{
    boot_metadata_t md;
    uint32_t active_slot;
    uint32_t booted_slot;
    int metadata_ok;

    active_slot = META_SLOT_NONE;
    metadata_ok = load_active_metadata(&md, &active_slot);
    if (!metadata_ok) {
        return;
    }

    booted_slot = md.last_booted_slot;

    /*
     * Slot-specific check:
     * this binary confirms itself only if stage-0 says it was booted
     * from the exact slot it belongs to.
     */
    if (!img_boot_slots_matching(booted_slot)) {
        return;
    }

    /*
     * Confirm only if stage-0 launched this slot as a pending/trial boot.
     */
    if (md.slot[booted_slot].state != SLOT_STATE_PENDING) {
        return;
    }

    if (md.slot[booted_slot].boot_in_progress == 0u) {
        return;
    }

    md.slot[booted_slot].state               = SLOT_STATE_CONFIRMED;
    md.slot[booted_slot].tries_remaining     = 0u;
    md.slot[booted_slot].boot_in_progress    = 0u;
    md.slot[booted_slot].last_fail_reason    = FAIL_REASON_NONE;
    md.slot[booted_slot].runtime_reset_count = 0u;
    md.slot[booted_slot].runtime_fail_reason = RUNTIME_FAIL_NONE;

    (void)persist_metadata(&md, &active_slot);
}

void report_runtime_failure(uint32_t runtime_fail_reason)
{
    boot_metadata_t md;
    uint32_t active_slot;
    uint32_t booted_slot;
    int metadata_ok;

    active_slot = META_SLOT_NONE;
    metadata_ok = load_active_metadata(&md, &active_slot);
    if (!metadata_ok) {
        return;
    }

    booted_slot = md.last_booted_slot;

    if (!img_boot_slots_matching(booted_slot)) {
        return;
    }

    if ((md.slot[booted_slot].state != SLOT_STATE_CONFIRMED) &&
        (md.slot[booted_slot].state != SLOT_STATE_SUSPECT)) {
        return;
    }

    md.slot[booted_slot].state               = SLOT_STATE_SUSPECT;
    md.slot[booted_slot].boot_in_progress    = 0u;
    md.slot[booted_slot].runtime_fail_reason = runtime_fail_reason;

    (void)persist_metadata(&md, &active_slot);
}

int main(void)
{
    const uint32_t LED5_BIT = 1u << 0;

    /* gpio bit 0 as output */
    gpioregs[2] = LED5_BIT;

    /* if .bss was NOT cleared, show a different behavior */
    if (bss_probe != 0u) {
        while (1) {
            gpioregs[1] = LED5_BIT;   /* steady ON = startup problem */
        }
    }

    /*
    * Intentionally do not confirm this PENDING image.
    * Used to verify Stage-0 trial-boot retry handling.
    */
    while (1) {
        gpioregs[1] = LED5_BIT;  /* high */
        delay(4000000);
        gpioregs[1] = 0;         /* low */
        delay(4000000);

        /*
         * report_runtime_failure(RUNTIME_FAIL_TEST);
         * while (1) { }
         */
    }
}