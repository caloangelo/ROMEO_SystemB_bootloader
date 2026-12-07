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

#define FRAM_CMD_READ       0x03u

#define META_ACTIVE_NONE    0u
#define META_ACTIVE_A       1u
#define META_ACTIVE_B       2u

#define DUMP_MAGIC          0x4D44554Du  /* "MDUM" */
#define TEXT_DUMP_SIZE      2048u

typedef struct {
    uint32_t magic;
    uint32_t reader_state;
    uint32_t error_flags;

    uint32_t metadata_size;
    uint32_t meta_a_base;
    uint32_t meta_b_base;

    uint32_t a_valid;
    uint32_t b_valid;
    uint32_t active_copy;

    uint32_t active_generation_counter;
    uint32_t active_crc32;
    uint32_t active_last_booted_slot;

    uint32_t a_generation_counter;
    uint32_t a_crc32;
    uint32_t a_last_booted_slot;

    uint32_t b_generation_counter;
    uint32_t b_crc32;
    uint32_t b_last_booted_slot;

    uint32_t slot_state[BOOT_SLOT_COUNT];
    uint32_t slot_tries_remaining[BOOT_SLOT_COUNT];
    uint32_t slot_boot_in_progress[BOOT_SLOT_COUNT];
    uint32_t slot_last_fail_reason[BOOT_SLOT_COUNT];
    uint32_t slot_runtime_reset_count[BOOT_SLOT_COUNT];
    uint32_t slot_runtime_fail_reason[BOOT_SLOT_COUNT];

    boot_metadata_t raw_a;
    boot_metadata_t raw_b;
    boot_metadata_t active;
} metadata_dump_t;

volatile uint32_t g_reader_state;
volatile uint32_t g_error_flags;

volatile uint32_t g_meta_a_valid;
volatile uint32_t g_meta_b_valid;
volatile uint32_t g_active_copy;

volatile uint32_t g_active_generation_counter;
volatile uint32_t g_active_crc32;
volatile uint32_t g_active_last_booted_slot;

volatile uint32_t g_slot0_state;
volatile uint32_t g_slot1_state;
volatile uint32_t g_slot2_state;
volatile uint32_t g_slot3_state;

volatile uint32_t g_slot0_tries_remaining;
volatile uint32_t g_slot1_tries_remaining;
volatile uint32_t g_slot2_tries_remaining;
volatile uint32_t g_slot3_tries_remaining;

volatile uint32_t g_slot0_boot_in_progress;
volatile uint32_t g_slot1_boot_in_progress;
volatile uint32_t g_slot2_boot_in_progress;
volatile uint32_t g_slot3_boot_in_progress;

volatile uint32_t g_slot0_last_fail_reason;
volatile uint32_t g_slot1_last_fail_reason;
volatile uint32_t g_slot2_last_fail_reason;
volatile uint32_t g_slot3_last_fail_reason;

volatile uint32_t g_slot0_runtime_reset_count;
volatile uint32_t g_slot1_runtime_reset_count;
volatile uint32_t g_slot2_runtime_reset_count;
volatile uint32_t g_slot3_runtime_reset_count;

volatile uint32_t g_slot0_runtime_fail_reason;
volatile uint32_t g_slot1_runtime_fail_reason;
volatile uint32_t g_slot2_runtime_fail_reason;
volatile uint32_t g_slot3_runtime_fail_reason;

volatile uint32_t g_metadata_dump_addr;
volatile uint32_t g_metadata_dump_size;
volatile uint32_t g_metadata_text_addr;
volatile uint32_t g_metadata_text_size;

static boot_metadata_t g_md_a;
static boot_metadata_t g_md_b;
static boot_metadata_t g_md_active;

static metadata_dump_t g_metadata_dump;
static char g_metadata_text[TEXT_DUMP_SIZE];
static uint32_t g_text_pos;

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

static void fram_send_24bit_addr(uint32_t addr)
{
    (void)spim_transfer_byte((uint8_t)((addr >> 16) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)((addr >> 8) & 0xFFu));
    (void)spim_transfer_byte((uint8_t)(addr & 0xFFu));
}

static void fram_read_bytes(uint32_t addr, uint8_t *dst, uint32_t len)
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

static void text_putc(char c)
{
    if (g_text_pos < (TEXT_DUMP_SIZE - 1u)) {
        g_metadata_text[g_text_pos] = c;
        g_text_pos++;
        g_metadata_text[g_text_pos] = '\0';
    }
}

static void text_puts(const char *s)
{
    while (*s != '\0') {
        text_putc(*s);
        ++s;
    }
}

static void text_put_hex32(uint32_t v)
{
    static const char h[] = "0123456789ABCDEF";
    uint32_t shift;

    text_puts("0x");

    for (shift = 28u; shift <= 28u; shift -= 4u) {
        text_putc(h[(v >> shift) & 0xFu]);

        if (shift == 0u) {
            break;
        }
    }
}

