/*
 */
#define LWIP_POSIX_SOCKETS_IO_NAMES         0

#include <stdbool.h>
#include "fcntl.h"
#include "unistd.h"

#include "FreeRTOS.h"
#include "task.h"
#include <queue.h>
#include "spiffs.h"
#include "esp_spiffs.h"
#include <esplibs/libmain.h>

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "lwip/netdb.h"
#include "lwip/dns.h"

#include "izi8266.h"
#include "mqtt_izi.h"
#include "file.h"
#include "wifi.h"
#include "hardware.h"

// check TCP_WND value
_Static_assert(TCP_WND==TCP_MSS*2, "TCP_WND shall be defined to TCP_MSS*2");
// check buf read size : header read algo is weak and look for end of header over one buffer only.
// when header spans multiple headers, it is missed
_Static_assert(SOCKET_RECV_BUF_SIZE>=256, "need at least 256 due to weak header skipping algo");

static xQueueHandle download_queue;
typedef struct {
  char filename[FILE_NAME_SIZE];
  void* callback;
} download_queue_item_t;

extern spiffs fs;
#define outfile "download.tmp"

// code
bool file_exists(char* filename)
{
  int f = open(filename, O_RDONLY);
  if (f<0) return false;
  close(f);
  return true;
}

int delete_file(char *f)
{
  return SPIFFS_remove(&fs, f);
}

int format_fs()
{
  SPIFFS_unmount(&fs);  // FS must be unmounted before formating
  if (SPIFFS_format(&fs) == SPIFFS_OK)
    return (esp_spiffs_mount() == SPIFFS_OK);
  else
    return 0;
}

int get_fs_usage()
{
  u32_t total,used;
  SPIFFS_info(&fs, &total, &used);
  return (used/(total/100));
}

void print_fs_info(const char *s)
{
  u32_t total,used;

  SPIFFS_info(&fs, &total, &used);
  IDEB if (s && *s) printf("%s: ",s);
  IDEB printf("file system: total:%d, used:%d\n",total,used);
}

bool is_eof(int f) {
  return (SPIFFS_eof(&fs, f)?true:false);
}

void rename_file(const char* old, const char* new) {
  SPIFFS_rename(&fs, old, new);
//  SPIFFS_unmount(&fs);
//  esp_spiffs_mount();
}

//request to download file
//
bool request_download(char* filename) {
    return request_download_cb(filename,NULL);
}
bool request_download_cb(char* filename, void* cb) {
    download_queue_item_t item;

    IDEB printf("%s: request to download file %s\n",__func__,filename);
    if (strlen(filename)>FILE_NAME_SIZE) {
        IERR printf("File name too long. Max %d", FILE_NAME_SIZE);
        return false;
    }
    memcpy(item.filename,filename,FILE_NAME_SIZE);
    item.callback=cb;
    if (xQueueSend(download_queue, (void *) &item, 0) == pdFALSE) {
        IERR printf("Download queue overflow\n");
        return false;
    }
    return true;
}

