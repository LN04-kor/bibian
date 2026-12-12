/* 식: C와 같은 우선순위
 *   ||  <  &&  <  == !=  <  < <= > >=  <  + - | ^  <  * / % << >> &  <  단항 ! - ~ try  <  후위 . [] ()  <  기본
 *   비트 연산은 Go처럼 산술과 같은 층에 둔다 (C처럼 비교보다 낮으면 'x & 1 == 0'이 틀리게 묶인다).
 * 괄호 묶음 '(식)' 안에서는 줄바꿈을 건너뛰지 않는다. 인자 목록, 배열·구조체 리터럴 안에서는 건너뛴다. */
#include <string.h>

#include "parse/parse_internal.h"

static NodeId unary(Parser *p);

static NodeId binary(Parser *p, NodeId left, const Token *op, NodeId right) {
    NodeId n = p_node(p, N_BINARY, p_join(p_get(p, left)->span, p_get(p, right)->span));
    p_get(p, n)->flags = op->kind;
    p_get(p, n)->a = left;
    p_get(p, n)->b = right;
    return n;
}

static int precedence(TokenKind k) {
    switch (k) {
    case TK_OROR: return 1;
    case TK_ANDAND: return 2;
    case TK_EQEQ: case TK_NOTEQ: return 3;
    case TK_LT: case TK_LTEQ: case TK_GT: case TK_GTEQ: return 4;
    case TK_PLUS: case TK_MINUS: case TK_PIPE: case TK_CARET: return 5;
    case TK_STAR: case TK_SLASH: case TK_PERCENT: case TK_SHL: case TK_SHR: case TK_AMP: return 6;
    default: return 0;
    }
}

/* 왼쪽으로 묶이는 사슬 a + b + c ...는 고리마다 AST가 한 단계 깊어진다 */
static NodeId binary_expr(Parser *p, int min_prec) {
    NodeId left = unary(p);
    if (!left) return 0;
    uint32_t entered = 0;
    for (;;) {
        const Token *op = p_peek(p, 0);
        int prec = precedence(op->kind);
        if (prec == 0 || prec < min_prec) break;
        if (!p_enter(p, op->span)) {
            left = 0;
            break;
        }
        entered++;
        p_advance(p);
        NodeId right = binary_expr(p, prec + 1);
        if (!right) {
            left = 0;
            break;
        }
        left = binary(p, left, op, right);
    }
    p->depth -= entered;
    return left;
}

NodeId p_expr(Parser *p) {
    return binary_expr(p, 1);
}

void p_args(Parser *p, NodeId call) {
    NodeVec args = {0};
    p_skip_newlines(p);
    while (!p_at(p, TK_RPAREN)) {
        const Token *start = p_peek(p, 0);
        uint32_t flags = 0;
        if (p_eat(p, TK_ARROW)) flags |= AF_MOVE;
        else if (p_eat(p, TK_MUT)) flags |= AF_MUT;
        NodeId v = p_expr(p);
        if (!v) break;
        NodeId arg = p_node(p, N_ARG, p_join(start->span, p_get(p, v)->span));
        p_get(p, arg)->a = v;
        p_get(p, arg)->flags = flags;
        vec_push(&args, arg);
        p_skip_newlines(p);
        if (!p_eat(p, TK_COMMA)) break;
        p_skip_newlines(p);
    }
    if (!p->failed) {
        const Token *close = p_peek(p, 0);
        if (p_expect(p, TK_RPAREN, "P0004", "expected ')' after arguments"))
            p_get(p, call)->span = p_join(p_get(p, call)->span, close->span);
    }
    p_set_list(p, call, &args);
    vec_free(&args);
}

static NodeId struct_literal_rest(Parser *p, const Token *name, NodeId lib);

