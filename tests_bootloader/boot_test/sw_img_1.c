#include <stdint.h>

#define GRGPIO_BASE 0x80000700u

volatile uint32_t * const gpioregs = (volatile uint32_t *)GRGPIO_BASE;

/* must be placed in .bss and start at zero */
static volatile uint32_t bss_probe;

static void delay(volatile uint32_t count)
{
    while (count--) {
        __asm__ volatile ("nop");
    }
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

    while (1) {
        gpioregs[1] = LED5_BIT;  /* high */
        delay(800000);
        gpioregs[1] = 0;         /* low */
        delay(800000);
    }
}