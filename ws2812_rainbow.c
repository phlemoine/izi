/**
 * @file   es2812_rainbow.c
 * @author Ondřej Hruška, 2016
 *
 * @brief  Example of a rainbow effect with
 *         WS2812 connected to GPIO2.
 *
 * This demo is in the public domain.
 */

#include "espressif/esp_common.h"
#include "FreeRTOS.h"
#include "task.h"
#include "esp/uart.h" // uart_set_baud
#include <stdio.h> // printf
#include <stdint.h>

#include "ws2812.h"
#include "ws2812_rainbow.h"


#define delay_ms(ms) vTaskDelay((ms) / portTICK_RATE_MS)


/** GPIO number used to control the RGBs */
static const uint8_t pin = 4;


/**
 */

void tskws2812 (void *pvParameters)
{
    // duration between color changes
    const uint8_t delay = 25;

    ws2812_rgb_t x = {.num = 0xFF0000}; // RED color

    while (1) {
        // iterate through the spectrum

        // note: This would be _WAY_ easier with HSL

        while(x.g < 0xFF) { x.g++; ws2812_set(pin, x.num); delay_ms(delay); } // R->RG
        while(x.r > 0x00) { x.r--; ws2812_set(pin, x.num); delay_ms(delay); } // RG->G
        while(x.b < 0xFF) { x.b++; ws2812_set(pin, x.num); delay_ms(delay); } // G->GB
        while(x.g > 0x00) { x.g--; ws2812_set(pin, x.num); delay_ms(delay); } // GB->B
        while(x.r < 0xFF) { x.r++; ws2812_set(pin, x.num); delay_ms(delay); } // B->BR
        while(x.b > 0x00) { x.b--; ws2812_set(pin, x.num); delay_ms(delay); } // BR->R
    }
}

bool ws2812_control(ws2812_commands_t command)
{
    ws2812_rgb_t x;

    switch (command)
    {
    case WS2812_RAINBOW:
        xTaskCreate(&tskws2812, (signed char *)"tskws2812", 512, NULL, 2, NULL);
        return true;
        break;
    case WS2812_PURPLE: 
printf("purple\n");
        {ws2812_rgb_t c=WS2812_RGB(0, 0xFF, 0xFF);
        x=c;}
        break;
    case WS2812_BLUE: 
printf("blue\n");
        {ws2812_rgb_t c=WS2812_RGB(0, 0, 0xFF);
        x=c;}
        break;
    case WS2812_RED:
printf("red\n");
        {ws2812_rgb_t c=WS2812_RGB(0xFF,0,0);
        x=c;}
        break;
    case WS2812_YELLOW:
printf("yellow\n");
        {ws2812_rgb_t c=WS2812_RGB(0, 0xFF, 0xFF);
        x=c;}
        break;
    case WS2812_WHITE:
printf("white\n");
        {ws2812_rgb_t c=WS2812_RGB(0xFF, 0xFF, 0xFF);
        x=c;}
        break;
    case WS2812_GREEN:
printf("green\n");
        {ws2812_rgb_t c=WS2812_RGB(0, 0xFF, 0);
        x=c;}
        break;
    case WS2812_OFF:
    default:
        ws2812_off(pin);
        return true;
    }

    ws2812_set(pin, x.num); 
    return true;
}

bool ws2812_control_rgb(char* c)
{
  // c should be 0xrrggbb
  // 0 30
  // 9 39
  // a 61 A 41
  // f 66 F 46
  int r,g,b;
  c[8]=0;
printf("%s\n",c);
printf("%c\n",c[2]);
printf("%x\n",c[2]);
printf("%d\n",c[2]&0x0F);
printf("%d\n",(c[2]&0x0F)+9);


  r =(c[2]>0x60?(c[2]&0x0F)+9:c[2]&0x0F)<<4;
  r|=(c[3]>0x60?(c[3]&0x0F)+9:c[3]&0x0F);
  g =(c[4]>0x60?(c[4]&0x0F)+9:c[4]&0x0F)<<4;
  g|=(c[5]>0x60?(c[5]&0x0F)+9:c[5]&0x0F);
  b =(c[6]>0x60?(c[6]&0x0F)+9:c[6]&0x0F)<<4;
  b|=(c[7]>0x60?(c[7]&0x0F)+9:c[7]&0x0F);
printf("%x %x %x\n",r,g,b);

  return true;
}

/**
 * @brief "rainbow" effect on a RGB strip (30 pixels - can be adjusted)
 *
 * This example shows how to use the "procedural generation" of colors.
 *
 * The pixel colors are calculated on the fly, which saves RAM
 * (especially with large displays).
 */
void demo_strip(void *pvParameters)
{
    const uint8_t anim_step = 10;
    const uint8_t anim_max = 250;

    // Number of your "pixels"
    const uint8_t pixel_count = 30;

    // duration between color changes
    const uint8_t delay = 25;

    ws2812_rgb_t color = WS2812_RGB(anim_max, 0, 0);
    uint8_t step = 0;

    ws2812_rgb_t color2 = WS2812_RGB(anim_max, 0, 0);
    uint8_t step2 = 0;

    while (1) {

        color = color2;
        step = step2;

        // Start a data sequence (disables interrupts)
        ws2812_seq_start();

        for (uint8_t i = 0; i < pixel_count; i++) {

            // send a color
            ws2812_seq_rgb(pin, color.num);

            // now we have a few hundred nanoseconds
            // to calculate the next color

            if (i == 1) {
                color2 = color;
                step2 = step;
            }

            switch (step) {
                case 0: color.g += anim_step; if (color.g >= anim_max) step++;  break;
                case 1: color.r -= anim_step; if (color.r == 0) step++; break;
                case 2: color.b += anim_step; if (color.b >= anim_max) step++; break;
                case 3: color.g -= anim_step; if (color.g == 0) step++; break;
                case 4: color.r += anim_step; if (color.r >= anim_max) step++; break;
                case 5: color.b -= anim_step; if (color.b == 0) step = 0; break;
            }
        }

        // End the data sequence, display colors (interrupts are restored)
        ws2812_seq_end();

        // wait a bit
        delay_ms(delay);
    }
}


void ws2812_init(void)
{

    // Configure the GPIO
    gpio_enable(pin, GPIO_OUTPUT);

}