static NodeId postfix(Parser *p, NodeId e) {
    for (;;) {
        if (p_at(p, TK_COLONCOLON)) { /* io::F(...): 라이브러리 함수 호출 */
            const Token *colons = p_advance(p);
            if (p_get(p, e)->kind != N_NAME || p_get(p, e)->a) {
                p_error(p, colons->span, "P0024", "only a library name can come before '::', like 'io::PrintLn(...)'");
                return 0;
            }
            const Token *name = p_peek(p, 0);
            if (!p_expect(p, TK_NAME, "P0005", "expected a function name after '::'")) return 0;
            if (p_at(p, TK_LBRACE)) { /* geo::Point{...} */
                e = struct_literal_rest(p, name, e);
                if (!e) return 0;
                continue;
            }
            if (p_at(p, TK_DOT)) { /* geo::Color.Red: 라이브러리의 enum 값 */
                NodeId t = p_node(p, N_TYPE_NAME, p_join(p_get(p, e)->span, name->span));
                p_get(p, t)->name = name->sym;
                p_get(p, t)->a = e;
                e = t;
                continue;
            }
            if (!p_at(p, TK_LPAREN)) { /* geo::MAX: 라이브러리의 const (이름 해석이 확인한다) */
                NodeId v = p_node(p, N_NAME, p_join(p_get(p, e)->span, name->span));
                p_get(p, v)->name = name->sym;
                p_get(p, v)->a = e;
                e = v;
                continue;
            }
            p_advance(p);
            NodeId m = p_node(p, N_METHOD_CALL, p_join(p_get(p, e)->span, name->span));
            p_get(p, m)->a = e;
            p_get(p, m)->name = name->sym;
            p_get(p, m)->flags = MCF_PATH;
            p_args(p, m);
            if (p->failed) return 0;
            e = m;
        } else if (p_at(p, TK_DOT)) {
            p_advance(p);
            const Token *name = p_peek(p, 0);
            if (!p_expect(p, TK_NAME, "P0005", "expected a field or method name after '.'")) return 0;
            if (p_at(p, TK_LPAREN)) {
                p_advance(p);
                NodeId m = p_node(p, N_METHOD_CALL, p_join(p_get(p, e)->span, name->span));
                p_get(p, m)->a = e;
                p_get(p, m)->name = name->sym;
                p_args(p, m);
                if (p->failed) return 0;
                e = m;
            } else {
                NodeId f = p_node(p, N_FIELD_ACCESS, p_join(p_get(p, e)->span, name->span));
                p_get(p, f)->a = e;
                p_get(p, f)->name = name->sym;
                e = f;
            }
        } else if (p_at(p, TK_LBRACKET)) {
            p_advance(p);
            NodeId idx = p_expr(p);
            if (!idx) return 0;
            const Token *close = p_peek(p, 0);
            if (!p_expect(p, TK_RBRACKET, "P0016", "expected ']'")) return 0;
            NodeId n = p_node(p, N_INDEX, p_join(p_get(p, e)->span, close->span));
            p_get(p, n)->a = e;
            p_get(p, n)->b = idx;
            e = n;
        } else if (p_at(p, TK_LPAREN)) {
            Node *callee = p_get(p, e);
            if (callee->kind != N_NAME) {
                p_error(p, p_peek(p, 0)->span, "P0012", "only names and methods can be called");
                return 0;
            }
            p_advance(p);
            /* 이름 노드를 호출 노드로 바꾼다 */
            callee->kind = N_CALL;
            p_args(p, e);
            if (p->failed) return 0;
        } else {
            return e;
        }
    }
}

static NodeId literal(Parser *p, NodeKind kind) {
    const Token *t = p_advance(p);
    NodeId n = p_node(p, kind, t->span);
    p_get(p, n)->name = t->sym;
    return n;
}

