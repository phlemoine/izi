#ifndef __H_FILE_H
#define __H_FILE_H

bool request_download(char* filename);
bool file_exist(char* filename);
void init_download();

int download_file( char* host, char* path, char* file);
#pragma message "kept for http_get"

#endif
