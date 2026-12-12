/* 항목: 구조체, 함수 (메서드는 구조체 안) */
#include <string.h>

#include "parse/parse_internal.h"

/* '(' 다음부터: 매개변수 목록과 ')' */
static void params(Parser *p, NodeId fn) {
    NodeVec v = {0};
    if (!p_at(p, TK_RPAREN)) {
        for (;;) {
            const Token *mut = p_at(p, TK_MUT) ? p_advance(p) : NULL;
            NodeId ty = p_type(p, false, false);
            if (!ty) break;
            const Token *name = p_peek(p, 0);
            if (!p_expect(p, TK_NAME, "P0005", "expected a parameter name")) break;
            NodeId prm = p_node(p, N_PARAM, name->span);
            p_get(p, prm)->name = name->sym;
            p_get(p, prm)->a = ty;
            if (mut) p_get(p, prm)->flags |= PF_MUT;
            if (p_at(p, TK_ARROW)) {
                p_get(p, prm)->span = p_join(p_get(p, prm)->span, p_advance(p)->span);
                p_get(p, prm)->flags |= PF_MOVE;
                if (mut) p_error(p, mut->span, "P0013", "a parameter is either 'mut' or '<-', not both");
            }
            vec_push(&v, prm);
            if (!p_eat(p, TK_COMMA)) break;
        }
    }
    p_expect(p, TK_RPAREN, "P0001", "expected ')' after parameters");
    p_set_list(p, fn, &v);
    vec_free(&v);
}

/* 반환 타입과 이름을 읽은 뒤, '(' 부터 본문 끝까지 */
static NodeId function_rest(Parser *p, NodeKind kind, NodeId ret, const Token *name, uint32_t flags) {
    NodeId fn = p_node(p, kind, name->span);
    p_get(p, fn)->name = name->sym;
    p_get(p, fn)->a = ret;
    p_get(p, fn)->flags = flags;
    p_advance(p); /* '(' */
    params(p, fn);
    if (p->failed) return fn;
    NodeId body = p_block(p);
    p_get(p, fn)->b = body;
    return fn;
}

static NodeId struct_decl(Parser *p) {
    p_advance(p); /* struct */
    const Token *name = p_peek(p, 0);
    if (!p_expect(p, TK_NAME, "P0005", "expected a struct name")) return 0;
    NodeId st = p_node(p, N_STRUCT, name->span);
    p_get(p, st)->name = name->sym;
    if (!p_expect(p, TK_LBRACE, "P0006", "expected '{' after the struct name")) return st;
    NodeVec members = {0};
    p_skip_newlines(p);
    while (!p_at(p, TK_RBRACE) && !p_at(p, TK_EOF)) {
        p->failed = false;
        size_t before = p->pos;
        const Token *start = p_peek(p, 0);
        uint32_t flags = 0;
        if (p_at_pub_marker(p)) {
            p_error(p, start->span, "P0026", "'pubSOF' and 'pubEOF' go at the top level, outside structs and functions");
        } else if (p_at(p, TK_PUB)) {
            /* 멤버마다 공개를 정하지 않는다: pub struct의 필드와 메서드는 모두 공개된다 */
            p_error(p, start->span, "P0025",
                    "'pub' cannot mark a member; members of a 'pub struct' are all public, so mark the struct");
        }
        if (!p->failed && p_eat(p, TK_MUT)) flags |= MF_MUT;
        if (p_at(p, TK_NAME) && (p_kind(p, 1) == TK_NEWLINE || p_kind(p, 1) == TK_RBRACE)) {
            const char *nm = sym_str(p->in, start->sym);
            p_error(p, start->span, "P0002", "expected a field type before '%s'; write '<type> %s'", nm, nm);
        }
        if (!p->failed) {
            NodeId ty = p_type(p, true, true);
            const Token *mname = p_peek(p, 0);
            if (ty && p_expect(p, TK_NAME, "P0005", "expected a field or method name")) {
                if (p_at(p, TK_LPAREN)) {
                    vec_push(&members, function_rest(p, N_METHOD, ty, mname, flags));
                } else {
                    if (flags & MF_MUT) p_error(p, start->span, "P0018", "'mut' can only mark a method");
                    NodeId f = p_node(p, N_FIELD, mname->span);
                    p_get(p, f)->name = mname->sym;
                    p_get(p, f)->a = ty;
                    vec_push(&members, f);
                }
            }
        }
        if (!p->failed && !p_at(p, TK_NEWLINE) && !p_at(p, TK_RBRACE))
            p_error(p, p_peek(p, 0)->span, "P0009", "expected end of member");
        if (p->failed) p_sync_statement(p);
        p_skip_newlines(p);
        if (p->pos == before) p_advance(p);
    }
    p->failed = false; /* 멤버 단위로 회복했다 */
    p_expect(p, TK_RBRACE, "P0006", "expected '}' to close the struct");
    p_set_list(p, st, &members);
    vec_free(&members);
    return st;
}

