/* 문장과 블록 */
#include <string.h>

#include "parse/parse_internal.h"

static NodeId statement(Parser *p);

static NodeId block_inner(Parser *p);

NodeId p_block(Parser *p) {
    if (!p_enter(p, p_peek(p, 0)->span)) return 0;
    NodeId n = block_inner(p);
    p_leave(p);
    return n;
}

static NodeId block_inner(Parser *p) {
    const Token *open = p_peek(p, 0);
    if (!p_expect(p, TK_LBRACE, "P0006", "expected '{'")) return 0;
    NodeId blk = p_node(p, N_BLOCK, open->span);
    NodeVec stmts = {0};
    p_skip_newlines(p);
    while (!p_at(p, TK_RBRACE) && !p_at(p, TK_EOF)) {
        size_t before = p->pos;
        p->failed = false;
        NodeId s = statement(p);
        if (s) vec_push(&stmts, s);
        if (!p->failed && !p_at(p, TK_NEWLINE) && !p_at(p, TK_RBRACE)) {
            if (p_at(p, TK_ELSE))
                p_error(p, p_peek(p, 0)->span, "P0014", "'else' must be on the same line as '}'");
            else
                p_error(p, p_peek(p, 0)->span, "P0009", "expected end of statement");
        }
        if (p->failed) p_sync_statement(p);
        p_skip_newlines(p);
        if (p->pos == before) p_advance(p);
    }
    p->failed = false; /* 문장 단위로 회복했다 */
    const Token *close = p_peek(p, 0);
    if (p_expect(p, TK_RBRACE, "P0006", "expected '}' to close the block"))
        p_get(p, blk)->span = p_join(open->span, close->span);
    p_set_list(p, blk, &stmts);
    vec_free(&stmts);
    return blk;
}

/* '(' 조건 ')' */
static NodeId paren_cond(Parser *p, const char *after) {
    if (!p_at(p, TK_LPAREN)) {
        p_error(p, p_peek(p, 0)->span, "P0003", "expected '(' after '%s'", after);
        return 0;
    }
    p_advance(p);
    NodeId cond = p_expr(p);
    if (!cond) return 0;
    if (!p_expect(p, TK_RPAREN, "P0004", "expected ')'")) return 0;
    return cond;
}

static NodeId if_stmt(Parser *p) {
    const Token *kw = p_advance(p);
    NodeId n = p_node(p, N_IF, kw->span);
    NodeId cond = paren_cond(p, "if");
    if (!cond) return n;
    p_get(p, n)->a = cond;
    p_set_b(p, n, p_block(p));
    if (p->failed) return n;
    if (p_at(p, TK_ELSE)) {
        p_advance(p);
        p_set_c(p, n, p_at(p, TK_IF) ? if_stmt(p) : p_block(p));
    }
    return n;
}

static const char RANGE_FORM[] = "write 'loop range(int i = 0 until n) { }'";

/* 'range' 다음부터: (타입 이름 = 시작 until 끝) 본문. range와 until은 이 자리에서만 낱말로 읽는다. */
static NodeId range_loop(Parser *p, const Token *kw) {
    p_advance(p); /* range */
    p_advance(p); /* ( */
    NodeId n = p_node(p, N_LOOP_RANGE, kw->span);
    NodeId ty = p_type(p, false, false);
    if (!ty) return n;
    const Token *name = p_peek(p, 0);
    if (!p_expect(p, TK_NAME, "P0005", "expected a loop variable name")) return n;
    NodeId var = p_node(p, N_RANGE_VAR, name->span);
    p_get(p, var)->name = name->sym;
    p_get(p, var)->a = ty;
    p_get(p, n)->a = var;
    if (!p_at(p, TK_ASSIGN)) {
        p_error(p, p_peek(p, 0)->span, "P0019", "expected '=' and a start value; %s", RANGE_FORM);
        return n;
    }
    p_advance(p);
    NodeId from = p_expr(p);
    if (!from) return n;
    p_get(p, var)->b = from;
    if (!p_at_word(p, 0, "until")) {
        p_error(p, p_peek(p, 0)->span, "P0019", "expected 'until' and an end value; %s", RANGE_FORM);
        return n;
    }
    p_advance(p);
    NodeId end = p_expr(p);
    if (!end) return n;
    p_get(p, n)->b = end;
    if (!p_expect(p, TK_RPAREN, "P0004", "expected ')'")) return n;
    p_set_c(p, n, p_block(p));
    return n;
}

static NodeId loop_stmt(Parser *p) {
    const Token *kw = p_advance(p);
    if (p_at_word(p, 0, "range") && p_kind(p, 1) == TK_LPAREN) return range_loop(p, kw);
    if (!p_at(p, TK_LPAREN)) {
        p_error(p, p_peek(p, 0)->span, "P0017",
                "expected 'loop range(int i = 0 until n) { }' or 'loop (condition) { }'");
        return 0;
    }
    NodeId n = p_node(p, N_LOOP_WHILE, kw->span);
    NodeId cond = paren_cond(p, "loop");
    if (!cond) return n;
    p_get(p, n)->a = cond;
    p_set_b(p, n, p_block(p));
    return n;
}

