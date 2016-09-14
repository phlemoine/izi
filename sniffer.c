#include "sniffer.h"
#include <esp/uart.h>
#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <semphr.h>
#include "izi8266.h"
#include "hardware.h"



#define DEBOUNCE 1
#define GPIO_HANDLER gpio05_interrupt_handler
#define MAX_WAIT_MS 5000 // should be 500
static xQueueHandle tsqueue;
int rts_interrupt_mode;
extern xSemaphoreHandle xSemaphore_i2pins;
extern xQueueHandle publish_queue;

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

bool intr_task()
{
    IDEB printf("%s: Waiting for %s on gpio %d...\r\n", __func__,
                 rts_interrupt_mode==GPIO_INTTYPE_EDGE_POS?"signal up":"signal down",
                 GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE);

#if DEBOUNCE == 1
    uint32_t last = 0;
#endif
    while(1) {
        uint32_t intr_ts;
        xQueueReceive(tsqueue, &intr_ts, portMAX_DELAY);
        intr_ts *= portTICK_RATE_MS;
#if DEBOUNCE == 1
        if(last < intr_ts-200) {
            last = intr_ts;
#endif
            IDEB printf("%s: Sniffer RTS %s\n", __func__,
                                                rts_interrupt_mode==GPIO_INTTYPE_EDGE_POS?
                                                "signal up":"signal down");


            return true;
#if DEBOUNCE == 1
        }
#endif
    }
    return false;
}

bool process_message(char* buf) {
    if (!strncmp(buf,"found waldo:",12)) {
        if (xQueueSend(publish_queue, (void *) buf, 0) == pdFALSE) {
            IERR printf("Publish queue overflow\n");
            return false;
        }
        return true;
    }
    return false;
}

bool receive_message(int timeout_ms) {
    int retries=0;
    timeout_ms/=100;
#define MAX_RX_BUF 100
    char buf[MAX_RX_BUF+1];
    int r=0;

    IDEB print_mem_status(__func__);

    while(1) {
        int c = get_char_from_sniffer();
        if (c>0) {
            IDEB2 printf("%s: Received: %c ('S' to Stop)\n",__func__,c);
            buf[r++]=c;
            if (r==MAX_RX_BUF) return false;
            retries=0;
        }
        else {
            vTaskDelay(100 / portTICK_RATE_MS);
            if (++retries==timeout_ms) {
                IERR printf("%s: timeout while waiting transmission from sniffer\n",__func__);
                return false;
            }
        }
        if (c=='S') { buf[r]=0;break; }
    }
    IDEB printf("%s: Received: %s\n",__func__,buf);

    //process message
    process_message(buf);
    return true;
}

void tsksniffer(void *pvParameters)
{
    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");


    while (1) {
        intr_task(); // return when intr received
        init_hardware(IZI_UART); // take sema and init HW pins
// set main.13/snif.0 to 0 to ack request
        gpio_write(GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE, 0);

//        send_cava();
	receive_message(MAX_WAIT_MS); // wait for full message to be received or timeout

//wait for GPIO main.5 to go back up
//        intr_task(); // return when intr received

        gpio_write(GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE, 1);
	hardware_release();// give sema
    }
}

void GPIO_HANDLER(void)
{
    uint32_t now = xTaskGetTickCountFromISR();
    xQueueSendToBackFromISR(tsqueue, &now, NULL);
/*
            // now wait for complementary edge
            rts_interrupt_mode = rts_interrupt_mode==GPIO_INTTYPE_EDGE_NEG?
                                                     GPIO_INTTYPE_EDGE_POS:
                                                     GPIO_INTTYPE_EDGE_NEG;
            gpio_set_interrupt(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, rts_interrupt_mode);
*/
}


void init_sniffer()
{
    tsqueue = xQueueCreate(2, sizeof(uint32_t));
    gpio_enable(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, GPIO_INPUT);
    rts_interrupt_mode=GPIO_INTTYPE_EDGE_NEG;
    gpio_set_interrupt(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, rts_interrupt_mode);

    xTaskCreate(&tsksniffer, (signed char *)"tsksniffer", 200, NULL, PRIO_OTHER, NULL);

}