static void text_put_dec_small(uint32_t v)
{
    if (v < 10u) {
        text_putc((char)('0' + v));
        return;
    }

    text_put_hex32(v);
}

static void text_put_field(const char *name, uint32_t value)
{
    text_puts(name);
    text_puts(" = ");
    text_put_hex32(value);
    text_putc('\n');
}

static void text_put_slot(uint32_t index, const boot_slot_metadata_t *sm)
{
    text_puts("slot[");
    text_put_dec_small(index);
    text_puts("]\n");

    text_puts("  state               = ");
    text_put_hex32(sm->state);
    text_putc('\n');

    text_puts("  tries_remaining     = ");
    text_put_hex32(sm->tries_remaining);
    text_putc('\n');

    text_puts("  boot_in_progress    = ");
    text_put_hex32(sm->boot_in_progress);
    text_putc('\n');

    text_puts("  last_fail_reason    = ");
    text_put_hex32(sm->last_fail_reason);
    text_putc('\n');

    text_puts("  runtime_reset_count = ");
    text_put_hex32(sm->runtime_reset_count);
    text_putc('\n');

    text_puts("  runtime_fail_reason = ");
    text_put_hex32(sm->runtime_fail_reason);
    text_putc('\n');
}

static void make_text_dump(void)
{
    uint32_t i;
    const boot_metadata_t *md;

    md = &g_md_active;

    g_text_pos = 0u;
    g_metadata_text[0] = '\0';

    text_puts("FRAM METADATA READER DUMP\n");
    text_puts("=========================\n\n");

    text_put_field("FRAM_META_A_BASE", FRAM_META_A_BASE);
    text_put_field("FRAM_META_B_BASE", FRAM_META_B_BASE);
    text_put_field("sizeof(boot_metadata_t)", (uint32_t)sizeof(boot_metadata_t));

    text_putc('\n');

    text_put_field("copy A valid", g_meta_a_valid);
    text_put_field("copy B valid", g_meta_b_valid);
    text_put_field("active copy", g_active_copy);

    text_putc('\n');

    text_puts("ACTIVE METADATA\n");
    text_puts("---------------\n");

    text_put_field("magic", md->magic);
    text_put_field("version", md->version);
    text_put_field("generation_counter", md->generation_counter);
    text_put_field("crc32", md->crc32);
    text_put_field("last_booted_slot", md->last_booted_slot);

    text_putc('\n');

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        text_put_slot(i, &md->slot[i]);
        text_putc('\n');
    }
}

static void expose_slot_globals(const boot_metadata_t *md)
{
    g_slot0_state = md->slot[0].state;
    g_slot1_state = md->slot[1].state;
    g_slot2_state = md->slot[2].state;
    g_slot3_state = md->slot[3].state;

    g_slot0_tries_remaining = md->slot[0].tries_remaining;
    g_slot1_tries_remaining = md->slot[1].tries_remaining;
    g_slot2_tries_remaining = md->slot[2].tries_remaining;
    g_slot3_tries_remaining = md->slot[3].tries_remaining;

    g_slot0_boot_in_progress = md->slot[0].boot_in_progress;
    g_slot1_boot_in_progress = md->slot[1].boot_in_progress;
    g_slot2_boot_in_progress = md->slot[2].boot_in_progress;
    g_slot3_boot_in_progress = md->slot[3].boot_in_progress;

    g_slot0_last_fail_reason = md->slot[0].last_fail_reason;
    g_slot1_last_fail_reason = md->slot[1].last_fail_reason;
    g_slot2_last_fail_reason = md->slot[2].last_fail_reason;
    g_slot3_last_fail_reason = md->slot[3].last_fail_reason;

    g_slot0_runtime_reset_count = md->slot[0].runtime_reset_count;
    g_slot1_runtime_reset_count = md->slot[1].runtime_reset_count;
    g_slot2_runtime_reset_count = md->slot[2].runtime_reset_count;
    g_slot3_runtime_reset_count = md->slot[3].runtime_reset_count;

    g_slot0_runtime_fail_reason = md->slot[0].runtime_fail_reason;
    g_slot1_runtime_fail_reason = md->slot[1].runtime_fail_reason;
    g_slot2_runtime_fail_reason = md->slot[2].runtime_fail_reason;
    g_slot3_runtime_fail_reason = md->slot[3].runtime_fail_reason;
}

