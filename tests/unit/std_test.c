/* std 단위 테스트: 내장한 std 모듈 표와 시그니처. 실패하면 위치를 출력하고 1로 끝난다. */
#include "std/std.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                               \
        }                                                                             \
    } while (0)

/* 시그니처 줄의 함수 이름: '(' 바로 앞 낱말 */
static size_t fn_name(const char *line, const char *end, char *out, size_t cap) {
    const char *paren = memchr(line, '(', (size_t)(end - line));
    if (!paren) return 0;
    const char *s = paren;
    while (s > line && (s[-1] == '_' || (s[-1] >= 'a' && s[-1] <= 'z') || (s[-1] >= 'A' && s[-1] <= 'Z') ||
                        (s[-1] >= '0' && s[-1] <= '9')))
        s--;
    size_t n = (size_t)(paren - s);
    if (n == 0 || n + 1 > cap) return 0;
    memcpy(out, s, n);
    out[n] = '\0';
    return n;
}

static void test_table(void) {
    int io = std_module_find("io"), fs = std_module_find("fs");
    CHECK(io >= 0);
    CHECK(fs >= 0);
    CHECK(std_module_find("nope") == -1);
    CHECK(std_module_find("") == -1);
    CHECK(std_module_count() >= 2);
    if (io >= 0) {
        CHECK(strcmp(std_module_name(io), "io") == 0);
        CHECK(std_has_intrinsic(io, "Print"));
        CHECK(std_has_intrinsic(io, "PrintLn"));
        CHECK(!std_has_intrinsic(io, "Prin"));
    }
    if (fs >= 0) {
        CHECK(!std_has_intrinsic(fs, "PrintLn"));
        Buf b = {0};
        std_signatures(fs, &b);
        buf_putc(&b, '\0');
        CHECK(strcmp(b.data, "str | Fail ReadFile(str path)\n") == 0);
        buf_free(&b);
    }
}

/* 모든 모듈: 시그니처마다 짝이 되는 C 함수 bbn_std_<모듈>_<이름>( 이 있다 */
static void test_pairs(void) {
    for (int m = 0; m < std_module_count(); m++) {
        Buf b = {0};
        std_signatures(m, &b);
        buf_putc(&b, '\0');
        const char *src = std_module_source(m);
        for (const char *line = b.data; line && *line;) {
            const char *end = strchr(line, '\n');
            if (!end) end = line + strlen(line);
            char name[128], want[256];
            CHECK(fn_name(line, end, name, sizeof name) > 0);
            snprintf(want, sizeof want, "bbn_std_%s_%s(", std_module_name(m), name);
            if (!strstr(src, want)) {
                fprintf(stderr, "missing C function %s\n", want);
                failures++;
            }
            line = *end ? end + 1 : end;
        }
        buf_free(&b);
    }
}

int main(void) {
    test_table();
    test_pairs();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    return 0;
}
