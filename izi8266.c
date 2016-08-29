/*
 */
#define IDEB if(0)

#include "espressif/esp_common.h"

#include "esp/uart.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "esp8266.h"

#include "fcntl.h"
#include "unistd.h"

#include <stdio.h>
#include <stdint.h>

#include "i2s_dma/i2s_dma.h"

#include "espressif/esp_sta.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"

#include "string.h"
#include "stdio.h"

//Priorities of the reader and the decoder thread. Higher = higher prio.
#define PRIO_READER 1
#define PRIO_PLAYER 1

// Very simple WAV header, ignores most fields
typedef struct __attribute__((packed)) {
    uint8_t ignore_0[22];
    uint16_t num_channels;
    uint32_t sample_rate;
    uint8_t ignore_1[6];
    uint16_t bits_per_sample;
    uint8_t ignore_2[4];
    uint32_t data_size;
    uint8_t data[];
} dumb_wav_header_t;

// When samples are not sent fast enough underrun condition occurs
volatile uint32_t underrun_counter = 0;
volatile uint32_t filebuf_underrun = 0;

#define DMA_BUFFER_SIZE         2048
#define DMA_QUEUE_SIZE          4
#define FILE_BUFFER_SIZE 1024*28

// Circular list of descriptors
static dma_descriptor_t dma_block_list[DMA_QUEUE_SIZE];

// Array of buffers for circular list of descriptors
static uint8_t dma_buffer[DMA_QUEUE_SIZE][DMA_BUFFER_SIZE];

// Queue of empty DMA blocks
static xQueueHandle dma_queue;

// AP credentials
//TODO : well... you know
#define AP_NAME "NETGEAR86"
#define AP_PASS "vanillabird433"
#define HOST_ADDRESS "ec2-52-90-85-171.compute-1.amazonaws.com"
#define HOST_PATH    "/sampledir/fes.wav"
#define streamPort 80

// use a buffer to read the file ahead of its playback 
uint8_t file_buf[FILE_BUFFER_SIZE];
int circ_read=0;
int circ_write=0;
bool eof=false;
bool player_running=false;

/**
 * Create a circular list of DMA descriptors
 */
