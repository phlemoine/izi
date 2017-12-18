/*
 *
 */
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
#define MAX_WAIT_MS 15000 // should be 500, or way less TODO
static xQueueHandle msg_queue;

//#define DEBUG_RTS_INTR
#ifdef DEBUG_RTS_INTR
xQueueHandle ts_queue;
#endif

int call_waldo(char *sz_command)
{
    char sz[MAX_WALDO_CALL_MSG];
    IDEB printf("%s: Started\n",__func__);
    if (strlen(sz_command) >= MAX_WALDO_CALL_MSG) {
        IERR printf("Error: message too long (max=%d)\n",MAX_WALDO_CALL_MSG);
        return -1;
    }
    strncpy(sz,sz_command,MAX_WALDO_CALL_MSG);
    xQueueSend(msg_queue, sz, 0);
    return 0;
}
// main sends to waldo on TX1
int put_char_to_waldo(char data)
{
// put onto tx1
  return uart_putc_nowait(UART_WALDO_TX_MAIN_SIDE,data);
}

int send_message(char *data, int len)
{
    IDEB2 printf("%s: Started\n",__func__);
    for (int i=0; i<len; i++)
        if (put_char_to_waldo(data[i])) {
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
    char sz_command[MAX_WALDO_CALL_MSG];
    IDEB2 printf("%s: Started\n",__func__);
    int msg_exist = xQueueReceive(msg_queue, sz_command, 0);
    if (msg_exist == pdFALSE) {
        send_cava();
        return true;
    }

    IDEB printf("%s: sending %s\n",__func__,sz_command);
    send_message(sz_command,strlen(sz_command));
    return true;
}

// main receive from waldo on RX0
int get_char_from_waldo()
{
  return uart_getc_nowait(UART_WALDO_RX_MAIN_SIDE); //use uart 0 to receive
}

bool process_message(char* buf) {
    char *x;

    if (!strncmp(buf,"found waldo:",12)) {
        char msg[PUB_MSG_MAX_SIZE];
        strcpy(msg,MSG_STATUS_WALDO); // {"waldo":{"f":"X","d":99}}
        x = strchr(msg,'X');          // find X
        *x=buf[12];                   // replace X by nickname_1
        x = strchr(msg,'9');          // find 9
        if (buf[13] >= '0' && buf[13] <= '9') {
            *x++=buf[13];             // replace 9 by MSD
            *x=buf[14];               // replace next R by LSD
        }

        if (!postfor_publish(msg,CRITICAL_MSG) ) {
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
    uint16_t retries=0;
    char buf[MAX_RX_BUF+1];
    uint8_t c, r=0;
    #define TICK_RATE 100
    timeout_ms/=TICK_RATE;

    IDEB print_mem_status(__func__);

    for(;;) {
        c = get_char_from_waldo();
        if ( (c>=32 /*space*/) && (c<=125) ) {
            IDEB2 printf("%s: Received: %c ('S' to Stop)\n",__func__,c);
            buf[r++]=c;
            if (r==MAX_RX_BUF) {
                IERR printf("%s: error: message too long\n",__func__);
                return false;
            }
            retries=0;
        }
        else {
            vTaskDelay(TICK_RATE / portTICK_RATE_MS);
            if (++retries==timeout_ms) {
                IERR printf("%s: error: timeout while waiting transmission from waldo\n",__func__);
                // clear rx fifo
                uart_clear_rxfifo(UART_WALDO_RX_MAIN_SIDE);
                strcpy(buf,MSG_TIMEOUTWALDO);
                postfor_publish(buf,CRITICAL_MSG);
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
    char sz_command[MAX_WALDO_CALL_MSG];
    IDEB printf("%s: started\n", __func__);
    for (;;) {
        xQueuePeek(msg_queue, sz_command, portMAX_DELAY);
        //looks like we have false starts (spurious intr??)
        // this would be a case where we have a cava queued and RTS is not down
        // this also happens after a timeout
        if ((1 == gpio_read(GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE)) && *sz_command=='c') {
            IERR printf("%s: BINGO\n",__func__);
            xQueueReceive(msg_queue,sz_command,0);
        }
        else break;
    }
}

void tskwaldo(void *pvParameters)
{
    uint8_t wait;
    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    // waldo is reset at startup and is ready for receiving message for a while

    for (;;) {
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
        if (0 == gpio_read(GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE)) {
            // set main.13/waldo.0 to 0 to ack request
            gpio_write(GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE, 0);
            vTaskDelay(1500 / portTICK_RATE_MS);
        } else {
            // set main.13/waldo.0 to 0 to initiate request
            gpio_write(GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE, 0);

            //gpio XX should be 0 already if waldo has initiated the request
            // or we shall wait for it to be 0, indicating it is ready
            wait=50; // seen few times ack taking 2x10+2!
            while (gpio_read(GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE) && --wait)
                vTaskDelay(50 / portTICK_RATE_MS); //TODO : replace with intr and sema
            printf("wait left: %d\n",wait);
            //TODO: handle wait==0
        }

        // TODO alternatively send and receive instead of doing one then the other
        // check here if there are messages to send
        send_pending_messages();

        while(receive_message(MAX_WAIT_MS)); // wait for full message to be received or timeout

        gpio_write(GPIO_MAIN_TO_WALDO_RTS_MAIN_SIDE, 1);
        hardware_release();// give sema
        vTaskDelay(1000 / portTICK_RATE_MS); //TODO what for ?
        IDEB printf("%s: %d: ok: closing rx/tx loop -", __func__, xTaskGetTickCount());
        IDEB print_mem_status("");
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

    const char sz_cava[]=
        "cavaZ\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"; // one \0 added at compile time
    _Static_assert((sizeof(sz_cava)==MAX_WALDO_CALL_MSG), "cava message must be of buf size");
    xQueueSendFromISR(msg_queue, sz_cava, 0);
}


void init_waldo()
{
#ifdef DEBUG_RTS_INTR
    ts_queue=xQueueCreate(20,sizeof(int));
#endif
    msg_queue = xQueueCreate(WALDO_MSG_QUEUE, sizeof(char)*MAX_WALDO_CALL_MSG);
    gpio_enable(GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE, GPIO_INPUT);
    gpio_set_interrupt(GPIO_WALDO_TO_MAIN_RTS_MAIN_SIDE, GPIO_INTTYPE_EDGE_NEG);

    xTaskCreate(&tskwaldo, (signed char *)"tskwaldo", STACK_WALDO, NULL, PRIO_WALDO, NULL);
}
