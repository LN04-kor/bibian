/* bbnc copies: 소스에 적힌 깊은 복사와 이동 위치를 한 줄씩 (Spec 6.4).
 *
 *   <path>:<line>:<col>: copy 'a' (Student)   '='로 소유 값을 깊은 복사 (a는 복사되는 쪽)
 *   <path>:<line>:<col>: move 'a'             '<-'로 변수를 넘김, 또는 지역 변수를 return (자동 이동)
 *
 * 호출 결과를 받는 '<-'(`x <- F()`)는 옮길 변수가 없어 적지 않는다. */
#include "own/own.h"

#include <stdlib.h>

typedef struct {
    Span span;
    bool move;
    NodeId what;
    TypeId type;
} Entry;

typedef struct {
    const Ast *ast;
    const Resolved *res;
    const Typed *typed;
    const SourceMap *sm;
    const Interner *in;
    Vec(Entry) items;
} Report;

static const Node *nd(Report *r, NodeId id) {
    return ast_node(r->ast, id);
}

static bool is_place(Report *r, NodeId v) {
    NodeKind k = nd(r, v)->kind;
    return k == N_NAME || k == N_FIELD_ACCESS || k == N_INDEX;
}

static bool owned(Report *r, TypeId t) {
    return t && type_is_owned(r->typed->table, t);
}

static void add(Report *r, NodeId what, bool move) {
    Entry e = {nd(r, what)->span, move, what, typed_expr(r->typed, what)};
    vec_push(&r->items, e);
}

static void copy_if_owned(Report *r, NodeId v) {
    if (v && is_place(r, v) && owned(r, typed_expr(r->typed, v))) add(r, v, false);
}

static void move_if_name(Report *r, NodeId v) {
    if (v && nd(r, v)->kind == N_NAME) add(r, v, true);
}

static int cmp_entry(const void *a, const void *b) {
    const Entry *x = a, *y = b;
    if (x->span.lo != y->span.lo) return x->span.lo < y->span.lo ? -1 : 1;
    return 0;
}

void report_copies(const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm,
                   const Interner *in, Buf *out) {
    Report r = {ast, res, typed, sm, in, {0}};
    for (NodeId id = 1; id < ast->node_count; id++) {
        const Node *n = nd(&r, id);
        switch (n->kind) {
        case N_VAR:
            if (n->flags & VF_MOVE) move_if_name(&r, n->b);
            else copy_if_owned(&r, n->b);
            break;
        case N_ASSIGN:
            copy_if_owned(&r, n->b);
            break;
        case N_MOVE_ASSIGN:
            move_if_name(&r, n->b);
            break;
        case N_ARG:
            if (n->flags & AF_MOVE) move_if_name(&r, n->a);
            break;
        case N_FIELD_INIT:
            if (n->flags & FIF_MOVE) move_if_name(&r, n->a);
            break;
        case N_RETURN:
            /* 지역 변수의 소유 값을 return하면 자동 이동이다 (빌린 값은 O0011로 이미 막힘) */
            if (n->a && nd(&r, n->a)->kind == N_NAME && owned(&r, typed_expr(typed, n->a))) {
                DeclKind k = resolved_get(res, resolved_decl(res, n->a))->kind;
                if (k == D_LOCAL || k == D_PARAM) add(&r, n->a, true);
            }
            break;
        default:
            break;
        }
    }
    if (r.items.len) qsort(r.items.items, r.items.len, sizeof *r.items.items, cmp_entry);
    Buf ty = {0};
    for (size_t i = 0; i < r.items.len; i++) {
        const Entry *e = &r.items.items[i];
        uint32_t line, col;
        source_line_col(sm, e->span, &line, &col);
        const char *text = source_get(sm, e->span.file)->text + e->span.lo;
        int len = (int)(e->span.hi - e->span.lo);
        buf_printf(out, "%s:%u:%u: %s '%.*s'", source_get(sm, e->span.file)->path, (unsigned)line,
                   (unsigned)col, e->move ? "move" : "copy", len, text);
        if (!e->move) {
            ty.len = 0;
            type_string(typed->table, in, e->type, &ty);
            buf_printf(out, " (%.*s)", (int)ty.len, ty.data);
        }
        buf_putc(out, '\n');
    }
    buf_free(&ty);
    vec_free(&r.items);
}
