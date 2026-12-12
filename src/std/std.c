/* std 모듈 표. 규칙은 std.h 머리말에 있다. */
#include "std/std.h"

#include <string.h>

#include "bbn_std_embed.h"
#include "lex/lex.h"
#include "parse/parse.h"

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

typedef struct {
    const char *name;
    bool found;
} FunctionQuery;

/* 시그니처 줄의 함수 이름: '(' 바로 앞 낱말 */
static void find_function(const char *s, size_t n, void *ctx) {
    FunctionQuery *q = ctx;
    if (is_intrinsic(s, n)) {
        s += sizeof INTRINSIC - 1;
        n -= sizeof INTRINSIC - 1;
    } else {
        const char *paren = memchr(s, '(', n);
        if (!paren) return;
        const char *b = paren;
        while (b > s && b[-1] != ' ') b--;
        n = (size_t)(paren - b);
        s = b;
    }
    if (strlen(q->name) == n && memcmp(s, q->name, n) == 0) q->found = true;
}

bool std_has_function(int m, const char *name) {
    FunctionQuery q = {name, false};
    each_mark(m, find_function, &q);
    return q.found;
}

int std_use_module(const Ast *ast, const Interner *in, NodeId use) {
    const Node *n = ast_node(ast, use);
    if (n->kind != N_USE || (n->flags & UF_FILE) || n->count != 2) return -1;
    if (strcmp(sym_str(in, ast_node(ast, ast_child(ast, n, 0))->name), "std") != 0) return -1;
    /* 모듈은 둘째 낱말로 찾는다 (name은 'as'로 바뀐 이름일 수 있다) */
    return std_module_find(sym_str(in, ast_node(ast, ast_child(ast, n, 1))->name));
}

void std_attach(Arena *arena, Ast *ast, SourceMap *sm, Interner *in, Diags *diags) {
    bool seen[BBN_STD_COUNT ? BBN_STD_COUNT : 1] = {0};
    /* 붙이는 동안 N_FILE 목록이 바뀌므로 use 노드를 먼저 모은다 */
    Vec(NodeId) uses = {0};
    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId id = ast_child(ast, file, i);
        if (ast_node(ast, id)->kind == N_USE) vec_push(&uses, id);
    }
    for (size_t i = 0; i < uses.len; i++) {
        int m = std_use_module(ast, in, uses.items[i]);
        if (m < 0 || seen[m]) continue;
        seen[m] = true;
        Buf text = {0}, path = {0};
        std_signatures(m, &text);
        if (!text.len) {
            buf_free(&text);
            continue;
        }
        buf_printf(&path, "<std::%s>", std_module_name(m));
        uint32_t f = source_add(sm, path.data, text.data, text.len);
        TokenList toks = lex_file(arena, sm, f, in, diags);
        parse_externs(arena, ast, &toks, in, diags, uses.items[i]);
        buf_free(&text);
        buf_free(&path);
    }
    vec_free(&uses);
}
