#define NO_CRITICAL_MSG 0
#define CRITICAL_MSG    1

int postfor_publish( char* buf, uint8_t critical);
void init_mqtt();
void tskmqttinit(void *pvParameters);
void tskmqttloop(void *pvParameters);