//download file
//
int open_and_connect_socket(char* host, char* path, char* file) {
    uint8_t failures=0;
    int s=-1,err;
    struct addrinfo *res=NULL;
    struct in_addr *addr=NULL;
    char* req=NULL;
    const struct addrinfo hints = {
        .ai_family = PF_INET,
        .ai_socktype = SOCK_STREAM,
    };

    req=IZI_MALLOC(HTTTP_REQ_BUF_SIZE);

    IDEB printf ("%s: Download file %s\n",__func__,file);

    while (get_wifi_alive() && failures<=10) {
        IDEB2 printf("%s: Running DNS lookup for %s...\n", __func__, host);
        err = getaddrinfo(host, WEB_PORT, &hints, &res);

        if(err != 0 || res == NULL) {
            IERR printf("DNS lookup failed err=%d res=%p\n", err, res);
            if(res) freeaddrinfo(res);
            vTaskDelay(1000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        /* Note: inet_ntoa is non-reentrant, look at ipaddr_ntoa_r for "real" code */
        addr = &((struct sockaddr_in *)res->ai_addr)->sin_addr;
        IDEB2 printf("%s: DNS lookup succeeded. IP=%s\n", __func__, inet_ntoa(*addr));

        s = socket(res->ai_family, res->ai_socktype, 0);
        if(s < 0) {
            IERR printf("... Failed to allocate socket.\n");
            if(res) freeaddrinfo(res);
            vTaskDelay(1000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        IDEB2 printf("... allocated socket\n");

        if(connect(s, res->ai_addr, res->ai_addrlen) != 0) {
            lwip_close(s);
            s=-1;
            if(res) freeaddrinfo(res);
            IERR printf("... socket connect failed.\n");
            vTaskDelay(4000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        IDEB2 printf("... socket connected\n");
        if(res) freeaddrinfo(res);

        snprintf(req,HTTTP_REQ_BUF_SIZE,
            "GET %s%s HTTP/1.1\r\n"
            "Host: %s:%s\r\n\r\n",
            path,file,host,WEB_PORT);
        if (lwip_write(s, req, strlen(req)) < 0) {
            IERR printf("... socket send failed\n");
            lwip_close(s);
            s=-1;
            vTaskDelay(4000 / portTICK_RATE_MS);
            failures++;
            continue;
        }
        IDEB2 printf("... socket send success\n");
        IDEB2 printf("%s\n",req);
        break;
    }

    IZI_FREE(req);
    IDEB print_mem_status(__func__);

    return s;
}

// return codes:
//  -1 : eror general
//  -2 : unused
//  -3 : size error
//  -404: HTTP not found error
//  < 10000: file system error
int get_file_and_write(int s, char* file) {
#ifdef DEBUG_FILE_SYSTEM_SLOW
#define SOCKET_RECV_BUF_SIZE 512  // compiler will warn about redefinition
#endif
        uint8_t testmode=(!strncmp(file,TEST_FILE_NAME,TEST_FILE_NAME_LEN));
        int fdw = -1;
        char* recv_buf=NULL;
        uint8_t http_header_found=0, http_status_code_found=0, http_contentlength_found=0;
        int i,r,w=0,rr=0,l=0;
        uint32_t expected_data_len=0;
        int ret_code=-1;

        recv_buf = IZI_MALLOC(SOCKET_RECV_BUF_SIZE);
//sdk_system_overclock();
        do {
            r = lwip_read(s, recv_buf, SOCKET_RECV_BUF_SIZE);
            rr+=r;
            if(r > 0) {
                IDEB2 printf("...... received %d\n",r);

                i=0;
                // search http status code
                //   expecting: HTTP/1.1 404 Not Found\d\a
                while ( (!http_status_code_found) && (i<r) ) {
                    IDEB2 printf ("pos %d:%c\n",i,recv_buf[i]);
                    IDEB if (recv_buf[i]<32) printf ("\\%x",recv_buf[i]);
                         else printf ("%c",recv_buf[i]);
                    if ( recv_buf[i]  =='H'
                       &&recv_buf[i+1]=='T'
                       &&recv_buf[i+2]=='T'
                       &&recv_buf[i+3]=='P' )
                    {
                        int code=0;
                        http_status_code_found=1;
                        i+=9; // move index to actual data
                        code =(recv_buf[i++]-'0')*100;
                        code+=(recv_buf[i++]-'0')*10;
                        code+=(recv_buf[i++]-'0')*1;
                        IDEB printf("\nhttp code found at pos #%d: HTTP %d\n",i,code);
                        if (code!=200) {
                            lwip_close(s);
                            IZI_FREE(recv_buf);
                            return -code;
                        }
                    }
                    else
                       i++;
                }

                // search for length : "Content-Length: "
                while ( (!http_contentlength_found) && (i<r) ) {
                    IDEB2 printf ("pos %d:%c\n",i,recv_buf[i]);
                    IDEB if (recv_buf[i]<32) printf ("\\%x",recv_buf[i]);
                         else printf ("%c",recv_buf[i]);
                    if ( recv_buf[i]  =='C'
                       &&recv_buf[i+1]=='o'
                       &&recv_buf[i+2]=='n'
                       &&recv_buf[i+3]=='t'
                       &&recv_buf[i+4]=='e'
                       &&recv_buf[i+5]=='n'
                       &&recv_buf[i+6]=='t'
                       &&recv_buf[i+7]=='-'
                       &&recv_buf[i+8]=='L'
                       &&recv_buf[i+9]=='e'
                       &&recv_buf[i+10]=='n'
                       &&recv_buf[i+11]=='g'
                       &&recv_buf[i+12]=='t'
                       &&recv_buf[i+13]=='h'
                       &&recv_buf[i+14]==':'
                       &&recv_buf[i+15]==' ' )
                    {
                        IDEB printf("\nlength found at pos #%d\n",i);
                        http_contentlength_found=1;
                        i+=16; // move index to actual data
                        l=i;   // store start of lenght
                        while (recv_buf[++l]!='\r');
                        // now 'l' is at end of 'lenght'. decode backwards until 'i'
                        int p10=1;
                        while (--l>=i) {
                            expected_data_len+=((uint32_t)(recv_buf[l]-'0'))*p10;
                            p10*=10;
                            //char buf[30];
                            //snprintf(buf, sizeof(buf), "{\"debug\":\"%c:%d\"}",recv_buf[l],expected_data_len);
                            //postfor_publish(buf,CRITICAL_MSG);
                        }
                        IDEB printf("\nlength=%d\n",expected_data_len);
                    }
                    else
                       i++;
                }

                // search http header end
                while ( (!http_header_found) && (i<r) ) {
                    IDEB2 printf ("pos %d:%c\n",i,recv_buf[i]);
                    IDEB if (recv_buf[i]<32) printf ("\\%x",recv_buf[i]);
                         else printf ("%c",recv_buf[i]);
                    if ( recv_buf[i]  =='\r'
                       &&recv_buf[i+1]=='\n'
                       &&recv_buf[i+2]=='\r'
                       &&recv_buf[i+3]=='\n' )
                    {
                        IDEB printf("\nheader found at pos #%d\n",i);
                        http_header_found=1;
                        i+=4; // move index to actual data
                        rr=r-i;
                        fdw = open(outfile, O_WRONLY|O_CREAT, 0);
                        IDEB2 printf("fdw=%d\n",fdw);
                        if (fdw<0) {
                            IERR printf("Cannot open file for creation (%s)\n",file);
                            IERR printf(file_exists(file)?"File exists\n":"File did NOT exist\n");
                            lwip_close(s);
                            IZI_FREE(recv_buf);
                            return fdw;
                        }
                    }
                    else
                       i++;
                }
                if (http_header_found) {
                    if (testmode) w=1; else {
                      w = write(fdw, recv_buf+i, r-i);
#ifdef DEBUG_FILE_SYSTEM_SLOW
taskYIELD();
#endif
                    }
                    IDEB printf("read=%d, written:%d\n",r,w);
                    if (w <= -1) {
                        IERR printf("FATAL : Write error %d\n",w);
                        break;
                    }
                }
            }
        } while(r > 0);

        close(fdw);
        lwip_close(s);
        IZI_FREE(recv_buf);
//sdk_system_restoreclock();

        if ( (r>=0) && (w>0) )
          if (expected_data_len == rr)
              ret_code=rr;
          else
              ret_code=-3;
        else
        {
          if (w<0)
              return ret_code=w;
          else
              ret_code=-1;
        }

        if (ret_code<0)
            delete_file(outfile);
        else
            rename_file(outfile,file);
        return ret_code;
}

int download_file( char* host, char* path, char* file) {
    int s;

    if (!init_hardware(IZI_DOWNLOAD)) // prevent intr masking to impact audio playback
        return -9999;
    s=open_and_connect_socket(host, path, file);
    if (s>=0) // 0 is a valid socket #
      s=get_file_and_write(s,file);
    hardware_release();
    return s;
}

extern char *get_path_name();
extern char *get_host_addr();

void tskdownload(void* pvParameters) {
  char msg[PUB_MSG_MAX_SIZE];

  IDEB printf("%s: started -",__func__);
  IDEB print_mem_status("");

  download_queue_item_t item;
  int rc=0;
  while (xQueueReceive(download_queue, &item, portMAX_DELAY ) == pdTRUE) {
    // check if wifi alive. if not, requeue item and wait 20 sec
    if (!get_wifi_alive()) {
        xQueueSendToBack(download_queue, &item, 0); //repost mess in q
        vTaskDelay(20000 / portTICK_RATE_MS);
        continue;
    }

    IDEB print_mem_status(__func__);
    IDEB print_fs_info(__func__);

    // check if file has alread been downloaded
    //  there are scenarios where host requests a download and a playback before download has completed
    if (file_exists(item.filename)) {
        IDEB printf("%s: file %s already exists. skipping download\n",__func__,item.filename);
        rc=1; // simulate successful download
    } else {
        IDEB printf("%s: downloading %s\n",__func__,item.filename);
        rc = download_file (get_host_addr(), get_path_name(), item.filename);
        IDEB printf("%s: File %s download: %s (rc=%d)\n",__func__,item.filename,(rc>0?"success":"failed"),rc);
        IDEB print_fs_info(__func__);
    }
    if ( (rc>0) && (item.callback) ) {
        typedef void (*call_back) (char*);
        report_fs();
        ((call_back)item.callback)(item.filename);
    } else {
        snprintf(msg, sizeof(msg), MSG_DOWNLOAD_FAIL, rc);  // "{\"download_fail\":%d}"
        postfor_publish(msg,CRITICAL_MSG);
    }
  }
  IERR printf("%s: UNEXPECTED TERMINATION",__func__);
  vQueueDelete(download_queue);
  vTaskDelete(NULL);
}

void init_download() {
    download_queue = xQueueCreate(FILE_DOWNLOAD_QUEUE_SIZE, sizeof(download_queue_item_t));
#ifdef DEBUG_FILE_SYSTEM_SLOW
    xTaskCreate(&tskdownload, (signed char *)"tskdownload", 560, NULL, PRIO_DOWNLOAD, NULL);
#else
    xTaskCreate(&tskdownload, (signed char *)"tskdownload", STACK_DOWNLOAD, NULL, PRIO_DOWNLOAD, NULL);
#endif
}
void init_filesystem() {
    esp_spiffs_init();
    if (esp_spiffs_mount() != SPIFFS_OK) {
        IERR printf("Error mount SPIFFS\n");
    }
    IDEB print_fs_info(__func__);
    IDEB printf("SPIFFS_LOG_PAGE_SIZE=%d,SPIFFS_LOG_BLOCK_SIZE=%d\n",
                SPIFFS_LOG_PAGE_SIZE,SPIFFS_LOG_BLOCK_SIZE);
}
