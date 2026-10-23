#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    FILE *input = fopen("nested/level1/level2/payload.txt", "r");
    if (input == NULL) {
        return 20;
    }

    char line[64];
    int valid = fgets(line, sizeof(line), input) != NULL &&
                strcmp(line, "conteudo-recursivo-de-teste\n") == 0;
    fclose(input);
    if (!valid) {
        return 21;
    }

    const char *marker = getenv("CLOUDIST_COPY_MARKER");
    if (marker == NULL) {
        return 22;
    }

    FILE *out = fopen(marker, "w");
    if (out == NULL) {
        return 23;
    }
    fputs("recursive-copy-ok\n", out);
    fclose(out);
    return 0;
}
