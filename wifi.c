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
#include "build_defs.h"

// program const
#define AP_SSID "IZI-3615"
#define AP_PSK "awesomeizi"
#define LISTEN_PORT 80

volatile uint8_t wifi_alive = 0;
static xQueueHandle msg_waitconfig_queue;


uint8_t get_wifi_alive() {
  return wifi_alive;
}
void set_wifi_alive(uint8_t status) {
  wifi_alive=status;
  printf("%s: wifi is %s\n",__func__,status?"alive":"dead");
}

int wait_wifi_connection(uint8_t* _status) {
    uint8_t status = 0;
    uint8_t retries = 60;
    static uint8_t blinker = 0;
    extern uint8_t silent_reboot;

    IDEB printf("%s: started -", __func__);
    IDEB print_mem_status("");

    IDEB printf("%s: Connecting to WiFi\n", __func__);
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_auto_connect(1);

    do {
        if (!silent_reboot) ws2812_control_color(blinker++%2?COLOR_CONNECTING_ON:COLOR_CONNECTING_OFF);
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
            if (!silent_reboot) ws2812_control_color(COLOR_CONNECTED);
            IDEB printf("WiFi: Connected\n");
            set_wifi_alive(1);
        }
    }

    // return error code if requested
    if (_status) *_status=status;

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
        /*
        .authmode = AUTH_OPEN,
        .password = "",
        */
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
    netconn_bind(nc, IP_ADDR_ANY, LISTEN_PORT);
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


    char buf[150];

    struct sdk_station_config config;
    sdk_wifi_station_get_config(&config);
    IDEB printf("SSID:%s\r\npwd:%s\r\n",config.ssid,config.password);

    struct netbuf *nbuf=NULL;
    int dest=0,d=0;
    char parse='X';
    struct sdk_station_config c;
    memset(&c,0,sizeof(struct sdk_station_config));
    char temp_code[10];
    memset(temp_code,0,sizeof(temp_code));

    IDEB printf("%s: Waiting for AP info\n",__func__);
    // receive data until we are happy
    while((netconn_recv(client, &nbuf)) == ERR_OK) {
        do {
            char *data;
            uint16_t len;

            // obtain a pointer to the data in the fragment
            netbuf_data(nbuf, (void**)&data, &len);

IDEB printf("%s: data received: len %d\n",__func__,len);
            // move data to where it belongs
            //  receiving a GET request with parameters as:
            //   s for SSID
            //   p for password
            //   c for temp code
            //
            //   parse GET request and identify parameter being read
            //   - starts with ? or &
            //   - param name is 1 char
            //   - should immediately follow ? or &
            //   - should be followed by =
            //   - value is any length until next &
            //
            //   parse: parse phase state
            //   - X: flag to ignore char until first param (found with '?')
            //   - P: parsing a param name
            //   - S: waiting for the = sign
            //   - V: parsing a value
            //   - D: Done
            for (int i=0;i<len;i++) {
IDEB printf("%c %c \n",data[i],parse);
                if (parse=='X' && data[i]!='?') { continue; }
                else if ((data[i] == '&') || (data[i] == '?')) { parse='P'; continue; }
                else if (parse=='P' && data[i] == 's') { dest=0; parse='S'; continue; }
                else if (parse=='P' && data[i] == 'p') { dest=1; parse='S'; continue; }
                else if (parse=='P' && data[i] == 'c') { dest=2; parse='S'; continue; }
                else if (data[i] == '=') { parse='V'; d=0; }
                else if (data[i] == ' ') { parse='D'; break; }
                else if (parse == 'V') {
                    switch (dest) {
                        case 0: c.ssid[d++]    =data[i]; break;
                        case 1: c.password[d++]=data[i]; break;
                        case 2: temp_code[d++] =data[i]; break;
                    }
                }
            }
        } while(netbuf_next(nbuf) >= 0);
        netbuf_delete(nbuf);

        if (parse=='D') break;
    }

    IDEB printf("<- end\n%s: AP info received: %s, %s\n",__func__,c.ssid,c.password);

    // store temp code in file
    int fdw = open(TEMP_CODE_FILENAME, O_WRONLY|O_CREAT, 0);
    write(fdw, temp_code, strlen(temp_code));
    close(fdw);

    // all good ?
    //  send a redirect... indeed, the config from html page cannot query over http...
    //  so the implementation is to have the brower querying over http as a form submit
    //  and the device to redictect to next page
#define URL "https://api.i2hcomm.com:8443/izi-web/redirfromdevice.jsp"
    char thing_id[20];
    strncpy(thing_id,get_sub_topic(),sizeof(thing_id));
    char *s=strchr(thing_id,'/');
    *s=0;
/*
 * version with HTTP redirect. not ideal, as connection drops, browser displays a connection lost page
 */
#define PAGE_HEADER  "<html><body style=\"background-color:#dcf5bd;\">"
#define MESSAGE_WAIT "<h2 style=\"font-size=4em;text-align:center;font-family:Verdana;background-color:#cdafd1;"\
                     "color:#000000;padding-top: 10px; padding-bottom: 10px; padding-left: 5px; padding-right: 5px;\""\
                     "Configuration in progress... Please hold on...</h2>"
