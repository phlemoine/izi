
typedef enum {
    WS2812_RAINBOW, 
    WS2812_RED, WS2812_GREEN, WS2812_BLUE,
    WS2812_YELLOW, WS2812_PURPLE, WS2812_TURQUOISE,
    WS2812_WHITE, WS2812_OFF
} ws2812_commands_t ;
void ws2812_init(void);
bool ws2812_control(ws2812_commands_t );
bool ws2812_control_rgb(char*);

