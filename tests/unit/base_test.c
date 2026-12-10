/* base 모듈 단위 테스트. 실패하면 위치를 출력하고 1로 끝난다. */
#include "base/base.h"

#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static Span at(uint32_t file, const char *text, const char *needle) {
    const char *p = strstr(text, needle);
    uint32_t lo = (uint32_t)(p - text);
    Span s = {file, lo, lo + (uint32_t)strlen(needle)};
    return s;
}

static void test_line_col_crlf(void) {
    SourceMap sm;
    sourcemap_init(&sm);
    const char *text = "a\r\nb";
    uint32_t f = source_add(&sm, "t.bbn", text, strlen(text));
    uint32_t line, col;
    source_line_col(&sm, at(f, source_get(&sm, f)->text, "b"), &line, &col);
    CHECK(line == 2);
    CHECK(col == 1);
    sourcemap_free(&sm);
}

static void test_line_col_utf8(void) {
    SourceMap sm;
    sourcemap_init(&sm);
    const char *text = "가나x";
    uint32_t f = source_add(&sm, "t.bbn", text, strlen(text));
    uint32_t line, col;
    source_line_col(&sm, at(f, source_get(&sm, f)->text, "x"), &line, &col);
    CHECK(line == 1);
    CHECK(col == 3);
    sourcemap_free(&sm);
}

static void test_bom_skipped(void) {
    SourceMap sm;
    sourcemap_init(&sm);
    const char *text = "\xEF\xBB\xBFint";
    uint32_t f = source_add(&sm, "t.bbn", text, strlen(text));
    const Source *s = source_get(&sm, f);
    CHECK(s->len == 3);
    CHECK(strcmp(s->text, "int") == 0);
    uint32_t line, col;
    source_line_col(&sm, at(f, s->text, "int"), &line, &col);
    CHECK(line == 1 && col == 1);
    sourcemap_free(&sm);
}

static void test_diag_format(void) {
    SourceMap sm;
    sourcemap_init(&sm);
    const char *text = "x\ny z";
    uint32_t f = source_add(&sm, "t.bbn", text, strlen(text));
    Diags d;
    diag_init(&d);
    /* 늦게 보고해도 위치 순으로 출력된다 */
    diag_warning(&d, at(f, text, "z"), "W0001", "late %s", "warn");
    diag_error(&d, at(f, text, "x"), "E0000", "boom");
    CHECK(diag_error_count(&d) == 1);

    char *buf = NULL;
    size_t size = 0;
    FILE *out = tmpfile();
    CHECK(out != NULL);
    if (out) {
        diag_print(&d, &sm, out);
        size = (size_t)ftell(out);
        rewind(out);
        buf = calloc(size + 1, 1);
        CHECK(fread(buf, 1, size, out) == size);
        fclose(out);
        CHECK(strcmp(buf, "t.bbn:1:1: error[E0000]: boom\n"
                          "t.bbn:2:3: warning[W0001]: late warn\n") == 0);
        if (strcmp(buf, "t.bbn:1:1: error[E0000]: boom\nt.bbn:2:3: warning[W0001]: late warn\n") != 0)
            fprintf(stderr, "got: [%s]\n", buf);
        free(buf);
    }
    diag_free(&d);
    sourcemap_free(&sm);
}

static void test_intern_same(void) {
    Interner in;
    interner_init(&in);
    Sym a = intern(&in, "count", 5);
    Sym b = intern(&in, "countx", 5); /* 앞 5글자만 */
    Sym c = intern(&in, "other", 5);
    CHECK(a != 0);
    CHECK(a == b);
    CHECK(a != c);
    CHECK(strcmp(sym_str(&in, a), "count") == 0);
    CHECK(sym_len(&in, c) == 5);
    /* 표가 커져도 같은 번호 */
    char name[16];
    for (int i = 0; i < 5000; i++) {
        int n = snprintf(name, sizeof name, "n%d", i);
        intern(&in, name, (size_t)n);
    }
    CHECK(intern(&in, "count", 5) == a);
    CHECK(intern(&in, "n4999", 5) == intern(&in, "n4999", 5));
    interner_free(&in);
}

static void test_arena_and_buf(void) {
    Arena a;
    arena_init(&a);
    for (int i = 0; i < 1000; i++) {
        unsigned char *p = arena_alloc(&a, 100);
        CHECK(((uintptr_t)p % 16) == 0);
        CHECK(p[0] == 0 && p[99] == 0);
    }
    void *big = arena_alloc(&a, 1 << 20);
    CHECK(big != NULL);
    CHECK(strcmp(arena_strndup(&a, "hello!", 5), "hello") == 0);
    arena_free(&a);

    Buf b = {0};
    buf_puts(&b, "a");
    buf_printf(&b, "%d-%s", 42, "x");
    buf_putc(&b, '!');
    CHECK(strcmp(b.data, "a42-x!") == 0);
    CHECK(b.len == 6);
    char tail[129];
    memset(tail, 'z', sizeof tail - 1);
    tail[sizeof tail - 1] = '\0';
    buf_printf(&b, "%s", tail);
    CHECK(b.len == 6 + strlen(tail));
    CHECK(memcmp(b.data, "a42-x!", 6) == 0);
    CHECK(strcmp(b.data + 6, tail) == 0);
    buf_free(&b);
    buf_printf(&b, "%s", "first");
    CHECK(strcmp(b.data, "first") == 0);
    buf_free(&b);

    Vec(int) v = {0};
    for (int i = 0; i < 100; i++) vec_push(&v, i);
    CHECK(v.len == 100 && v.items[99] == 99);
    vec_free(&v);
}

int main(void) {
    test_line_col_crlf();
    test_line_col_utf8();
    test_bom_skipped();
    test_diag_format();
    test_intern_same();
    test_arena_and_buf();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("base_test: ok\n");
    return 0;
}