/* enum 이름 { 값, 값, ... }: 값 사이는 쉼표, 줄바꿈은 자유, 끝 쉼표 허용 */
static NodeId enum_decl(Parser *p) {
    p_advance(p); /* enum */
    const Token *name = p_peek(p, 0);
    if (!p_expect(p, TK_NAME, "P0005", "expected an enum name")) return 0;
    NodeId en = p_node(p, N_ENUM, name->span);
    p_get(p, en)->name = name->sym;
    if (!p_expect(p, TK_LBRACE, "P0006", "expected '{' after the enum name")) return en;
    NodeVec vals = {0};
    p_skip_newlines(p);
    if (p_at(p, TK_RBRACE))
        p_error(p, p_peek(p, 0)->span, "P0028", "an enum needs at least one value, like 'enum %s { A, B }'",
                sym_str(p->in, name->sym));
    while (!p->failed && !p_at(p, TK_RBRACE)) {
        const Token *v = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0028", "expected a value name in the enum")) break;
        NodeId val = p_node(p, N_ENUM_VALUE, v->span);
        p_get(p, val)->name = v->sym;
        vec_push(&vals, val);
        p_skip_newlines(p);
        if (!p_eat(p, TK_COMMA)) {
            if (!p_at(p, TK_RBRACE))
                p_error(p, p_peek(p, 0)->span, "P0028", "expected ',' between enum values");
            break;
        }
        p_skip_newlines(p);
    }
    p_set_list(p, en, &vals);
    vec_free(&vals);
    if (!p->failed) p_expect(p, TK_RBRACE, "P0006", "expected '}' to close the enum");
    return en;
}

/* const 타입 이름 = 식 */
static NodeId const_decl(Parser *p) {
    p_advance(p); /* const */
    NodeId ty = p_type(p, false, false);
    if (!ty) return 0;
    const Token *name = p_peek(p, 0);
    if (!p_expect(p, TK_NAME, "P0005", "expected a constant name, like 'const int MAX = 100'")) return 0;
    NodeId n = p_node(p, N_CONST, name->span);
    p_get(p, n)->name = name->sym;
    p_get(p, n)->a = ty;
    if (!p_at(p, TK_ASSIGN)) {
        p_error(p, p_peek(p, 0)->span, "P0030", "a constant needs '=' and a value, like 'const int %s = 100'",
                sym_str(p->in, name->sym));
        return n;
    }
    p_advance(p);
    p_set_b(p, n, p_expr(p));
    return n;
}

/* use std::io [{ A, B }]  또는  use "file.bbn" */
static NodeId use_decl(Parser *p) {
    const Token *kw = p_advance(p);
    NodeId n = p_node(p, N_USE, kw->span);
    NodeVec segs = {0};
    if (p_at(p, TK_STR)) {
        /* 라이브러리 이름(파일 이름에서 .bbn을 뺀 것)은 modules_load가 채운다 */
        const Token *path = p_advance(p);
        NodeId s = p_node(p, N_USE_SEG, path->span);
        p_get(p, s)->name = path->sym;
        vec_push(&segs, s);
        p_get(p, n)->flags |= UF_FILE;
        p_get(p, n)->span = p_join(kw->span, path->span);
    }
    for (;;) {
        if (p_get(p, n)->flags & UF_FILE) break;
        const Token *seg = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a library name like 'std::io' or a file path in quotes")) break;
        NodeId s = p_node(p, N_USE_SEG, seg->span);
        p_get(p, s)->name = seg->sym;
        p_get(p, n)->name = seg->sym; /* 별칭 = 마지막 낱말 */
        p_get(p, n)->span = p_join(kw->span, seg->span);
        vec_push(&segs, s);
        if (p_at(p, TK_DOT) && p_kind(p, 1) == TK_NAME) {
            p_error(p, p_peek(p, 0)->span, "P0024", "library paths use '::'; write 'use %s::%s'",
                    sym_str(p->in, seg->sym), sym_str(p->in, p_peek(p, 1)->sym));
            break;
        }
        if (!p_eat(p, TK_COLONCOLON)) break;
    }
    p_set_list(p, n, &segs);
    vec_free(&segs);
    /* use "lib/rules.bbn" as r, use std::text as t: 이 파일 안에서 쓸 라이브러리 이름. 'as'는 이 자리에서만 낱말이다 */
    if (!p->failed && p_at(p, TK_NAME) && strcmp(sym_str(p->in, p_peek(p, 0)->sym), "as") == 0) {
        p_advance(p);
        const Token *alias = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a library name after 'as', like 'use \"rules.bbn\" as r'"))
            return n;
        p_get(p, n)->name = alias->sym;
        p_get(p, n)->flags |= UF_ALIAS;
        p_get(p, n)->span = p_join(kw->span, alias->span);
    }
    if (p->failed || !p_at(p, TK_LBRACE)) return n;
    const Token *open = p_advance(p);
    NodeId lst = p_node(p, N_USE_LIST, open->span);
    NodeVec items = {0};
    p_skip_newlines(p);
    if (p_at(p, TK_RBRACE)) {
        p_error(p, p_peek(p, 0)->span, "P0021", "empty list; remove '{}' to use the whole library");
    }
    while (!p->failed && !p_at(p, TK_RBRACE)) {
        const Token *it = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a function or struct name in the list")) break;
        NodeId item = p_node(p, N_USE_ITEM, it->span);
        p_get(p, item)->name = it->sym;
        vec_push(&items, item);
        p_skip_newlines(p);
        if (!p_eat(p, TK_COMMA)) break;
        p_skip_newlines(p);
    }
    p_set_list(p, lst, &items);
    vec_free(&items);
    p_get(p, n)->b = lst;
    if (!p->failed) p_expect(p, TK_RBRACE, "P0006", "expected '}' to close the list");
    return n;
}

