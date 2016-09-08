#ifndef _H_HARDWARE_H
#define _H_HARDWARE_H
typedef enum { IZI_STARTUP, IZI_AUDIO, IZI_LED, IZI_UART, IZI_OFF } izi_hw_mode_t;
bool init_hardware(izi_hw_mode_t);
bool hardware_release();

void led_red_on();
void led_red_off();
void led_blue_on();
void led_blue_off();
#endif
