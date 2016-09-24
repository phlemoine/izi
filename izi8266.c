/*
 */
#define LWIP_POSIX_SOCKETS_IO_NAMES         0

#include "esp/uart.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include <queue.h>
#include <semphr.h>

#include <ssid_config.h>

#include <espressif/esp_system.h>
#include <espressif/esp_wifi.h>
#include <espressif/esp_sta.h>

#include <paho_mqtt_c/MQTTESP8266.h>
#include <paho_mqtt_c/MQTTClient.h>

#include "fcntl.h"
#include "unistd.h"

#include "spiffs.h"
#include "esp_spiffs.h"

#include "i2s_dma/i2s_dma.h"

#include "izi8266.h"
#include "ws2812_i2s.h"
#include "audio.h"
#include "file.h"
#include "waldo.h"
#include "hardware.h"
#include "mqtt_izi.h"


// program const

#define TADA_FILE_NAME "tada.wav"




volatile int wifi_alive = 0;
extern void tskmqttinit(void *pvParameters);
extern void tskmqttloop(void *pvParameters);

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

void topic_received(MessageData *md) {
    MQTTMessage *message = md->message;//TODO save this..use macro
    int i;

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
    } else if (!strncmp(message->payload, "test:file", 9)) {
        if (xTaskCreate(&test_file_task, (signed char *)"test_file_task", 150, NULL, PRIO_TEST, NULL)
            !=pdPASS) printf("Error in creating task");
    } else if (!strncmp(message->payload, "test:rgb", 8)) {
        ws2812_control_rgb(((unsigned char*)(message->payload+8)));
    } else if (!strncmp(message->payload, "test:col", 8)) {
        ws2812_control(
          ((char*)message->payload)[8]=='b'?WS2812_BLUE:
          ((char*)message->payload)[8]=='w'?WS2812_WHITE:
          ((char*)message->payload)[8]=='y'?WS2812_YELLOW:
          ((char*)message->payload)[8]=='r'?WS2812_RED:
          ((char*)message->payload)[8]=='p'?WS2812_PURPLE:
          ((char*)message->payload)[8]=='t'?WS2812_TURQUOISE:
          ((char*)message->payload)[8]=='e'?WS2812_EMERALD:
          ((char*)message->payload)[8]=='l'?WS2812_LILAS:
          ((char*)message->payload)[8]=='o'?WS2812_ORANGE:
          ((char*)message->payload)[8]=='s'?WS2812_SALMON:
          ((char*)message->payload)[8]=='c'?WS2812_CORAL:
          ((char*)message->payload)[8]=='d'?WS2812_DARK_ORANGE:
          ((char*)message->payload)[8]=='g'?WS2812_GREEN:WS2812_OFF
//move this in ws2812 function TODO
        );
    } else if (!strncmp(message->payload, "test:take", 9)) {
        init_hardware(IZI_AUDIO); //for test, huh? audio init does nothing but take sema
    } else if (!strncmp(message->payload, "test:give", 9)) {
        init_hardware(IZI_OFF);   //for test, huh?
    } else if (!strncmp(message->payload, "test:call", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        call_waldo(((char*)(message->payload+9)));
    } else if (!strncmp(message->payload, "test:rstw", 9)) {
        reset_waldo();
    } else if (!strncmp(message->payload, "test:rsti", 9)) {
        sdk_system_restart();
    } else if (!strncmp(message->payload, "test:form", 9)) {
        format_fs();
    } else if (!strncmp(message->payload, "test:ldon", 9)) {
        hardware_led_ctrl_on();
    } else if (!strncmp(message->payload, "test:ldof", 9)) {
        hardware_led_ctrl_off();
    }
}

