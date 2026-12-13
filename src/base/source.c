/* 원본 파일과 위치 계산 */
#include "base/base.h"

#include <string.h>

void sourcemap_init(SourceMap *sm) {
    memset(sm, 0, sizeof *sm);
}

void sourcemap_free(SourceMap *sm) {
    for (size_t i = 0; i < sm->files.len; i++) {
        Source *s = &sm->files.items[i];
        free(s->path);
        free(s->text);
        free(s->line_starts);
    }
    vec_free(&sm->files);
}

static char *dup_str(const char *s) {
    size_t n = strlen(s);
    char *p = bbn_malloc(n + 1);
    memcpy(p, s, n + 1);
    return p;
}

/* text는 bbn_malloc으로 받은 것, 소유권을 가져간다 */
static uint32_t add_owned(SourceMap *sm, const char *path, char *text, size_t len) {
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF) {
        memmove(text, text + 3, len - 3);
        len -= 3;
        text[len] = '\0';
    }
    Source s;
    s.path = dup_str(path);
    s.text = text;
    s.len = len;
    size_t lines = 1;
    for (size_t i = 0; i < len; i++)
        if (text[i] == '\n') lines++;
    s.line_starts = bbn_malloc(lines * sizeof *s.line_starts);
    s.line_count = 0;
    s.line_starts[s.line_count++] = 0;
    for (size_t i = 0; i < len; i++)
        if (text[i] == '\n') s.line_starts[s.line_count++] = (uint32_t)(i + 1);
    vec_push(&sm->files, s);
    return (uint32_t)(sm->files.len - 1);
}

int source_load(SourceMap *sm, const char *path, uint32_t *out_file) {
    char *text;
    size_t len;
    if (os_read_file(path, &text, &len) != 0) return -1;
    *out_file = add_owned(sm, path, text, len);
    return 0;
}

int source_load_stdin(SourceMap *sm, const char *path, uint32_t *out_file) {
    char *text;
    size_t len;
    if (os_read_stdin(&text, &len) != 0) return -1;
    *out_file = add_owned(sm, path, text, len);
    return 0;
}

uint32_t source_add(SourceMap *sm, const char *path, const char *text, size_t len) {
    char *copy = bbn_malloc(len + 1);
    memcpy(copy, text, len);
    copy[len] = '\0';
    return add_owned(sm, path, copy, len);
}

const Source *source_get(const SourceMap *sm, uint32_t file) {
    return &sm->files.items[file];
}

void source_line_col(const SourceMap *sm, Span span, uint32_t *line, uint32_t *col) {
    const Source *s = source_get(sm, span.file);
    uint32_t pos = span.lo;
    if (pos > s->len) pos = (uint32_t)s->len;
    /* pos 이하에서 가장 큰 줄 시작 (이분 탐색) */
    size_t lo = 0, hi = s->line_count;
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (s->line_starts[mid] <= pos) lo = mid;
        else hi = mid;
    }
    uint32_t c = 1;
    for (uint32_t i = s->line_starts[lo]; i < pos; i++)
        if (((unsigned char)s->text[i] & 0xC0) != 0x80) c++;
    *line = (uint32_t)lo + 1;
    *col = c;
}
