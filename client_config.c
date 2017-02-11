#include "client_config.h"

typedef struct {
    char MQTT_SUB_TOPIC[21]; // thing_id + /control, id is 7digits, 5+7+1+7 = 20
    char MQTT_PUB_TOPIC[20]; // thing_id + /status,                 5+7+1+6 = 19
    char server_path[21];    // thing_id + x/.../x/x/x/             5+7*2   = 19
    char client_cert[1300];
    char client_key [1800];
    char host_addr[50];
    char padding[2];
} mqtt_conf_t;

_Static_assert(sizeof(mqtt_conf_t)%4 == 0,"mqtt_conf_t must be aligned to 4 bytes");


static mqtt_conf_t* get_conf() {
  return (mqtt_conf_t*)0x402f7000;
}

char* get_sub_topic()   {return get_conf()->MQTT_SUB_TOPIC;}
char* get_pub_topic()   {return get_conf()->MQTT_PUB_TOPIC;}
char* get_path_name()   {return get_conf()->server_path;}
char* get_host_addr()   {return get_conf()->host_addr;}
char* get_client_cert() {return get_conf()->client_cert;}
char* get_client_key()  {return get_conf()->client_key;}
