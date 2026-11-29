#ifndef FILESYSTEM__H
#define FILESYSTEM__H

#include <stddef.h>
#include <dirent.h>
#include <sys/types.h>

/**
 * Checks whether a path exists and is a directory.
 *
 * @param path Directory path.
 *
 * @return 1 if it exists and is a directory, 0 otherwise.
 */
int path_exists(const char *path);

/**
 * Checks whether a path exists and is a regular file.
 *
 * @param path File path.
 *
 * @return 1 if it exists and is a regular file, 0 otherwise.
 */
int file_exists(const char *path);

/**
 * Converts the given path into an absolute path, resolving symbolic links,
 * relative components ('.' and '..'), and redundant separators. The resolved
 * path is copied into the provided buffer.
 *
 * @param path Path to resolve.
 * @param buffer Destination buffer where the absolute path will be stored.
 * @param size Size of the destination buffer, in bytes.
 *
 * @return 0 if the path was successfully resolved and copied to the buffer
 * @return 1 if the path could not be resolved or the buffer is too small.
 */
int absolute_path(const char *path, char *buffer, size_t size);

/**
 * Lists the .conf files of a folder in alphabetical order.
 *
 * @param dir_path Folder path.
 * @param namelist Where the list is stored.
 *
 * @return Number of files, or -1 on error.
 */
int get_conf_files(const char *dir_path, struct dirent ***namelist);

/**
 * Frees the list returned by get_conf_files().
 *
 * @param namelist List of files.
 * @param count Number of files.
 */
void free_conf_files(struct dirent **namelist, int count);

/**
 * Writes "<dir>/<name>" into buffer.
 *
 * @param buffer Destination buffer.
 * @param size Size of the buffer, in bytes.
 * @param dir Folder.
 * @param name File or folder name.
 *
 * @return 0 on success.
 * @return 1 if the path does not fit in the buffer.
 */
int path_join(char *buffer, size_t size, const char *dir, const char *name);

/**
 * Creates a folder (an existing folder is reused).
 *
 * @param path Folder path.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int make_dir(const char *path);

/**
 * Reads up to length bytes, repeating read() until EOF.
 *
 * @return Number of bytes read, or -1 on error.
 */
ssize_t read_all(int fd, void *buffer, size_t length);

/**
 * Writes length bytes, repeating write() until everything is written.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int write_all(int fd, const void *buffer, size_t length);

/**
 * Recursively copies the folder src into dst.
 *
 * @param src Source folder.
 * @param dst Destination folder.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int copy_dir(const char *src, const char *dst);


#endif // FILESYSTEM__H