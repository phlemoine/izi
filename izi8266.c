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
#include "build_defs.h"


// program const
#define TADA_FILE_NAME "hllo.wav"
#define NO_TADA_FILE_NAME "xxxx.wav"





extern uint8_t ssl_reset;
extern uint8_t mqtt_connected;
extern uint8_t use2channels;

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

void report_fs() {
    char msg[PUB_MSG_MAX_SIZE];
/*  snprintf(msg, sizeof(msg), "V%sT%u:H%u:FS%02u",
        IZI_VERSION,
        xTaskGetTickCount(), xPortGetFreeHeapSize(),
        get_fs_usage());
*/
    snprintf(msg, sizeof(msg), MSG_STATUS_FS, // "{"fs":"%02u","t":"%u"}"
        get_fs_usage(), xTaskGetTickCount() );
    postfor_publish(msg,NO_CRITICAL_MSG);
}

void report_mem() {
    char msg[PUB_MSG_MAX_SIZE];

    snprintf(msg, sizeof(msg), MSG_STATUS_MEM, // "{"h":"%u","t":"%u"}"
        xPortGetFreeHeapSize(), xTaskGetTickCount() );
    postfor_publish(msg,NO_CRITICAL_MSG);
}

void hello() {
    char msg[PUB_MSG_MAX_SIZE]=MSG_HELLO; //"{\"hello\":\"xxxxxx\"}"              // 6 digits code can be empty
    int fdr;
    char *c;

    // say hello. add code if present
    if (file_exists(TEMP_CODE_FILENAME)) {
        fdr=open(TEMP_CODE_FILENAME,O_RDONLY);
        c = strchr(msg, ':');
        read (fdr, c+2, 6);
        close(fdr);
    }
    postfor_publish(msg,CRITICAL_MSG);

    // did we restart? send code
    if (file_exists(REBOOT_CODE_FILENAME)) {
        memset(msg,0,sizeof(msg));
        fdr=open(REBOOT_CODE_FILENAME,O_RDONLY);
        read (fdr, msg, PUB_MSG_MAX_SIZE);
        close(fdr);
        if (!*msg) // empty string
            strncpy(msg,MSG_RESTART_REASON,PUB_MSG_MAX_SIZE); // MSG_RESTART_REASON "{\"reboot_self\":0}" => unknown reason
        postfor_publish(msg,CRITICAL_MSG);
        delete_file(REBOOT_CODE_FILENAME);

    } else {
        // read restart reason
        /* enum sdk_rst_reason {
            DEFAULT_RST	  = 0,
            WDT_RST	      = 1,
            EXCEPTION_RST = 2,
            SOFT_RST      = 3
        };*/
        struct sdk_rst_info* rst_info=NULL;
        rst_info = sdk_system_get_rst_info();
        IDEB printf("Restart reason: %d\r\n",rst_info->reason);
        // format reboot code in json string
        strncpy(msg,MSG_RESTART_REASN2,PUB_MSG_MAX_SIZE); // MSG_RESTART_REASN2 "{\"reboot_wdt\":0}"
        c=strchr(msg,':')+1;
        *c=rst_info->reason+0x30;
        postfor_publish(msg,CRITICAL_MSG);
    }

    // send build version
//    snprintf(msg, sizeof(msg), "bTime:%s %s",__DATE__,__TIME__);
    strncpy(msg, MSG_STATUS_VERSION, sizeof(msg) ); // "{"ver":"1.0 20170223 0705"}"
    c = strchr(msg,':')+2;
    strcpy(c+=4, IZI_VERSION);
    *c++ = BUILD_YEAR_CH0;
    *c++ = BUILD_YEAR_CH1;
    *c++ = BUILD_YEAR_CH2;
    *c++ = BUILD_YEAR_CH3;
    *c++ = BUILD_MONTH_CH0;
    *c++ = BUILD_MONTH_CH1;
    *c++ = BUILD_DAY_CH0;
    *c++ = BUILD_DAY_CH1;
     c++;
    *c++ = BUILD_HOUR_CH0;
    *c++ = BUILD_HOUR_CH1;
    *c++ = BUILD_MIN_CH0;
    *c++ = BUILD_MIN_CH1;

    postfor_publish(msg,CRITICAL_MSG);

    // post reset reason
    extern uint8_t sdk_rtc_get_reset_reason(void);
    uint8_t reason=sdk_rtc_get_reset_reason();
    snprintf(msg,sizeof(msg),"{\"reboot_reason\":%d}",reason);
    postfor_publish(msg,CRITICAL_MSG);
}

