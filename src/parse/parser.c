/* 파서 공통: 토큰 다루기, 노드 만들기, 오류 회복, 파일 */
#include <string.h>

#include "parse/parse_internal.h"

const Token *p_peek(const Parser *p, size_t ahead) {
    size_t i = p->pos + ahead;
    if (i >= p->len) i = p->len - 1; /* 마지막은 EOF */
    return &p->toks[i];
}

TokenKind p_kind(const Parser *p, size_t ahead) {
    return p_peek(p, ahead)->kind;
}

bool p_at_word(const Parser *p, size_t offset, const char *word) {
    const Token *t = p_peek(p, offset);
    return t->kind == TK_NAME && strcmp(sym_str(p->in, t->sym), word) == 0;
}

int p_at_pub_marker(const Parser *p) {
    TokenKind next = p_kind(p, 1);
    if (next != TK_NEWLINE && next != TK_EOF && next != TK_RBRACE) return 0;
    if (p_at_word(p, 0, "pubSOF")) return 1;
    if (p_at_word(p, 0, "pubEOF")) return 2;
    return 0;
}

bool p_at(const Parser *p, TokenKind k) {
    return p_kind(p, 0) == k;
}

const Token *p_advance(Parser *p) {
    const Token *t = p_peek(p, 0);
    if (p->pos < p->len - 1) p->pos++;
    return t;
}

bool p_eat(Parser *p, TokenKind k) {
    if (!p_at(p, k)) return false;
    p_advance(p);
    return true;
}

void p_error(Parser *p, Span at, const char *code, const char *fmt, ...) {
    if (p->failed) return;
    p->failed = true;
    Buf b = {0};
    va_list ap;
    va_start(ap, fmt);
    buf_vprintf(&b, fmt, ap);
    va_end(ap);
    diag_error(p->diags, at, code, "%s", b.data ? b.data : "");
    buf_free(&b);
}

bool p_expect(Parser *p, TokenKind k, const char *code, const char *msg) {
    if (p_eat(p, k)) return true;
    p_error(p, p_peek(p, 0)->span, code, "%s", msg);
    return false;
}

void p_skip_newlines(Parser *p) {
    while (p_at(p, TK_NEWLINE)) p_advance(p);
}

NodeId p_node(Parser *p, NodeKind kind, Span span) {
    Node n;
    memset(&n, 0, sizeof n);
    n.kind = kind;
    n.span = span;
    vec_push(&p->nodes, n);
    return (NodeId)(p->nodes.len - 1);
}

Node *p_get(Parser *p, NodeId id) {
    return &p->nodes.items[id];
}

void p_set_a(Parser *p, NodeId id, NodeId v) {
    p_get(p, id)->a = v;
}

void p_set_b(Parser *p, NodeId id, NodeId v) {
    p_get(p, id)->b = v;
}

void p_set_c(Parser *p, NodeId id, NodeId v) {
    p_get(p, id)->c = v;
}

void p_set_list(Parser *p, NodeId id, const NodeVec *v) {
    Node *n = p_get(p, id);
    n->list = (uint32_t)p->lists.len;
    n->count = (uint32_t)v->len;
    for (size_t i = 0; i < v->len; i++) vec_push(&p->lists, v->items[i]);
}

Span p_join(Span a, Span b) {
    Span s = a;
    if (b.hi > s.hi) s.hi = b.hi;
    return s;
}

void p_sync_statement(Parser *p) {
    int depth = 0;
    while (!p_at(p, TK_EOF)) {
        TokenKind k = p_kind(p, 0);
        if (depth == 0 && k == TK_RBRACE) return;
        if (k == TK_LBRACE) depth++;
        if (k == TK_RBRACE) depth--;
        p_advance(p);
        if (depth == 0 && k == TK_NEWLINE) return;
    }
}

/* 공개 영역 표시 줄 (pubSOF / pubEOF, 문맥 낱말). 처리했으면 true */
static bool pub_marker(Parser *p, const Token **open) {
    int m = p_at_pub_marker(p);
    if (!m) return false;
    const Token *t = p_advance(p);
    if (m == 1) {
        if (*open) {
            p_error(p, t->span, "P0026", "a public region is already open; close it with 'pubEOF' first");
        } else {
            *open = t;
        }
    } else if (!*open) {
        p_error(p, t->span, "P0026", "'pubEOF' has no 'pubSOF' before it; remove it or add 'pubSOF' above");
    } else {
        *open = NULL;
    }
    return true;
}

