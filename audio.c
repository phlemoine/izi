/*
 */

#define LWIP_POSIX_SOCKETS_IO_NAMES         0

#define REUSE_DMA_BUF 1

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include <queue.h>

#include <espressif/esp_system.h>

#include "fcntl.h"
#include "unistd.h"

#include <stdio.h>
#include "i2s_dma/i2s_dma.h"

#include "audio.h"
#include "izi8266.h"
#include "file.h"
#include "hardware.h"
#include "mqtt_izi.h"

#define DMA_BUFFER_SIZE        1024// 2048
#define MAX_DMA_QUEUE_SIZE          16//8
#define MIN_DMA_QUEUE_SIZE         6// 3

static xQueueHandle playback_queue;

// Circular list of descriptors
static dma_descriptor_t dma_block_list[MAX_DMA_QUEUE_SIZE];

// Queue of empty DMA blocks
static xQueueHandle dma_queue;

// When samples are not sent fast enough underrun condition occurs
volatile uint32_t underrun_counter = 0;

#if !REUSE_DMA_BUF
uint8_t file_buf[DMA_BUFFER_SIZE/2];
#endif
volatile uint8_t use2channels=0;

#define AUDIO_PB_OK    1
#define AUDIO_PB_ERROR 0

//audio wav player
/**
 * Create a circular list of DMA descriptors
 */
void clear_descriptors_list()
{
    for (int i = 0; i < MAX_DMA_QUEUE_SIZE; i++)
    {
        if (dma_block_list[i].buf_ptr) IZI_FREE(dma_block_list[i].buf_ptr);
        dma_block_list[i].buf_ptr=NULL;
    }
}

static inline bool init_descriptors_list()
{
    IDEB print_mem_status(__func__);

    int max=MAX_DMA_QUEUE_SIZE;
    for (int i = 0; i < max; i++) {
        dma_block_list[i].owner = 1;
        dma_block_list[i].eof = 1;
        dma_block_list[i].sub_sof = 0;
        dma_block_list[i].unused = 0;
        dma_block_list[i].datalen = DMA_BUFFER_SIZE;
        dma_block_list[i].blocksize = DMA_BUFFER_SIZE;
        dma_block_list[i].next_link_ptr = &dma_block_list[i+1];
        dma_block_list[i].buf_ptr = IZI_MALLOC(DMA_BUFFER_SIZE);
        if (dma_block_list[i].buf_ptr == NULL) {
            if (i<MIN_DMA_QUEUE_SIZE) {
              IERR printf("%s: alloc failed: allocated %d, min is %d \n",__func__,i,MIN_DMA_QUEUE_SIZE);
              clear_descriptors_list();
              return false; 
            } else {
              max=i;
              break;
            }
        } else {
            IDEB2 printf("%s: alloc ok: %d - %x",__func__,i,(int)dma_block_list[i].buf_ptr);
            IDEB2 print_mem_status("");
        }
        memset(dma_block_list[i].buf_ptr, 0x01, DMA_BUFFER_SIZE);
    }
    IDEB printf("%s: alloc ok %d DMA blocks -",__func__,max);
    IDEB print_mem_status(NULL);
    dma_block_list[max-1].next_link_ptr = &dma_block_list[0];

    // The queue depth is one smaller than the amount of buffers we have,
    // because there's always a buffer that is being used by the DMA subsystem
    // *right now* and we don't want to be able to write to that simultaneously
    dma_queue = xQueueCreate(max- 1, sizeof(uint8_t*));
    if (!dma_queue) return false;

    return true;
}

// DMA interrupt handler. It is called each time a DMA block is finished processing.
static void dma_isr_handler(void)
{
    portBASE_TYPE task_awoken = pdFALSE;

    if (i2s_dma_is_eof_interrupt()) {
        dma_descriptor_t *descr = i2s_dma_get_eof_descriptor();

        if (xQueueIsQueueFullFromISR(dma_queue)) {
            // List of empty blocks is full. Sender don't send data fast enough.
            int dummy;
            underrun_counter++;
            // Discard top of the queue
            xQueueReceiveFromISR(dma_queue, &dummy, &task_awoken);
        }
        // Push the processed buffer to the queue so sender can refill it.
        xQueueSendFromISR(dma_queue, (void*)(&descr->buf_ptr), &task_awoken);
    }
    i2s_dma_clear_interrupt();

    portEND_SWITCHING_ISR(task_awoken);
}


