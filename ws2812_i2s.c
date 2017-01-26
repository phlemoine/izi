/**
 */
#include "espressif/esp_common.h"
#include "FreeRTOS.h"
#include "task.h"
#include <semphr.h>

#include <stdlib.h>

#include "ws2812_i2s.h"
#include "ws2812_i2s/ws2812_i2s.h"
#include "izi8266.h"
#include "hardware.h"

#define LED_NUMBER 1
xSemaphoreHandle semaphore_ws2812;
volatile uint32_t requested_color;

#ifdef WS2812_DEBUG
volatile int r=0, e=0;
#endif

void tskws2812 (void *pvParameters)
{
    IDEB printf("%s: started -",__func__);
    IDEB print_mem_status("");

    for(;;) {
        xSemaphoreTake(semaphore_ws2812, portMAX_DELAY);
        ws2812_pixel_t colour;
        colour.red  = (requested_color&0xFF0000)>>16;
        colour.green= (requested_color&0xFF00)>>8;
        colour.blue =  requested_color&0xFF;

        if (init_hardware(IZI_LED))
        {
            IDEB printf("red:%x,green:%x,blue:%x\n",colour.red,colour.green,colour.blue);
            // after spending several days debugging, the only option was to set the led color twice
            ws2812_i2s_init(LED_NUMBER);
            ws2812_i2s_update(&colour);
            ws2812_i2s_init(LED_NUMBER);
            hardware_led_ctrl_on();
            ws2812_i2s_update(&colour);
            vTaskDelay(200 / portTICK_RATE_MS); // looks like we should not shut the led off too rapidly
            hardware_release();
        }

#ifdef WS2812_DEBUG
        IDEB printf ("%s: requests: %d, executed: %d <------------------------------------\n",
                     __func__,r,++e);
#endif
        IDEB print_mem_status(__func__);
    }
    IERR printf("%s: ERROR: UNEXPECTED TERMINATION",__func__);
    vTaskDelete(NULL);
}

bool ws2812_control_color(char* col)
{
    ws2812_pixel_t colour = {0, 0, 0};
    switch (*col)
    {
    case 'w'://WS2812_WHITE
      colour.blue=0xff; colour.red=0xff; colour.green=0xff; break;
    case 'e'://WS2812_EMERALD
      colour.red=85;   colour.green=200; colour.blue=120;   break;
    case 'l'://WS2812_LILAS
      colour.red=85;   colour.green=63;  colour.blue=212;   break;
    case 't'://WS2812_TURQUOISE
      colour.red=64;   colour.green=208; colour.blue=224;   break;
    case 's'://WS2812_SALMON
      colour.red=0xff; colour.green=160; colour.blue=122;   break;
    case 'c'://WS2812_CORAL
      colour.red=0xff; colour.green=127; colour.blue=80;    break;
    case 'y'://WS2812_YELLOW
      colour.red=0xff; colour.green=0xff; break;
    case 'Y'://WS2812_LIGHT YELLOW
      colour.red=0x7f; colour.green=0x7f; break;
    case 'p'://WS2812_PURPLE
      colour.red=0xff; colour.blue=0xff;  break;
    case 'o'://WS2812_ORANGE
      colour.red=0xff; colour.green=165;  break;
    case 'd'://WS2812_DARK_ORANGE
      colour.red=0xff; colour.green=140;  break;
    case 'b'://WS2812_BLUE
      colour.blue=0xFF;  break;
    case 'r'://WS2812_RED
      colour.red=0xFF;   break;
    case 'g'://WS2812_GREEN
      colour.green=0xff; break;
    default: // already set to 0
    break;
    }

    requested_color = colour.red<<16 | colour.green<<8 | colour.blue;
    // notify task
#ifdef WS2812_DEBUG
    IDEB printf ("%s: requests: %d, executed: %d <------------------------------------\n",
                 __func__,++r,e);
#endif
    xSemaphoreGive(semaphore_ws2812);
    return true;
}

bool ws2812_control_rgb(char* c)
{
  // c should be 0xrrggbb
  // 0 30
  // 9 39
  // a 61 A 41
  // f 66 F 46
  uint32_t r,g,b;
  r =(c[2]>0x40?(c[2]&0x0F)+9:c[2]&0x0F)<<4;
  r|=(c[3]>0x40?(c[3]&0x0F)+9:c[3]&0x0F);
  g =(c[4]>0x40?(c[4]&0x0F)+9:c[4]&0x0F)<<4;
  g|=(c[5]>0x40?(c[5]&0x0F)+9:c[5]&0x0F);
  b =(c[6]>0x40?(c[6]&0x0F)+9:c[6]&0x0F)<<4;
  b|=(c[7]>0x40?(c[7]&0x0F)+9:c[7]&0x0F);

  requested_color = r<<16 | g<<8 | b;
  // notify task
#ifdef WS2812_DEBUG
  IDEB printf ("%s: requests: %d, executed: %d <------------------------------------\n",
               __func__,++r,e);
#endif
  xSemaphoreGive(semaphore_ws2812);

  return true;
}


void init_ws2812(void)
{
    vSemaphoreCreateBinary(semaphore_ws2812);
    xSemaphoreTake(semaphore_ws2812, 0); // really ??
    // launch task
#ifdef DEBUG_AUDIO
    xTaskCreate(&tskws2812, (signed char *)"tskws2812", 300, NULL, PRIO_WS2812, NULL);
#else
    xTaskCreate(&tskws2812, (signed char *)"tskws2812", STACK_WS2812, NULL, PRIO_WS2812, NULL);
#endif
}
