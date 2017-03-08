/* Very basic example showing usage of access point mode and the DHCP server.

   The ESP in the example runs a telnet server on 172.16.0.1 (port 23) that
   outputs some status information if you connect to it, then closes
   the connection.

   This example code is in the public domain.
*/
#include <string.h>

#include <espressif/esp_common.h>
#include <esp/uart.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <dhcpserver.h>

#include <lwip/api.h>
#include "fcntl.h"
#include "unistd.h"

#include "izi8266.h"
#include "ws2812_i2s.h"
#include "client_config.h"

// program const
#define AP_SSID "IZI-3615"
#define AP_PSK "awesomeizi"
#define TELNET_PORT 23

volatile uint8_t wifi_alive = 0;


uint8_t get_wifi_alive() {
  return wifi_alive;
}
void set_wifi_alive(uint8_t status) {
  wifi_alive=status;
  printf("%s: wifi is %s\n",__func__,status?"alive":"dead");
}

int wait_wifi_connection() {
    uint8_t status = 0;
    uint8_t retries = 60;
    static uint8_t blinker = 0;

    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    IDEB printf("%s: Connecting to WiFi\n", __func__);
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_auto_connect(1);

    do {
        ws2812_control_color(blinker++%2?COLOR_CONNECTING_ON:COLOR_CONNECTING_OFF);
        vTaskDelay(1000 / portTICK_RATE_MS);
        status = sdk_wifi_station_get_connect_status();
        IDEB printf("%s: status = %d\n", __func__, status);
        if (status == STATION_WRONG_PASSWORD) {
            IERR printf("WiFi: wrong password\n");
            break;
        } else if (status == STATION_NO_AP_FOUND) {
            IERR printf("WiFi: AP not found\n");
            break;
        } else if (status == STATION_CONNECT_FAIL) {
            IERR printf("WiFi: connection failed\n");
            break;
        } else if (status == STATION_IDLE) {
            sdk_wifi_station_connect();
        }
        --retries;
    } while ((status != STATION_GOT_IP) && (retries));

    // are we connected ?
    if ((status = sdk_wifi_station_get_connect_status())
            == STATION_GOT_IP) {
        if (!get_wifi_alive()) {
            ws2812_control_color(COLOR_CONNECTED);
            IDEB printf("WiFi: Connected\n");
            set_wifi_alive(1);
        }
    }

    IDEB printf("%s: exit -", __func__);
    IDEB print_mem_status(NULL);
    return get_wifi_alive();
}

void goto_ap_mode() {
    sdk_wifi_set_opmode(SOFTAP_MODE);
    struct ip_info ap_ip;
    IP4_ADDR(&ap_ip.ip, 192, 168, 17, 1);
    IP4_ADDR(&ap_ip.gw, 0, 0, 0, 0);
    IP4_ADDR(&ap_ip.netmask, 255, 255, 0, 0);
    sdk_wifi_set_ip_info(1, &ap_ip);

    struct sdk_softap_config ap_config = {
        .ssid = AP_SSID,
        .ssid_hidden = 0,
        .channel = 3,
        .ssid_len = strlen(AP_SSID),
        .authmode = AUTH_WPA_WPA2_PSK,
        .password = AP_PSK,
        .max_connection = 1,
        .beacon_interval = 100,
    };
    sdk_wifi_softap_set_config(&ap_config);

    ip_addr_t first_client_ip;
    IP4_ADDR(&first_client_ip, 192, 168, 17, 2);
    dhcpserver_start(&first_client_ip, 4);
}