/* match (식) { 값, 값 { } ... else { } }: 갈래마다 한 줄에서 시작, else는 맨 끝 */
static NodeId match_stmt(Parser *p) {
    const Token *kw = p_advance(p);
    NodeId n = p_node(p, N_MATCH, kw->span);
    NodeId subj = paren_cond(p, "match");
    if (!subj) return n;
    p_get(p, n)->a = subj;
    if (!p_expect(p, TK_LBRACE, "P0006", "expected '{' after 'match (...)'")) return n;
    NodeVec arms = {0};
    bool seen_else = false;
    p_skip_newlines(p);
    while (!p->failed && !p_at(p, TK_RBRACE) && !p_at(p, TK_EOF)) {
        const Token *start = p_peek(p, 0);
        if (seen_else) {
            p_error(p, start->span, "P0029", "'else' must be the last case of 'match'");
            break;
        }
        NodeId arm = p_node(p, N_MATCH_ARM, start->span);
        NodeVec names = {0};
        if (p_eat(p, TK_ELSE)) {
            p_get(p, arm)->flags |= ARM_ELSE;
            seen_else = true;
        } else {
            for (;;) {
                const Token *v = p_peek(p, 0);
                NodeId nm = 0;
                if (v->kind == TK_NAME) { /* Red, MAX, geo::MAX ('{'를 구조체 리터럴로 읽지 않도록 식으로 읽지 않는다) */
                    p_advance(p);
                    nm = p_node(p, N_NAME, v->span);
                    p_get(p, nm)->name = v->sym;
                    if (p_at(p, TK_COLONCOLON)) {
                        p_advance(p);
                        const Token *name = p_peek(p, 0);
                        if (!p_expect(p, TK_NAME, "P0029", "expected a constant name after '::' in 'match'")) break;
                        NodeId q = p_node(p, N_NAME, p_join(v->span, name->span));
                        p_get(p, q)->name = name->sym;
                        p_get(p, q)->a = nm;
                        nm = q;
                    }
                } else if (v->kind == TK_INT || v->kind == TK_CHAR || v->kind == TK_MINUS || v->kind == TK_FLOAT) { /* 1, 'w', -1 (1.5는 types가 알린다) */
                    nm = p_expr(p);
                    if (!nm) break;
                } else {
                    p_expect(p, TK_NAME, "P0029", "expected a value, a number or 'else' in 'match', like 'Red { }' or '1 { }'");
                    break;
                }
                vec_push(&names, nm);
                if (!p_eat(p, TK_COMMA)) break;
                p_skip_newlines(p);
            }
        }
        p_set_list(p, arm, &names);
        vec_free(&names);
        if (p->failed) break;
        if (!p_at(p, TK_LBRACE)) {
            p_error(p, p_peek(p, 0)->span, "P0029", "expected '{' to start the case");
            break;
        }
        p_set_b(p, arm, p_block(p));
        vec_push(&arms, arm);
        if (p->failed) break;
        if (!p_at(p, TK_NEWLINE) && !p_at(p, TK_RBRACE)) {
            p_error(p, p_peek(p, 0)->span, "P0029", "put each case of 'match' on its own line");
            break;
        }
        p_skip_newlines(p);
    }
    size_t narms = arms.len;
    p_set_list(p, n, &arms);
    vec_free(&arms);
    if (!p->failed && !narms && p_at(p, TK_RBRACE))
        p_error(p, p_peek(p, 0)->span, "P0029", "'match' needs at least one case");
    if (p->failed) {
        /* 오류 뒤에는 match를 닫는 '}'까지 건너뛴다 (다음 문장부터 다시 읽는다) */
        int depth = 1;
        while (!p_at(p, TK_EOF)) {
            if (p_at(p, TK_LBRACE)) depth++;
            if (p_at(p, TK_RBRACE) && --depth == 0) break;
            p_advance(p);
        }
        if (p_at(p, TK_RBRACE)) p_advance(p);
        return n;
    }
    p_expect(p, TK_RBRACE, "P0006", "expected '}' to close 'match'");
    return n;
}

static NodeId free_stmt(Parser *p) {
    const Token *kw = p_advance(p);
    NodeId n = p_node(p, N_FREE, kw->span);
    if (!p_expect(p, TK_LPAREN, "P0003", "expected '(' after 'free'")) return n;
    p_set_a(p, n, p_expr(p));
    p_expect(p, TK_RPAREN, "P0004", "expected ')'");
    return n;
}

