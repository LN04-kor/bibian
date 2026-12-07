/* bbnc dump resolve: 형식은 resolve.h에 있다. */
#include "resolve/resolve.h"

#include <stdlib.h>

typedef struct {
    uint32_t lo;
    NodeId id;
} Entry;

static int by_position(const void *pa, const void *pb) {
    const Entry *a = pa, *b = pb;
    if (a->lo != b->lo) return a->lo < b->lo ? -1 : 1;
    return a->id < b->id ? -1 : a->id > b->id;
}

/* 위치 "줄:열". 덤프하는 파일(main_file)이 아니면 앞에 파일 이름 ("<std::fs>:1:12") */
static uint32_t main_file;

static void put_pos(Buf *out, const SourceMap *sm, Span span) {
    uint32_t line, col;
    if (span.file != main_file) buf_printf(out, "%s:", source_get(sm, span.file)->path);
    source_line_col(sm, span, &line, &col);
    buf_printf(out, "%u:%u", line, col);
}

static void put_decl_name(Buf *out, const Resolved *r, const Interner *in, const Decl *d) {
    if (d->owner) buf_printf(out, "%s.", sym_str(in, resolved_get(r, d->owner)->name));
    buf_puts(out, sym_str(in, d->name));
}

static const char *use_word(NodeKind k) {
    switch (k) {
    case N_CALL:
    case N_METHOD_CALL: return "call";
    case N_TYPE_NAME: return "type";
    case N_STRUCT_LIT: return "lit";
    default: return "name";
    }
}

static const char *jump_word(NodeKind k) {
    return k == N_BREAK ? "break" : "continue";
}

void resolve_dump(const Resolved *r, const Ast *ast, const SourceMap *sm, const Interner *in, Buf *out) {
    Vec(Entry) es = {0};
    main_file = ast_node(ast, ast->root)->span.file;
    for (NodeId id = 1; id < r->node_count; id++) {
        if (!r->decl_of[id] && !r->loop_of[id]) continue;
        if (ast_node(ast, id)->span.file != main_file) continue; /* std 시그니처 */
        Entry e = {ast_node(ast, id)->span.lo, id};
        vec_push(&es, e);
    }
    if (es.len) qsort(es.items, es.len, sizeof *es.items, by_position);

    for (size_t i = 0; i < es.len; i++) {
        NodeId id = es.items[i].id;
        const Node *n = ast_node(ast, id);
        put_pos(out, sm, n->span);
        if (r->loop_of[id]) {
            buf_printf(out, " %s -> loop ", jump_word(n->kind));
            put_pos(out, sm, ast_node(ast, r->loop_of[id])->span);
            buf_putc(out, '\n');
            continue;
        }
        const Decl *d = resolved_get(r, r->decl_of[id]);
        if (d->node == id) {
            buf_printf(out, " decl %s ", decl_kind_name(d->kind));
            put_decl_name(out, r, in, d);
        } else {
            buf_printf(out, " %s %s -> %s", use_word(n->kind), sym_str(in, n->name), decl_kind_name(d->kind));
            if (d->kind != D_BUILTIN) {
                buf_putc(out, ' ');
                put_decl_name(out, r, in, d);
                buf_putc(out, ' ');
                put_pos(out, sm, ast_node(ast, d->node)->span);
            }
        }
        buf_putc(out, '\n');
    }
    vec_free(&es);
}
