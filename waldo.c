// TODO: rename snif, sniffer and SNIFFER to waldo


#include "waldo.h"
#include <esp/uart.h>
#include <stdio.h>
#include <string.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <semphr.h>
#include "izi8266.h"
#include "hardware.h"
#include "mqtt_izi.h"



#define GPIO_HANDLER gpio05_interrupt_handler
#define MAX_WAIT_MS 15000 // should be 500
static xQueueHandle msg_queue;

//#define DEBUG_RTS_INTR
#ifdef DEBUG_RTS_INTR
xQueueHandle ts_queue;
#endif

int call_waldo(char *sz_command)
{
    IDEB printf("%s: Started\n",__func__);
    if (strlen(sz_command) >= MAX_WALDO_CALL_MSG) {
        IERR printf("Error: message too long (max=%d)\n",MAX_WALDO_CALL_MSG);
        return -1;
    }
    char sz[MAX_WALDO_CALL_MSG];
    strncpy(sz,sz_command,MAX_WALDO_CALL_MSG);
    xQueueSend(msg_queue, sz, 0);
    return 0;
}
// main sends to sniffer on TX1
int put_char_to_sniffer(char data)
{
// put onto tx1
  return uart_putc_nowait(UART_WALDO_TX_MAIN_SIDE,data);
}

int send_message(char *data, int len)
{
    IDEB2 printf("%s: Started\n",__func__);
    for (int i=0; i<len; i++)
        if (put_char_to_sniffer(data[i])) {
            IDEB printf("%s: Failed to send one char (%c)\n",__func__,data[i]);
            return -1;
        }
    uart_flush_txfifo(UART_WALDO_TX_MAIN_SIDE);
    IDEB2 printf("%s: Success: sent %s (%d)\n",__func__,data,len);
    return len; // ben ouais
}

void send_cava()
{
    IDEB printf("%s: sending cava\n",__func__);
    send_message("cavaZ",5);
}

bool send_pending_messages()
{
    IDEB2 printf("%s: Started\n",__func__);
    char sz_command[MAX_WALDO_CALL_MSG];
    int msg_exist = xQueueReceive(msg_queue, sz_command, 0);
    if (msg_exist == pdFALSE) {
        send_cava();
        return true;
    }

    IDEB printf("%s: sending %s\n",__func__,sz_command);
    send_message(sz_command,strlen(sz_command));
    return true;
}

// main receive from sniffer on RX0
int get_char_from_sniffer()
{
  return uart_getc_nowait(UART_WALDO_RX_MAIN_SIDE); //use uart 0 to receive
}

bool process_message(char* buf) {
    if (!strncmp(buf,"found waldo:",12)) {
        if (!mqtt_publish(buf) ) {
            return false;
        }
    } else if (!strncmp(buf,"ack",3)) {
        send_pending_messages();
        return true;
    } else if (!strncmp(buf,"end",3)) {
        return false; // close comm
    }

    send_cava();
    return true;
}

bool receive_message(int timeout_ms) {
    int retries=0;
    timeout_ms/=100;
    char buf[MAX_RX_BUF+1];
    int r=0;

    IDEB print_mem_status(__func__);

    while(1) {
        int c = get_char_from_sniffer();
        if (c>0) {
            IDEB2 printf("%s: Received: %c ('S' to Stop)\n",__func__,c);
            buf[r++]=c;
            if (r==MAX_RX_BUF) {
                IERR printf("%s: error: message too long\n",__func__);
                return false;
            }
            retries=0;
        }
        else {
            vTaskDelay(100 / portTICK_RATE_MS);
            if (++retries==timeout_ms) {
                IERR printf("%s: error: timeout while waiting transmission from sniffer\n",__func__);
                // clear rx fifo
                uart_clear_rxfifo(UART_WALDO_RX_MAIN_SIDE);
                return false;
            }
        }
        if (c=='S') { buf[r]=0;break; }
    }
    IDEB printf("%s: Received: %s\n",__func__,buf);

    //process message
    return process_message(buf);
}