static bool at_statement_end(const Parser *p) {
    return p_at(p, TK_NEWLINE) || p_at(p, TK_RBRACE) || p_at(p, TK_EOF);
}

/* NAME NAME, NAME [] ... NAME 이면 선언 */
static bool at_declaration(const Parser *p) {
    if (!p_at(p, TK_NAME)) return false;
    size_t i = 1;
    if (p_kind(p, 1) == TK_COLONCOLON && p_kind(p, 2) == TK_NAME) i = 3; /* geo::Point p = ... */
    while (p_kind(p, i) == TK_LBRACKET && p_kind(p, i + 1) == TK_RBRACKET) i += 2;
    return p_kind(p, i) == TK_NAME;
}

static NodeId declaration(Parser *p) {
    NodeId ty = p_type(p, false, false);
    const Token *name = p_advance(p);
    NodeId n = p_node(p, N_VAR, name->span);
    p_get(p, n)->name = name->sym;
    p_get(p, n)->a = ty;
    if (p_at(p, TK_ARROW)) {
        p_get(p, n)->flags |= VF_MOVE;
    } else if (!p_at(p, TK_ASSIGN)) {
        p_error(p, p_peek(p, 0)->span, "P0009", "expected '=' or '<-' with an initial value");
        return n;
    }
    p_advance(p);
    p_set_b(p, n, p_expr(p));
    return n;
}

static bool is_call(const Parser *p, NodeId e) {
    const Node *n = &p->nodes.items[e];
    return n->kind == N_CALL || n->kind == N_METHOD_CALL || n->kind == N_TRY;
}

static NodeId simple_statement(Parser *p) {
    if (at_declaration(p)) return declaration(p);
    NodeId e = p_expr(p);
    if (!e) return 0;
    if (p_at(p, TK_ASSIGN) || p_at(p, TK_ARROW)) {
        bool move = p_at(p, TK_ARROW);
        p_advance(p);
        NodeId n = p_node(p, move ? N_MOVE_ASSIGN : N_ASSIGN, p_get(p, e)->span);
        NodeId v = p_expr(p);
        p_get(p, n)->a = e;
        p_get(p, n)->b = v;
        return n;
    }
    if (!is_call(p, e)) {
        const Node *x = p_get(p, e);
        if (x->kind == N_NAME && x->a)
            p_error(p, x->span, "P0010", "only calls and assignments can be statements; to call it write '%s::%s(...)'",
                    sym_str(p->in, p_get(p, x->a)->name), sym_str(p->in, x->name));
        else if (x->kind == N_BINARY && x->flags == TK_EQEQ && p_get(p, x->a)->kind == N_NAME && p_get(p, x->b)->kind == N_NAME)
            p_error(p, x->span, "P0010",
                    "only calls and assignments can be statements; did you mean '%s = %s'?",
                    sym_str(p->in, p_get(p, x->a)->name), sym_str(p->in, p_get(p, x->b)->name));
        else
            p_error(p, x->span, "P0010", "only calls and assignments can be statements");
        return 0;
    }
    NodeId n = p_node(p, N_EXPR_STMT, p_get(p, e)->span);
    p_get(p, n)->a = e;
    return n;
}

static NodeId statement(Parser *p) {
    const Token *t = p_peek(p, 0);
    if (p_at_pub_marker(p)) {
        p_error(p, t->span, "P0026", "'pubSOF' and 'pubEOF' go at the top level, outside structs and functions");
        return 0;
    }
    switch (t->kind) {
    case TK_LBRACE:
        return p_block(p);
    case TK_IF:
        return if_stmt(p);
    case TK_ELSE:
        /* 줄바꿈이 문장을 끝내므로 '}' 다음 줄의 else는 if와 이어지지 않는다 */
        p_error(p, t->span, "P0014", "'else' must be on the same line as '}'");
        return 0;
    case TK_LOOP:
        if (p_kind(p, 1) == TK_DOT && p_peek(p, 2)->kind == TK_NAME &&
            strcmp(sym_str(p->in, p_peek(p, 2)->sym), "index") == 0)
            return simple_statement(p);
        return loop_stmt(p);
    case TK_BREAK:
    case TK_CONTINUE:
        p_advance(p);
        return p_node(p, t->kind == TK_BREAK ? N_BREAK : N_CONTINUE, t->span);
    case TK_RETURN: {
        p_advance(p);
        NodeId n = p_node(p, N_RETURN, t->span);
        if (!at_statement_end(p)) p_set_a(p, n, p_expr(p));
        return n;
    }
    case TK_FREE:
        return free_stmt(p);
    case TK_MATCH:
        return match_stmt(p);
    case TK_CONST:
        p_error(p, t->span, "P0030", "'const' goes at the top level, outside functions; use a variable here");
        return 0;

    default:
        return simple_statement(p);
    }
}
