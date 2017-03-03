PROGRAM=izi8266
EXTRA_COMPONENTS = extras/i2s_dma \
                   extras/paho_mqtt_c \
                   extras/mbedtls \
                   extras/ws2812_i2s \
                   extras/dhcpserver \
                   extras/rboot-ota \
                   extras/spiffs
FLASH_SIZE = 32

# spiffs configuration
SPIFFS_BASE_ADDR = 0x100000
SPIFFS_SIZE = 0x100000
#SPIFFS_LOG_PAGE_SIZE
SPIFFS_LOG_BLOCK_SIZE = 4096

all:
	$(shell touch build_defs.h)

include ../esp-open-rtos/common.mk
 
$(eval $(call make_spiffs_image,files))