void wait_start()
{
    IDEB printf("%s: started\n", __func__);
    char sz_command[MAX_WALDO_CALL_MSG];
    while (1) {
        xQueuePeek(msg_queue, sz_command, portMAX_DELAY);
        //looks like we have false starts (spurious intr??)
        // this would be a case where we have a cava queued and RTS is not down
        if ((1 == gpio_read(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE)) && *sz_command=='c') {
            IERR printf("%s: BINGO\n",__func__);
            xQueueReceive(msg_queue,sz_command,0);
        }
        else break;
    }
}

void tskwaldo(void *pvParameters)
{
    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    // reset waldo before actually waiting for intr
    reset_waldo();
    vTaskDelay(400 / portTICK_RATE_MS);

    while (1) {
        wait_start();
        IDEB printf("%s: %d: starting rx/tx loop -", __func__, xTaskGetTickCount());
        IDEB print_mem_status("");
#ifdef DEBUG_RTS_INTR
        int ts;
        if (pdTRUE==xQueueReceive(ts_queue,&ts,0)) { printf ("gpio5 intr ts=%d\n",ts);}
#endif
        init_hardware(IZI_UART); // take sema and init HW pins
        // are we initiating the request ? then RTS from waldo is high
        // if he is initiating, RTS is low
        // if he is initiating, he needs time to set uart after we ack... lets do that
        if (0 == gpio_read(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE)) {
            // set main.13/snif.0 to 0 to ack request
            gpio_write(GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE, 0);
            vTaskDelay(1500 / portTICK_RATE_MS);
        } else {
            // set main.13/snif.0 to 0 to initiate request
            gpio_write(GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE, 0);

            //gpio XX should be 0 already if waldo has initiated the request
            // or we shall wait for it to be 0, indicating it is ready
            int wait=50; // seen few times ack taking 2x10+2!
            while (gpio_read(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE) && --wait)
                vTaskDelay(50 / portTICK_RATE_MS); //TODO : replace with intr and sema
            printf("wait left: %d\n",wait);
            //TODO: handle wait==0
        }

        // check here if there are messages to send
        send_pending_messages();

        while(receive_message(MAX_WAIT_MS)); // wait for full message to be received or timeout

        gpio_write(GPIO_MAIN_TO_SNIFFER_RTS_MAIN_SIDE, 1);
	hardware_release();// give sema
        IDEB printf("%s: %d: ok: closing rx/tx loop -", __func__, xTaskGetTickCount());
        IDEB print_mem_status("");
//taskYIELD();
vTaskDelay(50 / portTICK_RATE_MS);
    }
}

void GPIO_HANDLER(void)
{
/*TODO : debounce
    static int last_ts=0;
    int ts=xTaskGetTickCountFromISR();
    if ((last_ts>0) && (last_ts-ts < 200)) return; //debounce
    last_ts=ts;
*/
#ifdef DEBUG_RTS_INTR
    int ts=xTaskGetTickCountFromISR();
    xQueueSendFromISR(ts_queue, &ts, 0);
#endif

    char sz_command[MAX_WALDO_CALL_MSG];
    strcpy(sz_command,"cavaZ");
    xQueueSendFromISR(msg_queue, sz_command, 0);
}


void init_sniffer()
{

#ifdef DEBUG_RTS_INTR
    ts_queue=xQueueCreate(20,sizeof(int));
#endif
    msg_queue = xQueueCreate(WALDO_MSG_QUEUE, sizeof(char)*MAX_WALDO_CALL_MSG);
    gpio_enable(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, GPIO_INPUT);
    gpio_set_interrupt(GPIO_SNIFFER_TO_MAIN_RTS_MAIN_SIDE, GPIO_INTTYPE_EDGE_NEG);

    xTaskCreate(&tskwaldo, (signed char *)"tskwaldo", 220, NULL, PRIO_WALDO, NULL);

}