static NodeId array_literal(Parser *p) {
    const Token *open = p_advance(p);
    NodeId n = p_node(p, N_ARRAY_LIT, open->span);
    NodeVec elems = {0};
    p_skip_newlines(p);
    while (!p_at(p, TK_RBRACKET)) {
        const Token *start = p_peek(p, 0);
        uint32_t flags = p_eat(p, TK_ARROW) ? AF_MOVE : 0;
        NodeId v = p_expr(p);
        if (!v) break;
        NodeId el = p_node(p, N_ARG, p_join(start->span, p_get(p, v)->span));
        p_get(p, el)->a = v;
        p_get(p, el)->flags = flags;
        vec_push(&elems, el);
        p_skip_newlines(p);
        if (!p_eat(p, TK_COMMA)) break;
        p_skip_newlines(p);
    }
    const Token *close = p_peek(p, 0);
    if (!p->failed && p_expect(p, TK_RBRACKET, "P0016", "expected ']' to close the array"))
        p_get(p, n)->span = p_join(open->span, close->span);
    p_set_list(p, n, &elems);
    vec_free(&elems);
    return p->failed ? 0 : n;
}

/* 이름 '{' 다음부터. lib는 geo::Point{...}의 라이브러리 이름 노드 (없으면 0) */
static NodeId struct_literal_rest(Parser *p, const Token *name, NodeId lib) {
    p_advance(p); /* '{' */
    Span start = lib ? p_join(p_get(p, lib)->span, name->span) : name->span;
    NodeId n = p_node(p, N_STRUCT_LIT, start);
    p_get(p, n)->name = name->sym;
    p_get(p, n)->a = lib;
    NodeVec fields = {0};
    p_skip_newlines(p);
    while (!p_at(p, TK_RBRACE)) {
        const Token *f = p_peek(p, 0);
        if (!p_expect(p, TK_NAME, "P0005", "expected a field name")) break;
        if (!p_expect(p, TK_COLON, "P0015", "expected ':' after the field name")) break;
        uint32_t flags = p_eat(p, TK_ARROW) ? FIF_MOVE : 0;
        NodeId v = p_expr(p);
        if (!v) break;
        NodeId fi = p_node(p, N_FIELD_INIT, f->span);
        p_get(p, fi)->name = f->sym;
        p_get(p, fi)->flags = flags;
        p_get(p, fi)->a = v;
        vec_push(&fields, fi);
        p_skip_newlines(p);
        if (!p_eat(p, TK_COMMA)) break;
        p_skip_newlines(p);
    }
    const Token *close = p_peek(p, 0);
    if (!p->failed && p_expect(p, TK_RBRACE, "P0006", "expected '}' to close the struct literal"))
        p_get(p, n)->span = p_join(start, close->span);
    p_set_list(p, n, &fields);
    vec_free(&fields);
    return p->failed ? 0 : n;
}

static NodeId primary(Parser *p) {
    const Token *t = p_peek(p, 0);
    switch (t->kind) {
    case TK_NAME:
        if (p_kind(p, 1) == TK_LBRACE) return struct_literal_rest(p, p_advance(p), 0);
        return literal(p, N_NAME);
    case TK_INT: return literal(p, N_INT);
    case TK_FLOAT: return literal(p, N_FLOAT);
    case TK_CHAR: return literal(p, N_CHAR);
    case TK_STR: return literal(p, N_STR);
    case TK_TRUE:
    case TK_FALSE: {
        p_advance(p);
        NodeId n = p_node(p, N_BOOL, t->span);
        p_get(p, n)->flags = t->kind == TK_TRUE;
        return n;
    }
    case TK_LPAREN: {
        p_advance(p);
        NodeId e = p_expr(p);
        if (!e) return 0;
        if (!p_expect(p, TK_RPAREN, "P0004", "expected ')'")) return 0;
        return e;
    }
    case TK_LBRACKET:
        return array_literal(p);
    case TK_FAIL: {
        p_advance(p);
        NodeId n = p_node(p, N_FAIL_LIT, t->span);
        if (!p_expect(p, TK_LPAREN, "P0003", "expected '(' after 'Fail'")) return 0;
        NodeId msg = p_expr(p);
        if (!msg) return 0;
        const Token *close = p_peek(p, 0);
        if (!p_expect(p, TK_RPAREN, "P0004", "expected ')'")) return 0;
        p_get(p, n)->a = msg;
        p_get(p, n)->span = p_join(t->span, close->span);
        return n;
    }
    default:
        p_error(p, t->span, "P0008", "expected an expression");
        return 0;
    }
}

