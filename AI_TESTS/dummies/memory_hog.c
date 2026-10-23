#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const size_t requested = (size_t)2 * 1024U * 1024U * 1024U;
    void *memory = malloc(requested);
    const char *marker = getenv("CLOUDIST_MEMORY_MARKER");

    if (memory == NULL) {
        if (marker != NULL) {
            FILE *out = fopen(marker, "w");
            if (out != NULL) {
                fputs("rlimit-as-enforced\n", out);
                fclose(out);
            }
        }
        return 0;
    }

    free(memory);
    return 90;
}