/* 파일 하나의 항목들을 items 끝에 붙인다.
 * pubSOF와 pubEOF 사이(맨 바깥, 들여쓰기 없음)의 함수·구조체는 pub이다. 영역은 겹칠 수 없고 파일 안에서 닫는다. */
static void file_items(Parser *p, NodeVec *items) {
    bool seen_decl = false;
    const Token *open = NULL; /* 열린 공개 영역의 pubSOF */
    p_skip_newlines(p);
    while (!p_at(p, TK_EOF)) {
        size_t before = p->pos;
        p->failed = false;
        if (pub_marker(p, &open)) {
            if (p->failed) p_sync_statement(p);
            p_skip_newlines(p);
            continue;
        }
        if (open && p_at(p, TK_USE)) {
            p_error(p, p_peek(p, 0)->span, "P0025", "'use' cannot be inside 'pubSOF' ... 'pubEOF'; move it to the top");
        } else if (open && p_at(p, TK_PUB)) {
            diag_warning(p->diags, p_peek(p, 0)->span, "W0002",
                         "'pub' is not needed inside 'pubSOF' ... 'pubEOF'; remove it");
        }
        if (!p->failed && p_at(p, TK_USE) && seen_decl)
            p_error(p, p_peek(p, 0)->span, "P0020", "'use' must come before other declarations; move it to the top");
        else if (!p_at(p, TK_USE))
            seen_decl = true;
        NodeId item = p->failed ? 0 : p_item(p);
        if (item && open) {
            Node *it = p_get(p, item);
            if (it->kind == N_FUNC || it->kind == N_STRUCT || it->kind == N_ENUM || it->kind == N_CONST)
                it->flags |= F_PUB;
        }
        if (item) vec_push(items, item);
        if (p->failed || !p_at(p, TK_NEWLINE)) {
            if (!p->failed && !p_at(p, TK_EOF))
                p_error(p, p_peek(p, 0)->span, "P0009", "expected end of declaration");
            p_sync_statement(p);
            if (p_at(p, TK_RBRACE)) p_advance(p); /* 짝 없는 '}' */
        }
        p_skip_newlines(p);
        if (p->pos == before) p_advance(p); /* 진행 보장 */
    }
    if (open)
        p_error(p, open->span, "P0027", "'pubSOF' is never closed; add 'pubEOF' after the last public declaration");
}

Ast *parse_file(Arena *arena, const TokenList *toks, const Interner *in, Diags *diags) {
    Parser p;
    memset(&p, 0, sizeof p);
    p.toks = toks->items;
    p.len = toks->len;
    p.diags = diags;
    p.in = in;
    p_node(&p, N_NONE, toks->items[0].span); /* 0번 = 없음 */

    NodeId file = p_node(&p, N_FILE, toks->items[0].span);
    NodeVec items = {0};
    file_items(&p, &items);
    p_set_list(&p, file, &items);
    vec_free(&items);

    Ast *ast = arena_alloc(arena, sizeof *ast);
    ast->node_count = p.nodes.len;
    ast->nodes = arena_alloc(arena, p.nodes.len * sizeof *ast->nodes);
    memcpy(ast->nodes, p.nodes.items, p.nodes.len * sizeof *ast->nodes);
    ast->list_len = p.lists.len;
    ast->lists = arena_alloc(arena, (p.lists.len ? p.lists.len : 1) * sizeof *ast->lists);
    if (p.lists.len) memcpy(ast->lists, p.lists.items, p.lists.len * sizeof *ast->lists);
    ast->root = file;
    vec_free(&p.nodes);
    vec_free(&p.lists);
    return ast;
}

