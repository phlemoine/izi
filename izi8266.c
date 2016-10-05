/*
 */
#define LWIP_POSIX_SOCKETS_IO_NAMES         0


#include "esp/uart.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include <queue.h>
#include <semphr.h>

#include <espressif/esp_system.h>
#include <espressif/esp_wifi.h>
#include <espressif/esp_sta.h>

#include <paho_mqtt_c/MQTTESP8266.h>
#include <paho_mqtt_c/MQTTClient.h>

#include "fcntl.h"
#include "unistd.h"

#include "i2s_dma/i2s_dma.h"

#include "izi8266.h"
#include "ws2812_i2s.h"
#include "audio.h"
#include "file.h"
#include "waldo.h"
#include "hardware.h"
#include "mqtt_izi.h"
#include "wifi.h"
#include "ota.h"


// program const
#define TADA_FILE_NAME "hllo.wav"




extern uint8_t ssl_reset;

void  test_file_task(void* pvParameters)
{
  while ( 1 ) {
        request_download(TEST_FILE_NAME);
        vTaskDelay(10000 / portTICK_RATE_MS);
  }
}

void print_mem_status(const char* s){
    IDEB if (s && *s) printf("%s:",s);
    IDEB printf(" free heap %u, free stack %lu\n",
           xPortGetFreeHeapSize(), 4*uxTaskGetStackHighWaterMark(NULL));
}

void report() {
    char msg[PUB_MSG_MAX_SIZE];
    snprintf(msg, sizeof(msg), "V%sT%u:H%u:FS%02u",
        IZI_VERSION,
        xTaskGetTickCount(), xPortGetFreeHeapSize(),
        get_fs_usage());
    postfor_publish(msg);
}

void hello() {
    char msg[PUB_MSG_MAX_SIZE]="hello";

    int fdr;
    if (file_exists(TEMP_CODE_FILENAME)) {
        strcat(msg," xxxxxx"); //ensure 0 terminated string
        fdr=open(TEMP_CODE_FILENAME,O_RDONLY);
        read (fdr, msg+6,6);
        close(fdr);
    }

    postfor_publish(msg);

    snprintf(msg, sizeof(msg), "%s%s",__DATE__,__TIME__);
    postfor_publish(msg);
}