static void wifi_task(void *pvParameters) {
    uint8_t status = 0;
    uint8_t retries = 30;
    struct sdk_station_config config = { .ssid = WIFI_SSID, .password = WIFI_PASS, };

    printf("%s: started -", __func__);
    print_mem_status("");

    printf("%s: Connecting to WiFi\n", __func__);
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_config(&config);

    while (!wifi_alive) {

        while ((status != STATION_GOT_IP) && (retries)) {
            status = sdk_wifi_station_get_connect_status();
            printf("%s: status = %d\n", __func__, status);
            if (status == STATION_WRONG_PASSWORD) {
                IERR printf("WiFi: wrong password\n");
                break;
            } else if (status == STATION_NO_AP_FOUND) {
                IERR printf("WiFi: AP not found\n");
                break;
            } else if (status == STATION_CONNECT_FAIL) {
                IERR printf("WiFi: connection failed\n");
                break;
            }
            vTaskDelay(1000 / portTICK_RATE_MS);
            --retries;
        }

        while ((status = sdk_wifi_station_get_connect_status())
                == STATION_GOT_IP) {
            if (wifi_alive == 0) {
                IDEB printf("WiFi: Connected\n");
                wifi_alive = 1;
                // will cause loop to end
break;
            }
            vTaskDelay(500 / portTICK_RATE_MS);
        }
break;
        wifi_alive = 0;
        IERR printf("WiFi: disconnected\n");
        vTaskDelay(1000 / portTICK_RATE_MS);
    }

    printf("%s: exit -", __func__);
    print_mem_status(NULL);
    vTaskDelete(NULL);
}

void tsklauncher(void *pvParameters) {
    printf("%s: started -",__func__);
    print_mem_status("");

// launch audio and wait for completion
//    request_playback(TADA_FILE_NAME);
//    vTaskDelay(5000 / portTICK_RATE_MS);

// init wifi
//    if (xTaskCreate(&wifi_task, (int8_t *) "wifi_task", 180, NULL, PRIO_WIFI, NULL)
//       !=pdPASS) printf("Error in creating task");
wifi_alive=1;
// wait for wifi to connect and exit
    vTaskDelay(6000 / portTICK_RATE_MS);
// init mqtt
    if (xTaskCreate(&tskmqttinit, (int8_t *) "tskmqttinit", 1536, NULL, PRIO_MQTT, NULL)
       !=pdPASS) printf("Error in creating task");
// wait for mqtt to be initialized and exit
    vTaskDelay(20000 / portTICK_RATE_MS);

    if (xTaskCreate(&tskmqttloop, (signed char *)"tskmqttloop", 300, NULL, PRIO_MQTT, NULL)
       !=pdPASS) printf("Error in creating task");

    init_waldo();

    // monitor our baby
    int tick=1;
#define TICK_SECOND 1
#define TICK_5_SECONDS  (    5/TICK_SECOND)
#define TICK_1_MINUTE   ( 1*60/TICK_SECOND)
#define TICK_10_MINUTES (10*60/TICK_SECOND)

    printf("%s: starting monitoring -", __func__);
    print_mem_status("");

    for(;;) {
        if (!wifi_alive) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        if (tick == 1) {
            // "register" to the system
            postfor_publish("hello");
        }

        if (!(tick%TICK_5_SECONDS)) {
            //check wifi status
        }

        if (!(tick%TICK_1_MINUTE)) {
            IDEB print_mem_status(__func__);
        }

        if (!(tick%TICK_10_MINUTES)) {
            IDEB print_fs_info(__func__);
            IDEB printf("%s: Schedule to publish\n",__func__);

            char msg[PUB_MSG_MAX_SIZE];
            snprintf(msg, sizeof(msg), "V%sT%u:H%u:FS%u",
                IZI_VERSION,
                xTaskGetTickCount(), xPortGetFreeHeapSize(),
                get_fs_usage());
            postfor_publish(msg);
        }

        vTaskDelay(TICK_SECOND*1000 / portTICK_RATE_MS);
        tick++;
    }

    printf("%s: UNEXPECTED exit -", __func__);
    print_mem_status(NULL);
    vTaskDelete(NULL);
}

void user_init(void) {
    uart_set_baud(0, 115200);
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
    xTaskCreate(&tsklauncher, (signed char *)"tsklauncher", 170, NULL, PRIO_LAUNCHER, NULL);
}
void sdk_user_rf_pre_init(void)
{
printf ("%s: started\n",__func__);
}
