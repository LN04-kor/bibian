/* bbnc dump types: 형식은 types.h에 있다. */
#include "types/types_internal.h"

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

static bool is_decl_node(NodeKind k) {
    return k == N_FIELD || k == N_PARAM || k == N_VAR || k == N_RANGE_VAR || k == N_FAIL_VAR || k == N_FUNC ||
           k == N_METHOD;
}

void types_dump(const Typed *t, const Resolved *res, const Ast *ast, const SourceMap *sm, const Interner *in,
                Buf *out) {
    Vec(Entry) es = {0};
    uint32_t main_file = ast_node(ast, ast->root)->span.file;
    for (NodeId id = 1; id < t->node_count; id++) {
        if (!t->expr_type[id] && !is_decl_node(ast_node(ast, id)->kind)) continue;
        if (ast_node(ast, id)->span.file != main_file) continue; /* std 시그니처 */
        Entry e = {ast_node(ast, id)->span.lo, id};
        vec_push(&es, e);
    }
    if (es.len) qsort(es.items, es.len, sizeof *es.items, by_position);
    for (size_t i = 0; i < es.len; i++) {
        NodeId id = es.items[i].id;
        const Node *n = ast_node(ast, id);
        uint32_t line, col;
        source_line_col(sm, n->span, &line, &col);
        buf_printf(out, "%u:%u %s", line, col, node_kind_name(n->kind));
        TypeId ty;
        if (is_decl_node(n->kind)) {
            buf_printf(out, " %s", sym_str(in, n->name));
            ty = typed_decl(t, resolved_decl(res, id));
        } else {
            switch (n->kind) {
            case N_NAME:
            case N_CALL:
            case N_METHOD_CALL:
            case N_FIELD_ACCESS:
            case N_INT:
            case N_FLOAT: buf_printf(out, " %s", sym_str(in, n->name)); break;
            case N_BINARY:
            case N_UNARY: buf_printf(out, " %s", token_kind_text((TokenKind)n->flags)); break;
            default: break;
            }
            ty = t->expr_type[id];
        }
        buf_puts(out, " : ");
        type_string(t->table, in, ty, out);
        buf_putc(out, '\n');
    }
    vec_free(&es);
}
