/*
 */
#define LWIP_POSIX_SOCKETS_IO_NAMES         0
#define IDEB 
#define IDEB2 if(0)
#define IERR

#define REUSE_DMA_BUF 1

#include "esp/uart.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include <queue.h>
#include <ssid_config.h>

#include <espressif/esp_system.h>
#include <espressif/esp_wifi.h>
#include <espressif/esp_sta.h>

#include "fcntl.h"
#include "unistd.h"

#include "spiffs.h"
#include "esp_spiffs.h"

#include "i2s_dma/i2s_dma.h"

#include <paho_mqtt_c/MQTTESP8266.h>
#include <paho_mqtt_c/MQTTClient.h>

// this must be ahead of any mbedtls header files so the local mbedtls/config.h can be properly referenced
#include "ssl_connection.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "lwip/netdb.h"
#include "lwip/dns.h"

#include "ws2812_rainbow.h"

// check TCP_WND value
#ifndef TCP_WND
 #error TCP_WND shall be defined to TCP_MSS*2
#else
 #if !(TCP_WND == TCP_MSS*2)
  #error TCP_WND shall be defined to TCP_MSS*2
 #else
  //#pragma message "TCP_WND properly defined"
 #endif
#endif


// program const
#define WEB_PORT "80"
#if 0
#define HOST_ADDRESS "chainxor.org"
#define HOST_PATH    "/"
#define TEST_FILE_NAME    "index.html"
#endif
#if 1
#define HOST_ADDRESS "ec2-52-90-85-171.compute-1.amazonaws.com"
#define HOST_PATH    "/sampledir/"
#define TEST_FILE_NAME    "test.txt"
#endif

#define MQTT_PUB_TOPIC "esp8266/status"
#define MQTT_SUB_TOPIC "esp8266/control"
#define MQTT_PORT 8883
#define GPIO_RED_LED  0
#define GPIO_BLUE_LED 2
#define GPIO_LED GPIO_RED_LED
#define LED_OFF 1
#define LED_ON  0
#define TADA_FILE_NAME "tada.wav"

#define PRIO_PLAYER 1
#define PRIO_MQTT    2 // cannot be lower priority or it causes timer stop failures
#define PRIO_GETHTTP 3
#define PRIO_DOWNLOAD 3
#define PRIO_WIFI  5
#define PRIO_BEAT  4
#define PRIO_OTHER 6

#define FILE_NAME_SIZE 9

bool request_playback(char*);

/* certs, key, and endpoint */
extern char *ca_cert, *client_endpoint, *client_cert, *client_key;

static int wifi_alive = 0;
// mqtt stack
static int ssl_reset;
static SSLConnection _ssl_conn;
static SSLConnection *ssl_conn=&_ssl_conn;
static xQueueHandle publish_queue;
MQTTClient client;
struct Network network;
uint8_t mqtt_buf[100];
uint8_t mqtt_readbuf[100];
MQTTPacket_connectData data = MQTTPacket_connectData_initializer;

//audio variabls
//simple WAV header, ignores most fields
typedef struct __attribute__((packed)) {
uint8_t ignore_0[22];
uint16_t num_channels;
uint32_t sample_rate;
uint8_t ignore_1[6];
uint16_t bits_per_sample;
uint8_t ignore_2[4];
uint32_t data_size;
uint8_t data[];
} dumb_wav_header_t;

// When samples are not sent fast enough underrun condition occurs
volatile uint32_t underrun_counter = 0;

#define DMA_BUFFER_SIZE         2048
#define MAX_DMA_QUEUE_SIZE          8
#define MIN_DMA_QUEUE_SIZE          3

// Circular list of descriptors
static dma_descriptor_t dma_block_list[MAX_DMA_QUEUE_SIZE];

// Queue of empty DMA blocks
static xQueueHandle dma_queue;

#if !REUSE_DMA_BUF
uint8_t file_buf[DMA_BUFFER_SIZE/2];
#endif

