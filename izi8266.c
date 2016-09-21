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

#include "fcntl.h"
#include "unistd.h"

#include "spiffs.h"
#include "esp_spiffs.h"

#include "i2s_dma/i2s_dma.h"

#include <paho_mqtt_c/MQTTESP8266.h>
#include <paho_mqtt_c/MQTTClient.h>

// this must be ahead of any mbedtls header files so the local mbedtls/config.h can be properly referenced
#include "ssl_connection.h"

#include "izi8266.h"
#include "ws2812_i2s.h"
#include "audio.h"
#include "file.h"
#include "waldo.h"
#include "hardware.h"


// program const

#define MQTT_PUB_TOPIC "esp8266/status"
#define MQTT_SUB_TOPIC "esp8266/control"
#define MQTT_PORT 8883
#define TADA_FILE_NAME "tada.wav"



/* certs, key, and endpoint */
extern char *ca_cert, *client_endpoint, *client_cert, *client_key;

volatile int wifi_alive = 0;
// mqtt stack
volatile int ssl_reset;
static SSLConnection _ssl_conn;
static SSLConnection *ssl_conn=&_ssl_conn;
MQTTClient client;
struct Network network;
#define MQTT_BUF_SIZE 100
uint8_t mqtt_buf[MQTT_BUF_SIZE];
uint8_t mqtt_readbuf[MQTT_BUF_SIZE];
MQTTPacket_connectData data = MQTTPacket_connectData_initializer;

#define PUB_QUEUE_SIZE 10
#define PUB_MSG_MAX_SIZE 50
xQueueHandle publish_queue;


#define HOST_ADDRESS "ec2-52-90-85-171.compute-1.amazonaws.com"
#define HOST_PATH    "/sampledir/"
#define TEST_FILE_NAME    "test.txt"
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

// MQTT tasks
static void beat_task(void *pvParameters) {
    char msg[PUB_MSG_MAX_SIZE];

    printf("%s: started -", __func__);
    print_mem_status("");

    // "register" to the system
    xQueueSend(publish_queue, "hello", 0);//TODO probably bad... queue may copy max lenght, not sz
    while (1) {
        if (!wifi_alive) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        IDEB printf("%s: Schedule to publish\n",__func__);
        IDEB print_mem_status(__func__);
        IDEB print_fs_info(__func__);

        snprintf(msg, sizeof(msg), "%u: free heap %u, free stack %lu",
            xTaskGetTickCount(), xPortGetFreeHeapSize(),
            4*uxTaskGetStackHighWaterMark(NULL));
        if (xQueueSend(publish_queue, (void *) msg, 0) == pdFALSE) {
            IERR printf("Publish queue overflow\n");
        }

        vTaskDelay(10*60*1000 / portTICK_RATE_MS);
    }
}

static void topic_received(MessageData *md) {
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
    }
}

static const char *get_my_id(char* my_id) {
    // Use MAC address for Station as unique ID
    int8_t i;
    uint8_t x;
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
    return my_id;
}

static int mqtt_ssl_read(Network* n, unsigned char* buffer, int len,
        int timeout_ms) {
    int r = ssl_read(ssl_conn, buffer, len, timeout_ms);
    if (r <= 0
            && (r != MBEDTLS_ERR_SSL_WANT_READ
                    && r != MBEDTLS_ERR_SSL_WANT_WRITE
                    && r != MBEDTLS_ERR_SSL_TIMEOUT)) {
        IERR printf("%s: TLS read error (%d), resetting\n", __func__, r);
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
        IERR printf("%s: TLS write error (%d), resetting\n", __func__, r);
        ssl_reset = 1;
    }
    return r;
}


void mqtt_task_loop() {

    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

        MQTTSubscribe(&client, MQTT_SUB_TOPIC, QOS1, topic_received);
        xQueueReset(publish_queue);// why?  TODO

        while (wifi_alive && !ssl_reset) {

            char msg[PUB_MSG_MAX_SIZE];
            while (xQueueReceive(publish_queue, (void *) msg, 0) == pdTRUE) {
                IDEB print_mem_status(__func__);
                IDEB printf("%s: Publishing: %s\n",__func__, msg);

                MQTTMessage message;
                message.payload = msg;
                message.payloadlen = strlen(msg);
                message.dup = 0;
                message.qos = QOS1;
                message.retained = 0;
                if (SUCCESS != MQTTPublish(&client, MQTT_PUB_TOPIC, &message)) {
                    IERR printf("error while publishing MQTT message\n");
                    ssl_reset=1;
                    break;
                }
            }

            if (DISCONNECTED == MQTTYield(&client, 1000))
                break;
        }
        printf("%s: Connection dropped, request restart\n", __func__);
        sdk_system_restart();

        ssl_destroy(ssl_conn);
        vTaskDelete(NULL);
}