volatile uint8_t silent_reboot=0;  // global var
static void set_silent_reboot() {
    // silent reboot ?
    // get reboot code
    // do we have a file?
    if (file_exists(REBOOT_CODE_FILENAME))
        silent_reboot=1;
    else {
        // read bootloader restart reason
        extern uint8_t sdk_rtc_get_reset_reason(void);
        uint8_t reason=sdk_rtc_get_reset_reason();
        if (reason != 2) silent_reboot=1;
        else {
            // read restart reason
            /* enum sdk_rst_reason {
                DEFAULT_RST	  = 0,
                WDT_RST	      = 1,
                EXCEPTION_RST = 2,
                SOFT_RST      = 3
            };*/
            struct sdk_rst_info* rst_info=NULL;
            rst_info = sdk_system_get_rst_info();
            if (rst_info->reason==0) silent_reboot=0; else silent_reboot=1;
        }
    }
}

static void play_tada() {
    // play tada if not silently rebooting
    if (!silent_reboot)
        request_playback(TADA_FILE_NAME);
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

    } else if (!strncmp(message->payload, "play:", 5)) {
        ((char*)message->payload)[13]=0;
        printf("Play %s\n",(char*)message->payload+5);
        request_playback(message->payload+5);
    } else if (!strncmp(message->payload, "file:dwlf", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        request_download(message->payload+9);
    } else if (!strncmp(message->payload, "file:delf", 9)) {
        *((char*)message->payload+message->payloadlen)=0;
        delete_file(message->payload+9);
    } else if (!strncmp(message->payload, "led:rgb", 7)) {
        ws2812_control_rgb(message->payload+7);
    } else if (!strncmp(message->payload, "led:col", 7)) {
        ws2812_control_color(message->payload+7);
    } else if (!strncmp(message->payload, "waldo:", 6)) {
        *((char*)message->payload+message->payloadlen)=0;
        call_waldo(message->payload+6);
    } else if (!strncmp(message->payload, "file:form", 9)) {
        format_fs();
        postfor_publish(MSG_FORMAT_OK,CRITICAL_MSG);
    } else if (!strncmp(message->payload, "rept:fs",  7)) {
        report_fs();
    } else if (!strncmp(message->payload, "rept:mem", 8)) {
        report_mem();

//test and maintenance commands
    } else if (!strncmp(message->payload, "test:file", 9)) {
        if (xTaskCreate(&test_file_task, (signed char *)"test_file_task", 150, NULL, PRIO_TEST, NULL)
            !=pdPASS) printf("Error in creating task");
    } else if (!strncmp(message->payload, "test:take", 9)) {
        init_hardware(IZI_AUDIO); //for test, huh? audio init does nothing but take sema
    } else if (!strncmp(message->payload, "test:give", 9)) {
        hardware_release();   //for test, huh?
    } else if (!strncmp(message->payload, "syst:rstw", 9)) {
        reset_waldo();
    } else if (!strncmp(message->payload, "test:prgw", 9)) {
        init_hardware(IZI_PROGWALDO);
    } else if (!strncmp(message->payload, "syst:rsti", 9)) {
        izi_system_restart(ERROR_TEST_RESTART);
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
    } else if (!strncmp(message->payload, "syst:clrw", 9)) {
        struct sdk_station_config* c;
        c=IZI_MALLOC(sizeof(struct sdk_station_config));
        memset(c,0,sizeof(struct sdk_station_config));
        sdk_wifi_station_set_config(c);
        IZI_FREE(c);
    } else if (!strncmp(message->payload, "fota:slot", 9)) {
        fota_all_in_one(FOTA_SWAP, NULL);
    } else if (!strncmp(message->payload, "fota:", 5)) {
        *((char*)message->payload+message->payloadlen)=0;
        fota_all_in_one(FOTA_FILE, message->payload+5);
    } else if (!strncmp(message->payload, "test:2chn", 9)) {
        use2channels=1;
    } else if (!strncmp(message->payload, "test:g0w0", 9)) { // gpio 0 waldo set to 0
        gpio_control(13,0);
    } else if (!strncmp(message->payload, "test:g0w1", 9)) { // gpio 0 waldo set to 1
        gpio_control(13,1);
    } else if (!strncmp(message->payload, "test:g15w0", 10)) { // gpio 15 waldo set to 0
        gpio_control(3,0);
    } else if (!strncmp(message->payload, "test:g15w1", 10)) { // gpio 15 waldo set to 1
        gpio_control(3,1);
    } else if (!strncmp(message->payload, "test:rstw0", 10)) { // gpio 14 izi = reset Waldo set to 0
        gpio_control(14,0);
    } else if (!strncmp(message->payload, "test:rstw1", 10)) { // gpio 14 izi = reset Waldo set to 1
        gpio_control(14,1);
    }

// huh, what?
    else {
        postfor_publish("unknown command",CRITICAL_MSG);
        e=1;
        IERR printf("Error: unknown command\n");
    }
    if (!e) IDEB printf("success: command executed\n");
}


