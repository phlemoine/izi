#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>
#include "i2s_dma/i2s_dma.h"
#include <stdio.h>
#include <esp/gpio.h>
#include <esp/uart.h>
#include "hardware.h"

#include "espressif/esp_wifi.h"
#include "espressif/esp8266/eagle_soc.h"
#include "espressif/esp8266/pin_mux_register.h"
#include "espressif/esp8266/uart_register.h"

#define LED_OFF 1
#define LED_ON  0
#define LED_CONTROL_ON  0
#define LED_CONTROL_OFF 1


// semaphore
// protect i2s pins use for
//   - i2s audio
//   - rx/tx uart
//   - ws2812
static xSemaphoreHandle xSemaphore_i2s_pins;




bool init_hardware(izi_hw_mode_t mode)
{
    if (!xSemaphore_i2s_pins)
        xSemaphore_i2s_pins = xSemaphoreCreateMutex();

    if (xSemaphoreTake(xSemaphore_i2s_pins, portMAX_DELAY) == pdFALSE)
        return false;

    switch (mode) {
    case IZI_STARTUP:
        // no audio: taken care in hardware_release
        // setup pins for led control: setting value taken care in hardware_release
//        gpio_set_pullup(GPIO_LED_CONTROL,true,false);
        gpio_enable(GPIO_LED_CONTROL, GPIO_OUTPUT);

        // setup pins for RTS to waldo
        gpio_enable(GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE, GPIO_OUTPUT);
        gpio_write(GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE, 1);
        // setup pins for reset waldo
        gpio_enable(GPIO_RST_WALDO, GPIO_OUTPUT);
        gpio_write(GPIO_RST_WALDO, 1);
        reset_waldo();
        // on board leds
        led_red_off();
        //led_blue_off();
        sdk_wifi_status_led_install(0, PERIPHS_IO_MUX_GPIO0_U, FUNC_GPIO0);
        hardware_release();
    break;
    case IZI_AUDIO:
        // dma and i2s init taken care in audio.c
        // i2s pins are configured init_dma (see i2s_dma.c)
        // audio amp is set right after 1st buffer is ready, and shut off right after playback ends
    break;
    case IZI_LED:
        // hardware control on is taken care in ws2812.c due to that problem with i2s
        // which solution is to send the update color command twice
        //hardware_led_ctrl_on();
    break;
    case IZI_UART:
        uart_set_baud(0, 115200);
        uart_set_baud(1, 115200);
        // get UART RX0 and TX1 ready
        PIN_FUNC_SELECT(PERIPHS_IO_MUX_U0RXD_U, FUNC_U0RXD);
        PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO2_U, FUNC_U1TXD_BK);
        //clear rx0 and tx1 fifo
        SET_PERI_REG_MASK  (UART_CONF0(0), UART_RXFIFO_RST);
        CLEAR_PERI_REG_MASK(UART_CONF0(0), UART_RXFIFO_RST);
        SET_PERI_REG_MASK  (UART_CONF0(1), UART_TXFIFO_RST);
        CLEAR_PERI_REG_MASK(UART_CONF0(1), UART_TXFIFO_RST);
        //set rx fifo trigger to 1
        WRITE_PERI_REG(UART_CONF1(0),
                        ((1 & UART_RXFIFO_FULL_THRHD) << UART_RXFIFO_FULL_THRHD_S));
        WRITE_PERI_REG(UART_CONF1(1),
                        ((30 & UART_TXFIFO_EMPTY_THRHD)<<UART_TXFIFO_EMPTY_THRHD_S));

    break;
    case IZI_DOWNLOAD:
        // just acquire sema
    break;
    case IZI_PROGWALDO:
        // programming (BL) requires
        //  GPIO0 down              <- that's pin 13
        //  reset down and then up  <- that's pin 14
        //  GPIO2 up                <- no pin, but pulled up on board
        //  GPIO15 down             <- that's pin 3, RX0
        gpio_enable(14, GPIO_OUTPUT);
        gpio_enable(13, GPIO_OUTPUT);
        gpio_enable(3,  GPIO_OUTPUT);
        gpio_write(14, 0); // reset and keep in reset
        gpio_write(13, 0); // set boot config
        gpio_write(3,  0); // again
        vTaskDelay(300 / portTICK_RATE_MS);
        gpio_write(14, 1); // release reset
    break;
    default:
        return  false;
    break;
    }
    return true;
}

