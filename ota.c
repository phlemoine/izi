#define LWIP_POSIX_SOCKETS_IO_NAMES         0
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include <espressif/esp_system.h>

#include "fcntl.h"
#include "unistd.h"

#include <stdio.h>

#include "mbedtls/sha256.h"
#include "rboot-api.h"

#include "izi8266.h"
#include "file.h"
#include "ota.h"
#include "ws2812_i2s.h"


#define FOTA_BUFFER_SIZE       1024
//#pragma message SECTOR_SIZE <-- used in this code

// use this as relative to base and substract the 0x2000 offset where code starts
#define MAX_ADDRESS 0xf7000 // f7 is certificate location, f8: looks like some data are at this address
#define MAX_IMAGE_SIZE_TOTAL         0x100000 // that is 1MB
#define MAX_IMAGE_SIZE               (MAX_ADDRESS-0x2000)

extern uint8_t shutdown;

// copy preloaded file to unused slot
int copy_firmware(char* filename, size_t base_addr) {
    int fdr,read_bytes,i,offset=0;
    uint32_t* data=NULL;

    IDEB printf("%s: Started\n",__func__);

    // pre-conditions
    if (!file_exists(filename)) {
        IERR printf("%s: no FOTA file to copy\n",__func__);
        return 0;
    }

    // erase
    IDEB printf("Erasing...\n");
    for (i=0;i<(MAX_IMAGE_SIZE)/SECTOR_SIZE;i++) {
        sdk_spi_flash_erase_sector((base_addr+i*SECTOR_SIZE) / SECTOR_SIZE);
        taskYIELD();
    }

    // open file
    fdr = open(filename, O_RDONLY);
    IDEB2 printf("fdr=%d\n",fdr);
    if (fdr<0) {
        IERR printf("Error opening file : %d\n",fdr);
        return fdr;
    }

    // init vars
    data=IZI_MALLOC(FOTA_BUFFER_SIZE);
    if (!data) {
        IERR printf("no memory for that\n"); close(fdr); return 0;}
/* sdk_spi_flash_write requires a word aligned buffer
 * so if the allocation is unaligned then we are in trouble
 */
    if ((uint32_t)data%4) {
        IERR printf("oops not gonna work TODO\n"); IZI_FREE(data); close(fdr); return 0;}

    // read file and write to flash
    IDEB printf("Writing...\n");
    for(;;) {
        read_bytes = read(fdr, data, FOTA_BUFFER_SIZE);
        if (read_bytes<=0) {
            IERR printf("Error: read bytes=%d\n",read_bytes);
            break; }
        sdk_spi_flash_write(base_addr+offset, data, read_bytes);
        offset+=read_bytes;
        if (is_eof(fdr)) break;
        taskYIELD();
    }

    // tear down
    close(fdr);
    IZI_FREE(data);
    IDEB printf("%s: exit\n",__func__);
    return 1;
}

void print_rboot_conf() {
    rboot_config conf = rboot_get_config();
    IDEB {
    printf("Currently running on slot %d/%d\n", conf.current_rom, conf.count);
    printf("Image addresses in flash:\n");
    for(int i = 0; i <conf.count; i++) {
        printf("%s%d: address 0x%08x\n", i==conf.current_rom?"->":"  ",i,conf.roms[i]);
    }}
}

static void swap_slot() {
    rboot_config conf = rboot_get_config();
    vPortEnterCritical();
    if (!rboot_set_current_rom(conf.current_rom==1?0:1)) {
        vPortExitCritical();
        IERR printf("OTA failed to set new rboot slot\n");
    } else {
        izi_system_restart(RESTART_OK_OTA_SWAP_SLOT);
    }
}

static int verification(size_t base_addr) {
    IDEB printf("Calculating SHA256 [%08x]\n",base_addr);

    uint32_t length;
    bool valid = rboot_verify_image(base_addr, &length, NULL);
    static mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    valid = valid &&
             rboot_digest_image(base_addr,
                                length,
                                (rboot_digest_update_fn)mbedtls_sha256_update,
                                &ctx);
    static uint8_t hash_result[32];
    mbedtls_sha256_finish(&ctx, hash_result);
    mbedtls_sha256_free(&ctx);

    if(!valid)
    {
        IERR printf("Not valid after all :(\n");
        return 0;
    }
    return 1;
}

static void tskfota(void* pvParameters) { // pvParameters must be freed up by rx
    rboot_config conf = rboot_get_config();
    int slot=conf.current_rom==1?0:1;
    uint8_t fw_copy=1;

    IDEB printf("%s: Started",__func__);
    IDEB print_mem_status("");

    if (pvParameters) {
        IDEB printf("%s: copy %s to slot %d [%08x]\n",__func__, (char*)pvParameters,
                                                      slot,conf.roms[slot]);
        if (copy_firmware(pvParameters,conf.roms[slot]))
            delete_file(pvParameters);
        else
            fw_copy=0;
    }
    if (fw_copy && verification(conf.roms[slot]))
        swap_slot();
    ws2812_control_color(COLOR_FOTAFAILED);
    IERR printf("oops we may be running empty... restarting...\n");
    izi_system_restart(ERROR_OTA_FAILED);

    vTaskDelete(NULL);
}

void tskfotalauncher(char* filename) {
    char *f=NULL;
    // signal that other hungry guy we need his memory
    // it will take 100 ms for the task to read this...
    // worse case, if wifi dropped, it will take up to 20 sec :-(
    shutdown=1;

    if (filename) {
        f=IZI_MALLOC(FILE_NAME_SIZE);
        memcpy(f,filename,FILE_NAME_SIZE);
    }
    xTaskCreate(&tskfota, (signed char*)"tskfota", 300, f, PRIO_FOTA, NULL);
}

void fota_all_in_one(int mode, char* filename) {

    // ws2812_control_color(COLOR_FOTA_IN_PROCESS);
    IDEB print_rboot_conf();
    if (mode==FOTA_FILE) {
        format_fs();
        request_download_cb(filename,tskfotalauncher);
    } else {
        tskfotalauncher(NULL);
        //vTaskDelay(2000 / portTICK_RATE_MS);
    }
}
