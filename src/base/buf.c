/* 문자열 버퍼 */
#include "base/base.h"

#include <string.h>

static void buf_reserve(Buf *b, size_t extra) {
    size_t need = b->len + extra + 1;
    if (need <= b->cap) return;
    size_t n = b->cap ? b->cap * 2 : 64;
    while (n < need) n *= 2;
    b->data = bbn_realloc(b->data, n);
    b->cap = n;
}

void buf_push(Buf *b, const char *s, size_t n) {
    buf_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void buf_puts(Buf *b, const char *s) {
    buf_push(b, s, strlen(s));
}

void buf_putc(Buf *b, char c) {
    buf_push(b, &c, 1);
}

void buf_vprintf(Buf *b, const char *fmt, va_list ap) {
    buf_reserve(b, 0);
    size_t available = b->cap - b->len;
    va_list copy;
    va_copy(copy, ap);
    int n = vsnprintf(b->data + b->len, available, fmt, copy);
    va_end(copy);
    if (n >= 0 && (size_t)n >= available) {
        buf_reserve(b, (size_t)n);
        available = b->cap - b->len;
        n = vsnprintf(b->data + b->len, available, fmt, ap);
    }
    if (n >= 0 && (size_t)n < available)
        b->len += (size_t)n;
    else
        b->data[b->len] = '\0';
}

void buf_printf(Buf *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    buf_vprintf(b, fmt, ap);
    va_end(ap);
}

void buf_free(Buf *b) {
    free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}
