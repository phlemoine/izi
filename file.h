#ifndef __H_FILE_H
#define __H_FILE_H

bool request_download_cb(char* filename, void* callback);
bool request_download(char* filename);
bool file_exists(char* filename);
void init_download();
int  get_fs_usage();
void print_fs_info(const char *s);
int  delete_file(char *filename);
int  format_fs();
void init_filesystem();
#endif
