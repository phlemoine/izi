#include <FreeRTOS.h>
#include <queue.h>
#include <stdio.h>

#include "mqtt_izi.h"
#include "izi8266.h"

extern xQueueHandle publish_queue;

inline int mqtt_publish( char* buf) {
    if (xQueueSend(publish_queue, (void*) buf, 0) == pdTRUE)
        return 1;
    else {
        IERR printf("Publish queue overflow\n");
        return 0;
    }
}