#define HTML_END     "</body></html>"

    snprintf(buf, sizeof(buf), "HTTP/1.0 200 OK\r\n");
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "Refresh: 5; url=%s?c=%s&v=%c%c%c%c&thing=%s\r\n",
            URL,temp_code,
	        BUILD_HOUR_CH0, BUILD_HOUR_CH1, BUILD_MIN_CH0, BUILD_MIN_CH1,
            thing_id);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "Content-type: text/html\r\n");
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "Content-length: %d\r\n",
            strlen(PAGE_HEADER)+
            strlen(MESSAGE_WAIT)+
            strlen(HTML_END));
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "\r\n");
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), PAGE_HEADER);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), MESSAGE_WAIT);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), HTML_END);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

/*
    // unused:
    snprintf(buf, sizeof(buf), "{\"status\":\"OK\"},\r\n");
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "{\"version\":\"%s %c%c%c%c\"},\r\n",
	     IZI_VERSION, BUILD_HOUR_CH0, BUILD_HOUR_CH1, BUILD_MIN_CH0, BUILD_MIN_CH1);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "{\"uptime\",%d},\r\n",
	     xTaskGetTickCount()*portTICK_RATE_MS/1000);
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "{\"heap\":%d},\r\n", (int)xPortGetFreeHeapSize());
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
    snprintf(buf, sizeof(buf), "{\"address\":\"%d.%d.%d.%d\"},\r\n",
             ip4_addr1(&client_addr), ip4_addr2(&client_addr),
             ip4_addr3(&client_addr), ip4_addr4(&client_addr));
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);

    snprintf(buf, sizeof(buf), "{\"serial\":\"%s\"},\r\n",get_sub_topic());
    netconn_write(client, buf, strlen(buf), NETCONN_COPY);
*/

    netconn_close(client);
    vTaskDelay(1000 / portTICK_RATE_MS);
    netconn_delete(client);

    // set config, reboot
    sdk_wifi_set_opmode (STATION_MODE);
    sdk_wifi_station_set_auto_connect(1);
    sdk_wifi_station_set_config(&c);

}

void frc1_interrupt_handler(void)
{
    static int i=0;
    if (i++<=2*60*10)  return; // 2 minutes of 60 seconds. not sure why x10 needed
    xQueueSendFromISR(msg_waitconfig_queue, "P", 0);
}

void arm_timer() {
    /* stop timer and mask interrupts as a precaution */
    timer_set_interrupts(FRC1, false);
    timer_set_run(FRC1, false);

    /* set up ISRs */
    _xt_isr_attach(INUM_TIMER_FRC1, frc1_interrupt_handler);

    /* configure timer frequencies */
    timer_set_frequency(FRC1, 2*60*1000*1000); // miicro seconds

    /* unmask interrupts and start timers */
    timer_set_interrupts(FRC1, true);
    timer_set_run(FRC1, true);
}

void tskapmode (void *pvParameters) {
    // pvParameters contains error code that trigger this call TBCoded
    goto_ap_mode();

    receive_config();
    vTaskDelay(1000 / portTICK_RATE_MS);
    izi_system_restart(RESTART_WIFI_CONFIG);
}

void getconfig_ap_mode(uint8_t status) {
    IDEB printf("%s: started\n", __func__);

    xTaskCreate(tskapmode, (signed char *)"tskapmode", 512, &status, 2, NULL); // it's ok to pass status even if it is a stack var
                                                                               // since the function never returns - see below

    // if config is valid, start timer for X mins to wait for config then restart if nothing received
    if (1==1) {
    //    xTaskCreate(tskwaitcfg, (signed char *)"tskwaitcfg", 512, NULL, 2, NULL);
        // msg queue for timer
        msg_waitconfig_queue = xQueueCreate(WAITCFG_MSG_QUEUE, sizeof(char)*MAX_WAITCFG_MSG);

        // start timer
        arm_timer();

        // wait for message ...
        char sz_command[MAX_WAITCFG_MSG+1];
        xQueueReceive(msg_waitconfig_queue, sz_command, portMAX_DELAY);

        // ... and reboot
        IDEB printf("%s bingo, no config in allocated time, reboot",__func__);
        izi_system_restart(RESTART_WIFI_CONFIG);
    }

    vTaskDelay(portMAX_DELAY); // never coming back without a reboot
}

void init_wifi() {
    // do we have a valid config ?
    // if yes, try it. if not go to AP mode
    // trying credentials
    // if invalid or connection unsuccesful, go to AP mode
    uint8_t status=-1;
    struct sdk_station_config *config;
    config = pvPortMalloc(sizeof(struct sdk_station_config));
    sdk_wifi_station_get_config(config);
    IDEB printf("Wifi config:\nSSID:%s\nPswd:%s\n",config->ssid,config->password);
    if ((config->ssid[0]==0) || (config->ssid[0]==0xff)) {
        ws2812_control_color(COLOR_INVALID_CONFIG);
        getconfig_ap_mode(status);
    } else {
        if (!wait_wifi_connection(&status)) {
            ws2812_control_color(COLOR_LOST_CONFIG); // we had a config, it's lost
            getconfig_ap_mode(status);
        }
    }
    vPortFree(config);
}