static inline void init_descriptors_list()
{
    memset(dma_buffer, 0, DMA_QUEUE_SIZE * DMA_BUFFER_SIZE);

    for (int i = 0; i < DMA_QUEUE_SIZE; i++) {
        dma_block_list[i].owner = 1;
        dma_block_list[i].eof = 1;
        dma_block_list[i].sub_sof = 0;
        dma_block_list[i].unused = 0;
        dma_block_list[i].buf_ptr = dma_buffer[i];
        dma_block_list[i].datalen = DMA_BUFFER_SIZE;
        dma_block_list[i].blocksize = DMA_BUFFER_SIZE;
        if (i == (DMA_QUEUE_SIZE - 1)) {
            dma_block_list[i].next_link_ptr = &dma_block_list[0];
        } else {
            dma_block_list[i].next_link_ptr = &dma_block_list[i + 1];
        }
    }

    // The queue depth is one smaller than the amount of buffers we have,
    // because there's always a buffer that is being used by the DMA subsystem
    // *right now* and we don't want to be able to write to that simultaneously
    dma_queue = xQueueCreate(DMA_QUEUE_SIZE - 1, sizeof(uint8_t*));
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


static bool play_data()
{
    uint8_t *curr_dma_buf;

    // Get a free block from the DMA queue. This call will suspend the task
    // until a free block is available in the queue.
    if (xQueueReceive(dma_queue, &curr_dma_buf, portMAX_DELAY) == pdFALSE) {
        // Or timeout occurs
        printf("Couldn't get free blocks to push data\n");
        return false;
    }
    // convert 1 channel to 2 channels on the fly
    // by inserting a null word every other word
    for (int i=0;i<DMA_BUFFER_SIZE/2;i+=2) {
      curr_dma_buf[i*2]  =file_buf[circ_read+i];
      curr_dma_buf[i*2+1]=file_buf[circ_read+i+1];
      curr_dma_buf[i*2+2]=0;
      curr_dma_buf[i*2+3]=0;
    }
    circ_read += DMA_BUFFER_SIZE/2;
    circ_read %= FILE_BUFFER_SIZE;
    IDEB printf("rendered : circ_read=%d, circ_write=%d\n",circ_read,circ_write);
    // always ensure 1k data is ready
    if ( abs(circ_write-circ_read) < 1024 ) return false;

    return true;
}

void tskplay(void *pvParameters)
{
    printf("I am the king task, let me do my job\n");
    while (!eof) {
        i2s_dma_start(dma_block_list);
        while (play_data()) {};
        i2s_dma_stop();
        if (!eof) {
          filebuf_underrun++;
          IDEB printf("missing data ################################################################################# :-(\n");
          while (abs(circ_write-circ_read) < 1024) { vTaskDelay(1/portTICK_RATE_MS); }
        }
    }
    printf("eof... killing task");
    player_running=false;
    vTaskDelete(NULL);
}


int getIpForHost(const char *host, struct sockaddr_in *ip) {
	struct hostent *he;
	struct in_addr **addr_list;
	he=gethostbyname(host);
	if (he==NULL) return 0;
	addr_list=(struct in_addr **)he->h_addr_list;
	if (addr_list[0]==NULL) return 0;
	ip->sin_family=AF_INET;
	memcpy(&ip->sin_addr, addr_list[0], sizeof(ip->sin_addr));
	return 1;
}
//Open a connection to a webserver and request an URL. Yes, this possibly is one of the worst ways to do this,
//but RAM is at a premium here, and this works for most of the cases.
//int ICACHE_FLASH_ATTR openConn(const char *streamHost, const char *streamPath) {
int openConn(const char *streamHost, const char *streamPath) {
	while(1) {
		struct sockaddr_in remote_ip;
		bzero(&remote_ip, sizeof(struct sockaddr_in));
		if (!getIpForHost(streamHost, &remote_ip)) {
			vTaskDelay(1000/portTICK_RATE_MS);
			continue;
		}
		int sock=socket(PF_INET, SOCK_STREAM, 0);
		if (sock==-1) {
			continue;
		}

		remote_ip.sin_port = htons(streamPort);
		printf("Connecting to server %s...\n",
                     ipaddr_ntoa((const ip_addr_t*)&remote_ip.sin_addr.s_addr));
		if (connect(sock, (struct sockaddr *)(&remote_ip), sizeof(struct sockaddr))!=00) {
			close(sock);
			printf("Conn err.\n");
			vTaskDelay(1000/portTICK_RATE_MS);
			continue;
		}
		//Create HTTP request
		write(sock, "GET ", 4);
		write(sock, streamPath, strlen(streamPath));
		write(sock, " HTTP/1.0\r\nHost: ", 17);
		write(sock, streamHost, strlen(streamHost));
		write(sock, "\r\n\r\n", 4);
		return sock;
	}
}

//Reader task. This will try to read data from a TCP socket into the SPI fifo buffer.
//void ICACHE_FLASH_ATTR tskreader(void *pvParameters) {
void tskreader(void *pvParameters) {
while(1){
    printf("Opening connection to %s%s\n",HOST_ADDRESS,HOST_PATH);
    int fd=openConn(HOST_ADDRESS, HOST_PATH);

    // read 'some' data that will include HTTP header and wav file header
    // steal dma_buffer :-)
    uint8_t *buf=dma_buffer[0];
    read(fd, (void*)buf, 260+sizeof(dumb_wav_header_t));
    //printf ("buf:%s\n",buf);
    // buffer contains HTTP header
    // search the sequence RIFF that will indicate the start of the file
    int wav_header_found=0,i=200;
    do {
        //printf ("pos %d:%c\n",i,buf[i]);
        if ( buf[i]  =='R' 
           &&buf[i+1]=='I'
           &&buf[i+2]=='F'
           &&buf[i+3]=='F' )
              wav_header_found=1; 
        else
           i++;
    } while (!wav_header_found);
    printf("'RIFF' found at pos #%d\n",i);

    dumb_wav_header_t* wav_header;
    wav_header = (dumb_wav_header_t*)(buf+i);
    printf("Number of channels: %d\n", wav_header->num_channels);
    printf("Bits per sample: %d\n", wav_header->bits_per_sample);
    printf("Sample rate: %d\n", wav_header->sample_rate);
    printf("Data size: %d\n", wav_header->data_size);
    int file_lenght=wav_header->data_size;

    if (wav_header->bits_per_sample != 16) {
        printf("Only 16 bit per sample is supported\n");
        return;
    }

    if (wav_header->num_channels != 1) {
        printf("Only 1 channel is supported\n");
        return;
    }

    printf("opened wav file from web. matches format !!!\n");

    // init dma and i2s port
    i2s_clock_div_t clock_div = i2s_get_clock_div(wav_header->sample_rate * 2 * 16);
    printf("i2s clock dividers, bclk=%d, clkm=%d\n", clock_div.bclk_div, clock_div.clkm_div);
    i2s_pins_t i2s_pins = {.data = true, .clock = true, .ws = true};
    i2s_dma_init(dma_isr_handler, clock_div, i2s_pins);

    // done init

    // play the freaking wav file !!!
    // we read 2048 bytes. need to reposition the actual data at the begining of the buffer
    // and get the missing bytes to fill to 2k
    // i still gives the offset to actual data
    /*
    for (int j=0; j<DMA_BUFFER_SIZE-i; j++) {
        dma_buffer[0][j]=dma_buffer[0][j+i];
    }
    n=read(fd, (void*)&dma_buffer[0][i], DMA_BUFFER_SIZE-i);
    */

    // done with init and finding atual data. start playback
    init_descriptors_list();
    
    eof=false;
    circ_read=FILE_BUFFER_SIZE;
    circ_write=0;
    player_running=false;
    int total_read=0;

    do {
        IDEB printf("read file: circ_read=%d, circ_write=%d\n",circ_read,circ_write);
        int to_read = circ_read-circ_write;
        if (to_read<0) to_read=FILE_BUFFER_SIZE+to_read;
        int read=0;
        if (to_read>0){
          do {
            int request = to_read-read;
            if (request+circ_write>FILE_BUFFER_SIZE) request = FILE_BUFFER_SIZE-circ_write;
            int read_bytes = read(fd, file_buf+circ_write, request);
            read+=read_bytes; total_read+=read_bytes;
            circ_write += read_bytes;
            circ_write %= FILE_BUFFER_SIZE;
            IDEB printf("read file: read=%d, to_read=%d, circ_write=%d, totat=%d\n",
                   read,to_read,circ_write,total_read);
            if ((read_bytes <= 0) || (total_read>=file_lenght-100))  {
                IDEB printf("End of file reached\n");
                eof=true;
                break;
            }
          } while (read < to_read);
        }

        // ok, here we are... first buffer is filled, start rendering it 
        // once a buffer is pushed, read an other one
        //printf("rendering ...\n");
        if ( !player_running ) {
            circ_read=0;
            IDEB printf("Creating player task\n");
            if (xTaskCreate(tskplay, (signed char *)"tskplay", 200, NULL, PRIO_PLAYER, NULL)
               !=pdPASS) {
                   printf("Error creating player task!\n");
                   break;
            }
            player_running=true;
        }

    } while (!eof);

    vQueueDelete(dma_queue);
    close(fd);

    printf("underrun counter: dma: %d, file: %d\n", underrun_counter, filebuf_underrun);
}
    // reading file completed. return
    vTaskDelete(NULL);
    return;
}

// connect to wifi and start file reader
// reuse from :
// https://github.com/espressif/ESP8266_MP3_DECODER/blob/master/mp3/user/user_main.c
//void ICACHE_FLASH_ATTR tskconnect(void *pvParameters) {
void tskconnect(void *pvParameters) {
	//Wait a few secs for the stack to settle down
	vTaskDelay(3000/portTICK_RATE_MS);
	/*
	//Go to station mode
	sdk_wifi_station_disconnect();
	if (sdk_wifi_get_opmode() != STATION_MODE) { 
		sdk_wifi_set_opmode(STATION_MODE);
	}

	//Connect to the defined access point.
	struct sdk_station_config config = {
            .ssid = AP_NAME,
            .password = AP_PASS,
        };
        sdk_wifi_station_set_config(&config);
	sdk_wifi_station_connect();
*/
        printf("Maybe we are connected to %s... or not\n", AP_NAME);

	//Fire up the reader task. The reader task will fire up the MP3 decoder as soon
	//as it has read enough MP3 data.
	if (xTaskCreate(tskreader, (signed char*)"tskreader", 230, NULL, PRIO_READER, NULL)
           !=pdPASS)
                printf("Error creating reader task!\n");
	//We're done. Delete this task.
	vTaskDelete(NULL);
}


// main... well , not main-main, but still ...
void user_init(void)
{
    uart_set_baud(0, 115200);

    xTaskCreate(tskconnect, (signed char*)"tskconnect", 200, NULL, 3, NULL);

}