static void fill_binary_dump(void)
{
    uint32_t i;

    g_metadata_dump.magic = DUMP_MAGIC;
    g_metadata_dump.reader_state = g_reader_state;
    g_metadata_dump.error_flags = g_error_flags;

    g_metadata_dump.metadata_size = (uint32_t)sizeof(boot_metadata_t);
    g_metadata_dump.meta_a_base = FRAM_META_A_BASE;
    g_metadata_dump.meta_b_base = FRAM_META_B_BASE;

    g_metadata_dump.a_valid = g_meta_a_valid;
    g_metadata_dump.b_valid = g_meta_b_valid;
    g_metadata_dump.active_copy = g_active_copy;

    g_metadata_dump.active_generation_counter = g_md_active.generation_counter;
    g_metadata_dump.active_crc32 = g_md_active.crc32;
    g_metadata_dump.active_last_booted_slot = g_md_active.last_booted_slot;

    g_metadata_dump.a_generation_counter = g_md_a.generation_counter;
    g_metadata_dump.a_crc32 = g_md_a.crc32;
    g_metadata_dump.a_last_booted_slot = g_md_a.last_booted_slot;

    g_metadata_dump.b_generation_counter = g_md_b.generation_counter;
    g_metadata_dump.b_crc32 = g_md_b.crc32;
    g_metadata_dump.b_last_booted_slot = g_md_b.last_booted_slot;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        g_metadata_dump.slot_state[i] = g_md_active.slot[i].state;
        g_metadata_dump.slot_tries_remaining[i] = g_md_active.slot[i].tries_remaining;
        g_metadata_dump.slot_boot_in_progress[i] = g_md_active.slot[i].boot_in_progress;
        g_metadata_dump.slot_last_fail_reason[i] = g_md_active.slot[i].last_fail_reason;
        g_metadata_dump.slot_runtime_reset_count[i] = g_md_active.slot[i].runtime_reset_count;
        g_metadata_dump.slot_runtime_fail_reason[i] = g_md_active.slot[i].runtime_fail_reason;
    }

    memcpy(&g_metadata_dump.raw_a, &g_md_a, (unsigned int)sizeof(boot_metadata_t));
    memcpy(&g_metadata_dump.raw_b, &g_md_b, (unsigned int)sizeof(boot_metadata_t));
    memcpy(&g_metadata_dump.active, &g_md_active, (unsigned int)sizeof(boot_metadata_t));
}

int main(void)
{
    g_reader_state = 0x11111111u;
    g_error_flags = 0u;

    g_meta_a_valid = 0u;
    g_meta_b_valid = 0u;
    g_active_copy = META_ACTIVE_NONE;

    g_active_generation_counter = 0u;
    g_active_crc32 = 0u;
    g_active_last_booted_slot = BOOT_SLOT_NONE;

    g_metadata_dump_addr = (uint32_t)(uintptr_t)&g_metadata_dump;
    g_metadata_dump_size = (uint32_t)sizeof(g_metadata_dump);
    g_metadata_text_addr = (uint32_t)(uintptr_t)&g_metadata_text[0];
    g_metadata_text_size = 0u;

    g_reader_state = 0x22222222u;

    fram_read_bytes(FRAM_META_A_BASE,
                    (uint8_t *)&g_md_a,
                    (uint32_t)sizeof(boot_metadata_t));

    fram_read_bytes(FRAM_META_B_BASE,
                    (uint8_t *)&g_md_b,
                    (uint32_t)sizeof(boot_metadata_t));

    g_reader_state = 0x33333333u;

    g_meta_a_valid = (uint32_t)metadata_is_valid(&g_md_a);
    g_meta_b_valid = (uint32_t)metadata_is_valid(&g_md_b);

    if ((g_meta_a_valid != 0u) && (g_meta_b_valid != 0u)) {
        if (g_md_a.generation_counter >= g_md_b.generation_counter) {
            memcpy(&g_md_active, &g_md_a, (unsigned int)sizeof(boot_metadata_t));
            g_active_copy = META_ACTIVE_A;
        } else {
            memcpy(&g_md_active, &g_md_b, (unsigned int)sizeof(boot_metadata_t));
            g_active_copy = META_ACTIVE_B;
        }
    } else if (g_meta_a_valid != 0u) {
        memcpy(&g_md_active, &g_md_a, (unsigned int)sizeof(boot_metadata_t));
        g_active_copy = META_ACTIVE_A;
    } else if (g_meta_b_valid != 0u) {
        memcpy(&g_md_active, &g_md_b, (unsigned int)sizeof(boot_metadata_t));
        g_active_copy = META_ACTIVE_B;
    } else {
        g_error_flags = 1u;
        g_active_copy = META_ACTIVE_NONE;
    }

    g_active_generation_counter = g_md_active.generation_counter;
    g_active_crc32 = g_md_active.crc32;
    g_active_last_booted_slot = g_md_active.last_booted_slot;

    expose_slot_globals(&g_md_active);
    fill_binary_dump();
    make_text_dump();

    g_metadata_text_size = g_text_pos + 1u;

    if (g_error_flags == 0u) {
        g_reader_state = 0xAAAAAAAAu;
    } else {
        g_reader_state = 0xEEEEEEEEu;
    }

    spim_user_exit();

    while (1) {
    }

    return 0;
}