
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <stdio.h>
#include <string.h>

#include <esplibs/libmain.h>
#include <espressif/esp_system.h>
#include <espressif/esp_wifi.h>
#include <espressif/esp_sta.h>

#include "client_config.h"
#include "mqtt_izi.h"
#include "wifi.h"
#include "izi8266.h"

#include <paho_mqtt_c/MQTTESP8266.h>
#include <paho_mqtt_c/MQTTClient.h>

// this must be ahead of any mbedtls header files so the local mbedtls/config.h can be properly referenced
#include "ssl_connection.h"

#if MAX_MESSAGE_HANDLERS !=2
// defined in MQTTClient.h
#error Recommending to limit to 2 handlers for memory saving purpose
#endif

extern void topic_received(MessageData *md);

/* certs, key, and endpoint */
extern char *ca_cert;
//, *client_cert, *client_key;
//extern char *MQTT_SUB_TOPIC, *MQTT_PUB_TOPIC;
// control vars
volatile uint8_t ssl_reset;
volatile uint8_t shutdown; // indicate we want to properly shutdown tasks (FOTA needs 4k mallo)
volatile uint8_t mqtt_connected=0;

// mqtt stack
static SSLConnection _ssl_conn;
static SSLConnection *ssl_conn=&_ssl_conn;
MQTTClient client;
struct Network network;
uint8_t mqtt_buf[MQTT_BUF_SIZE];
uint8_t mqtt_readbuf[MQTT_BUF_SIZE];
MQTTPacket_connectData data = MQTTPacket_connectData_initializer;

xQueueHandle publish_queue;

// AWS IoT client endpoint
const char *client_endpoint = "a2ouryztz2hgke.iot.us-east-1.amazonaws.com";
#define MQTT_PORT 8883


inline int postfor_publish( char* buf, uint8_t critical) {
     // what happens if buf is shorter than a queue item ?? TODO
    if (xQueueSend(publish_queue, (void*) buf, 0) == pdTRUE)
    {
        if ( strlen(buf) > PUB_MSG_MAX_SIZE )
            return postfor_publish(buf+PUB_MSG_MAX_SIZE,critical);
        return 1;
    }
    else {
        IERR printf("Publish queue overflow\n");
        return 0;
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


void tskmqttloop(void *pvParameters) {

//    uint8_t repost=0;
    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    while (!ssl_reset && !shutdown) {

        char msg[PUB_MSG_MAX_SIZE];
        while (xQueueReceive(publish_queue, (void *) msg, 0) == pdTRUE) {
            if (!get_wifi_alive() ||
                !mqtt_connected   ||
                xPortGetFreeHeapSize() < 10000) // need at least 10k RAM for MQTTpublish
            {
                xQueueSendToBack(publish_queue, msg,0); //repost mess in q
//                if (!repost) postfor_publish("delaying mqtt publish",NO_CRITICAL_MSG);
//                repost=1; //only post one per occurence to avoiding filling up the Q
                vTaskDelay(1000 / portTICK_RATE_MS);
                continue;
            }
//            repost=0;
            IDEB print_mem_status(__func__);
            IDEB printf("%s: Publishing: %s\n",__func__, msg);

            MQTTMessage message;
            message.payload = msg;
            message.payloadlen = strlen(msg);
            message.dup = 0;
            message.qos = QOS1;
            message.retained = 0;
            if (SUCCESS != MQTTPublish(&client, get_pub_topic(), &message)) {
                IERR printf("%s: error while publishing MQTT message\n",__func__);
                IDEB print_mem_status(__func__);
                ssl_reset=1;
                break;
           }
        }

        if (MQTTYield(&client, 100) == DISCONNECTED)
            break;
    }
    // if ssl dropped while wifi was up, reset
    if (ssl_reset && get_wifi_alive()) {
        IERR printf("%s: Connection dropped, request restart\n", __func__);
        izi_system_restart(ERROR_MQTT_CONN_DROPPED);
    }

    // if ssl dropped bcoz no wifi, exit graciously
    ssl_destroy(ssl_conn);

    IDEB printf("%s: exit -",__func__);
    IDEB print_mem_status(NULL);
    vTaskDelete(NULL);
}

void tskmqttinit(void *pvParameters) {

    int ret = 0;
    static char mqtt_client_id[20]; //17 should be sufficient TODO

    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    sdk_system_overclock();

    memset(&client, 0 , sizeof(MQTTClient));
    memset(mqtt_client_id, 0, sizeof(mqtt_client_id));
    strcpy(mqtt_client_id, "ESP-");
    get_my_id(mqtt_client_id+4);
    IDEB printf("Connecting with MQTT client id = %s\n",mqtt_client_id);

    for(;;) {
        if (!get_wifi_alive()) {
            vTaskDelay(1000 / portTICK_RATE_MS);
            continue;
        }

        ssl_reset = 0;
        ssl_init(ssl_conn);
        ssl_conn->ca_cert_str = ca_cert;
        ssl_conn->client_cert_str = get_client_cert();
        ssl_conn->client_key_str = get_client_key();

        NewNetwork(&network);
        network.mqttread = mqtt_ssl_read;
        network.mqttwrite = mqtt_ssl_write;

        IDEB printf("%s: Connecting to MQTT server %s\n", __func__, client_endpoint);
        ret = ssl_connect(ssl_conn, client_endpoint, MQTT_PORT);

        if (ret) {
            IERR printf("error connecting to MQTT server: %d\n", ret);
            ssl_destroy(ssl_conn);
            if (ret==-82) {
                // if err -82 happens 3 times, ssl_connect will eventually
                // fail internally on err -17168 and -24960 and never return
                izi_system_restart(ERROR_82_MQTT_CONNECT);
            }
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
        IDEB printf("Send MQTT connect ...\n");
        ret = MQTTConnect(&client, &data);
        if (ret) {
            IERR printf("error sending MQTT connect: %d\n", ret);
            ssl_destroy(ssl_conn);
            continue;
        }
        mqtt_connected=1;
        IDEB printf("MQTT: Connected\n");
        break;
    }

    MQTTSubscribe(&client, get_sub_topic(), QOS1, topic_received);

    sdk_system_restoreclock();

    IDEB printf("%s: exit -", __func__);
    IDEB print_mem_status(NULL);
    vTaskDelete(NULL);
}

void init_mqtt() {

    publish_queue = xQueueCreate(PUB_QUEUE_SIZE, PUB_MSG_MAX_SIZE);
}
