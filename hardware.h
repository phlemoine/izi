#ifndef _H_HARDWARE_H
#define _H_HARDWARE_H
typedef enum { IZI_STARTUP, IZI_AUDIO, IZI_LED, IZI_UART, IZI_DOWNLOAD, IZI_PROGWALDO
 } izi_hw_mode_t;
bool init_hardware(izi_hw_mode_t);
bool hardware_release();

void led_red_on();
void led_red_off();
void led_blue_on();
void led_blue_off();
void reset_waldo();
void hardware_audio_amp_on();
void hardware_audio_amp_off();
void hardware_led_ctrl_on();
void hardware_led_ctrl_off();
void gpio_control(int,int);

#define GPIO_MAX98357A_SD 4
#define GPIO_RED_LED  0
#define GPIO_BLUE_LED 2 // also I2S, I2S also using 3 and 15
#define GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE 5
#define GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE 13
#define GPIO_LED_CONTROL 12
#define GPIO_RST_WALDO 14
#define GPIO_0_WALDO 13
#define GPIO_15_WALDO 3

#define UART_WALDO_RX_MAIN_SIDE 0
#define UART_WALDO_TX_MAIN_SIDE 1

#define GPIO_WALDO_TO_MAIN_RTS_SNIF_SIDE 14
#define GPIO_MAIN_TO_WALDO_RTS_SNIF_SIDE 0
#endif