// audio playback queue, file download queue
static xQueueHandle download_queue, playback_queue;
#define AUDIO_PLAYBACK_QUEUE_SIZE 5
#define FILE_DOWNLOAD_QUEUE_SIZE  5

//helpers
//
void print_mem_status(const char* s){
    uint32_t free_heap = xPortGetFreeHeapSize();
    uint32_t free_stack = uxTaskGetStackHighWaterMark(NULL);
    IDEB printf("%s: free heap %u, free stack %u\n", s, free_heap, free_stack * 4);
}

bool file_exist(char* filename)
{
  int f = open(filename, O_RDONLY);
  if (f<0) return false;
  close(f);
  return true;
}

//download file
//
bool request_download(char* filename) {
    printf("%s: request to download file %s\n",__func__,filename);
    if (xQueueSend(download_queue, (void *) filename, 0) == pdFALSE) {
        IERR printf("Download queue overflow\n");
        return false;
    }
    return true;
}
int download_file( char* host, char* path, char* file) {
    IDEB printf ("%s: Download file %s\n",__func__,file);
int failures=0;
    int s;

    while(1) {
        const struct addrinfo hints = {
            .ai_family = PF_INET,
            .ai_socktype = SOCK_STREAM,
        };
        struct addrinfo *res;

        printf("%s: Running DNS lookup for %s...\n", __func__, host);
        int err = getaddrinfo(host, WEB_PORT, &hints, &res);

        if(err != 0 || res == NULL) {
            printf("DNS lookup failed err=%d res=%p\n", err, res);
            if(res)
                freeaddrinfo(res);
            vTaskDelay(1000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        /* Note: inet_ntoa is non-reentrant, look at ipaddr_ntoa_r for "real" code */
        struct in_addr *addr = &((struct sockaddr_in *)res->ai_addr)->sin_addr;
        printf("%s: DNS lookup succeeded. IP=%s\n", __func__, inet_ntoa(*addr));

        s = socket(res->ai_family, res->ai_socktype, 0);
        if(s < 0) {
            printf("... Failed to allocate socket.\n");
            freeaddrinfo(res);
            vTaskDelay(1000 / portTICK_RATE_MS);
            failures++;
            continue;
        }

        printf("... allocated socket\n");
        if(connect(s, res->ai_addr, res->ai_addrlen) != 0) {
            lwip_close(s);
            freeaddrinfo(res);
            printf("... socket connect failed.\n");
            vTaskDelay(4000 / portTICK_RATE_MS);
            failures++;
            continue;
        }

        printf("... socket connected\n");
        freeaddrinfo(res);

        char req[200];
        snprintf(req,200,
            "GET %s%s HTTP/1.1\r\n"
            "Host: %s:%s\r\n\r\n",
            path,file,host,WEB_PORT);
        if (lwip_write(s, req, strlen(req)) < 0) {
            printf("... socket send failed\n");
            lwip_close(s);
            vTaskDelay(4000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        IDEB  printf("... socket send success\n");
        IDEB2 printf("%s\n",req);
        break;
    }

        print_mem_status(__func__);

#define SOCKET_RECV_BUF_SIZE 128
        int testmode=(!strncmp(file,TEST_FILE_NAME,8));
        int fdw = -1;
        static char recv_buf[SOCKET_RECV_BUF_SIZE];
        int wav_header_found=0,i;
        int r,w=0,rr=0;
        do {
            r = lwip_read(s, recv_buf, SOCKET_RECV_BUF_SIZE-1);
            rr+=r;
            if(r > 0) {
                IDEB2 {recv_buf[r]=0; printf("%s", recv_buf);}
                IDEB2 printf("...... total received %d\n",rr);

                i=0;
                while ( (!wav_header_found) && (i<r) ) {
                    IDEB2 printf ("pos %d:%c\n",i,recv_buf[i]);
                    if ( recv_buf[i]  =='R' 
                       &&recv_buf[i+1]=='I'
                       &&recv_buf[i+2]=='F'
                       &&recv_buf[i+3]=='F' )
                    {
                        IDEB printf("'RIFF' found at pos #%d\n",i);
                        wav_header_found=1; 
                        fdw = open(file, O_WRONLY|O_CREAT, 0);
                        printf("fdw=%d\n",fdw);
                        if (fdw<0) {
                            IERR printf("Cannot open file for creation (%s)\n",file);
                            IERR printf(file_exist(file)?"File exists\n":"File did NOT exist\n");
                            lwip_close(s);
                            return fdw;
                        }
                    }
                    else
                       i++;
                }
                if (wav_header_found) {
                    if (testmode) w=1; else
                      w = write(fdw, recv_buf+i, r-i);
                    IDEB2 printf("read=%d, written:%d\n",r,w);
                    if (w <= -1) {
                        printf("write error\n");
                        break;
                    }
                }
            }
        } while(r > 0);

        close(fdw);
        lwip_close(s);

        if ( (r>=0) && (w>0) )
          return rr;
        else
          return -1;
}
void tskdownload(void* pvParameters) {
  printf("%s: started\n",__func__);
  print_mem_status(__func__);

  char filename[FILE_NAME_SIZE];
  int rc=0;
  while (xQueueReceive(download_queue, filename, portMAX_DELAY ) == pdTRUE) {

    IDEB print_mem_status(__func__);
    IDEB printf("%s: downloading %s\n",__func__,filename);
    rc = download_file (HOST_ADDRESS, HOST_PATH, filename);
    IDEB printf("%s: File %s download: %s (rc=%d)\n",__func__,filename,(rc>0?"success":"failed"),rc);
    if (rc>0)
        request_playback(filename);//TODO: be smarter on what to do after the download
  }
  printf("%s: UNEXPECTED TERMINATION",__func__);
  vQueueDelete(download_queue);
  vTaskDelete(NULL);
}

void init_download() {
    download_queue = xQueueCreate(FILE_DOWNLOAD_QUEUE_SIZE, FILE_NAME_SIZE);
    xTaskCreate(&tskdownload, (signed char *)"tskdownload", 360, NULL, PRIO_DOWNLOAD, NULL);
}

void http_get_task(void *pvParameters)
{
    int successes = 0, failures = 0;
    portTickType task_tick,prev_tick;
    task_tick = xTaskGetTickCount();
    printf("%s: task starting... reading file %s%s%s\n",__func__,HOST_ADDRESS,HOST_PATH,TEST_FILE_NAME);

    while(1) {
        int rc = download_file(HOST_ADDRESS,HOST_PATH,TEST_FILE_NAME);
        prev_tick = task_tick;
        task_tick = xTaskGetTickCount();
        printf("... done reading file: received %d bytes in %u\n", rc, task_tick-prev_tick);
        if (rc<=0)
            failures++;
        else
            successes++;
        printf("success = %d fail = %d\n", successes, failures);
        vTaskDelay(10000 / portTICK_RATE_MS);
    }
}

//audio wav player

/**
 * Create a circular list of DMA descriptors
 */
void clear_descriptors_list()
{
    for (int i = 0; i < MAX_DMA_QUEUE_SIZE; i++)
    {
        if (dma_block_list[i].buf_ptr) vPortFree(dma_block_list[i].buf_ptr);
        dma_block_list[i].buf_ptr=NULL;
    }
}

static inline bool init_descriptors_list()
{
    print_mem_status(__func__);

    int max=MAX_DMA_QUEUE_SIZE;
    for (int i = 0; i < max; i++) {
        dma_block_list[i].owner = 1;
        dma_block_list[i].eof = 1;
        dma_block_list[i].sub_sof = 0;
        dma_block_list[i].unused = 0;
        dma_block_list[i].buf_ptr = pvPortMalloc(DMA_BUFFER_SIZE);
        if (dma_block_list[i].buf_ptr == NULL) {
            printf("alloc failed: %d\n",i);
            if (i<MIN_DMA_QUEUE_SIZE) {
              clear_descriptors_list();
              return false; 
            } else {
              max=i;
              break;
            }
        } else {
            printf("alloc ok: %d - ",i);
            print_mem_status("");
        }
        memset(dma_block_list[i].buf_ptr, 0, DMA_BUFFER_SIZE);
        dma_block_list[i].datalen = DMA_BUFFER_SIZE;
        dma_block_list[i].blocksize = DMA_BUFFER_SIZE;
        dma_block_list[i].next_link_ptr = &dma_block_list[i+1];
    }
    dma_block_list[max-1].next_link_ptr = &dma_block_list[0];

    // The queue depth is one smaller than the amount of buffers we have,
    // because there's always a buffer that is being used by the DMA subsystem
    // *right now* and we don't want to be able to write to that simultaneously
    dma_queue = xQueueCreate(max- 1, sizeof(uint8_t*));
    return true;
}

// DMA interrupt handler. It is called each time a DMA block is finished processing.
static void dma_isr_handler(void)
{
    portBASE_TYPE task_awoken = pdFALSE;

    if (i2s_dma_is_eof_interrupt()) {
        dma_descriptor_t *descr = i2s_dma_get_eof_descriptor();

        if (xQueueIsQueueFullFromISR(dma_queue)) {
            // List of empty blocks is full. Sender don't send data fast enough.
            int dummy;
            underrun_counter++;
            // Discard top of the queue
            xQueueReceiveFromISR(dma_queue, &dummy, &task_awoken);
        }
        // Push the processed buffer to the queue so sender can refill it.
        xQueueSendFromISR(dma_queue, (void*)(&descr->buf_ptr), &task_awoken);
    }
    i2s_dma_clear_interrupt();

    portEND_SWITCHING_ISR(task_awoken);
}


static bool play_data(int fd, int chan)
//static bool IRAM_ATTR play_data(int fd, int chan)
//static bool ICACHE_FLASH_ATTR play_data(int fd, int chan)
{
    uint8_t *curr_dma_buf;

    // Get a free block from the DMA queue. This call will suspend the task
    // until a free block is available in the queue.
    if (xQueueReceive(dma_queue, &curr_dma_buf, portMAX_DELAY) == pdFALSE) {
        // Or timeout occurs
        IERR printf("Couldn't get free blocks to push data\n");
        return false;
    }
    // convert 1 channel to 2 channels on the fly
    // by inserting a null word every other word

    if (chan == 1)
    {
#if REUSE_DMA_BUF
        int read_bytes = read(fd, curr_dma_buf, DMA_BUFFER_SIZE/2);
        if (read_bytes<=0) return false;
        for (int i=DMA_BUFFER_SIZE/2-2; i>=0; i-=2) {
          curr_dma_buf[i*2]  =curr_dma_buf[i];
          curr_dma_buf[i*2+1]=curr_dma_buf[i+1];
          curr_dma_buf[i*2+2]=0;
          curr_dma_buf[i*2+3]=0;
        }
#else
        int read_bytes = read(fd, file_buf, DMA_BUFFER_SIZE/2);
        if (read_bytes<=0) return false;
        for (int i=0;i<DMA_BUFFER_SIZE/2;i+=2) {
            curr_dma_buf[i*2]  =file_buf[i];
            curr_dma_buf[i*2+1]=file_buf[i+1];
            curr_dma_buf[i*2+2]=0;
            curr_dma_buf[i*2+3]=0;
        }
#endif
    } else {
        int read_bytes = read(fd, curr_dma_buf, DMA_BUFFER_SIZE);
        if (read_bytes<=0) return false;
    }

    return true;
}


int playback_wav(char *filename) {

    int rc=0;
    int fdr = open(filename, O_RDONLY);
    IDEB printf("playback wav file %s: fdr=%d\n",filename, fdr);
    if (fdr<0) return fdr;

    dumb_wav_header_t wav_header;
    int read_bytes = read(fdr, &wav_header, sizeof(dumb_wav_header_t));
    if (read_bytes<=0) {
        printf("%s: cannot read file ! that happened with build option, read is used in lwip and spiffs\n",__func__);
        return read_bytes;
    }

    IDEB{
    printf("Number of channels: %d\n", wav_header.num_channels);
    printf("Bits per sample: %d\n", wav_header.bits_per_sample);
    printf("Sample rate: %d\n", wav_header.sample_rate);
    printf("Data size: %d\n", wav_header.data_size);}

    if (wav_header.bits_per_sample != 16) {
        IERR printf("Only 16 bit per sample is supported\n");
        return -1;
    }

    if  ( (wav_header.num_channels != 1) && (wav_header.num_channels != 2) )  {
        IERR printf("Only 1 and 2 channels are supported\n");
        return -2;
    }

    // init dma and i2s port
    i2s_clock_div_t clock_div = i2s_get_clock_div(wav_header.sample_rate * 2 * 16);
    IDEB printf("i2s clock dividers, bclk=%d, clkm=%d\n", clock_div.bclk_div, clock_div.clkm_div);
    i2s_pins_t i2s_pins = {.data = true, .clock = true, .ws = true};
    i2s_dma_init(dma_isr_handler, clock_div, i2s_pins);
    // done with init and finding atual data. start playback
    if (!init_descriptors_list() ) { 
        IERR printf("%s: error init_descriptors\n",__func__);
        close(fdr);
        return -3;
    } 
    underrun_counter = 0;
//sdk_system_update_cpu_freq(160);
    i2s_dma_start(dma_block_list);
    while (play_data(fdr,wav_header.num_channels)) {};

    i2s_dma_stop();
//sdk_system_update_cpu_freq(80);
    clear_descriptors_list();
    vQueueDelete(dma_queue);
    close(fdr);

    IDEB printf("underrun counter: dma: %d\n", underrun_counter);
    return rc;
}


//tasks code
//audio playback
bool request_playback(char* filename){

    printf("%s: request to playback %s\n",__func__,filename);
    if (xQueueSend(playback_queue, (void *) filename, 0) == pdFALSE) {
        IERR printf("Playback queue overflow\n");
        return false;
    }
    return true;
}
void tskplaywav(void *pvParameters) {

  IDEB printf("%s: started\n",__func__);
  IDEB print_mem_status(__func__);

  char filename[FILE_NAME_SIZE];
  while (xQueueReceive(playback_queue, filename, portMAX_DELAY ) == pdTRUE) {

    IDEB print_mem_status(__func__);
    if (!file_exist(filename))
    {
        request_download(filename);
        IDEB printf("%s: File %s download requested",__func__,filename);
    }
    else
    {
        IDEB printf("%s: play %s\n",__func__,filename);
        playback_wav(filename);
    }
  }
  IERR printf("%s: UNEXPECTED TERMINATION",__func__);
  vQueueDelete(playback_queue);
  vTaskDelete(NULL);
}
void init_audio() {
    playback_queue = xQueueCreate(AUDIO_PLAYBACK_QUEUE_SIZE, FILE_NAME_SIZE);
    xTaskCreate(&tskplaywav, (signed char *)"tskplaywav", 350, NULL, PRIO_PLAYER, NULL);
}


// MQTT tasks
static void beat_task(void *pvParameters) {
    char msg[16];
    int count = 0;

    while (1) {
        if (!wifi_alive) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        IDEB printf("%s: Schedule to publish\n",__func__);
        IDEB print_mem_status(__func__);

        snprintf(msg, sizeof(msg), "%d", count);
        if (xQueueSend(publish_queue, (void *) msg, 0) == pdFALSE) {
            IERR printf("Publish queue overflow\n");
        }

        vTaskDelay(10000 / portTICK_RATE_MS);
    }
}

static void topic_received(MessageData *md) {
    MQTTMessage *message = md->message;
    int i;

    printf("Received: ");
    for (i = 0; i < md->topic->lenstring.len; ++i)
        printf("%c", md->topic->lenstring.data[i]);

    printf(" = ");
    for (i = 0; i < (int) message->payloadlen; ++i)
        printf("%c", ((char *) (message->payload))[i]);
    printf("\n");

    if (!strncmp(message->payload, "red on", 6)) {
        printf("Turning on red LED\n");
        gpio_enable(GPIO_RED_LED, GPIO_OUTPUT);
        gpio_write(GPIO_RED_LED, LED_ON);
    } else if (!strncmp(message->payload, "red off", 7)) {
        printf("Turning off red LED\n");
        gpio_enable(GPIO_RED_LED, GPIO_OUTPUT);
        gpio_write(GPIO_RED_LED, LED_OFF);
    } else if (!strncmp(message->payload, "blue on", 7)) {
        printf("Turning on blue LED\n");
        gpio_enable(GPIO_BLUE_LED, GPIO_OUTPUT);
        gpio_write(GPIO_BLUE_LED, LED_ON);
    } else if (!strncmp(message->payload, "blue off", 8)) {
        printf("Turning off blue LED\n");
        gpio_enable(GPIO_BLUE_LED, GPIO_OUTPUT);
        gpio_write(GPIO_BLUE_LED, LED_OFF);
    } else if (!strncmp(message->payload+4, ".wav", 4)) {
        ((char*)message->payload)[8]=0;
        printf("Play %s\n",(char*)message->payload);
        request_playback(message->payload);
    } else if (!strncmp(message->payload, "test:file", 9)) {
        if (xTaskCreate(&http_get_task, (signed char *)"get_task", 512, NULL, PRIO_GETHTTP, NULL)
            !=pdPASS) printf("Error in creating task");
    } else if (!strncmp(message->payload, "test:rain", 9)) {
        ws2812_init();
        ws2812_control(WS2812_RAINBOW);
    } else if (!strncmp(message->payload, "test:rgb", 8)) {
        ws2812_init();
        ws2812_control_rgb(((char*)(message->payload+8)));
    } else if (!strncmp(message->payload, "test:col", 8)) {
        ws2812_init();
        ws2812_control(
          ((char*)message->payload)[8]=='b'?WS2812_BLUE:
          ((char*)message->payload)[8]=='w'?WS2812_WHITE:
          ((char*)message->payload)[8]=='y'?WS2812_YELLOW:
          ((char*)message->payload)[8]=='r'?WS2812_RED:
          ((char*)message->payload)[8]=='p'?WS2812_PURPLE:
          ((char*)message->payload)[8]=='g'?WS2812_GREEN:WS2812_OFF
        );
    }
}

static const char *get_my_id(void) {
    // Use MAC address for Station as unique ID
    static char my_id[13];
    static bool my_id_done = false;
    int8_t i;
    uint8_t x;
    if (my_id_done)
        return my_id;
    if (!sdk_wifi_get_macaddr(STATION_IF, (uint8_t *) my_id))
        return NULL;
    for (i = 5; i >= 0; --i) {
        x = my_id[i] & 0x0F;
        if (x > 9)
            x += 7;
        my_id[i * 2 + 1] = x + '0';
        x = my_id[i] >> 4;
        if (x > 9)
            x += 7;
        my_id[i * 2] = x + '0';
    }
    my_id[12] = '\0';
    my_id_done = true;
    return my_id;
}

static int mqtt_ssl_read(Network* n, unsigned char* buffer, int len,
        int timeout_ms) {
    int r = ssl_read(ssl_conn, buffer, len, timeout_ms);
    if (r <= 0
            && (r != MBEDTLS_ERR_SSL_WANT_READ
                    && r != MBEDTLS_ERR_SSL_WANT_WRITE
                    && r != MBEDTLS_ERR_SSL_TIMEOUT)) {
        printf("%s: TLS read error (%d), resetting\n", __func__, r);
        ssl_reset = 1;
    };
    return r;
}

static int mqtt_ssl_write(Network* n, unsigned char* buffer, int len,
        int timeout_ms) {
    int r = ssl_write(ssl_conn, buffer, len, timeout_ms);
    if (r <= 0
            && (r != MBEDTLS_ERR_SSL_WANT_READ
                    && r != MBEDTLS_ERR_SSL_WANT_WRITE)) {
        printf("%s: TLS write error (%d), resetting\n", __func__, r);
        ssl_reset = 1;
    }
    return r;
}


void mqtt_task_loop() {

    int ret = 0;

    printf("%s: started\n", __func__);

        MQTTSubscribe(&client, MQTT_SUB_TOPIC, QOS1, topic_received);
        xQueueReset(publish_queue);

        while (wifi_alive && !ssl_reset) {

            char msg[64];
            while (xQueueReceive(publish_queue, (void *) msg, 0) == pdTRUE) {
                portTickType task_tick = xTaskGetTickCount();
                uint32_t free_heap = xPortGetFreeHeapSize();
                uint32_t free_stack = uxTaskGetStackHighWaterMark(NULL);
                snprintf(msg, sizeof(msg), "%u: free heap %u, free stack %u",
                        task_tick, free_heap, free_stack * 4);
                printf("%s: Publishing: %s\n",__func__, msg);

                MQTTMessage message;
                message.payload = msg;
                message.payloadlen = strlen(msg);
                message.dup = 0;
                message.qos = QOS1;
                message.retained = 0;
                ret = MQTTPublish(&client, MQTT_PUB_TOPIC, &message);
                if (ret != SUCCESS) {
                    printf("error while publishing message: %d\n", ret);
                    break;
                }
            }

            ret = MQTTYield(&client, 1000);
            if (ret == DISCONNECTED)
                break;
        }
        printf("%s: Connection dropped, request restart\n", __func__);
        ssl_destroy(ssl_conn);
        vTaskDelete(NULL);
}

static void mqtt_task_init(void *pvParameters) {
    int ret = 0;
    char mqtt_client_id[20];

    memset(&client, 0 , sizeof(MQTTClient));
    memset(mqtt_client_id, 0, sizeof(mqtt_client_id));
    strcpy(mqtt_client_id, "ESP-");
    strcat(mqtt_client_id, get_my_id());

    printf("%s: started\n", __func__);

    while (1) {
        if (!wifi_alive) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        ssl_reset = 0;
        ssl_init(ssl_conn);
        ssl_conn->ca_cert_str = ca_cert;
        ssl_conn->client_cert_str = client_cert;
        ssl_conn->client_key_str = client_key;

        NewNetwork(&network);
        network.mqttread = mqtt_ssl_read;
        network.mqttwrite = mqtt_ssl_write;

        print_mem_status(__func__);
        printf("%s: Connecting to MQTT server %s\n", __func__, client_endpoint);
        ret = ssl_connect(ssl_conn, client_endpoint, MQTT_PORT);

        if (ret) {
            IERR printf("error connecting to MQTT server: %d\n", ret);
            ssl_destroy(ssl_conn);
            continue;
        }
        NewMQTTClient(&client, &network, 5000, mqtt_buf, 100, mqtt_readbuf,
                100);

        data.willFlag = 0;
        data.MQTTVersion = 4;
        data.cleansession = 1;
        data.clientID.cstring = mqtt_client_id;
        data.username.cstring = NULL;
        data.password.cstring = NULL;
        data.keepAliveInterval = 1000;
        printf("Send MQTT connect ...\n");
        ret = MQTTConnect(&client, &data);
        if (ret) {
            printf("error sending MQTT connect: %d\n", ret);
            ssl_destroy(ssl_conn);
            continue;
        }
        IDEB printf("MQTT: Connected\n");
        break;
    }

    ret=xTaskCreate(&mqtt_task_loop, (signed char *)"mqtt_task_loop", 400, NULL, PRIO_MQTT, NULL);
    if (ret!=pdPASS) printf ("failed to start mqtt loop");
    ret=xTaskCreate(&beat_task, (int8_t *) "beat_task", 170, NULL, PRIO_BEAT, NULL);
    if (ret!=pdPASS) printf ("failed to start mqtt beat");

    vTaskDelete(NULL);
}

static void wifi_task(void *pvParameters) {
    uint8_t status = 0;
    uint8_t retries = 30;
    struct sdk_station_config config = { .ssid = WIFI_SSID, .password = WIFI_PASS, };

    printf("%s: Connecting to WiFi\n", __func__);
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_config(&config);

    while (1) {
        wifi_alive = 0;

        while ((status != STATION_GOT_IP) && (retries)) {
            status = sdk_wifi_station_get_connect_status();
            printf("%s: status = %d\n", __func__, status);
            if (status == STATION_WRONG_PASSWORD) {
                printf("WiFi: wrong password\n");
                break;
            } else if (status == STATION_NO_AP_FOUND) {
                printf("WiFi: AP not found\n");
                break;
            } else if (status == STATION_CONNECT_FAIL) {
                printf("WiFi: connection failed\n");
                break;
            }
            vTaskDelay(1000 / portTICK_RATE_MS);
            --retries;
        }

        while ((status = sdk_wifi_station_get_connect_status())
                == STATION_GOT_IP) {
            if (wifi_alive == 0) {
                printf("WiFi: Connected\n");
                wifi_alive = 1;
            }
            vTaskDelay(5000 / portTICK_RATE_MS);
            print_mem_status(__func__);
        }

        wifi_alive = 0;
        printf("WiFi: disconnected\n");
        vTaskDelay(1000 / portTICK_RATE_MS);
    }
}

void tskdelayed(void *pvParameters) {
    printf("%s: started\n",__func__);

    int rc;
// init tasks
// group 0
    print_mem_status(__func__);
    rc=xTaskCreate(&wifi_task, (int8_t *) "wifi_task", 180, NULL, PRIO_WIFI, NULL);
    if (rc!=pdPASS) printf("Error in creating task");
// group 1
    vTaskDelay(2000 / portTICK_RATE_MS);
    print_mem_status(__func__);
    request_playback(TADA_FILE_NAME);
    rc=xTaskCreate(&mqtt_task_init, (int8_t *) "mqtt_task_init", 1536, NULL, PRIO_MQTT, NULL);
    if (rc!=pdPASS) printf("Error in creating task");
// group 2
    vTaskDelay(5000 / portTICK_RATE_MS);
    print_mem_status(__func__);
// group 3
    vTaskDelay(35000 / portTICK_RATE_MS);
    print_mem_status(__func__);
// all done 
// TODO: wait here for mqtt loop to exit ... this will mean it needs a reinit... loop on mqtt init
    vTaskDelete(NULL);
}

void user_init(void) {
    uart_set_baud(0, 115200);
    printf("SDK version: %s\n", sdk_system_get_sdk_version() );
    print_mem_status(__func__);

// data init
    esp_spiffs_init();
    if (esp_spiffs_mount() != SPIFFS_OK) {
        printf("Error mount SPIFFS\n");
    }
    publish_queue = xQueueCreate(3, 16);
    init_audio();
    init_download();

// hw init
    gpio_enable(GPIO_RED_LED, GPIO_OUTPUT);
    gpio_write (GPIO_RED_LED, LED_OFF);
    //gpio_enable(GPIO_BLUE_LED, GPIO_OUTPUT);
    //gpio_write (GPIO_BLUE_LED, LED_OFF);

// init tasks
    xTaskCreate(&tskdelayed, (signed char *)"tskdelayed", 200, NULL, PRIO_OTHER, NULL);
}

