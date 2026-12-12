/* std 단위 테스트: 내장한 std 모듈 표와 시그니처. 실패하면 위치를 출력하고 1로 끝난다. */
#include "std/std.h"

#include "lex/lex.h"
#include "parse/parse.h"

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
        CHECK(strcmp(b.data, "str | Fail ReadFile(str path)\nvoid | Fail WriteFile(str path, str data)\n"
                  "u8[] | Fail ReadBytes(str path)\nvoid | Fail WriteBytes(str path, u8[] data)\n"
                         "void | Fail AppendFile(str path, str data)\nvoid | Fail Remove(str path)\n"
                         "void | Fail Rename(str from, str to)\nvoid | Fail MakeDir(str path)\n"
                         "str[] | Fail ListDir(str path)\n") == 0);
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

/* 소스를 읽고 std_attach. 외부 함수 개수를 돌려주고, 마지막 외부 함수를 *last에 */
static int attach_count(const char *text, NodeId *last, const Ast **out_ast, int *errors) {
    static Arena arena;
    static Interner in;
    static SourceMap sm;
    static bool init;
    if (!init) {
        arena_init(&arena);
        interner_init(&in);
        sourcemap_init(&sm);
        init = true;
    }
    Diags d;
    diag_init(&d);
    uint32_t f = source_add(&sm, "t.bbn", text, strlen(text));
    TokenList toks = lex_file(&arena, &sm, f, &in, &d);
    Ast *ast = parse_file(&arena, &toks, &in, &d);
    std_attach(&arena, ast, &sm, &in, &d);
    *errors = diag_error_count(&d);
    int n = 0;
    *last = 0;
    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId id = ast_child(ast, file, i);
        const Node *fn = ast_node(ast, id);
        if (fn->kind == N_FUNC && (fn->flags & FF_EXTERN)) {
            n++;
            *last = id;
        }
    }
    *out_ast = ast;
    return n;
}

static void test_attach(void) {
    NodeId last;
    const Ast *ast;
    int errors;
    CHECK(attach_count("use std::fs\nvoid Main() {\n}\n", &last, &ast, &errors) == 9); /* ReadFile ... ListDir */
    CHECK(errors == 0);
    if (last) {
        const Node *fn = ast_node(ast, last);
        CHECK(fn->b == 0);
        CHECK(fn->count == 1); /* 마지막은 ListDir(path) */
        CHECK(ast_node(ast, fn->c)->kind == N_USE);
        CHECK(ast_node(ast, fn->a)->kind == N_TYPE_FAIL);
    }
    /* io에는 intrinsic만 있다 (Scan 전) — 모듈의 외부 함수 수만큼 */
    int io = std_module_find("io");
    Buf b = {0};
    std_signatures(io, &b);
    int io_funcs = 0;
    for (size_t i = 0; i < b.len; i++) io_funcs += b.data[i] == '\n';
    buf_free(&b);
    CHECK(attach_count("use std::io\nvoid Main() {\n}\n", &last, &ast, &errors) == io_funcs);
    /* 같은 모듈 두 번, 없는 모듈: 한 번만 붙고 오류는 resolve가 낸다 */
    CHECK(attach_count("use std::fs\nuse std::fs\nuse std::nope\nvoid Main() {\n}\n", &last, &ast, &errors) == 9);
    CHECK(errors == 0);
}

int main(void) {
    test_table();
    test_pairs();
    test_attach();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    return 0;
}