static NodeId try_expr(Parser *p) {
    const Token *kw = p_advance(p);
    NodeId call = postfix(p, primary(p));
    if (!call) return 0;
    NodeKind ck = p_get(p, call)->kind;
    if (ck != N_CALL && ck != N_METHOD_CALL) {
        p_error(p, kw->span, "P0011", "'try' must be followed by a call");
        return 0;
    }
    NodeId n = p_node(p, N_TRY, p_join(kw->span, p_get(p, call)->span));
    p_get(p, n)->a = call;
    if (p_at(p, TK_OR)) {
        p_advance(p);
        if (p_at(p, TK_LBRACE)) {
            p_set_c(p, n, p_block(p));
        } else if (p_at(p, TK_LPAREN) && p_kind(p, 1) == TK_NAME && p_kind(p, 2) == TK_NAME) {
            /* or (str why) { } : 실패 이유를 블록 안의 변수로 받는다 */
            p_advance(p);
            const Token *ty = p_advance(p);
            const Token *name = p_advance(p);
            if (strcmp(sym_str(p->in, ty->sym), "str") != 0) {
                p_error(p, ty->span, "P0031", "the failure reason is a 'str'; write 'or (str %s) { ... }'",
                        sym_str(p->in, name->sym));
                return 0;
            }
            if (!p_expect(p, TK_RPAREN, "P0004", "expected ')'")) return 0;
            if (!p_at(p, TK_LBRACE)) {
                p_error(p, p_peek(p, 0)->span, "P0031", "expected '{' after 'or (str %s)'; the reason is read in a block",
                        sym_str(p->in, name->sym));
                return 0;
            }
            NodeId var = p_node(p, N_FAIL_VAR, name->span);
            p_get(p, var)->name = name->sym;
            NodeVec one = {0};
            vec_push(&one, var);
            p_set_list(p, n, &one);
            vec_free(&one);
            p_set_c(p, n, p_block(p));
        } else if (p_at(p, TK_LPAREN) && p_kind(p, 1) == TK_NAME && p_kind(p, 2) == TK_RPAREN &&
                   p_kind(p, 3) == TK_LBRACE) {
            const Token *name = p_peek(p, 1);
            p_error(p, name->span, "P0031", "write the type of the failure reason: 'or (str %s) { ... }'",
                    sym_str(p->in, name->sym));
            return 0;
        } else if (p_at(p, TK_NAME) && p_kind(p, 1) == TK_LBRACE && p_kind(p, 2) != TK_RBRACE &&
                   !(p_kind(p, 2) == TK_NAME && p_kind(p, 3) == TK_COLON)) {
            /* 'or e {' : 블록 앞 이름은 없다 (구조체 리터럴 'or P{x: 1}'과 구분) */
            const Token *name = p_peek(p, 0);
            p_error(p, name->span, "P0022", "to read the failure reason write 'or (str %s) { ... }'", sym_str(p->in, name->sym));
            return 0;
        } else {
            NodeId v = p_expr(p);
            if (!v) return 0;
            p_get(p, n)->b = v;
        }
    }
    return n;
}

static NodeId unary_inner(Parser *p);

static NodeId unary(Parser *p) {
    if (!p_enter(p, p_peek(p, 0)->span)) return 0;
    NodeId n = unary_inner(p);
    p_leave(p);
    return n;
}

static NodeId unary_inner(Parser *p) {
    const Token *t = p_peek(p, 0);
    if (t->kind == TK_BANG || t->kind == TK_MINUS || t->kind == TK_TILDE) {
        p_advance(p);
        NodeId v = unary(p);
        if (!v) return 0;
        NodeId n = p_node(p, N_UNARY, p_join(t->span, p_get(p, v)->span));
        p_get(p, n)->flags = t->kind;
        p_get(p, n)->a = v;
        return n;
    }
    if (t->kind == TK_TRY) return try_expr(p);
    NodeId e = primary(p);
    if (!e) return 0;
    return postfix(p, e);
}
