#include <FreeRTOS.h>
#include <semphr.h>
#include "i2s_dma/i2s_dma.h"
#include <esp/gpio.h>
#include <esp/uart.h>
#include "hardware.h"

#include "espressif/esp8266/eagle_soc.h"
#include "espressif/esp8266/pin_mux_register.h"

#define GPIO_MAX98357A_SD 4
#define GPIO_RED_LED  0
#define GPIO_BLUE_LED 2
#define GPIO_LED GPIO_RED_LED
#define LED_OFF 1
#define LED_ON  0


extern xSemaphoreHandle xSemaphore_i2pins;

void fake_dma_isr_handler(void){}


bool init_hardware(izi_hw_mode_t mode)
{
    if (xSemaphoreTake(xSemaphore_i2pins, portMAX_DELAY) == pdFALSE)
        return false;

    switch (mode) {
    case IZI_STARTUP:
        led_red_off();
        led_blue_off();
        hardware_release();
    break;
    case IZI_AUDIO:
        gpio_enable(GPIO_MAX98357A_SD, GPIO_OUT_OPEN_DRAIN);
        gpio_write(GPIO_MAX98357A_SD, GPIO_OUT_OPEN_DRAIN);
        // dma and i2s init taken care in audio.c
    break;
    case IZI_LED:
    break;
    case IZI_UART:
        uart_set_baud(0, 115200);
        // get UART RX0 and TX1 ready
        PIN_FUNC_SELECT(PERIPHS_IO_MUX_U0RXD_U, FUNC_U0RXD);
        PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO2_U, FUNC_U1TXD_BK);
    break;
    case IZI_OFF: default: return false;
    break;
    }
    return true;
}

bool hardware_release()
{
    const int sample_rate=16000;
    i2s_clock_div_t clock_div = i2s_get_clock_div(sample_rate * 2 * 16);
    i2s_pins_t i2s_pins = {.data = true, .clock = true, .ws = true};
    i2s_dma_init(fake_dma_isr_handler, clock_div, i2s_pins);
    gpio_enable(GPIO_MAX98357A_SD, GPIO_OUTPUT);
    gpio_write(GPIO_MAX98357A_SD, 0); // shutdown audio amp

    return (xSemaphoreGive(xSemaphore_i2pins) == pdTRUE);
}

void led_red_on() {
    gpio_enable(GPIO_RED_LED, GPIO_OUTPUT);
    gpio_write(GPIO_RED_LED, LED_ON);
}
void led_red_off() {
    gpio_enable(GPIO_RED_LED, GPIO_OUTPUT);
    gpio_write(GPIO_RED_LED, LED_OFF);
}
void led_blue_on() {
    gpio_enable(GPIO_BLUE_LED, GPIO_OUTPUT);
    gpio_write(GPIO_BLUE_LED, LED_ON);
}
void led_blue_off() {
    gpio_enable(GPIO_BLUE_LED, GPIO_OUTPUT);
    gpio_write(GPIO_BLUE_LED, LED_OFF);
}