void tsklauncher(void *pvParameters) {
    int w=9000;

    IDEB printf("%s: started -",__func__);
    IDEB print_mem_status("");

// launch audio and wait for completion
    play_tada();

// init wifi
    init_wifi();
// wait for wifi to connect and exit
    vTaskDelay(6000 / portTICK_RATE_MS);
// init mqtt
#ifndef DEBUG_NO_START_MQTT
    if (xTaskCreate(&tskmqttinit, (int8_t *) "tskmqttinit", STACK_MQTTINIT, NULL, PRIO_MQTT, NULL)
       !=pdPASS) { IERR printf("Error in creating init task\n"); izi_system_restart(ERROR_TSK_CREATE); }
// wait for mqtt to be initialized and exit
    do {
        vTaskDelay(w / portTICK_RATE_MS);
        if (!mqtt_connected)
            w=w/2; //9000 - 4500 - 2250 - 1125 - 56
    } while (!mqtt_connected && w>1000);
    if (!mqtt_connected) { IERR printf("MQTT didnt connect in 13secs"); izi_system_restart(ERROR_DIDNT_CONNECT); }

    if (xTaskCreate(&tskmqttloop, (signed char *)"tskmqttloop", STACK_MQTTLOOP, NULL, PRIO_MQTT, NULL)
       !=pdPASS) { IERR printf("Error in creating loop task\n"); izi_system_restart(ERROR_TSK_CREATE); }
#endif

    init_waldo();

    // monitor our baby
    int tick=1;
#define TICK_RATE_SECOND 5
#define TICK_5_SECONDS  (    5/TICK_RATE_SECOND)
#define TICK_1_MINUTE   ( 1*60/TICK_RATE_SECOND)
#define TICK_10_MINUTES (10*60/TICK_RATE_SECOND)
#define TICK_60_MINUTES (60*60/TICK_RATE_SECOND)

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
            //report_fs();
            report_mem();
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
                izi_system_restart(ERROR_SSL_RESET);
#ifdef DEBUG_AUDIO
//request_playback(TADA_FILE_NAME);
//ws2812_control_color(tick%2?"o":"d");
#endif
        }

        if (!(tick%TICK_1_MINUTE)) {
            IDEB print_mem_status(__func__);
#ifdef DEBUG_AUDIO
//extern int dma_isr_counter;
//printf ("ws2812 dma counter: %d\n",dma_isr_counter);
#endif
        }
/*
        if (!(tick%TICK_1_MINUTE)) {
        //if (!(tick%TICK_10_MINUTES)) {
#pragma message "change back to 10 or 60 minutes"
            IDEB print_fs_info(__func__);
            report_fs();
        }
*/

        if (!(tick%TICK_60_MINUTES)) {
            report_mem();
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
    IDEB printf("SDK version: %s\n", sdk_system_get_sdk_version() );
    IDEB print_mem_status(__func__);
    IDEB print_rboot_conf();

// data init
    init_hardware(IZI_STARTUP);
    init_filesystem();
    set_silent_reboot();
    init_mqtt();
    init_audio();
    init_download();
    init_ws2812();

    IDEB print_mem_status(__func__);

// init tasks
    xTaskCreate(&tsklauncher, (signed char *)"tsklauncher", STACK_LAUNCHER, NULL, PRIO_LAUNCHER, NULL);
}

void izi_system_restart(RESTART_REASON_t code){
    char msg[PUB_MSG_MAX_SIZE]=MSG_RESTART_REASON;

    // store restart code in file
    char *c=strchr(msg,':')+1;
    *c=code+0x30;
    int fdw = open(REBOOT_CODE_FILENAME, O_WRONLY|O_CREAT, 0);
    write(fdw, msg, strlen(msg));
    close(fdw);

    vTaskDelay(500 / portTICK_RATE_MS);
    sdk_system_restart();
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
