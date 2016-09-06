/**
 * Example of ws2812_i2s library usage.
 *
 * This example shows light that travels in circle with fading tail.
 * As ws2812_i2s library using hardware I2S the output pin is GPIO3 and
 * can not be changed.
 *
 * This sample code is in the public domain.,
 */
#include "espressif/esp_common.h"
#include "FreeRTOS.h"
#include "task.h"
#include <semphr.h>

#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "ws2812_i2s.h"
#include "ws2812_i2s/ws2812_i2s.h"
#include "hizi8266.h"

const uint32_t LED_NUMBER = 1;

extern xSemaphoreHandle xSemaphore_i2pins;



void tskws2812 (void *pvParameters)
{
    uint32_t i = (uint32_t)pvParameters;
    ws2812_pixel_t colour;
    colour.red=(i&0xFF0000)>>16;
    colour.green=(i&0xFF00)>>8;
    colour.blue=i&0xFF;

    if (xSemaphoreTake(xSemaphore_i2pins, portMAX_DELAY) == pdTRUE)
    {
        IDEB printf("red:%x,green:%x,blue:%x\n",colour.red,colour.green,colour.blue);
        ws2812_i2s_init(LED_NUMBER);
        ws2812_i2s_update(&colour);
        xSemaphoreGive(xSemaphore_i2pins);
    }

    vTaskDelete(NULL);
}

bool ws2812_control(ws2812_commands_t command)
{
    ws2812_pixel_t colour = {0, 0, 0};
    colour.red=0;
    colour.green=0;
    colour.blue=0;

    switch (command)
    {
    case WS2812_RAINBOW:
        return false;
        break;
    case WS2812_EMERALD:
      colour.red=85;
      colour.blue=120;
      colour.green=200;
      break;
    case WS2812_LILAS:
      colour.red=85;
      colour.blue=212;
      colour.green=63;
      break;
    case WS2812_TURQUOISE:
      colour.red=64;
      colour.blue=224;
      colour.green=208;
      break;
    case WS2812_PURPLE: 
printf("purple\n");
      colour.blue=0xff;
      colour.red=0xff;
      break;
    case WS2812_BLUE: 
printf("blue\n");
      colour.blue=0xFF;
      break;
    case WS2812_RED:
printf("red\n");
      colour.red=0xFF;
      break;
    case WS2812_YELLOW:
printf("yellow\n");
      colour.green=0xff;
      colour.red=0xff;
      break;
    case WS2812_WHITE:
printf("white\n");
      colour.blue=0xff;
      colour.red=0xff;
      colour.green=0xff;
      break;
    case WS2812_GREEN:
printf("green\n");
      colour.green=0xff;
      break;
    case WS2812_ORANGE:
      colour.red=0xff;
      colour.green=165;
      break;
    case WS2812_SALMON:
      colour.red=0xff;
      colour.green=160;
      colour.blue=122;
      break;
    case WS2812_CORAL:
      colour.red=0xff;
      colour.green=127;
      colour.blue=80;
      break;
    case WS2812_DARK_ORANGE:
      colour.red=0xff;
      colour.green=140;
      break;
    case WS2812_OFF:
    default:
 // already set to 0
    break;
    }

    uint32_t colour_i;
    colour_i=colour.red<<16 | colour.green<<8 | colour.blue;
    IDEB2 printf("red:%x,green:%x,blue:%x ==> %x\n",colour.red,colour.green,colour.blue, colour_i);
    xTaskCreate(&tskws2812, (signed char *)"tskws2812", 512, (void*)colour_i, 2, NULL);
    return true;
}

bool ws2812_control_rgb(unsigned char* c)
{
  // c should be 0xrrggbb
  // 0 30
  // 9 39
  // a 61 A 41
  // f 66 F 46
  unsigned int r,g,b;
  r =(c[2]>0x40?(c[2]&0x0F)+9:c[2]&0x0F)<<4;
  r|=(c[3]>0x40?(c[3]&0x0F)+9:c[3]&0x0F);
  g =(c[4]>0x40?(c[4]&0x0F)+9:c[4]&0x0F)<<4;
  g|=(c[5]>0x40?(c[5]&0x0F)+9:c[5]&0x0F);
  b =(c[6]>0x40?(c[6]&0x0F)+9:c[6]&0x0F)<<4;
  b|=(c[7]>0x40?(c[7]&0x0F)+9:c[7]&0x0F);

  uint32_t colour_i;
  colour_i=r<<16 | g<<8 | b;
  IDEB2 printf("red:%x,green:%x,blue:%x ==> %x\n",r,g,b, colour_i);
  xTaskCreate(&tskws2812, (signed char *)"tskws2812", 512, (void*)colour_i, 2, NULL);

  return true;
}


void ws2812_init(void)
{

    // Configure the GPIO
  //  ws2812_i2s_init(LED_NUMBER);

}
