/*
 */
#ifndef __H_IZI8266_H
#define __H_IZI8266_H

#define IZI_VERSION "1.0"

#define IDEB
#define IDEB2 if(0)
#define IERR
//debug stuff
//#define DEBUG_FILE_SYSTEM_SLOW
//#define DEBUG_AUDIO
//#define DEBUG_NO_START_MQTT

#define debug0(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);
#define debug1(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);
#define debugE(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);

// status colors
#define COLOR_LOST_CONFIG     "o"
#define COLOR_INVALID_CONFIG  "b"
#define COLOR_CONNECTING_ON   "y"
#define COLOR_CONNECTING_OFF  "Y"
#define COLOR_CONNECTED       "Y"
#define COLOR_FOTA_IN_PROCESS "y"
#define COLOR_FOTAFAILED      "p"

// memory allocation related defines
#define FILE_NAME_SIZE 9
#define MQTT_BUF_SIZE 75              // MQTT API requires we provide the buffers
#define PUB_QUEUE_SIZE 8              // queue of PUB_MSG_MAX_SIZE
#define PUB_MSG_MAX_SIZE 30
#define AUDIO_PLAYBACK_QUEUE_SIZE 5   // queue of FILE_NAME_SIZE
#define FILE_DOWNLOAD_QUEUE_SIZE  5   // queue of FILE_NAME_SIZE + pointer
#define SOCKET_RECV_BUF_SIZE 1460     // buffer for reading socket/writing files
#define WALDO_MSG_QUEUE 10            // queue of MAX_WALDO_CALL_MSG
#define MAX_WALDO_CALL_MSG 30
#define MAX_RX_BUF MAX_WALDO_CALL_MSG // UART receive buffer
#define HTTTP_REQ_BUF_SIZE 200
#define WAITCFG_MSG_QUEUE 1
#define MAX_WAITCFG_MSG 1

// task priorities
#define PRIO_PLAYER  1 // accesses sema_i2s_pins
#define PRIO_MQTT    2 // cannot be lower priority or it causes timer stop failures
#define PRIO_FOTA    2
#define PRIO_WS2812  3 // accesses sema_i2s_pins
#define PRIO_BEAT    4
#define PRIO_DOWNLOAD 5
#define PRIO_WIFI  5
#define PRIO_WALDO 6   // accesses sema_i2s_pins
#define PRIO_TEST  6
#define PRIO_LAUNCHER 6

// stack sizes
// min seen...
//   audio : 32
//   tsklauncher : overflow on march 8 with 206. bumping up to 216
//   download : 96 (add an overflow during OTA with 250?)
//   init : overflow at 1536 in march'17 raising up to 1700
//   loop : 56. overflow on Oct4'17. adding 10 w
//   waldo : overflows on thing6 in march'17 ... was 44. raising up by 25 words
//   ws2812 : 28
#define STACK_AUDIO    220
#define STACK_LAUNCHER 216
#define STACK_DOWNLOAD 320
#define STACK_MQTTINIT 1700
#define STACK_MQTTLOOP 300
#define STACK_WALDO    200
#define STACK_WS2812   144

// program const
#define WEB_PORT "80"
#define TEST_FILE_NAME    "test.txt" // <-- update next line too
#define TEST_FILE_NAME_LEN 8 //  <-- update me if you update above
#define TEMP_CODE_FILENAME "tmpcode.txt"
#define REBOOT_CODE_FILENAME "rstrtrsn.txt"

//helpers
void print_mem_status(const char* s);
void report_fs();

typedef enum RESTART_REASON {
    ERROR_UNUSED=0,
    ERROR_TEST_RESTART,
    ERROR_TSK_CREATE,
    ERROR_DIDNT_CONNECT,
    ERROR_SSL_RESET,
    ERROR_MQTT_CONN_DROPPED,
    ERROR_82_MQTT_CONNECT,
    RESTART_OK_OTA_SWAP_SLOT,
    ERROR_OTA_FAILED,
    RESTART_WIFI_CONFIG
} RESTART_REASON_t;
void izi_system_restart(RESTART_REASON_t);

#if 1
#define IZI_MALLOC pvPortMalloc
#define IZI_FREE   vPortFree
#else
#define IZI_MALLOC malloc
#define IZI_FREE   free
#include <malloc.h>
#endif

// messages
// 123456789012345678901234567890|1
// {"hello","123456"}            | <-- code can be empty
// {"playback":"ok","f":"1234"}  |
// {"playback":"fail","f":"1234"}|
// {"fs":"99","t":"12345678"}    |
// {"h":"12345","t":"12345678"}  |
// {"ver":"1.0 20170223 0705"}   | <-- strip seconds out and reformat date
// {"found_waldo":"X"}           | <-- obsolete
// {"reboot_self":0}             |
// {"reboot_wdt":0}              |
// {"download_fail":-12345}      |
// {"format_fs":"ok"}            |
// {"waldo":{"f":"X","d":RR}}    |
// {"waldo":{"status":"timeout"}}|
//
#define MSG_HELLO          "{\"hello\":\"xxxxxx\"}"              // 6 digits code can be empty
#define MSG_PLAYBACK_OK    "{\"playback\":\"ok\",\"f\":\"Xwav\"}"
#define MSG_PLAYBACK_ERROR "{\"playback\":\"fail\",\"f\":\"Xwav\"}"
#define MSG_STATUS_VERSION "{\"ver\":\"1.0 20170223 0705\"}"     // strip seconds out and reformat date
#define MSG_STATUS_FS      "{\"fs\":\"%02u\",\"t\":\"%u\"}"
#define MSG_STATUS_MEM     "{\"h\":\"%u\",\"t\":\"%u\"}"
#define MSG_RESTART_REASON "{\"reboot_self\":0}"
#define MSG_RESTART_REASN2 "{\"reboot_wdt\":0}"
#define MSG_DOWNLOAD_FAIL  "{\"download_fail\":%d}"
#define MSG_FORMAT_OK      "{\"format_fs\":\"ok\"}"
#define MSG_STATUS_WALDO   "{\"waldo\":{\"f\":\"X\",\"d\":99}}"
#define MSG_TIMEOUTWALDO   "{\"waldo\":{\"status\":\"timeout\"}}"


#endif