NodeId p_extern_item(Parser *p, NodeId use) {
    NodeId ret = p_type(p, true, true);
    if (!ret) return 0;
    const Token *name = p_peek(p, 0);
    if (!p_expect(p, TK_NAME, "P0005", "expected a function name")) return 0;
    if (!p_at(p, TK_LPAREN)) {
        p_error(p, p_peek(p, 0)->span, "P0013", "expected '(' after the function name");
        return 0;
    }
    NodeId fn = p_node(p, N_FUNC, name->span);
    p_get(p, fn)->name = name->sym;
    p_get(p, fn)->a = ret;
    p_get(p, fn)->flags = FF_EXTERN;
    p_get(p, fn)->c = use;
    p_advance(p); /* '(' */
    params(p, fn);
    if (p->failed) return fn;
    const Node *f = p_get(p, fn);
    for (uint32_t i = 0; i < f->count; i++) {
        const Node *prm = p_get(p, p->lists.items[f->list + i]);
        if (prm->flags & PF_MOVE) p_error(p, prm->span, "P0013", "a std function cannot take a moved parameter");
        if (prm->flags & PF_MUT) p_error(p, prm->span, "P0013", "a std function cannot take a 'mut' parameter");
    }
    return fn;
}

NodeId p_item(Parser *p) {
    if (p_at(p, TK_USE)) return use_decl(p);
    uint32_t flags = 0;
    if (p_at(p, TK_PUB)) {
        const Token *pub = p_advance(p);
        flags = F_PUB;
        if (!p_at(p, TK_STRUCT) && !p_at(p, TK_ENUM) && !p_at(p, TK_CONST) && !p_at_type_start(p)) {
            p_error(p, pub->span, "P0025", "'pub' can only mark a function, a struct, an enum or a const");
            return 0;
        }
    }
    if (p_at(p, TK_STRUCT)) {
        NodeId st = struct_decl(p);
        if (st) p_get(p, st)->flags |= flags;
        return st;
    }
    if (p_at(p, TK_CONST)) {
        NodeId c = const_decl(p);
        if (c) p_get(p, c)->flags |= flags;
        return c;
    }
    if (p_at(p, TK_ENUM)) {
        NodeId en = enum_decl(p);
        if (en) p_get(p, en)->flags |= flags;
        return en;
    }
    if (p_at_type_start(p)) {
        NodeId ret = p_type(p, true, true);
        if (!ret) return 0;
        const Token *name = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a function name")) return 0;
        if (!p_at(p, TK_LPAREN)) {
            p_error(p, p_peek(p, 0)->span, "P0013",
                    "expected '(' after the function name; only functions, structs, enums and consts can be declared at top level");
            return 0;
        }
        return function_rest(p, N_FUNC, ret, name, flags);
    }
    p_error(p, p_peek(p, 0)->span, "P0013", "expected a function, struct, enum or const declaration");
    return 0;
}
