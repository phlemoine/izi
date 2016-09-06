/*
 */
#ifndef __H_IZI8266_H
#define __H_IZI8266_H

#define IDEB 
#define IDEB2 if(0)
#define IERR

#define FILE_NAME_SIZE 9
bool request_download(char* filename);

#define PRIO_PLAYER 1
#define PRIO_MQTT    2 // cannot be lower priority or it causes timer stop failures
#define PRIO_GETHTTP 3
#define PRIO_DOWNLOAD 3
#define PRIO_WIFI  5
#define PRIO_BEAT  4
#define PRIO_OTHER 6

//helpers
inline void print_mem_status(const char* s){
    uint32_t free_heap = xPortGetFreeHeapSize();
    uint32_t free_stack = uxTaskGetStackHighWaterMark(NULL);
    IDEB if (s && *s) printf("%s:",s);
    IDEB printf(" free heap %u, free stack %u\n", free_heap, free_stack * 4);
}

#endif