static bool play_data(int fd, int chan)
//static bool IRAM_ATTR play_data(int fd, int chan)
//static bool ICACHE_FLASH_ATTR play_data(int fd, int chan)
{
    uint8_t *curr_dma_buf;

#ifdef DEBUG_AUDIO
    IDEB printf("%s: tick: %d\n",__func__,xTaskGetTickCount());
#endif
    // Get a free block from the DMA queue. This call will suspend the task
    // until a free block is available in the queue.
    if (xQueueReceive(dma_queue, &curr_dma_buf, portMAX_DELAY) == pdFALSE) {
        // Or timeout occurs
        IERR printf("Couldn't get free blocks to push data\n");
        return false;
    }
    if (!curr_dma_buf) {
        IERR printf("got a null pointer !!\n");
        return false;
    }

    // convert 1 channel to 2 channels on the fly
    // by inserting a null word every other word

    if (chan == 1)
    {
#if REUSE_DMA_BUF
        int read_bytes = read(fd, curr_dma_buf, DMA_BUFFER_SIZE/2);
/*
        IDEB2 printf("read_bytes=%d, buf[10]=%x%x%x%x%x%x%x%x%x%x\n",read_bytes,
                     curr_dma_buf[0],curr_dma_buf[1],curr_dma_buf[2],curr_dma_buf[3],curr_dma_buf[4],
                     curr_dma_buf[5],curr_dma_buf[6],curr_dma_buf[7],curr_dma_buf[8],curr_dma_buf[9]);
*/
        if (read_bytes<=0) return false;
        for (int i=DMA_BUFFER_SIZE/2-2; i>=0; i-=2) {
          curr_dma_buf[i*2]  =curr_dma_buf[i];
          curr_dma_buf[i*2+1]=curr_dma_buf[i+1];
          if (use2channels) {
// enabling this code makes sound cracking
            curr_dma_buf[i*2+2]=curr_dma_buf[i];
            curr_dma_buf[i*2+3]=curr_dma_buf[i+1];
          } else {
            curr_dma_buf[i*2+2]=0;
            curr_dma_buf[i*2+3]=0;
          }
        }
#else
        int read_bytes = read(fd, file_buf, DMA_BUFFER_SIZE/2);
        if (read_bytes<=0) return false;
        for (int i=0;i<DMA_BUFFER_SIZE/2;i+=2) {
            curr_dma_buf[i*2]  =file_buf[i];
            curr_dma_buf[i*2+1]=file_buf[i+1];
            curr_dma_buf[i*2+2]=0;
            curr_dma_buf[i*2+3]=0;
        }
#endif
    } else {
        int read_bytes = read(fd, curr_dma_buf, DMA_BUFFER_SIZE);
        if (read_bytes<=0) return false;
    }
    return true;
}


