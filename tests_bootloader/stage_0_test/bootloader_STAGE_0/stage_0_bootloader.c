#include <stdint.h>


#define PAYLOAD_SRC_ADDR   0x00010000u   /* start of payload memory window */
#define PAYLOAD_DST_ADDR   0x40000000u   /* where payload is linked to run */
#define PAYLOAD_SIZE_BYTES 0x00002000u   /* first test: fixed size, example 8 KiB */


static void delay(volatile uint32_t count)
{
    while (count--) {
        __asm__ volatile ("nop");
    }
}

static void copy_words(const uint32_t *src, uint32_t *dst, uint32_t nwords)
{
    while (nwords--) {
        *dst++ = *src++;
    }
}

typedef void (*entry_fn_t)(void);

void stage0_main(void)
{
    const uint32_t *src = (const uint32_t *)PAYLOAD_SRC_ADDR;
    uint32_t *dst = (uint32_t *)PAYLOAD_DST_ADDR;
    uint32_t nwords = PAYLOAD_SIZE_BYTES / 4u;

    /* copy payload from non-volatile source to RAM */
    copy_words(src, dst, nwords);

    /* jump to payload entry */
    ((entry_fn_t)PAYLOAD_DST_ADDR)();

    while (1) {
        /* should never return */
    }
}