/*
 */
#ifndef __H_IZI8266_H
#define __H_IZI8266_H

#define IDEB 
#define IDEB2 if(0)
#define IERR
//#define DEBUG_FILE_SYSTEM_SLOW
//
#define debug0(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);
#define debug1(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);
#define debugE(fmt, ...) printf("%s" fmt "\n", __func__, ## __VA_ARGS__);

#define FILE_NAME_SIZE 9

#define PRIO_PLAYER  1 // accesses sema_i2s_pins
#define PRIO_MQTT    2 // cannot be lower priority or it causes timer stop failures
#define PRIO_WS2812  3 // accesses sema_i2s_pins
#define PRIO_BEAT    4
#define PRIO_DOWNLOAD 5
#define PRIO_WIFI  5
#define PRIO_WALDO 6   // accesses sema_i2s_pins
#define PRIO_TEST  6
#define PRIO_LAUNCHER 6

//helpers
void print_mem_status(const char* s);

#endif
