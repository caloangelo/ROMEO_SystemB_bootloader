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

typedef void (*entry_fn_t)(void);

enum {
    IMG_FAIL_NONE       = 0,
    IMG_FAIL_BAD_HEADER = 1,
    IMG_FAIL_BAD_CRC    = 2
};

enum {
    META_SLOT_NONE = 0,
    META_SLOT_A    = 1,
    META_SLOT_B    = 2
};

enum {
    SUSPECT_BOOT_LIMIT = 2u
};

#define SPIMCTRL_BASE      0xFFF01000u

#define SPIM_DS_EEPROM     0u
#define SPIM_DS_FRAM1      1u
#define SPIM_DS_FRAM2      2u
#define SPIM_DS_UNUSED     3u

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
#define FRAM_CMD_WRDI       0x04u
#define FRAM_CMD_RDSR       0x05u
#define FRAM_CMD_WRSR       0x01u
#define FRAM_CMD_WRITE      0x02u
#define FRAM_CMD_READ       0x03u

#define CRC_STORAGE_CHUNK_SIZE 256u

static uint8_t g_crc_storage_buf[CRC_STORAGE_CHUNK_SIZE];

static uint32_t crc32_update_raw(uint32_t crc, const uint8_t *data, uint32_t nbytes)
{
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

    return crc;
}

static uint32_t crc32_ieee(const uint8_t *data, uint32_t nbytes)
{
    return crc32_update_raw(0xFFFFFFFFu, data, nbytes) ^ 0xFFFFFFFFu;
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

static int fram_read_bytes(uint32_t ds,
                           uint32_t addr,
                           uint8_t *data,
                           uint32_t len)
{
    if (!fram_ds_is_valid(ds)) {
        spim_user_exit();
        return 0;
    }

    spim_user_select_cs(ds, 1);

    fram_begin(ds);

    (void)spim_transfer_byte(FRAM_CMD_READ);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        *data = spim_transfer_byte(0x00u);
        ++data;
        --len;
    }

    fram_end(ds);
    spim_user_exit();

    return 1;
}

static int eeprom_read_bytes(uint32_t addr, uint8_t *data, uint32_t len)
{
    volatile const uint8_t *src;

    spim_user_exit();

    src = (volatile const uint8_t *)(uintptr_t)addr;

    while (len != 0u) {
        *data = *src;
        ++data;
        ++src;
        --len;
    }

    return 1;
}

static int storage_read_bytes(uint32_t storage,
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


static int fram_write_bytes(uint32_t ds,
                            uint32_t addr,
                            const uint8_t *data,
                            uint32_t len)
{
    if (!fram_ds_is_valid(ds)) {
        spim_user_exit();
        return 0;
    }

    spim_user_select_cs(ds, 1);

    fram_write_enable(ds);

    fram_begin(ds);

    (void)spim_transfer_byte(FRAM_CMD_WRITE);
    fram_send_24bit_addr(addr);

    while (len != 0u) {
        (void)spim_transfer_byte(*data);
        ++data;
        --len;
    }

    fram_end(ds);
    spim_user_exit();

    return 1;
}

static int eeprom_write_bytes(uint32_t addr, const uint8_t *data, uint32_t len)
{
    // unimplemented --> Bootloader not supposed to write on EEPROM at this stage
    (void)addr;
    (void)data;
    (void)len;

    spim_user_exit();

    return 0;
}

static int storage_write_bytes(uint32_t storage,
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

static int image_header_is_valid(const image_header_t *hdr)
{
    if (hdr->magic != IMAGE_MAGIC) {
        return 0;
    }

    if (hdr->header_version != IMAGE_HEADER_VERSION) {
        return 0;
    }

    if ((hdr->image_size_bytes == 0u) ||
        (hdr->image_size_bytes > EXEC_RAM_MAX_SIZE)) {
        return 0;
    }

    if (hdr->load_addr != EXEC_RAM_BASE) {
        return 0;
    }

    if (hdr->entry_addr != EXEC_RAM_BASE) {
        return 0;
    }

    return 1;
}

static int crc32_storage(uint32_t storage,
                         uint32_t addr,
                         uint32_t nbytes,
                         uint32_t *out_crc)
{
    uint32_t crc;
    uint32_t offset;
    uint32_t remaining;
    uint32_t chunk;

    crc = 0xFFFFFFFFu;
    offset = 0u;
    remaining = nbytes;

    while (remaining != 0u) {
        chunk = remaining;

        if (chunk > CRC_STORAGE_CHUNK_SIZE) {
            chunk = CRC_STORAGE_CHUNK_SIZE;
        }

        if (!storage_read_bytes(storage,
                                addr + offset,
                                g_crc_storage_buf,
                                chunk)) {
            return 0;
        }

        crc = crc32_update_raw(crc, g_crc_storage_buf, chunk);

        offset += chunk;
        remaining -= chunk;
    }

    *out_crc = crc ^ 0xFFFFFFFFu;

    return 1;
}

static int validate_image_slot(uint32_t slot_index, uint32_t *out_img_fail_reason)
{
    const boot_slot_desc_t *slot;
    image_header_t hdr;
    uint32_t payload_addr;
    uint32_t computed_crc;

    slot = &g_boot_slots[slot_index];

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr,
                            (uint8_t *)&hdr,
                            (uint32_t)sizeof(image_header_t))) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    if (!image_header_is_valid(&hdr)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_HEADER;
        }
        return 0;
    }

    payload_addr = slot->base_addr + (uint32_t)sizeof(image_header_t);

    if (!crc32_storage(slot->storage,
                       payload_addr,
                       hdr.image_size_bytes,
                       &computed_crc)) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_CRC;
        }
        return 0;
    }

    if (computed_crc != hdr.payload_crc32) {
        if (out_img_fail_reason != 0) {
            *out_img_fail_reason = IMG_FAIL_BAD_CRC;
        }
        return 0;
    }

    if (out_img_fail_reason != 0) {
        *out_img_fail_reason = IMG_FAIL_NONE;
    }

    return 1;
}

