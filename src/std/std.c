/* std 모듈 표. 규칙은 std.h 머리말에 있다. */
#include "std/std.h"

#include <string.h>

#include "bbn_std_embed.h"

static const char MARK[] = "//bbn ";
static const char INTRINSIC[] = "intrinsic ";

int std_module_count(void) { return BBN_STD_COUNT; }

const char *std_module_name(int m) { return BBN_STD_NAMES[m]; }

const char *std_module_source(int m) { return (const char *)BBN_STD_SRC[m]; }

int std_module_find(const char *name) {
    for (int m = 0; m < BBN_STD_COUNT; m++)
        if (strcmp(BBN_STD_NAMES[m], name) == 0) return m;
    return -1;
}

/* 소스의 "//bbn " 줄마다 f(줄 내용 시작, 길이, ctx). 줄 내용은 표시 뒤부터 줄 끝('\r' 제외)까지 */
static void each_mark(int m, void (*f)(const char *s, size_t n, void *ctx), void *ctx) {
    const char *p = std_module_source(m);
    while (*p) {
        const char *end = strchr(p, '\n');
        if (!end) end = p + strlen(p);
        if ((size_t)(end - p) >= sizeof MARK - 1 && memcmp(p, MARK, sizeof MARK - 1) == 0) {
            const char *s = p + sizeof MARK - 1;
            const char *e = end;
            while (e > s && (e[-1] == '\r' || e[-1] == ' ')) e--;
            f(s, (size_t)(e - s), ctx);
        }
        p = *end ? end + 1 : end;
    }
}

static bool is_intrinsic(const char *s, size_t n) {
    return n >= sizeof INTRINSIC - 1 && memcmp(s, INTRINSIC, sizeof INTRINSIC - 1) == 0;
}

static void add_signature(const char *s, size_t n, void *ctx) {
    if (is_intrinsic(s, n)) return;
    buf_push(ctx, s, n);
    buf_putc(ctx, '\n');
}

void std_signatures(int m, Buf *out) { each_mark(m, add_signature, out); }

typedef struct {
    const char *name;
    bool found;
} IntrinsicQuery;

static void find_intrinsic(const char *s, size_t n, void *ctx) {
    IntrinsicQuery *q = ctx;
    if (!is_intrinsic(s, n)) return;
    s += sizeof INTRINSIC - 1;
    n -= sizeof INTRINSIC - 1;
    if (strlen(q->name) == n && memcmp(s, q->name, n) == 0) q->found = true;
}

bool std_has_intrinsic(int m, const char *name) {
    IntrinsicQuery q = {name, false};
    each_mark(m, find_intrinsic, &q);
    return q.found;
}
