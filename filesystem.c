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
#include <errno.h>
#include "constants.h"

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

/* scandir filter: only names ending in ".conf". */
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

int path_join(char *buffer, size_t size, const char *dir, const char *name) {
  int written = snprintf(buffer, size, "%s/%s", dir, name);

  if (written < 0 || (size_t)written >= size) {
    fprintf(stderr, "Path length exceeded MAX_PATH_SIZE: %s/%s\n", dir, name);
    return 1;
  }

  return 0;
}

int make_dir(const char *path) {
  if (mkdir(path, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH) == 0) {
    return 0;
  }

  if (errno == EEXIST && path_exists(path)) {
    return 0;
  }

  perror("mkdir error");
  return 1;
}

/* Reads up to length bytes, repeating read() until EOF. */
static ssize_t read_all(int fd, char *buffer, size_t length) {
  size_t total_bytes = 0;

  while (total_bytes < length) {
    ssize_t bytes_read = read(fd, buffer + total_bytes, length - total_bytes);

    if (bytes_read < 0) {
      perror("read error");
      return -1;
    }

    if (bytes_read == 0) {
      break;
    }

    total_bytes += (size_t)bytes_read;
  }

  return (ssize_t)total_bytes;
}

/* Writes length bytes, repeating write() until everything is written. */
static int write_all(int fd, const char *buffer, size_t length) {
  size_t done = 0;

  while (done < length) {
    ssize_t bytes_written = write(fd, buffer + done, length - done);

    if (bytes_written < 0) {
      perror("write error");
      return 1;
    }

    done += (size_t)bytes_written;
  }

  return 0;
}

/* Copies the file src to dst. */
static int copy_file(const char *src, const char *dst) {
  int fd_in = open(src, O_RDONLY);
  if (fd_in < 0) {
    perror("open error");
    return 1;
  }

  int fd_out = open(dst, O_CREAT | O_TRUNC | O_WRONLY, S_IRUSR | S_IWUSR);
  if (fd_out < 0) {
    perror("open error");
    close(fd_in);
    return 1;
  }

  char buffer[COPY_BUFFER_SIZE];
  int result = 0;

  while (1) {
    ssize_t bytes_read = read_all(fd_in, buffer, sizeof(buffer));

    if (bytes_read < 0) {
      result = 1;
      break;
    }

    if (bytes_read == 0) {
      break;
    }

    if (write_all(fd_out, buffer, (size_t)bytes_read) != 0) {
      result = 1;
      break;
    }
  }

  if (close(fd_in) < 0) {
    perror("close error");
    result = 1;
  }

  if (close(fd_out) < 0) {
    perror("close error");
    result = 1;
  }

  return result;
}

int copy_dir(const char *src, const char *dst) {
  if (make_dir(dst) != 0) {
    return 1;
  }

  DIR *dir = opendir(src);
  if (dir == NULL) {
    perror("opendir error");
    return 1;
  }

  int result = 0;
  struct dirent *entry;

  while (result == 0 && (entry = readdir(dir)) != NULL) {
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
      continue;
    }

    char src_path[MAX_PATH_SIZE];
    char dst_path[MAX_PATH_SIZE];

    if (path_join(src_path, sizeof(src_path), src, entry->d_name) != 0 ||
        path_join(dst_path, sizeof(dst_path), dst, entry->d_name) != 0) {
      result = 1;
      break;
    }

    if (path_exists(src_path)) {
      result = copy_dir(src_path, dst_path);
    } else if (file_exists(src_path)) {
      result = copy_file(src_path, dst_path);
    }
  }

  if (closedir(dir) < 0) {
    perror("closedir error");
    result = 1;
  }

  return result;
}