static uint32_t map_img_fail_reason(uint32_t img_fail_reason)
{
    if (img_fail_reason == IMG_FAIL_BAD_HEADER) {
        return FAIL_REASON_IMAGE_BAD_HEADER;
    }

    if (img_fail_reason == IMG_FAIL_BAD_CRC) {
        return FAIL_REASON_IMAGE_BAD_CRC;
    }

    return FAIL_REASON_NONE;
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
        (sm->last_fail_reason != FAIL_REASON_UNCONFIRMED_BOOT)) {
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

static void make_default_metadata(boot_metadata_t *md)
{
    uint32_t i;

    md->magic              = META_MAGIC;
    md->version            = META_VERSION;
    md->generation_counter = 0u;
    md->crc32              = 0u;

    md->last_booted_slot   = BOOT_SLOT_NONE;
    md->reserved0          = 0u;
    md->reserved1          = 0u;
    md->reserved2          = 0u;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        md->slot[i].state               = SLOT_STATE_INVALID;
        md->slot[i].tries_remaining     = 0u;
        md->slot[i].boot_in_progress    = 0u;
        md->slot[i].last_fail_reason    = FAIL_REASON_META_INVALID;
        md->slot[i].runtime_reset_count = 0u;
        md->slot[i].runtime_fail_reason = 0u;
    }
}