void topic_received(MessageData *md) {
    MQTTMessage *message = md->message;//TODO save this..use macro
    uint8_t i,e=0;

    IDEB printf("Received: ");
    for (i = 0; i < md->topic->lenstring.len; ++i)
        IDEB printf("%c", md->topic->lenstring.data[i]);

    IDEB printf(" = ");
    for (i = 0; i < (int) message->payloadlen; ++i)
        IDEB printf("%c", ((char *) (message->payload))[i]);
    IDEB printf("\n");
//add ideb here TODO
    if (!strncmp(message->payload, "red on", 6)) {
        printf("Turning on red LED\n");
        led_red_on();
    } else if (!strncmp(message->payload, "red off", 7)) {
        printf("Turning off red LED\n");
        led_red_off();
    } else if (!strncmp(message->payload, "blue on", 7)) {
        printf("Turning on blue LED\n");
        led_blue_on();
    } else if (!strncmp(message->payload, "blue off", 8)) {
        printf("Turning off blue LED\n");
        led_blue_off();

    } else if (!strncmp(message->payload+4, ".wav", 4)) {
        ((char*)message->payload)[8]=0;
        printf("Play %s\n",(char*)message->payload);
        request_playback(message->payload);
    } else if (!strncmp(message->payload, "test:dwlf", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        request_download(message->payload+9);
    } else if (!strncmp(message->payload, "test:rgb", 8)) {
        ws2812_control_rgb(message->payload+8);
    } else if (!strncmp(message->payload, "test:col", 8)) {
        ws2812_control_color(message->payload+8);
    } else if (!strncmp(message->payload, "test:call", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        call_waldo(message->payload+9);
    } else if (!strncmp(message->payload, "test:form", 9)) {
        format_fs();
    } else if (!strncmp(message->payload, "test:rept", 9)) {
        report();

//test and maintenance commands
    } else if (!strncmp(message->payload, "test:file", 9)) {
        if (xTaskCreate(&test_file_task, (signed char *)"test_file_task", 150, NULL, PRIO_TEST, NULL)
            !=pdPASS) printf("Error in creating task");
    } else if (!strncmp(message->payload, "test:take", 9)) {
        init_hardware(IZI_AUDIO); //for test, huh? audio init does nothing but take sema
    } else if (!strncmp(message->payload, "test:give", 9)) {
        hardware_release();   //for test, huh?
    } else if (!strncmp(message->payload, "test:rstw", 9)) {
        reset_waldo();
    } else if (!strncmp(message->payload, "test:prgw", 9)) {
        init_hardware(IZI_PROGWALDO);
    } else if (!strncmp(message->payload, "test:rsti", 9)) {
        sdk_system_restart();
    } else if (!strncmp(message->payload, "test:ldon", 9)) {
        hardware_led_ctrl_on();
    } else if (!strncmp(message->payload, "test:ldof", 9)) {
        hardware_led_ctrl_off();
    } else if (!strncmp(message->payload, "test:memo", 9)) {
        int m=2048; char* p[30]; int j=0;
        for (;;) {
          p[j]=pvPortMalloc(m);
          printf("[%2d] alloc of %4d ",j,m);
          if (!p[j]) { printf("failed\n");        m=m/2; if(m==128) break;}
          else       { printf("ok at %x\n",(int)p[j]); j++;  }
        }
        for (i=0;i<j;i++) vPortFree(p[i]);
    } else if (!strncmp(message->payload, "test:clrw", 9)) {
        struct sdk_station_config* c;
        c=IZI_MALLOC(sizeof(struct sdk_station_config));
        memset(c,0,sizeof(struct sdk_station_config));
        sdk_wifi_station_set_config(c);
        IZI_FREE(c);
    } else if (!strncmp(message->payload, "test:fota", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        fota_all_in_one(FOTA_FILE, message->payload+9);
    } else if (!strncmp(message->payload, "test:slot", 9)) {
        fota_all_in_one(FOTA_SWAP, NULL);
    }

// huh, what?
    else {
        postfor_publish("unknown command");
        e=1;
        IERR printf("Error: unknown command\n");
    }
    if (!e) IDEB printf("success: command executed\n");
}


void tsklauncher(void *pvParameters) {
    IDEB printf("%s: started -",__func__);
    IDEB print_mem_status("");

// launch audio and wait for completion
//    request_playback(TADA_FILE_NAME);

// init wifi
    init_wifi();
// wait for wifi to connect and exit
    vTaskDelay(6000 / portTICK_RATE_MS);
// init mqtt
#ifndef DEBUG_NO_START_MQTT
    if (xTaskCreate(&tskmqttinit, (int8_t *) "tskmqttinit", 1536, NULL, PRIO_MQTT, NULL)
       !=pdPASS) { printf("Error in creating init task\n"); sdk_system_restart(); }
#endif
// wait for mqtt to be initialized and exit
    vTaskDelay(13000 / portTICK_RATE_MS);

#ifndef DEBUG_NO_START_MQTT
    if (xTaskCreate(&tskmqttloop, (signed char *)"tskmqttloop",400/* 300*/, NULL, PRIO_MQTT, NULL)
       !=pdPASS) { IERR printf("Error in creating loop task\n"); sdk_system_restart(); }
#endif

    init_waldo();

    // monitor our baby
    int tick=1;
#define TICK_RATE_SECOND 5
#define TICK_5_SECONDS  (    5/TICK_RATE_SECOND)
#define TICK_1_MINUTE   ( 1*60/TICK_RATE_SECOND)
#define TICK_10_MINUTES (10*60/TICK_RATE_SECOND)

    IDEB printf("%s: starting monitoring -", __func__);
    IDEB print_mem_status("");

    for(;;) {
        if (!get_wifi_alive()) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        if (tick == 1) {
            // "register" to the system
            hello();
            report();
        }

        if (!(tick%TICK_5_SECONDS)) {
            //check wifi status
            if (sdk_wifi_station_get_connect_status()
                != STATION_GOT_IP) {
                set_wifi_alive(0);
                while (!wait_wifi_connection()) {}
            }
            // wifi still up or restored, reset if ssl connection was lost
            if (ssl_reset)
                sdk_system_restart();
#ifdef DEBUG_AUDIO
//request_playback(TADA_FILE_NAME);
//ws2812_control_color(tick%2?"o":"d");
switch( (tick)%4) {
case 0:
    SET_MASK_BITS(I2S.CONF,I2S_CONF_TX_RESET);
    CLEAR_MASK_BITS(I2S.CONF, I2S_CONF_TX_START);
    I2S.CONF = SET_FIELD(I2S.CONF, I2S_CONF_BCK_DIV, 0);
    I2S.CONF = SET_FIELD(I2S.CONF, I2S_CONF_CLKM_DIV, 0);
break;
case 1:
    SET_MASK_BITS(I2S.CONF,
                  ((48&I2S_CONF_CLKM_DIV_M)<<I2S_CONF_CLKM_DIV_S)| 
                  ((1&I2S_CONF_BCK_DIV_M)<<I2S_CONF_BCK_DIV_S));
    SET_MASK_BITS(I2S.CONF, I2S_CONF_TX_START);
    CLEAR_MASK_BITS(I2S.CONF, I2S_CONF_RESET_MASK);
break;
case 2:
    SET_MASK_BITS(I2S.CONF,I2S_CONF_TX_RESET);
    CLEAR_MASK_BITS(I2S.CONF, I2S_CONF_TX_START);
    I2S.CONF = SET_FIELD(I2S.CONF, I2S_CONF_BCK_DIV, 0);
    I2S.CONF = SET_FIELD(I2S.CONF, I2S_CONF_CLKM_DIV, 0);
break;
case 3:
    CLEAR_MASK_BITS(I2S.CONF, I2S_CONF_RESET_MASK);
    SET_MASK_BITS(I2S.CONF,
                  ((52&I2S_CONF_CLKM_DIV_M)<<I2S_CONF_CLKM_DIV_S)| 
                  ((6&I2S_CONF_BCK_DIV_M)<<I2S_CONF_BCK_DIV_S));
    SET_MASK_BITS(I2S.CONF, I2S_CONF_TX_START);
break;
}
#endif
        }

        if (!(tick%TICK_1_MINUTE)) {
            IDEB print_mem_status(__func__);
#ifdef DEBUG_AUDIO
//extern int dma_isr_counter;
//printf ("ws2812 dma counter: %d\n",dma_isr_counter);
#endif
        }

        if (!(tick%TICK_10_MINUTES)) {
            IDEB print_fs_info(__func__);
            IDEB printf("%s: Schedule to publish\n",__func__);

            report();
        }

        vTaskDelay(TICK_RATE_SECOND*1000 / portTICK_RATE_MS);
        tick++;
    }

    IERR printf("%s: UNEXPECTED exit -", __func__);
    IERR print_mem_status(NULL);
    vTaskDelete(NULL);
}

void user_init(void) {
    uart_set_baud(0, 115200);
    IDEB print_rboot_conf();
    IDEB printf("SDK version: %s\n", sdk_system_get_sdk_version() );
    IDEB print_mem_status(__func__);

// data init
    init_hardware(IZI_STARTUP);
    init_filesystem();
    init_mqtt();
    init_audio();
    init_download();
    init_ws2812();

    IDEB print_mem_status(__func__);

// init tasks
    xTaskCreate(&tsklauncher, (signed char *)"tsklauncher", 210, NULL, PRIO_LAUNCHER, NULL);
}
/*
void sdk_user_rf_pre_init(void)
{
printf ("%s: started\n",__func__);
}
void sdk_chip_v6_rf_init(void)
{
printf ("%s: started\n",__func__);
}
void sdk_rf_init(void)
{
printf ("%s: started\n",__func__);
}
*/
