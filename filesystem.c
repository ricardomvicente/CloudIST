#define _XOPEN_SOURCE 700

#include "filesystem.h"

#include <sys/stat.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <dirent.h>

typedef struct {
  char **paths;
  size_t size;
} FileList;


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

static int compare_paths(const void *a, const void *b) {
    const char *str1 = *(const char * const *)a;
    const char *str2 = *(const char * const *)b;

    return strcmp(str1, str2);
}

int list_conf_files(const char *directory, FileList *out_list) {
  if(directory == NULL || out_list == NULL) {
    return 1;
  }
  
  DIR *dir = opendir(directory);

  if(dir == NULL) {
    return 1;
  }

  out_list->paths = NULL;
  out_list->size = 0;

  struct dirent *entry;
  
  while ((entry = readdir(dir)) != NULL) {  // o readdir devolve ponteiro para a struct dirent de cada ficheiro
    char *name = entry->d_name;
    size_t len = strlen(name);

    // Ignora o que não acaba em ".conf".
    if (len <= 5 || strcmp(name + len - 5, ".conf") != 0)
      continue;

    // Aloca espaço para "dir" + "/" + "nome" + '\0' e constrói o caminho.
    char *path = malloc(strlen(directory) + 1 + len + 1);
    strcpy(path, directory);
    strcat(path, "/");
    strcat(path, name);

    // Só guarda se for um ficheiro normal.
    if (!file_exists(path)) {
      free(path);
      continue;
    }

    // Aumenta o array em 1 e guarda o caminho.
    out_list->paths = realloc(out_list->paths, (out_list->size + 1) * sizeof(char *));
    out_list->paths[out_list->size] = path;
    out_list->size++;
  }
  
  if(closedir(dir) != 0) {
    return 1;
  }

  if(out_list->size > 1) {
    qsort(out_list->paths, out_list->size, sizeof(char *), compare_paths);
  }

  return 0;
}

void free_conf_files(FileList *list){
  for (size_t i = 0; i < list->size; i++)
    free(list->paths[i]);   // cada caminho
  free(list->paths);        // o array
}