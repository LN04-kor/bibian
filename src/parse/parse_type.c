/* 타입: 이름 | 라이브러리::이름 | void, 뒤에 []를 여러 번, 맨 뒤에 | Fail */
#include "parse/parse_internal.h"

bool p_at_type_start(const Parser *p) {
    return p_at(p, TK_NAME) || p_at(p, TK_VOID);
}

NodeId p_type(Parser *p, bool allow_fail, bool allow_void) {
    const Token *t = p_peek(p, 0);
    NodeId ty;
    if (t->kind == TK_VOID) {
        p_advance(p);
        if (!allow_void) {
            p_error(p, t->span, "P0007", "'void' can only be a return type");
        }
        ty = p_node(p, N_TYPE_VOID, t->span);
    } else if (t->kind == TK_NAME && p_kind(p, 1) == TK_COLONCOLON) {
        /* geo::Point: 라이브러리 파일의 구조체 */
        p_advance(p);
        p_advance(p);
        const Token *name = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a type name after '::'")) return 0;
        NodeId lib = p_node(p, N_NAME, t->span);
        p_get(p, lib)->name = t->sym;
        ty = p_node(p, N_TYPE_NAME, p_join(t->span, name->span));
        p_get(p, ty)->name = name->sym;
        p_get(p, ty)->a = lib;
    } else if (t->kind == TK_NAME) {
        p_advance(p);
        ty = p_node(p, N_TYPE_NAME, t->span);
        p_get(p, ty)->name = t->sym;
    } else {
        p_error(p, t->span, "P0007", "expected a type");
        return 0;
    }
    while (p_at(p, TK_LBRACKET) && p_kind(p, 1) == TK_RBRACKET) {
        Span s = p_join(p_get(p, ty)->span, p_peek(p, 1)->span);
        p_advance(p);
        p_advance(p);
        NodeId arr = p_node(p, N_TYPE_ARRAY, s);
        p_get(p, arr)->a = ty;
        ty = arr;
    }
    if (allow_fail && p_at(p, TK_PIPE)) {
        p_advance(p);
        const Token *f = p_peek(p, 0);
        if (!p_expect(p, TK_FAIL, "P0007", "expected 'Fail' after '|'")) return ty;
        NodeId fail = p_node(p, N_TYPE_FAIL, p_join(p_get(p, ty)->span, f->span));
        p_get(p, fail)->a = ty;
        ty = fail;
    }
    return ty;
}
