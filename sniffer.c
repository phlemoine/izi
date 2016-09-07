#include "sniffer.h"
#include <esp/uart.h>
#include <stdio.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <semphr.h>
#include "hizi8266.h"
#include "hardware.h"


#include "espressif/esp8266/eagle_soc.h"
#include "espressif/esp8266/pin_mux_register.h"

#define DEBOUNCE 1
#define GPIO_SNIFFER_TO_MAIN_RTS_SNIF_SIDE 14
#define GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE 0 // should be 5 - using 0 for tests
#define GPIO_MAIN_TO_SNIFFER_RTS_SNIF_SIDE 0
#define GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE 13
#define RTS_INTERRUPT_TYPE GPIO_INTTYPE_EDGE_NEG
#define GPIO_HANDLER gpio00_interrupt_handler
#define MAX_WAIT_MS 5000 // should be 500
static xQueueHandle tsqueue;
extern xSemaphoreHandle xSemaphore_i2pins;

// main sends to sniffer on TX1
int put_char_to_sniffer()
{
// put onto tx1
  return 0;
}

// main receive from sniffer on RX0
int get_char_from_sniffer()
{
  return uart_getc_nowait(0); //use uart 0 to receive
}

bool buttonIntTask()
{
    printf("Waiting for button press interrupt on gpio %d...\r\n", GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE);

#if DEBOUNCE == 1
    uint32_t last = 0;
#endif
    while(1) {
        uint32_t button_ts;
        xQueueReceive(tsqueue, &button_ts, portMAX_DELAY);
        button_ts *= portTICK_RATE_MS;
#if DEBOUNCE == 1
        if(last < button_ts-200) {
            last = button_ts;
#endif
            printf("%s: Sniffer RTS received\n",__func__);
            return true;
#if DEBOUNCE == 1
        }
#endif
    }
    return false;
}


void hardware_init()
{
//take semaphore
    xSemaphoreTake(xSemaphore_i2pins, portMAX_DELAY);

    uart_set_baud(0, 115200);

// get UART RX0 and TX1 ready
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_U0RXD_U, FUNC_U0RXD);
    PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO2_U, FUNC_U1TXD_BK);
}

bool receive_message(int timeout_ms) {
    int retries=0;
    timeout_ms/=100;
    while(1) {
        int c = get_char_from_sniffer();
        if (c>0)
            printf("%s: Received: %c ('S' to Stop)\n",__func__,c);
        else {
            vTaskDelay(100 / portTICK_RATE_MS);
            if (++retries==timeout_ms) {
                printf("%s: timeout while waiting transmission from sniffer\n",__func__);
                return false;
            }
        }
        if (c=='S') break;
    }
    return true;
}

void tsksniffer(void *pvParameters)
{
    printf("%s: started -", __func__);
    print_mem_status("");

    while (1) {
        buttonIntTask(); // return when intr received
	hardware_init(); // take sema and init HW pins

//        send_cava();
	receive_message(MAX_WAIT_MS); // wait for full message to be received or timeout

//wait for GPIO main.5 to go back up

	hardware_release();// give sema
    }
}
    
void GPIO_HANDLER(void)
{
    uint32_t now = xTaskGetTickCountFromISR();
    xQueueSendToBackFromISR(tsqueue, &now, NULL);
}


void init_sniffer()
{
    gpio_enable(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, GPIO_INPUT);
    gpio_set_interrupt(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, RTS_INTERRUPT_TYPE);

    tsqueue = xQueueCreate(2, sizeof(uint32_t));
    xTaskCreate(&tsksniffer, (signed char *)"tsksniffer", 200, NULL, PRIO_OTHER, NULL);

}
  