static int read_metadata_copy(const boot_metadata_desc_t *desc,
                              boot_metadata_t *out_md)
{
    if (!storage_read_bytes(desc->storage,
                            desc->base_addr,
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

    a_valid = read_metadata_copy(&g_boot_metadata_a, &md_a);
    b_valid = read_metadata_copy(&g_boot_metadata_b, &md_b);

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
    const boot_metadata_desc_t *dst_desc;

    if (*io_active_slot == META_SLOT_A) {
        dst_slot = META_SLOT_B;
        dst_desc = &g_boot_metadata_b;
    } else {
        dst_slot = META_SLOT_A;
        dst_desc = &g_boot_metadata_a;
    }

    md->generation_counter += 1u;
    finalize_metadata_crc(md);

    if (!storage_write_bytes(dst_desc->storage,
                             dst_desc->base_addr,
                             (const uint8_t *)md,
                             (uint32_t)sizeof(boot_metadata_t))) {
        return 0;
    }

    *io_active_slot = dst_slot;

    return 1;
}

static int recover_from_incomplete_boot_slot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if ((sm->state == SLOT_STATE_PENDING) &&
        (sm->boot_in_progress != 0u) &&
        (md->last_booted_slot == slot_index)) {

        sm->boot_in_progress = 0u;
        sm->last_fail_reason = FAIL_REASON_UNCONFIRMED_BOOT;

        if (sm->tries_remaining == 0u) {
            sm->state = SLOT_STATE_INVALID;
        }

        return 1;
    }

    if (sm->boot_in_progress != 0u) {
        sm->boot_in_progress = 0u;
        return 1;
    }

    return 0;
}

/*
Properties "boot_in_progress" and "tries_remaining" == 0 is indicating a slot that won't be booted again
The same slot can't logically have the state set to PENDING
*/
static int normalize_slot_state(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if ((sm->state == SLOT_STATE_PENDING) &&
        (sm->boot_in_progress == 0u) &&
        (sm->tries_remaining == 0u)) {

        sm->state               = SLOT_STATE_INVALID;
        sm->last_fail_reason    = FAIL_REASON_UNCONFIRMED_BOOT;
        sm->runtime_reset_count = 0u;
        sm->runtime_fail_reason = 0u;
        return 1;
    }

    if ((sm->state == SLOT_STATE_SUSPECT) &&
        (sm->runtime_reset_count >= SUSPECT_BOOT_LIMIT)) {

        sm->state            = SLOT_STATE_INVALID;
        sm->tries_remaining  = 0u;
        sm->boot_in_progress = 0u;

        if (sm->last_fail_reason == FAIL_REASON_NONE) {
            sm->last_fail_reason = FAIL_REASON_UNCONFIRMED_BOOT;
        }

        return 1;
    }

    return 0;
}

static int apply_slot_validation_result(boot_metadata_t *md,
                                        uint32_t slot_index,
                                        int image_valid,
                                        uint32_t image_fail_reason)
{
    boot_slot_metadata_t *sm;
    uint32_t slot_role;
    uint32_t new_state;
    uint32_t new_tries_remaining;
    uint32_t new_boot_in_progress;
    uint32_t new_fail_reason;
    uint32_t new_runtime_reset_count;
    uint32_t new_runtime_fail_reason;

    sm = &md->slot[slot_index];
    slot_role = g_boot_slots[slot_index].role;

    if (image_valid != 0) {
        if (slot_role == SLOT_ROLE_GOLDEN) {
            new_state               = SLOT_STATE_CONFIRMED;
            new_tries_remaining     = 0u;
            new_boot_in_progress    = 0u;
            new_fail_reason         = FAIL_REASON_NONE;
            new_runtime_reset_count = 0u;
            new_runtime_fail_reason = 0u;

            if ((sm->state != new_state) ||
                (sm->tries_remaining != new_tries_remaining) ||
                (sm->boot_in_progress != new_boot_in_progress) ||
                (sm->last_fail_reason != new_fail_reason) ||
                (sm->runtime_reset_count != new_runtime_reset_count) ||
                (sm->runtime_fail_reason != new_runtime_fail_reason)) {

                sm->state               = new_state;
                sm->tries_remaining     = new_tries_remaining;
                sm->boot_in_progress    = new_boot_in_progress;
                sm->last_fail_reason    = new_fail_reason;
                sm->runtime_reset_count = new_runtime_reset_count;
                sm->runtime_fail_reason = new_runtime_fail_reason;
                return 1;
            }
        }

        return 0;
    }

    new_fail_reason = map_img_fail_reason(image_fail_reason);
    new_state = SLOT_STATE_INVALID;
    new_tries_remaining = 0u;
    new_boot_in_progress = 0u;
    new_runtime_reset_count = 0u;
    new_runtime_fail_reason = 0u;

    if ((sm->state != new_state) ||
        (sm->tries_remaining != new_tries_remaining) ||
        (sm->boot_in_progress != new_boot_in_progress) ||
        (sm->last_fail_reason != new_fail_reason) ||
        (sm->runtime_reset_count != new_runtime_reset_count) ||
        (sm->runtime_fail_reason != new_runtime_fail_reason)) {

        sm->state               = new_state;
        sm->tries_remaining     = new_tries_remaining;
        sm->boot_in_progress    = new_boot_in_progress;
        sm->last_fail_reason    = new_fail_reason;
        sm->runtime_reset_count = new_runtime_reset_count;
        sm->runtime_fail_reason = new_runtime_fail_reason;
        return 1;
    }

    return 0;
}

static int normalize_multiple_pending_normals(boot_metadata_t *md)
{
    uint32_t i;
    uint32_t pending_count;
    int slots_changed;

    pending_count = 0u;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_NORMAL) &&
            (md->slot[i].state == SLOT_STATE_PENDING)) {
            pending_count += 1u;
        }
    }

    if (pending_count <= 1u) {
        return 0;
    }

    slots_changed = 0;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_NORMAL) &&
            (md->slot[i].state == SLOT_STATE_PENDING)) {

            md->slot[i].state               = SLOT_STATE_INVALID;
            md->slot[i].tries_remaining     = 0u;
            md->slot[i].boot_in_progress    = 0u;
            md->slot[i].last_fail_reason    = FAIL_REASON_META_INVALID;
            md->slot[i].runtime_reset_count = 0u;
            md->slot[i].runtime_fail_reason = 0u;
            slots_changed = 1;
        }
    }

    return slots_changed;
}

