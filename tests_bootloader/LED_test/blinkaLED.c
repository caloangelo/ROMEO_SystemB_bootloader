#include <stdint.h>

#define GRGPIO_BASE 0x80000700u

volatile uint32_t * const gpioregs = (volatile uint32_t *)GRGPIO_BASE;

static void delay(volatile uint32_t count)
{
    while (count--) {
        __asm__ volatile ("nop");
    }
}

int main(void)
{
    const uint32_t LED5_BIT = 1u << 0;

    gpioregs[2] = LED5_BIT;   // direction: bit 0 as output

    while (1) {
        gpioregs[1] = LED5_BIT;  // output high
        delay(800000);
        gpioregs[1] = 0;         // output low
        delay(800000);
    }
}