static void mqtt_task_init(void *pvParameters) {
    int ret = 0;//TODO remove me
    char mqtt_client_id[20]; //17 should be sufficient TODO

    printf("%s: started -", __func__);
    print_mem_status("");

    memset(&client, 0 , sizeof(MQTTClient));
    memset(mqtt_client_id, 0, sizeof(mqtt_client_id));
    strcpy(mqtt_client_id, "ESP-");
    get_my_id(mqtt_client_id+4);
    IDEB printf("Connecting with MQTT client id = %s\n",mqtt_client_id);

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

        IDEB printf("%s: Connecting to MQTT server %s\n", __func__, client_endpoint);
        ret = ssl_connect(ssl_conn, client_endpoint, MQTT_PORT);

        if (ret) {
            IERR printf("error connecting to MQTT server: %d\n", ret);
            ssl_destroy(ssl_conn);
            continue;
        }
        NewMQTTClient(&client, &network, 5000, mqtt_buf, MQTT_BUF_SIZE,
                                               mqtt_readbuf, MQTT_BUF_SIZE);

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

    ret=xTaskCreate(&mqtt_task_loop, (signed char *)"mqtt_task_loop", 350, NULL, PRIO_MQTT, NULL);
    if (ret!=pdPASS) IERR printf ("failed to start mqtt loop");

    init_sniffer();

    vTaskDelay(1000 / portTICK_RATE_MS);
    ret=xTaskCreate(&beat_task, (int8_t *) "beat_task", 170, NULL, PRIO_BEAT, NULL);
    if (ret!=pdPASS) IERR printf ("failed to start mqtt beat");

    IDEB printf("%s: exit -", __func__);
    IDEB print_mem_status(NULL);
    vTaskDelete(NULL);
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

    while (1) {
        wifi_alive = 0;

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
break;
            }
            vTaskDelay(5000 / portTICK_RATE_MS);
            IDEB print_mem_status(__func__);
        }
break;
        wifi_alive = 0;
        IERR printf("WiFi: disconnected\n");
        vTaskDelay(1000 / portTICK_RATE_MS);
    }
    printf("%s: UNEXPECTED TERMINATION (for now)\n",__func__);
    printf("%s: exit -", __func__);
    print_mem_status(NULL);
    vTaskDelete(NULL);
}

void tskdelayed(void *pvParameters) {
    printf("%s: started -",__func__);
    print_mem_status("");

    int rc=pdPASS;
// init tasks
// group 0
    rc=xTaskCreate(&wifi_task, (int8_t *) "wifi_task", 180, NULL, PRIO_WIFI, NULL);
    if (rc!=pdPASS) printf("Error in creating task");
// group 1
    vTaskDelay(2000 / portTICK_RATE_MS);
    print_mem_status(__func__);
    request_playback(TADA_FILE_NAME);
    rc=xTaskCreate(&mqtt_task_init, (int8_t *) "mqtt_task_init", 1536, NULL, PRIO_MQTT, NULL);
    if (rc!=pdPASS) printf("Error in creating task");
// group 2
    vTaskDelay(20000 / portTICK_RATE_MS);
    print_mem_status(__func__);
// all done
// TODO: wait here for mqtt loop to exit ... this will mean it needs a reinit... loop on mqtt init
    printf("%s: exit -", __func__);
    print_mem_status(NULL);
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
    print_fs_info(__func__);

    publish_queue = xQueueCreate(PUB_QUEUE_SIZE, PUB_MSG_MAX_SIZE);

    init_hardware(IZI_STARTUP);
    init_audio();
    init_download();
    init_ws2812();


// init tasks
    xTaskCreate(&tskdelayed, (signed char *)"tskdelayed", 200, NULL, PRIO_LAUNCHER, NULL);
}