static int slot_is_candidate(const boot_metadata_t *md,
                             uint32_t slot_index,
                             int image_valid,
                             uint32_t required_role,
                             uint32_t required_state)
{
    const boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if (g_boot_slots[slot_index].role != required_role) {
        return 0;
    }

    if (image_valid == 0) {
        return 0;
    }

    if (sm->state != required_state) {
        return 0;
    }

    if ((required_state == SLOT_STATE_PENDING) &&
        ((sm->boot_in_progress != 0u) || (sm->tries_remaining == 0u))) {
        return 0;
    }

    if ((required_state == SLOT_STATE_SUSPECT) &&
        (sm->runtime_reset_count >= SUSPECT_BOOT_LIMIT)) {
        return 0;
    }

    return 1;
}

static uint32_t select_boot_slot(const boot_metadata_t *md,
                                 const int slot_valid[BOOT_SLOT_COUNT])
{
    uint32_t i;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_PENDING)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_CONFIRMED)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if (slot_is_candidate(md, i, slot_valid[i],
                              SLOT_ROLE_NORMAL, SLOT_STATE_SUSPECT)) {
            return i;
        }
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        if ((g_boot_slots[i].role == SLOT_ROLE_GOLDEN) &&
            (slot_valid[i] != 0)) {
            return i;
        }
    }

    return BOOT_SLOT_NONE;
}

static int slot_requires_confirmation(uint32_t slot_index)
{
    if (g_boot_slots[slot_index].role == SLOT_ROLE_NORMAL) {
        return 1;
    }

    return 0;
}

static void prepare_metadata_for_slot_boot(boot_metadata_t *md, uint32_t slot_index)
{
    boot_slot_metadata_t *sm;

    sm = &md->slot[slot_index];

    if (slot_requires_confirmation(slot_index) != 0) {
        if (sm->state == SLOT_STATE_PENDING) {
            sm->tries_remaining -= 1u;
            sm->boot_in_progress = 1u;
        } else {
            sm->boot_in_progress = 0u;
        }

        if (sm->state == SLOT_STATE_SUSPECT) {
            sm->runtime_reset_count += 1u;
        }

        sm->last_fail_reason = FAIL_REASON_NONE;
    } else {
        sm->boot_in_progress = 0u;
    }

    md->last_booted_slot = slot_index;
}

static void boot_image_from_slot(uint32_t slot_index)
{
    const boot_slot_desc_t *slot;
    image_header_t hdr;
    uint8_t *dst;

    slot = &g_boot_slots[slot_index];

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr,
                            (uint8_t *)&hdr,
                            (uint32_t)sizeof(image_header_t))) {
        while (1) {
        }
    }

    dst = (uint8_t *)(uintptr_t)hdr.load_addr;

    if (!storage_read_bytes(slot->storage,
                            slot->base_addr + (uint32_t)sizeof(image_header_t),
                            dst,
                            hdr.image_size_bytes)) {
        while (1) {
        }
    }

    ((entry_fn_t)(uintptr_t)hdr.entry_addr)();

    while (1) {
    }
}




void stage0_main(void)
{
    boot_metadata_t md;
    uint32_t active_meta_slot;
    int metadata_ok;
    int metadata_dirty;
    int slot_valid[BOOT_SLOT_COUNT];
    uint32_t slot_img_fail_reason[BOOT_SLOT_COUNT];
    uint32_t i;
    uint32_t boot_slot;

    active_meta_slot = META_SLOT_NONE;

    metadata_ok = load_active_metadata(&md, &active_meta_slot);
    if (!metadata_ok) {
        make_default_metadata(&md);
        (void)persist_metadata(&md, &active_meta_slot);
    }

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        slot_img_fail_reason[i] = IMG_FAIL_NONE;
        slot_valid[i] = validate_image_slot(i, &slot_img_fail_reason[i]);
    }

    metadata_dirty = 0;

    for (i = 0u; i < BOOT_SLOT_COUNT; ++i) {
        metadata_dirty |= recover_from_incomplete_boot_slot(&md, i);
        metadata_dirty |= normalize_slot_state(&md, i);
        metadata_dirty |= apply_slot_validation_result(&md,
                                                       i,
                                                       slot_valid[i],
                                                       slot_img_fail_reason[i]);
    }

    metadata_dirty |= normalize_multiple_pending_normals(&md);

    if (metadata_dirty != 0) {
        (void)persist_metadata(&md, &active_meta_slot);
    }

    boot_slot = select_boot_slot(&md, slot_valid);

    if (boot_slot != BOOT_SLOT_NONE) {
        prepare_metadata_for_slot_boot(&md, boot_slot);
        (void)persist_metadata(&md, &active_meta_slot);
        boot_image_from_slot(boot_slot);
    }

    while (1) {
    }
}