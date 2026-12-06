/* 운영체제와 닿는 코드는 여기에만 둔다. */
#include "base/base.h"

int os_read_file(const char *path, char **out, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    Buf b = {0};
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) buf_push(&b, chunk, n);
    int bad = ferror(f);
    fclose(f);
    if (bad) {
        buf_free(&b);
        return -1;
    }
    if (!b.data) {
        b.data = bbn_malloc(1);
        b.data[0] = '\0';
    }
    *out = b.data;
    *len = b.len;
    return 0;
}