bool hardware_release()
{
    hardware_audio_amp_off();
    hardware_led_ctrl_off();
    led_blue_off();
    led_red_off();
    return (xSemaphoreGive(xSemaphore_i2s_pins) == pdTRUE);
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

void reset_waldo() {
    // GPIO3 IZI ==> GPIO15 W
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_U0RXD_U, FUNC_GPIO3);
//    PIN_PULLUP_DIS(PERIPHS_IO_MUX_U0RXD_U);
    gpio_set_pullup(3, false, true);
    gpio_enable(3, GPIO_OUTPUT);

    // GPIO13 IZI ==> GPIO0 W
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_MTCK_U, FUNC_GPIO13);
    //PIN_PULLUP_DIS (PERIPHS_IO_MUX_MTCK_U);
    //gpio_set_pullup(13, true, true);
    //gpio_enable(13, GPIO_OUTPUT);
//    gpio_enable(13, GPIO_INPUT); //GPIO0_W pulled up on board
    gpio_enable(13, GPIO_OUT_OPEN_DRAIN);

    // GPIO14 IZI ==> RESET W
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_MTMS_U, FUNC_GPIO14);
    gpio_enable(GPIO_RST_WALDO, GPIO_OUTPUT);

    // other pins, trying stuff
    //gpio_enable(2, GPIO_INPUT);
    //gpio_enable(5, GPIO_INPUT);
    gpio_enable(2, GPIO_OUTPUT);
    gpio_enable(5, GPIO_OUTPUT);
    gpio_write(2, 0);
    gpio_write(5, 0);
//    gpio_enable(GPIO_0_WALDO, GPIO_INPUT);
//    gpio_enable(GPIO_15_WALDO, GPIO_INPUT);
//#define GPIO_0_WALDO 13
//#define GPIO_15_WALDO 3

    // reset flow
    gpio_write(GPIO_RST_WALDO, 1);                  // reset high
    vTaskDelay(300 / portTICK_RATE_MS);
    gpio_write(GPIO_RST_WALDO, 0);                  // reset low
    vTaskDelay(300 / portTICK_RATE_MS);
    gpio_write(GPIO_15_WALDO,  0);                  // waldo's GPIO15 to 0
    //gpio_write(GPIO_0_WALDO,   1);                  // waldo's GPIO0  to 1
    vTaskDelay(300 / portTICK_RATE_MS);
    gpio_write(GPIO_RST_WALDO, 1);                  // reset high

}
inline void hardware_audio_amp_on() {
    gpio_enable(GPIO_MAX98357A_SD, GPIO_OUT_OPEN_DRAIN);
    gpio_write(GPIO_MAX98357A_SD, 1);
}
inline void hardware_audio_amp_off() {
    // setting an open drain pin to 0 really forces it to 0 (yet TBV)
    gpio_enable(GPIO_MAX98357A_SD, GPIO_OUTPUT);
    gpio_write(GPIO_MAX98357A_SD, 0);
}
inline void hardware_led_ctrl_on() {
    gpio_write(GPIO_LED_CONTROL, LED_CONTROL_ON);
    vTaskDelay(100 / portTICK_RATE_MS);
}
inline void hardware_led_ctrl_off() {
    gpio_write(GPIO_LED_CONTROL, LED_CONTROL_OFF); // shutdown led control
    vTaskDelay(100 / portTICK_RATE_MS);
}
void gpio_control(int gpio,int val) {
    gpio_enable(gpio, GPIO_OUTPUT);
    gpio_write(gpio, val);
}
