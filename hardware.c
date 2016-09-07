#include <FreeRTOS.h>
#include <semphr.h>
#include "i2s_dma/i2s_dma.h"

extern xSemaphoreHandle xSemaphore_i2pins;

void fake_dma_isr_handler(void){}

void hardware_release()
{
    const int sample_rate=16000;
    i2s_clock_div_t clock_div = i2s_get_clock_div(sample_rate * 2 * 16);
    i2s_pins_t i2s_pins = {.data = true, .clock = true, .ws = true};
    i2s_dma_init(fake_dma_isr_handler, clock_div, i2s_pins);
    xSemaphoreGive(xSemaphore_i2pins);
}

