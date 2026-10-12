#define _XOPEN_SOURCE 700

#include "datacenter.h"
#include "filesystem.h"
#include "parser.h"
#include "constants.h"

#include <sys/stat.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <dirent.h>


int path_exists(const char *path){
  struct stat st;

  if (stat(path, &st) != 0)
    return 0;

  return S_ISDIR(st.st_mode);
}

int file_exists(const char *path){
  struct stat st;

  if (stat(path, &st) != 0)
    return 0;

  return S_ISREG(st.st_mode);
}

int absolute_path(const char *path, char *buffer, size_t size){
  char *resolved = realpath(path, NULL);

  if (resolved == NULL)
    return 1;

  if (strlen(resolved) >= size) {
    free(resolved);
    return 1;
  }

  strcpy(buffer, resolved);

  free(resolved);
  return 0;
}

static int is_conf_file(const struct dirent *entry) {
  if (entry == NULL) {
    return 0;
  }

  const char *ext = ".conf";
  size_t name_len = strlen(entry->d_name);
  size_t ext_len = strlen(ext);

  if (name_len < ext_len) {
    return 0;
  }

  return strcmp(entry->d_name + name_len - ext_len, ext) == 0;
}

int get_conf_files(const char *dir_path, struct dirent ***namelist) {
  return scandir(dir_path, namelist, is_conf_file, alphasort);
}

void free_conf_files(struct dirent **namelist, int count) {
  if (namelist == NULL || count <= 0) {
    return;
  }
  for (int i = 0; i < count; i++) {
    free(namelist[i]);
  }
  free(namelist);
}

