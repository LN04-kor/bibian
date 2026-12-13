/* 운영체제와 닿는 코드는 여기에만 둔다. */
#include "base/base.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int read_all(FILE *f, bool close, char **out, size_t *len) {
    Buf b = {0};
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) buf_push(&b, chunk, n);
    int bad = ferror(f);
    if (close) fclose(f);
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

int os_read_file(const char *path, char **out, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    return read_all(f, true, out, len);
}

int os_read_stdin(char **out, size_t *len) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY); /* \r\n을 그대로: 열 위치가 디스크 파일과 같아야 한다 */
#endif
    return read_all(stdin, false, out, len);
}
