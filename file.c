#include <stdbool.h>
#include "fcntl.h"
#include "unistd.h"


bool file_exist(char* filename)
{
  int f = open(filename, O_RDONLY);
  if (f<0) return false;
  close(f);
  return true;
}

