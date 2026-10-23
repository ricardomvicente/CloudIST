#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void) {
    signal(SIGXFSZ, SIG_IGN);
    int fd = open("too-large-sparse-file.bin", O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd < 0) {
        return 30;
    }

    if (lseek(fd, (off_t)2 * 1024 * 1024 * 1024, SEEK_SET) == (off_t)-1) {
        close(fd);
        return 31;
    }

    char byte = 'X';
    ssize_t written = write(fd, &byte, 1);
    close(fd);

    if (written != 1) {
        const char *marker = getenv("CLOUDIST_FSIZE_MARKER");
        if (marker != NULL) {
            FILE *out = fopen(marker, "w");
            if (out != NULL) {
                fputs("rlimit-fsize-enforced\n", out);
                fclose(out);
            }
        }
        return 0;
    }
    return 91;
}