void receive_config() {

    struct netconn *nc = netconn_new (NETCONN_TCP);
    if(!nc) {
      IERR printf("%s: Failed to allocate socket\n",__func__);
      return;
    }
    netconn_bind(nc, IP_ADDR_ANY, TELNET_PORT);
    netconn_listen(nc);

    struct netconn *client = NULL;
    err_t err = netconn_accept(nc, &client);

    if ( err != ERR_OK ) {
      if(client)
	netconn_delete(client);
        IERR printf("%s: Failed to accept socket\n",__func__);
        return;
    }

    ip_addr_t client_addr;
    uint16_t port_ignore;
    netconn_peer(client, &client_addr, &port_ignore);

    char buf[80];
    snprintf(buf, sizeof(buf), "Version %s\r\n",
	     IZI_VERSION);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "Uptime %d seconds\r\n",
	     xTaskGetTickCount()*portTICK_RATE_MS/1000);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "Free heap %d bytes\r\n", (int)xPortGetFreeHeapSize());
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "Your address is %d.%d.%d.%d\r\n",
             ip4_addr1(&client_addr), ip4_addr2(&client_addr),
             ip4_addr3(&client_addr), ip4_addr4(&client_addr));
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "I am %s\r\n",get_sub_topic());
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    struct sdk_station_config config;
    sdk_wifi_station_get_config(&config);
    snprintf(buf, sizeof(buf), "Wifi config:\r\nSSID:%s\r\nPswd:%s\r\n",config.ssid,config.password);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "\r\n");
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    struct netbuf *nbuf=NULL;
    int dest=0,d=0;
    struct sdk_station_config c;
    memset(&c,0,sizeof(struct sdk_station_config));
    memset(buf,0,sizeof(buf)); // reuse buf for temp code

    IDEB printf("%s: Waiting for AP info\n",__func__);
    // receive data until we are happy
    while((netconn_recv(client, &nbuf)) == ERR_OK) {
        do {
            char *data;
            uint16_t len;

            // obtain a pointer to the data in the fragment
            netbuf_data(nbuf, (void**)&data, &len);

IDEB printf("%s: data received: len %d\n",__func__,len);
if (len==24) continue;//TODO : might be a telnet header, not required for real usage
            // move data to where it belongs
            for (int i=0;i<len;i++) {
IDEB printf("%s: data received: %c\n",__func__,data[i]);
                if (data[i]=='\n') { dest++; d=0; continue;}
                else if (data[i]<32)  continue;
                else if (data[i]>127) continue;
                switch (dest) {
                    case 0: c.ssid[d++]    =data[i]; break;
                    case 1: c.password[d++]=data[i]; break;
                    case 2: buf[d++]       =data[i]; break;
                }
            }
        } while(netbuf_next(nbuf) >= 0);
        netbuf_delete(nbuf);

        if (dest==3) break;
    }

    IDEB printf("%s: AP info received: %s, %s\n",__func__,c.ssid,c.password);

    //netconn_close(conn);
    netconn_delete(client);

    // store temp code in file
    int fdw = open(TEMP_CODE_FILENAME, O_WRONLY|O_CREAT, 0);
    write(fdw, buf, strlen(buf));
    close(fdw);

    // set config, reboot
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_auto_connect(1);
    sdk_wifi_station_set_config(&c);

}

void tskapmode (void *pvParameters) {
    goto_ap_mode();
    receive_config();
    vTaskDelay(10000 / portTICK_RATE_MS);
    izi_system_restart(RESTART_WIFI_CONFIG);
}

void getconfig_ap_mode(void) {
    IDEB printf("%s: started\n", __func__);

    xTaskCreate(tskapmode, (signed char *)"tskapmode", 512, NULL, 2, NULL);
    vTaskDelay(portMAX_DELAY); // never coming back without a reboot 
}

void init_wifi() {
    // do we have a valid config ?
    // if yes, try it. if not go to AP mode
    // trying credentials
    // if invalid or connection unsuccesful, go to AP mode
    struct sdk_station_config *config;
    config = pvPortMalloc(sizeof(struct sdk_station_config));
    sdk_wifi_station_get_config(config);
    IDEB printf("Wifi config:\nSSID:%s\nPswd:%s\n",config->ssid,config->password);
    if ((config->ssid[0]==0) || (config->ssid[0]==0xff)) {
        ws2812_control_color(COLOR_INVALID_CONFIG);
        getconfig_ap_mode();
    } else {
        if (!wait_wifi_connection()) {
            ws2812_control_color(COLOR_LOST_CONFIG); // we had a config, it's lost
            getconfig_ap_mode();
        }
    }
    vPortFree(config);
}