int playback_wav(char *filename) {

    int fdr = open(filename, O_RDONLY);
    IDEB printf("playback wav file %s: fdr=%d\n",filename, fdr);
    if (fdr<0) return fdr;

    dumb_wav_header_t wav_header;
    int read_bytes = read(fdr, &wav_header, sizeof(dumb_wav_header_t));
    IDEB2 printf("read bytes:%d\n",read_bytes);
    if (read_bytes<=0) {
        IERR printf("%s: cannot read file (%d) !"
                        " that happened with build option, read is used in lwip and spiffs\n",
                        __func__,read_bytes);
        return read_bytes;
    }

    IDEB2{
    printf("Number of channels: %d\n", wav_header.num_channels);
    printf("Bits per sample: %d\n", wav_header.bits_per_sample);
    printf("Sample rate: %d\n", wav_header.sample_rate);
    printf("Data size: %d\n", wav_header.data_size);}

    if (wav_header.bits_per_sample != 16) {
        IERR printf("Only 16 bit per sample is supported\n");
        close(fdr);
        return -1;
    }

    if  ( (wav_header.num_channels != 1) && (wav_header.num_channels != 2) )  {
        IERR printf("Only 1 and 2 channels are supported\n");
        close(fdr);
        return -2;
    }

    // done with init and finding atual data. start playback
    if (!init_hardware(IZI_AUDIO)) {
        close(fdr);
        return -9999;
    }

    if (!init_descriptors_list() ) { 
        IERR printf("%s: error init_descriptors\n",__func__);
        close(fdr);
        if (!hardware_release())
            return -9998;
        return -3;
    }
    // init dma and i2s port
    i2s_clock_div_t clock_div = i2s_get_clock_div(wav_header.sample_rate * 2 * 16);
    IDEB2 printf("i2s clock dividers, bclk=%d, clkm=%d\n",
                  clock_div.bclk_div, clock_div.clkm_div);
    i2s_pins_t i2s_pins = {.data = true, .clock = true, .ws = true};
    hardware_audio_amp_on();
    i2s_dma_init(dma_isr_handler, clock_div, i2s_pins);
    underrun_counter = 0;
//vTaskSuspendAll (); <-- WDT
//sdk_system_overclock();
    i2s_dma_start(dma_block_list);
    while (play_data(fdr,wav_header.num_channels)) {};
    i2s_dma_stop();
    // shutdown amp as early as possible
    hardware_audio_amp_off();
//sdk_system_restoreclock();
//xTaskResumeAll ();

    // tear everything done before returning sema in case of error
    clear_descriptors_list();
    vQueueDelete(dma_queue);// shouldnt we keep the queue at all time TODO
    close(fdr);
    if (!hardware_release())
        return -9998;

    IDEB printf("%s: underrun counter: dma: %d\n", __func__, underrun_counter);
    return 0;
}


//audio playback
bool request_playback(char* filename){

    printf("%s: request to playback %s\n",__func__,filename);
    if (xQueueSend(playback_queue, (void *) filename, 0) == pdFALSE) {
        IERR printf("%s: Playback queue overflow\n",__func__);
        return false;
    }
    return true;
}

void post_playback_result(int res, char* filename) {

    char msg[PUB_MSG_MAX_SIZE];
    char *c;

    if (res == AUDIO_PB_OK) {
        strncpy(msg,MSG_PLAYBACK_OK,sizeof(msg));
    } else {
        strncpy(msg,MSG_PLAYBACK_ERROR,sizeof(msg));
    }

    c = strchr(msg, 'X');
    *c++=filename[0];
    *c++=filename[1];
    *c++=filename[2];
    *c++=filename[3];
    postfor_publish(msg,CRITICAL_MSG);
}

void tskplaywav(void *pvParameters) {

  char filename[FILE_NAME_SIZE];

  IDEB printf("%s: started -",__func__);
  IDEB print_mem_status("");

  while (xQueueReceive(playback_queue, filename, portMAX_DELAY ) == pdTRUE) {

    IDEB print_mem_status(__func__);
    if (!file_exists(filename))
    {
        IDEB printf("%s: File %s: requesting download\n",__func__,filename);
        request_download_cb(filename,request_playback);
    }
    else
    {
        IDEB2 printf("%s: play %s\n",__func__,filename);
        if ( playback_wav(filename) < 0)
            post_playback_result(AUDIO_PB_ERROR,filename);
        else
            post_playback_result(AUDIO_PB_OK,filename);

#ifdef DEBUG_FILE_SYSTEM_SLOW
delete_file(filename);
#endif

    }
  }
  IERR printf("%s: UNEXPECTED TERMINATION",__func__);
  vQueueDelete(playback_queue);
  vTaskDelete(NULL);
}
void init_audio() {
    playback_queue = xQueueCreate(AUDIO_PLAYBACK_QUEUE_SIZE, FILE_NAME_SIZE);
    xTaskCreate(&tskplaywav, (signed char *)"tskplaywav", STACK_AUDIO, NULL, PRIO_PLAYER, NULL);
}