void parse_externs(Arena *arena, Ast *ast, const TokenList *toks, const Interner *in, Diags *diags, NodeId use) {
    Parser p;
    memset(&p, 0, sizeof p);
    p.toks = toks->items;
    p.len = toks->len;
    p.diags = diags;
    p.in = in;
    for (size_t i = 0; i < ast->node_count; i++) vec_push(&p.nodes, ast->nodes[i]);
    for (size_t i = 0; i < ast->list_len; i++) vec_push(&p.lists, ast->lists[i]);

    const Node *file = &ast->nodes[ast->root];
    NodeVec items = {0};
    for (uint32_t i = 0; i < file->count; i++) vec_push(&items, ast->lists[file->list + i]);
    p_skip_newlines(&p);
    while (!p_at(&p, TK_EOF)) {
        size_t before = p.pos;
        p.failed = false;
        NodeId item = p_extern_item(&p, use);
        if (item && !p.failed) vec_push(&items, item);
        if (!p.failed && !p_at(&p, TK_NEWLINE) && !p_at(&p, TK_EOF))
            p_error(&p, p_peek(&p, 0)->span, "P0009", "expected end of a std signature");
        if (p.failed) p_sync_statement(&p);
        p_skip_newlines(&p);
        if (p.pos == before) p_advance(&p);
    }
    p_set_list(&p, ast->root, &items);
    vec_free(&items);

    ast->node_count = p.nodes.len;
    ast->nodes = arena_alloc(arena, p.nodes.len * sizeof *ast->nodes);
    memcpy(ast->nodes, p.nodes.items, p.nodes.len * sizeof *ast->nodes);
    ast->list_len = p.lists.len;
    ast->lists = arena_alloc(arena, (p.lists.len ? p.lists.len : 1) * sizeof *ast->lists);
    if (p.lists.len) memcpy(ast->lists, p.lists.items, p.lists.len * sizeof *ast->lists);
    vec_free(&p.nodes);
    vec_free(&p.lists);
}

/* 기존 AST로 파서를 채운다 (뒤에 붙이기용) */
static void parser_from_ast(Parser *p, const Ast *ast, const TokenList *toks, const Interner *in, Diags *diags) {
    memset(p, 0, sizeof *p);
    p->toks = toks->items;
    p->len = toks->len;
    p->diags = diags;
    p->in = in;
    for (size_t i = 0; i < ast->node_count; i++) vec_push(&p->nodes, ast->nodes[i]);
    for (size_t i = 0; i < ast->list_len; i++) vec_push(&p->lists, ast->lists[i]);
}

/* 파서의 노드·목록을 AST로 옮긴다 */
static void parser_to_ast(Parser *p, Arena *arena, Ast *ast) {
    ast->node_count = p->nodes.len;
    ast->nodes = arena_alloc(arena, p->nodes.len * sizeof *ast->nodes);
    memcpy(ast->nodes, p->nodes.items, p->nodes.len * sizeof *ast->nodes);
    ast->list_len = p->lists.len;
    ast->lists = arena_alloc(arena, (p->lists.len ? p->lists.len : 1) * sizeof *ast->lists);
    if (p->lists.len) memcpy(ast->lists, p->lists.items, p->lists.len * sizeof *ast->lists);
    vec_free(&p->nodes);
    vec_free(&p->lists);
}

struct ParseMore {
    Parser p;
    NodeVec items; /* 루트 N_FILE 목록 */
    NodeId root;
};

ParseMore *parse_more_begin(const Ast *ast, const Interner *in, Diags *diags) {
    ParseMore *m = bbn_calloc(1, sizeof *m);
    TokenList none = {0};
    parser_from_ast(&m->p, ast, &none, in, diags);
    m->root = ast->root;
    const Node *file = &ast->nodes[ast->root];
    for (uint32_t i = 0; i < file->count; i++) vec_push(&m->items, ast->lists[file->list + i]);
    return m;
}

void parse_more_file(ParseMore *m, const TokenList *toks) {
    m->p.toks = toks->items;
    m->p.len = toks->len;
    m->p.pos = 0;
    m->p.failed = false;
    m->p.depth = 0;
    file_items(&m->p, &m->items);
}

size_t parse_more_item_count(const ParseMore *m) {
    return m->items.len;
}

NodeId parse_more_item(const ParseMore *m, size_t i) {
    return m->items.items[i];
}

Node *parse_more_node(ParseMore *m, NodeId id) {
    return &m->p.nodes.items[id];
}

NodeId parse_more_child(const ParseMore *m, const Node *n, uint32_t i) {
    return m->p.lists.items[n->list + i];
}

void parse_more_end(ParseMore *m, Arena *arena, Ast *ast) {
    p_set_list(&m->p, m->root, &m->items);
    vec_free(&m->items);
    parser_to_ast(&m->p, arena, ast);
    free(m);
}

bool p_enter(Parser *p, Span at) {
    if (p->depth >= P_MAX_DEPTH) {
        if (!p->too_deep)
            p_error(p, at, "P0023", "nesting is too deep (more than %d levels); split the expression or block",
                    (int)P_MAX_DEPTH);
        p->too_deep = true;
        p->failed = true;
        return false;
    }
    p->depth++;
    return true;
}

void p_leave(Parser *p) {
    p->depth--;
}
