/* 타입 검사. 규칙은 types.h 머리말에 있다. */
#include "types/types_internal.h"

#include <stdint.h>
#include <string.h>

enum {
    EX_UNDER_TRY = 1u << 0,  /* 바로 위가 try */
    EX_ORBLOCK_OK = 1u << 1, /* or { } 를 받을 수 있는 자리 (문장, 대입 값, 선언 값) */
    EX_ORBLOCK_DECL = 1u << 3, /* 선언 값: or { } 블록이 반드시 빠져나가야 한다 (변수에 값이 없으므로) */
    EX_FAIL_OK = 1u << 2,    /* Fail(...)을 쓸 수 있는 자리 (| Fail 함수의 return) */
};

typedef struct {
    const Ast *ast;
    const Resolved *res;
    const SourceMap *sm;
    Interner *in;
    Diags *diags;
    TypeTable tt;
    TypeId *expr_type;
    TypeId *decl_type;
    DeclId *callee;
    NodeId func; /* 검사 중인 함수·메서드 */
    TypeId ret;  /* 그 반환 타입 */
    int tries;   /* 지금 문장의 try 수 */
    Buf names[4];
    int name_ring;
    ConstValue *consts;   /* DeclId → const 값 */
    uint64_t *case_value; /* NodeId → 정수 match 갈래 값 */
    int const_depth;      /* 계산 중인 const 사슬 길이 (재귀가 스택을 넘지 않게) */
    uint8_t *const_state; /* DeclId → 0 아직, 1 계산 중(순환 확인), 2 끝 */
} Checker;

/* ---------- 도움 함수 ---------- */

static const Node *nd(Checker *c, NodeId id) {
    return ast_node(c->ast, id);
}

static const char *sym(Checker *c, Sym s) {
    return sym_str(c->in, s);
}

/* 진단용 타입 이름. 한 진단에 넷까지 동시에 쓸 수 있다. */
static const char *ts(Checker *c, TypeId t) {
    Buf *b = &c->names[c->name_ring++ % 4];
    b->len = 0;
    type_string(&c->tt, c->in, t, b);
    buf_putc(b, '\0');
    return b->data;
}

/* 노드의 원문 (짧고 한 줄일 때만). 고칠 방법 안내에 쓴다. */
static const char *src_text(Checker *c, NodeId id) {
    Span sp = nd(c, id)->span;
    const Source *s = source_get(c->sm, sp.file);
    size_t n = sp.hi - sp.lo;
    if (n == 0 || n > 40 || memchr(s->text + sp.lo, '\n', n)) return "...";
    Buf *b = &c->names[c->name_ring++ % 4];
    b->len = 0;
    buf_push(b, s->text + sp.lo, n);
    buf_putc(b, '\0');
    return b->data;
}

static TypeKind kind_of(Checker *c, TypeId t) {
    return type_info(&c->tt, t)->kind;
}

static TypeId set_type(Checker *c, NodeId id, TypeId t) {
    c->expr_type[id] = t;
    return t;
}

static DeclId decl_of(Checker *c, NodeId id) {
    return resolved_decl(c->res, id);
}

static const Decl *decl(Checker *c, DeclId d) {
    return resolved_get(c->res, d);
}

static bool is_int_lit(Checker *c, NodeId id);

/* got을 want 자리에 쓸 수 있는지. 아니면 T0001. */
static bool expect(Checker *c, NodeId at, TypeId got, TypeId want) {
    if (got == want || got == T_ERROR || want == T_ERROR || want == 0) return true;
    const char *g = ts(c, got), *w = ts(c, want);
    if (want == T_FLOAT && is_int_lit(c, at))
        diag_error(c->diags, nd(c, at)->span, "T0001", "cannot use 'int' as 'float'; write '%s.0'", src_text(c, at));
    else if (type_is_numeric(got) && type_is_numeric(want))
        diag_error(c->diags, nd(c, at)->span, "T0001", "cannot use '%s' as '%s'; convert with 'ToType(%s, %s)'", g, w,
                   src_text(c, at), w);
    else if (kind_of(c, got) == TY_ENUM && want == T_INT)
        diag_error(c->diags, nd(c, at)->span, "T0001", "cannot use '%s' as 'int'; get its position with 'ToType(%s, int)'", g,
                   src_text(c, at));
    else
        diag_error(c->diags, nd(c, at)->span, "T0001", "cannot use '%s' as '%s'", g, w);
    return false;
}

/* ---------- 타입 표기 ---------- */

static TypeId type_of_node(Checker *c, NodeId id) {
    if (!id) return T_ERROR;
    const Node *n = nd(c, id);
    switch (n->kind) {
    case N_TYPE_VOID: return T_VOID;
    case N_TYPE_ARRAY: {
        TypeId e = type_of_node(c, n->a);
        if (e == T_VOID) {
            diag_error(c->diags, n->span, "T0001", "an array cannot hold 'void'");
            return T_ERROR;
        }
        return type_array(&c->tt, e);
    }
    case N_TYPE_FAIL: return type_fail_union(&c->tt, type_of_node(c, n->a));
    case N_TYPE_NAME: {
        const Decl *d = decl(c, decl_of(c, id));
        if (d->kind == D_STRUCT) return type_struct(&c->tt, decl_of(c, id));
        if (d->kind == D_ENUM) return type_enum(&c->tt, decl_of(c, id));
        return type_of_builtin(d->builtin);
    }
    default: return T_ERROR;
    }
}

/* ---------- 식 ---------- */

static TypeId expr(Checker *c, NodeId id, TypeId want, unsigned fl);
static void stmt(Checker *c, NodeId id);

static TypeId check(Checker *c, NodeId id, TypeId want) {
    TypeId t = expr(c, id, want, 0);
    expect(c, id, t, want);
    return t;
}

static bool is_int_lit(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    return n->kind == N_INT || (n->kind == N_UNARY && n->flags == TK_MINUS && nd(c, n->a)->kind == N_INT);
}

/* neg: 앞에 '-'가 붙은 리터럴 (-128은 i8에 들어간다) */
static TypeId int_literal(Checker *c, NodeId id, TypeId want, bool neg) {
    const Node *n = nd(c, id);
    TypeId t = type_is_integer(want) ? want : T_INT; /* float 자리에는 1.0처럼 실수 리터럴을 쓴다 (예외 없음) */
    uint64_t v;
    bool over = !lex_int_value(sym(c, n->name), &v);
    int64_t lo;
    uint64_t hi;
    type_int_range(t, &lo, &hi);
    uint64_t limit = neg && lo < 0 ? (uint64_t)INT64_MAX + 1 - (uint64_t)(INT64_MAX + lo + 1) : hi;
    if (over || v > limit) {
        if (t == T_INT)
            diag_error(c->diags, n->span, "T0002", "integer literal %s%s does not fit in 'int'", neg ? "-" : "",
                       sym(c, n->name));
        else
            diag_error(c->diags, n->span, "T0002", "integer literal %s%s does not fit in '%s' (%lld to %llu)",
                       neg ? "-" : "", sym(c, n->name), ts(c, t), (long long)lo, (unsigned long long)hi);
    }
    return t;
}

static const char *op_text(const Node *n) {
    return token_kind_text((TokenKind)n->flags);
}

static TypeId binary(Checker *c, NodeId id, TypeId want) {
    const Node *n = nd(c, id);
    TokenKind op = (TokenKind)n->flags;
    if (op == TK_ANDAND || op == TK_OROR) {
        check(c, n->a, T_BOOL);
        check(c, n->b, T_BOOL);
        return T_BOOL;
    }
    if (op == TK_SHL || op == TK_SHR) { /* 미는 횟수는 어떤 정수 타입이든 된다. 결과는 왼쪽 타입 */
        TypeId ta = expr(c, n->a, type_is_integer(want) ? want : 0, 0);
        TypeId tb = expr(c, n->b, 0, 0);
        if (ta == T_ERROR || tb == T_ERROR) return T_ERROR;
        if (!type_is_integer(ta)) {
            diag_error(c->diags, n->span, "T0003", "operator '%s' cannot be used on '%s'", op_text(n), ts(c, ta));
            return T_ERROR;
        }
        if (!type_is_integer(tb)) {
            diag_error(c->diags, nd(c, n->b)->span, "T0003", "the shift count must be an integer, not '%s'", ts(c, tb));
            return T_ERROR;
        }
        return ta;
    }
    bool bits = op == TK_AMP || op == TK_PIPE || op == TK_CARET;
    bool arith = bits || op == TK_PLUS || op == TK_MINUS || op == TK_STAR || op == TK_SLASH || op == TK_PERCENT;
    TypeId hint = arith && type_is_numeric(want) ? want : 0;
    TypeId ta, tb, t;
    if (hint) {
        ta = check(c, n->a, hint);
        tb = check(c, n->b, hint);
        t = hint;
        if (ta == T_ERROR || tb == T_ERROR) return T_ERROR;
    } else if (is_int_lit(c, n->a) && !is_int_lit(c, n->b)) {
        tb = expr(c, n->b, 0, 0);
        ta = expr(c, n->a, tb, 0);
        if (!expect(c, n->a, ta, tb)) return T_ERROR;
        t = tb;
    } else {
        ta = expr(c, n->a, 0, 0);
        tb = expr(c, n->b, ta, 0);
        if (!expect(c, n->b, tb, ta)) return T_ERROR;
        t = ta;
    }
    if (t == T_ERROR) return T_ERROR;
    bool ok;
    if (arith) ok = (op == TK_PERCENT || bits) ? type_is_integer(t) : type_is_numeric(t);
    else if (op == TK_EQEQ || op == TK_NOTEQ) ok = type_is_numeric(t) || t == T_BOOL || t == T_STR || kind_of(c, t) == TY_ENUM;
    else ok = type_is_numeric(t); /* < <= > >= */
    if (!ok) {
        const char *hint = "";
        if (t == T_BOOL && op == TK_AMP) hint = "; use '&&' for a bool";
        else if (t == T_BOOL && op == TK_PIPE) hint = "; use '||' for a bool";
        else if (t == T_BOOL && op == TK_CARET) hint = "; use '!=' for a bool";
        diag_error(c->diags, n->span, "T0003", "operator '%s' cannot be used on '%s'%s", op_text(n), ts(c, t), hint);
        return T_ERROR;
    }
    return arith ? t : T_BOOL;
}

static TypeId unary(Checker *c, NodeId id, TypeId want) {
    const Node *n = nd(c, id);
    if (n->flags == TK_BANG) {
        check(c, n->a, T_BOOL);
        return T_BOOL;
    }
    if (n->flags == TK_TILDE) {
        TypeId t = expr(c, n->a, type_is_integer(want) ? want : 0, 0);
        if (t != T_ERROR && !type_is_integer(t)) {
            diag_error(c->diags, n->span, "T0003", "operator '~' cannot be used on '%s'%s", ts(c, t),
                       t == T_BOOL ? "; use '!' for a bool" : "");
            return T_ERROR;
        }
        return t;
    }
    TypeId t = expr(c, n->a, type_is_numeric(want) ? want : 0, 0);
    if (t == T_ERROR) return T_ERROR;
    if (!(type_is_integer(t) && !type_is_unsigned(t)) && t != T_FLOAT) {
        diag_error(c->diags, n->span, "T0003", "operator '-' cannot be used on '%s'", ts(c, t));
        return T_ERROR;
    }
    return t;
}

static NodeId arg_value(Checker *c, const Node *call, uint32_t i) {
    return nd(c, ast_child(c->ast, call, i))->a;
}

static void args_unchecked(Checker *c, const Node *call) {
    for (uint32_t i = 0; i < call->count; i++) expr(c, arg_value(c, call, i), 0, 0);
}

static const char *callee_name(Checker *c, NodeId call);

/* 함수·메서드 선언 fn의 매개변수와 인자를 맞춘다. 반환 타입을 돌려준다. */
static TypeId call_user(Checker *c, NodeId at, const Node *call, NodeId fn) {
    const Node *f = nd(c, fn);
    c->callee[at] = decl_of(c, fn);
    if (call->count != f->count) {
        diag_error(c->diags, nd(c, at)->span, "T0004", "'%s' takes %u argument%s, but %u %s given", callee_name(c, at),
                   f->count, f->count == 1 ? "" : "s", call->count, call->count == 1 ? "was" : "were");
        args_unchecked(c, call);
    } else {
        for (uint32_t i = 0; i < call->count; i++) {
            NodeId prm = ast_child(c->ast, f, i);
            check(c, arg_value(c, call, i), c->decl_type[decl_of(c, prm)]);
        }
    }
    return c->decl_type[decl_of(c, fn)];
}

/* ToType(값, 타입). 바꿀 수 있는 것: 숫자 ↔ 숫자 (정수는 범위 검사, 실패는 실행 중 오류),
 * str → 숫자 타입 (해석. 바깥 데이터라 '| Fail': try가 필요하다), 숫자·bool → str, enum → int (순서 번호). */
static TypeId to_type(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    if (n->count != 2) {
        diag_error(c->diags, n->span, "T0004", "'ToType' takes 2 arguments, a value and a type, but %u %s given",
                   n->count, n->count == 1 ? "was" : "were");
        if (n->count) expr(c, arg_value(c, n, 0), 0, 0);
        return T_ERROR;
    }
    NodeId v = arg_value(c, n, 0), tn = arg_value(c, n, 1);
    TypeId t = expr(c, v, 0, 0);
    DeclId td = decl_of(c, tn);
    if (!td) return T_ERROR; /* resolve가 알렸다 */
    const Decl *tdl = decl(c, td);
    TypeId to = tdl->kind == D_BUILTIN ? type_of_builtin(tdl->builtin)
                : tdl->kind == D_STRUCT ? type_struct(&c->tt, td)
                                        : type_enum(&c->tt, td);
    const char *tos = ts(c, to);
    if (tdl->kind != D_BUILTIN || to == T_BOOL) {
        if (tdl->kind == D_ENUM)
            diag_error(c->diags, nd(c, tn)->span, "T0005",
                       "'ToType' cannot convert to enum '%s'; write a value like '%s.%s'", tos, tos,
                       sym(c, nd(c, ast_child(c->ast, nd(c, tdl->node), 0))->name));
        else
            diag_error(c->diags, nd(c, tn)->span, "T0005",
                       "'ToType' cannot convert to '%s'; it converts to a number or 'str'%s", tos,
                       to == T_BOOL ? " (for a bool, compare: 'x != 0')" : "");
        return T_ERROR;
    }
    if (t == T_ERROR) return to;
    const char *froms = ts(c, t);
    bool ok;
    if (to == T_STR) ok = type_is_numeric(t) || t == T_BOOL;
    else if (kind_of(c, t) == TY_ENUM) ok = to == T_INT;
    else if (t == T_STR) ok = type_is_numeric(to);
    else ok = type_is_numeric(t);
    if (!ok) {
        const char *hint = "";
        if (t == to) hint = "; it is already a 'str', copy it with 'str y = x'";
        else if (t == T_BOOL) hint = "; a bool does not convert to a number, use 'if'";
        else if (kind_of(c, t) == TY_ENUM) hint = "; an enum converts only to 'int' (its position)";
        diag_error(c->diags, nd(c, v)->span, "T0005", "'ToType' cannot convert '%s' to '%s'%s", froms, tos, hint);
    }
    if (ok && t == T_STR) return type_fail_union(&c->tt, to); /* 글자가 숫자가 아닐 수 있다 */
    return to;
}

/* Clamp(x, lo, hi): 같은 숫자 타입 셋. 타입은 리터럴이 아닌 첫 인자(모두 리터럴이면 int)를 따른다 */
static TypeId clamp_builtin(Checker *c, NodeId id, TypeId want) {
    const Node *n = nd(c, id);
    if (n->count != 3) {
        diag_error(c->diags, n->span, "T0004", "'Clamp' takes 3 arguments, a value, a minimum and a maximum, but %u %s given",
                   n->count, n->count == 1 ? "was" : "were");
        args_unchecked(c, n);
        return T_ERROR;
    }
    NodeId v[3] = {arg_value(c, n, 0), arg_value(c, n, 1), arg_value(c, n, 2)};
    int lead = 0;
    while (lead < 3 && is_int_lit(c, v[lead])) lead++;
    if (lead == 3) lead = 0;
    TypeId t = expr(c, v[lead], type_is_numeric(want) ? want : 0, 0);
    if (t == T_ERROR) {
        for (int i = 0; i < 3; i++)
            if (i != lead) expr(c, v[i], 0, 0);
        return T_ERROR;
    }
    if (!type_is_numeric(t)) {
        diag_error(c->diags, nd(c, v[lead])->span, "T0005", "'Clamp' takes numbers, not '%s'", ts(c, t));
        return T_ERROR;
    }
    bool ok = true;
    for (int i = 0; i < 3; i++)
        if (i != lead && !expect(c, v[i], expr(c, v[i], t, 0), t)) ok = false;
    return ok ? t : T_ERROR;
}

/* Min, Max: 같은 숫자 타입 둘 (정수 리터럴은 다른 쪽 타입을 따른다). Abs: 부호 있는 정수나 float */
static TypeId math_builtin(Checker *c, NodeId id, Builtin b, TypeId want) {
    const Node *n = nd(c, id);
    const char *name = sym(c, n->name);
    unsigned need = b == BI_ABS ? 1 : 2;
    if (n->count != need) {
        diag_error(c->diags, n->span, "T0004", "'%s' takes %u argument%s, but %u %s given", name, need,
                   need == 1 ? "" : "s", n->count, n->count == 1 ? "was" : "were");
        args_unchecked(c, n);
        return T_ERROR;
    }
    TypeId hint = type_is_numeric(want) ? want : 0;
    TypeId t;
    if (b == BI_ABS) {
        NodeId v = arg_value(c, n, 0);
        t = expr(c, v, hint, 0);
        if (t != T_ERROR && !(type_is_numeric(t) && !type_is_unsigned(t))) {
            diag_error(c->diags, nd(c, v)->span, "T0005", "'Abs' takes a signed integer or a float, not '%s'%s",
                       ts(c, t), type_is_unsigned(t) ? "; it is never negative" : "");
            return T_ERROR;
        }
        return t;
    }
    NodeId a = arg_value(c, n, 0), v2 = arg_value(c, n, 1);
    TypeId ta, tb;
    if (is_int_lit(c, a) && !is_int_lit(c, v2)) {
        tb = expr(c, v2, hint, 0);
        ta = expr(c, a, tb, 0);
        if (!expect(c, a, ta, tb)) return T_ERROR;
        t = tb;
    } else {
        ta = expr(c, a, hint, 0);
        tb = expr(c, v2, ta, 0);
        if (!expect(c, v2, tb, ta)) return T_ERROR;
        t = ta;
    }
    if (t != T_ERROR && !type_is_numeric(t)) {
        diag_error(c->diags, nd(c, a)->span, "T0005", "'%s' takes numbers, not '%s'", name, ts(c, t));
        return T_ERROR;
    }
    return t;
}

static TypeId call_builtin(Checker *c, NodeId id, Builtin b) {
    const Node *n = nd(c, id);
    const char *name = sym(c, n->name);
    switch (b) {
    case BI_PRINT:
    case BI_PRINTLN:
    case BI_EPRINT:
    case BI_EPRINTLN:
        for (uint32_t i = 0; i < n->count; i++) {
            NodeId v = arg_value(c, n, i);
            TypeId t = expr(c, v, 0, 0);
            if (t != T_ERROR && !type_is_numeric(t) && t != T_BOOL && t != T_STR && kind_of(c, t) != TY_ENUM)
                diag_error(c->diags, nd(c, v)->span, "T0005", "'%s' cannot print '%s'; print its parts instead", name,
                           ts(c, t));
        }
        return T_VOID;
    case BI_TOTYPE: return to_type(c, id);
    default:
        args_unchecked(c, n);
        return T_ERROR;
    }
}

/* 호출 이름: 라이브러리 함수면 "fs::ReadFile", 아니면 "ReadFile" */
static const char *callee_name(Checker *c, NodeId call) {
    const Node *n = nd(c, call);
    if (n->kind == N_METHOD_CALL && decl(c, decl_of(c, n->a))->kind == D_MODULE) {
        Buf *b = &c->names[c->name_ring++ % 4];
        b->len = 0;
        buf_printf(b, "%s::%s", sym(c, nd(c, n->a)->name), sym(c, n->name));
        buf_putc(b, '\0');
        return b->data;
    }
    return sym(c, n->name);
}

static bool is_totype(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    if (n->kind != N_CALL) return false;
    const Decl *d = decl(c, decl_of(c, id));
    return d && d->kind == D_BUILTIN && d->builtin == BI_TOTYPE;
}

/* | Fail 결과를 try 없이 쓰면 T0010. 성공 값 타입으로 이어 간다. */
static TypeId fail_result(Checker *c, NodeId id, TypeId t, unsigned fl) {
    if (kind_of(c, t) != TY_FAIL_UNION || (fl & EX_UNDER_TRY)) return t;
    const char *name = callee_name(c, id);
    if (is_totype(c, id))
        diag_error(c->diags, nd(c, id)->span, "T0010",
                   "'ToType' from 'str' to '%s' can fail when the text is not a number; write %s",
                   ts(c, type_info(&c->tt, t)->elem),
                   (fl & EX_ORBLOCK_DECL) ? "'try ToType(...) or <value>', or 'try ToType(...) or (str why) { return }'"
                   : (fl & EX_ORBLOCK_OK) ? "'try ToType(...) or (str why) { }'"
                                          : "'try ToType(...) or <value>', or assign it with 'x = try ToType(...) or "
                                            "(str why) { }'");
    else diag_error(c->diags, nd(c, id)->span, "T0010", "'%s' can fail; write 'try %s(...)'", name, name);
    return type_info(&c->tt, t)->elem;
}

static TypeId call(Checker *c, NodeId id, TypeId want, unsigned fl) {
    const Node *n = nd(c, id);
    const Decl *d = decl(c, decl_of(c, id));
    TypeId t;
    if (d->kind == D_BUILTIN && (d->builtin == BI_MIN || d->builtin == BI_MAX || d->builtin == BI_ABS))
        c->callee[id] = decl_of(c, id), t = math_builtin(c, id, d->builtin, want);
    else if (d->kind == D_BUILTIN && d->builtin == BI_CLAMP) c->callee[id] = decl_of(c, id), t = clamp_builtin(c, id, want);
    else if (d->kind == D_BUILTIN) c->callee[id] = decl_of(c, id), t = call_builtin(c, id, d->builtin);
    else if (d->kind == D_FUNC || d->kind == D_METHOD) t = call_user(c, id, n, d->node);
    else {
        args_unchecked(c, n);
        t = T_ERROR;
    }
    return fail_result(c, id, t, fl);
}

static bool is_const_name(Checker *c, NodeId id);
static bool is_place(Checker *c, NodeId id);

static TypeId method_call(Checker *c, NodeId id, unsigned fl) {
    const Node *n = nd(c, id);
    const Decl *lib = decl(c, decl_of(c, id));
    if (lib->kind == D_BUILTIN) { /* io::PrintLn */
        c->callee[id] = decl_of(c, id);
        return fail_result(c, id, call_builtin(c, id, lib->builtin), fl);
    }
    if (lib->kind == D_FUNC) return fail_result(c, id, call_user(c, id, n, lib->node), fl); /* fs::ReadFile */
    if (decl(c, decl_of(c, n->a))->kind == D_MODULE) { /* resolve가 이미 알렸다 */
        args_unchecked(c, n);
        return T_ERROR;
    }
    TypeId recv = expr(c, n->a, 0, 0);
    const char *name = sym(c, n->name);
    if (recv == T_ERROR) {
        args_unchecked(c, n);
        return T_ERROR;
    }
    const TypeInfo *ri = type_info(&c->tt, recv);
    if (ri->kind == TY_STRUCT) {
        DeclId m = struct_member(&c->tt, ri->decl, n->name);
        if (m && decl(c, m)->kind == D_METHOD) return fail_result(c, id, call_user(c, id, n, decl(c, m)->node), fl);
        if (m)
            diag_error(c->diags, n->span, "T0006", "'%s' is a field of '%s', not a method; remove '()'", name,
                       ts(c, recv));
        else
            diag_error(c->diags, n->span, "T0006", "'%s' has no method '%s'", ts(c, recv), name);
        args_unchecked(c, n);
        return T_ERROR;
    }
    BuiltinMethod bm;
    if (!builtin_method(&c->tt, recv, name, &bm)) {
        const char *hint = "";
        if (kind_of(c, recv) == TY_ARRAY && strcmp(name, "Append") == 0) hint = "; add an element with 'Push'";
        else if (recv == T_STR && strcmp(name, "Push") == 0) hint = "; add text with 'Append'";
        else if (kind_of(c, recv) == TY_ARRAY && (strcmp(name, "Remove") == 0 || strcmp(name, "Erase") == 0 ||
                                                  strcmp(name, "Delete") == 0))
            hint = "; remove an element with 'RemoveAt(i)' or take the last one with 'Pop()'";
        else if (kind_of(c, recv) == TY_ARRAY && strcmp(name, "Sort") == 0)
            hint = "; only arrays of numbers or 'str' can be sorted";
        else if (kind_of(c, recv) == TY_ARRAY && (strcmp(name, "Contains") == 0 || strcmp(name, "IndexOf") == 0))
            hint = "; only arrays of numbers, 'bool', 'str' or an enum can be searched";
        else if (recv == T_STR && strcmp(name, "Len") == 0) hint = "; use 'ByteLen()'";
        diag_error(c->diags, n->span, "T0006", "'%s' has no method '%s'%s", ts(c, recv), name, hint);
        args_unchecked(c, n);
        return T_ERROR;
    }
    if (builtin_method_mutates(name) && !is_place(c, n->a)) {
        if (is_const_name(c, n->a))
            diag_error(c->diags, nd(c, n->a)->span, "T0022",
                       "'%s' is a constant and cannot be changed; copy it into a variable first",
                       sym(c, nd(c, n->a)->name));
        else
            diag_error(c->diags, nd(c, n->a)->span, "T0022",
                       "'%s' changes the value it is called on; call it on a variable, field or element", name);
    }
    if ((int)n->count != bm.param_count) {
        diag_error(c->diags, n->span, "T0004", "'%s' takes %d argument%s, but %u %s given", name, bm.param_count,
                   bm.param_count == 1 ? "" : "s", n->count, n->count == 1 ? "was" : "were");
        args_unchecked(c, n);
    } else if (recv == T_STR && strcmp(name, "Append") == 0) {
        /* s.Append(x): x는 str 또는 정수 (정수는 10진 숫자를 그 자리에서 붙인다, 임시 문자열 없음).
         * u8은 'w' 같은 문자와 헷갈리므로 받지 않는다 (AppendByte 또는 ToType(b, int)). float는 자릿수를 정해야 하므로 받지 않는다 */
        NodeId v = arg_value(c, n, 0);
        TypeId t = expr(c, v, 0, 0);
        if (t == T_U8)
            diag_error(c->diags, nd(c, v)->span, "T0001",
                       "'Append' does not take 'u8'; add a character with 'AppendByte', or its number with "
                       "'Append(ToType(x, int))'");
        else if (t == T_FLOAT)
            diag_error(c->diags, nd(c, v)->span, "T0001",
                       "'Append' does not take 'float'; choose the digits with 'text::FormatFloat(x, digits)' "
                       "or use 'ToType(x, str)'");
        else if (t != T_ERROR && !type_is_integer(t))
            expect(c, v, t, T_STR);
    } else {
        if (bm.param_count >= 1) check(c, arg_value(c, n, 0), bm.param);
        if (bm.param_count >= 2) check(c, arg_value(c, n, 1), bm.param2);
    }
    return bm.ret;
}

static TypeId field_access(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    const Decl *vd = decl(c, decl_of(c, id));
    if (vd->kind == D_ENUM_VALUE) return type_enum(&c->tt, vd->owner);
    const Node *base = nd(c, n->a);
    if (base->kind == N_TYPE_NAME || decl(c, decl_of(c, n->a))->kind == D_ENUM) return T_ERROR; /* 이미 알렸다 */
    TypeId recv = expr(c, n->a, 0, 0);
    const char *name = sym(c, n->name);
    if (recv == T_ERROR) return T_ERROR;
    const TypeInfo *ri = type_info(&c->tt, recv);
    if (ri->kind == TY_STRUCT) {
        DeclId m = struct_member(&c->tt, ri->decl, n->name);
        if (m && decl(c, m)->kind == D_FIELD) return c->decl_type[m];
        if (m) {
            diag_error(c->diags, n->span, "T0007", "'%s' is a method; call it with '%s()'", name, name);
            return T_ERROR;
        }
    } else if (ri->kind == TY_FAIL && strcmp(name, "msg") == 0) {
        return T_STR;
    }
    diag_error(c->diags, n->span, "T0007", "'%s' has no field '%s'", ts(c, recv), name);
    return T_ERROR;
}

static TypeId index_expr(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    TypeId arr = expr(c, n->a, 0, 0);
    check(c, n->b, T_INT);
    if (arr == T_ERROR) return T_ERROR;
    if (kind_of(c, arr) == TY_ARRAY) return type_info(&c->tt, arr)->elem;
    if (arr == T_STR)
        diag_error(c->diags, n->span, "T0008", "cannot index 'str'; use '%s.ByteAt(i)'", src_text(c, n->a));
    else
        diag_error(c->diags, n->span, "T0008", "cannot index '%s'", ts(c, arr));
    return T_ERROR;
}

static TypeId array_lit(Checker *c, NodeId id, TypeId want) {
    const Node *n = nd(c, id);
    TypeId elem;
    uint32_t from = 0;
    if (kind_of(c, want) == TY_ARRAY) {
        elem = type_info(&c->tt, want)->elem;
    } else if (n->count > 0) {
        elem = expr(c, arg_value(c, n, 0), 0, 0);
        from = 1;
    } else {
        diag_error(c->diags, n->span, "T0009", "cannot tell the element type of '[]'; declare a variable first, e.g. 'int[] xs = []'");
        return T_ERROR;
    }
    for (uint32_t i = from; i < n->count; i++) check(c, arg_value(c, n, i), elem);
    return type_array(&c->tt, elem);
}

static TypeId struct_lit(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    DeclId st = decl_of(c, id);
    TypeId t = type_struct(&c->tt, st);
    for (uint32_t i = 0; i < n->count; i++) {
        NodeId fi = ast_child(c->ast, n, i);
        const Node *f = nd(c, fi);
        DeclId m = struct_member(&c->tt, st, f->name);
        bool twice = false;
        for (uint32_t j = 0; j < i; j++)
            if (nd(c, ast_child(c->ast, n, j))->name == f->name) twice = true;
        if (!m || decl(c, m)->kind != D_FIELD) {
            diag_error(c->diags, f->span, "T0007", "'%s' has no field '%s'", ts(c, t), sym(c, f->name));
            expr(c, f->a, 0, 0);
        } else {
            if (twice) diag_error(c->diags, f->span, "T0013", "field '%s' is given twice", sym(c, f->name));
            check(c, f->a, c->decl_type[m]);
        }
    }
    uint32_t nm;
    const DeclId *mem = resolved_members(c->res, st, &nm);
    for (uint32_t k = 0; k < nm; k++) {
        const Decl *dl = decl(c, mem[k]);
        if (dl->kind != D_FIELD) continue;
        bool given = false;
        for (uint32_t i = 0; i < n->count; i++)
            if (nd(c, ast_child(c->ast, n, i))->name == dl->name) given = true;
        if (!given)
            diag_error(c->diags, n->span, "T0012", "missing field '%s'; every field of '%s' must be given",
                       sym(c, dl->name), ts(c, t));
    }
    return t;
}

static bool leaves_block(Checker *c, NodeId id);

static TypeId try_expr(Checker *c, NodeId id, unsigned fl) {
    const Node *n = nd(c, id);
    if (++c->tries > 1)
        diag_error(c->diags, n->span, "T0016", "only one 'try' per expression; split it into two statements");
    TypeId t = expr(c, n->a, 0, EX_UNDER_TRY);
    TypeId inner = t;
    bool can_fail = false;
    if (t != T_ERROR) {
        if (kind_of(c, t) != TY_FAIL_UNION)
            diag_error(c->diags, n->span, "T0011", "'%s' cannot fail; remove 'try'%s", callee_name(c, n->a),
                       is_totype(c, n->a) ? " (only 'ToType' from 'str' to a number can fail)" : "");
        else
            inner = type_info(&c->tt, t)->elem, can_fail = true;
    }
    if (n->c) {
        if (!(fl & EX_ORBLOCK_OK))
            diag_error(c->diags, n->span, "T0015",
                       "'or { }' can only be used in a statement, an assignment or a declaration; use 'or <value>' here");
        int saved = c->tries;
        if (n->count) c->decl_type[decl_of(c, ast_child(c->ast, n, 0))] = T_STR; /* or (str why) */
        stmt(c, n->c);
        c->tries = saved;
        if ((fl & EX_ORBLOCK_DECL) && !leaves_block(c, n->c))
            diag_error(c->diags, nd(c, n->c)->span, "T0037",
                       "in a declaration, the 'or { }' block must leave with 'return', 'break', 'continue' or "
                       "'os::Exit'; otherwise the variable would have no value");
    } else if (n->b) {
        check(c, n->b, inner);
    } else if (can_fail && kind_of(c, c->ret) != TY_FAIL_UNION) {
        diag_error(c->diags, n->span, "T0014",
                   "'try' without 'or' needs a function that returns '... | Fail'; add 'or <value>' or make '%s' "
                   "return '%s | Fail'",
                   sym(c, nd(c, c->func)->name), ts(c, c->ret));
    }
    return inner;
}

static TypeId expr_inner(Checker *c, NodeId id, TypeId want, unsigned fl) {
    const Node *n = nd(c, id);
    switch (n->kind) {
    case N_INT: return int_literal(c, id, want, false);
    case N_FLOAT: return T_FLOAT;
    case N_CHAR: return T_U8;
    case N_STR: return T_STR;
    case N_BOOL: return T_BOOL;
    case N_NAME: {
        DeclId d = decl_of(c, id);
        return d ? c->decl_type[d] : T_ERROR;
    }
    case N_BINARY: return binary(c, id, want);
    case N_UNARY:
        if (n->flags == TK_MINUS && nd(c, n->a)->kind == N_INT) {
            set_type(c, n->a, int_literal(c, n->a, want, true));
            TypeId t = c->expr_type[n->a];
            if (type_is_unsigned(t)) {
                diag_error(c->diags, n->span, "T0003", "operator '-' cannot be used on '%s'", ts(c, t));
                return T_ERROR;
            }
            return t;
        }
        return unary(c, id, want);
    case N_CALL: return call(c, id, want, fl);
    case N_METHOD_CALL: return method_call(c, id, fl);
    case N_FIELD_ACCESS: return field_access(c, id);
    case N_INDEX: return index_expr(c, id);
    case N_ARRAY_LIT: return array_lit(c, id, want);
    case N_STRUCT_LIT: return struct_lit(c, id);
    case N_TRY: return try_expr(c, id, fl);
    case N_FAIL_LIT:
        check(c, n->a, T_STR);
        if (!(fl & EX_FAIL_OK)) {
            diag_error(c->diags, n->span, "T0017",
                       "'Fail(...)' can only be returned from a function that returns '... | Fail'");
            return T_ERROR;
        }
        return T_FAIL;
    default: return T_ERROR;
    }
}

static TypeId expr(Checker *c, NodeId id, TypeId want, unsigned fl) {
    if (!id) return T_ERROR;
    return set_type(c, id, expr_inner(c, id, want, fl));
}

/* ---------- 문장 ---------- */

static bool is_const_name(Checker *c, NodeId id) {
    return nd(c, id)->kind == N_NAME && decl(c, decl_of(c, id))->kind == D_CONST;
}

/* const는 리터럴처럼 값이지 자리가 아니다 */
static bool is_place(Checker *c, NodeId id) {
    NodeKind k = nd(c, id)->kind;
    if (is_const_name(c, id)) return false;
    return k == N_NAME || (k == N_FIELD_ACCESS && decl(c, decl_of(c, id))->kind != D_ENUM_VALUE) || k == N_INDEX;
}

static NodeId strip_try(Checker *c, NodeId id) {
    return nd(c, id)->kind == N_TRY ? nd(c, id)->a : id;
}

static bool is_call(Checker *c, NodeId id) {
    NodeKind k = nd(c, id)->kind;
    return k == N_CALL || k == N_METHOD_CALL;
}

/* `=`와 `<-`로 값을 넘길 때의 규칙. at: '<-'가 틀렸을 때 가리킬 선언·대입 노드. */
static void transfer(Checker *c, NodeId value, TypeId t, bool move, NodeId at) {
    if (t == T_ERROR) return;
    NodeId v = strip_try(c, value);
    bool owned = type_is_owned(&c->tt, t);
    if (move) {
        if (!owned)
            diag_error(c->diags, nd(c, at)->span, "T0024", "'%s' does not own memory; use '=' instead of '<-'",
                       ts(c, t));
        else if (!is_call(c, v) && !is_place(c, v))
            diag_error(c->diags, nd(c, value)->span, "T0025",
                       "'<-' moves from a variable or a call result; use '=' for a new value");
    } else if (owned && is_call(c, v)) {
        diag_error(c->diags, nd(c, v)->span, "T0023", "'%s' returns an owned '%s'; receive it with '<-'",
                   callee_name(c, v), ts(c, t));
    } else if (is_place(c, v) && type_has_drop(&c->tt, t)) {
        diag_error(c->diags, nd(c, value)->span, "T0020",
                   "'%s' has Drop and cannot be copied with '='; move it with '<-'", ts(c, t));
    }
}

static void assign(Checker *c, NodeId id, bool move) {
    const Node *n = nd(c, id);
    if (is_const_name(c, n->a)) {
        diag_error(c->diags, nd(c, n->a)->span, "T0022", "'%s' is a constant and cannot be changed; use a variable",
                   sym(c, nd(c, n->a)->name));
        expr(c, n->b, 0, EX_ORBLOCK_OK);
        return;
    }
    if (!is_place(c, n->a)) {
        diag_error(c->diags, nd(c, n->a)->span, "T0022", "cannot assign to this; assign to a variable, field or element");
        expr(c, n->b, 0, EX_ORBLOCK_OK);
        return;
    }
    const Node *target = nd(c, n->a);
    if (target->kind == N_NAME && decl(c, decl_of(c, n->a))->kind == D_LOOP_VAR) {
        diag_error(c->diags, target->span, "T0027", "loop variable '%s' is read-only", sym(c, target->name));
    }
    TypeId tt = expr(c, n->a, 0, 0);
    TypeId vt = expr(c, n->b, tt, EX_ORBLOCK_OK);
    if (expect(c, n->b, vt, tt)) transfer(c, n->b, vt, move, id);
}

static void var_decl(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    TypeId t = type_of_node(c, n->a);
    c->decl_type[decl_of(c, id)] = t;
    TypeId vt = expr(c, n->b, t, EX_ORBLOCK_OK | EX_ORBLOCK_DECL);
    if (expect(c, n->b, vt, t)) transfer(c, n->b, vt, (n->flags & VF_MOVE) != 0, id);
}

static void range_loop(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    const Node *var = nd(c, n->a);
    TypeId t = type_of_node(c, var->a);
    if (t != T_ERROR && !type_is_integer(t)) {
        diag_error(c->diags, nd(c, var->a)->span, "T0001", "a loop variable must be an integer type, not '%s'",
                   ts(c, t));
        t = T_ERROR;
    }
    c->decl_type[decl_of(c, n->a)] = t;
    check(c, var->b, t);
    check(c, n->b, t);
    stmt(c, n->c);
}

static void return_stmt(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    const char *fname = sym(c, nd(c, c->func)->name);
    bool fails = kind_of(c, c->ret) == TY_FAIL_UNION;
    TypeId want = fails ? type_info(&c->tt, c->ret)->elem : c->ret;
    if (!n->a) {
        if (want != T_VOID && want != T_ERROR)
            diag_error(c->diags, n->span, "T0019", "'%s' must return a '%s'", fname, ts(c, want));
        return;
    }
    if (want == T_VOID) {
        TypeId t = expr(c, n->a, 0, fails ? EX_FAIL_OK : 0);
        if (t != T_FAIL && t != T_ERROR)
            diag_error(c->diags, nd(c, n->a)->span, "T0019", "'%s' returns nothing; remove the value", fname);
        return;
    }
    TypeId t = expr(c, n->a, want, fails ? EX_FAIL_OK : 0);
    if (t == T_FAIL) return;
    expect(c, n->a, t, want);
}

static void free_stmt(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    TypeId t = expr(c, n->a, 0, 0);
    if (nd(c, n->a)->kind != N_NAME || is_const_name(c, n->a)) {
        diag_error(c->diags, nd(c, n->a)->span, "T0022", "'free' takes a variable");
        return;
    }
    if (t != T_ERROR && !type_is_owned(&c->tt, t))
        diag_error(c->diags, nd(c, n->a)->span, "T0024", "'%s' does not own memory; 'free' is not needed", ts(c, t));
}

static void expr_stmt(Checker *c, NodeId value) {
    TypeId t = expr(c, value, 0, EX_ORBLOCK_OK);
    NodeId v = strip_try(c, value);
    if (t != T_ERROR && is_call(c, v) && type_is_owned(&c->tt, t)) {
        const char *name = callee_name(c, v);
        bool pop = nd(c, v)->kind == N_METHOD_CALL && strcmp(name, "Pop") == 0;
        diag_error(c->diags, nd(c, v)->span, "T0029",
                   "the result of '%s' owns memory and would be thrown away; receive it with '%s x <- ...'%s", name,
                   ts(c, t), pop ? ", or drop the last element with 'RemoveAt(xs.Len() - 1)'" : "");
    }
}

/* match (x) { ... }: x는 enum, 갈래 값은 그 enum의 값, 겹치지 않고 빠짐없이 (else가 있으면 나머지) */
static bool const_eval(Checker *c, NodeId e, ConstValue *out);

/* 정수 match: 갈래 값은 리터럴이나 const (C switch의 case가 된다). 모든 값을 늘어놓을 수 없으므로 else가 반드시 있다 */
static void int_match(Checker *c, NodeId id, TypeId t) {
    const Node *n = nd(c, id);
    NodeId else_arm = 0;
    struct { uint64_t bits; NodeId at; } *seen = NULL;
    size_t nseen = 0, cap = 0;
    for (uint32_t i = 0; i < n->count; i++) {
        NodeId arm = ast_child(c->ast, n, i);
        const Node *a = nd(c, arm);
        if (a->flags & ARM_ELSE) else_arm = arm;
        for (uint32_t j = 0; j < a->count; j++) {
            NodeId v = ast_child(c->ast, a, j);
            const Node *vn = nd(c, v);
            if (vn->kind == N_NAME && !vn->a && !decl_of(c, v)) {
                diag_error(c->diags, vn->span, "T0039",
                           "'%s' is not a constant; a case of 'match' on '%s' is a number, a character like 'a', or a const",
                           sym(c, vn->name), ts(c, t));
                continue;
            }
            if (vn->kind == N_NAME && vn->a && !decl_of(c, v)) continue; /* geo::X: 이름 해석이 이미 알렸다 */
            if (check(c, v, t) == T_ERROR) continue;
            ConstValue cv;
            if (!const_eval(c, v, &cv)) {
                diag_error(c->diags, vn->span, "T0039",
                           "a case of 'match' on '%s' must be a number, a character like 'a', or a const", ts(c, t));
                continue;
            }
            uint64_t bits = cv.bits;
            c->case_value[v] = bits;
            size_t k = 0;
            while (k < nseen && seen[k].bits != bits) k++;
            if (k < nseen) {
                uint32_t line, col;
                source_line_col(c->sm, nd(c, seen[k].at)->span, &line, &col);
                if (type_is_unsigned(t))
                    diag_error(c->diags, vn->span, "T0032", "%llu is already handled at %u:%u", (unsigned long long)bits,
                               line, col);
                else
                    diag_error(c->diags, vn->span, "T0032", "%lld is already handled at %u:%u", (long long)(int64_t)bits,
                               line, col);
                continue;
            }
            if (nseen == cap) {
                cap = cap ? cap * 2 : 16;
                seen = bbn_realloc(seen, cap * sizeof *seen);
            }
            seen[nseen].bits = bits;
            seen[nseen].at = v;
            nseen++;
        }
        stmt(c, a->b);
    }
    if (!else_arm)
        diag_error(c->diags, n->span, "T0038", "'match' on '%s' needs an 'else' case; numbers cannot all be listed",
                   ts(c, t));
    free(seen);
}

static void match_stmt(Checker *c, NodeId id) {
    const Node *n = nd(c, id);
    TypeId t = expr(c, n->a, 0, 0);
    bool ok = t != T_ERROR;
    if (ok && type_is_integer(t)) {
        int_match(c, id, t);
        return;
    }
    if (ok && kind_of(c, t) != TY_ENUM) {
        diag_error(c->diags, nd(c, n->a)->span, "T0030", "'match' takes an enum or an integer value, but this is '%s'",
                   ts(c, t));
        ok = false;
    }
    DeclId en = ok ? type_info(&c->tt, t)->decl : 0;
    uint32_t nv = 0;
    resolved_members(c->res, en, &nv);
    NodeId *seen = ok ? bbn_calloc(nv ? nv : 1, sizeof *seen) : NULL;
    NodeId else_arm = 0;
    for (uint32_t i = 0; i < n->count; i++) {
        NodeId arm = ast_child(c->ast, n, i);
        const Node *a = nd(c, arm);
        if (a->flags & ARM_ELSE) else_arm = arm;
        for (uint32_t j = 0; ok && j < a->count; j++) {
            const Node *v = nd(c, ast_child(c->ast, a, j));
            if (v->kind != N_NAME || v->a) {
                diag_error(c->diags, v->span, "T0031", "a case of 'match' on enum '%s' is one of its value names, like '%s'",
                           ts(c, t), sym(c, decl(c, resolved_members(c->res, en, &nv)[0])->name));
                continue;
            }
            int k = resolved_enum_index(c->res, en, v->name);
            if (k < 0) {
                diag_error(c->diags, v->span, "T0031", "enum '%s' has no value '%s'", ts(c, t), sym(c, v->name));
            } else if (seen[k]) {
                uint32_t line, col;
                source_line_col(c->sm, nd(c, seen[k])->span, &line, &col);
                diag_error(c->diags, v->span, "T0032", "'%s' is already handled at %u:%u", sym(c, v->name), line, col);
            } else {
                seen[k] = ast_child(c->ast, a, j);
            }
        }
        stmt(c, a->b);
    }
    if (ok) {
        uint32_t nmem;
        const DeclId *mem = resolved_members(c->res, en, &nmem);
        Buf missing = {0};
        uint32_t count = 0;
        for (uint32_t k = 0; k < nv; k++) {
            if (seen[k]) continue;
            if (count < 5) buf_printf(&missing, "%s'%s'", count ? ", " : "", sym(c, decl(c, mem[k])->name));
            count++;
        }
        if (count > 5) buf_printf(&missing, " and %u more", count - 5);
        buf_putc(&missing, '\0');
        if (count && !else_arm)
            diag_error(c->diags, n->span, "T0033", "'match' does not handle %s; add %s or an 'else'", missing.data,
                       count == 1 ? "it" : "them");
        else if (!count && else_arm)
            diag_warning(c->diags, nd(c, else_arm)->span, "W0003",
                         "every value of '%s' is already handled, so this 'else' never runs; remove it", ts(c, t));
        buf_free(&missing);
    }
    free(seen);
}

static void stmt(Checker *c, NodeId id) {
    if (!id) return;
    const Node *n = nd(c, id);
    c->tries = 0;
    switch (n->kind) {
    case N_BLOCK:
        for (uint32_t i = 0; i < n->count; i++) stmt(c, ast_child(c->ast, n, i));
        break;
    case N_VAR: var_decl(c, id); break;
    case N_ASSIGN: assign(c, id, false); break;
    case N_MOVE_ASSIGN: assign(c, id, true); break;
    case N_IF:
        check(c, n->a, T_BOOL);
        stmt(c, n->b);
        stmt(c, n->c);
        break;
    case N_LOOP_WHILE:
        check(c, n->a, T_BOOL);
        stmt(c, n->b);
        break;
    case N_LOOP_RANGE: range_loop(c, id); break;
    case N_RETURN: return_stmt(c, id); break;
    case N_MATCH: match_stmt(c, id); break;
    case N_FREE: free_stmt(c, id); break;
    case N_EXPR_STMT: expr_stmt(c, n->a); break;
    case N_BREAK:
    case N_CONTINUE: break;
    default: expr_stmt(c, id); break;
    }
}

/* ---------- 모든 경로의 return ---------- */

static bool has_break(Checker *c, NodeId loop) {
    for (NodeId i = 1; i < c->ast->node_count; i++)
        if (nd(c, i)->kind == N_BREAK && resolved_loop(c->res, i) == loop) return true;
    return false;
}

/* os::Exit(...) 호출: 돌아오지 않는다 */
static bool is_exit_call(Checker *c, NodeId id) {
    if (!id || nd(c, id)->kind != N_METHOD_CALL || !c->callee[id]) return false;
    const Decl *d = decl(c, c->callee[id]);
    return d->kind == D_FUNC && (nd(c, d->node)->flags & FF_EXTERN) && strcmp(sym(c, d->name), "Exit") == 0;
}

static bool terminates(Checker *c, NodeId id) {
    if (!id) return false;
    const Node *n = nd(c, id);
    switch (n->kind) {
    case N_RETURN: return true;
    case N_BLOCK:
        for (uint32_t i = 0; i < n->count; i++)
            if (terminates(c, ast_child(c->ast, n, i))) return true;
        return false;
    case N_IF: return n->c && terminates(c, n->b) && terminates(c, n->c);
    case N_MATCH: /* 빠짐없음은 match_stmt가 확인한다 */
        for (uint32_t i = 0; i < n->count; i++)
            if (!terminates(c, nd(c, ast_child(c->ast, n, i))->b)) return false;
        return n->count > 0;
    case N_LOOP_WHILE:
        return nd(c, n->a)->kind == N_BOOL && nd(c, n->a)->flags && !has_break(c, id);
    case N_EXPR_STMT: return is_exit_call(c, n->a);
    default: return false;
    }
}

/* 선언의 or { } 블록이 끝까지 흘러가지 않는가: terminates에 더해 break·continue도 빠져나감으로 본다.
 * 블록 안 반복문 속의 break는 그 반복만 끝내므로 세지 않는다 (반복문은 terminates 규칙을 따른다). */
static bool leaves_block(Checker *c, NodeId id) {
    if (!id) return false;
    const Node *n = nd(c, id);
    switch (n->kind) {
    case N_BREAK:
    case N_CONTINUE: return true;
    case N_BLOCK:
        for (uint32_t i = 0; i < n->count; i++)
            if (leaves_block(c, ast_child(c->ast, n, i))) return true;
        return false;
    case N_IF: return n->c && leaves_block(c, n->b) && leaves_block(c, n->c);
    case N_MATCH:
        for (uint32_t i = 0; i < n->count; i++)
            if (!leaves_block(c, nd(c, ast_child(c->ast, n, i))->b)) return false;
        return n->count > 0;
    default: return terminates(c, id);
    }
}

/* ---------- const 계산 ---------- */

static bool const_decl_value(Checker *c, DeclId d, ConstValue *out);

static bool const_fail(Checker *c, NodeId at, const char *code, const char *msg) {
    diag_error(c->diags, nd(c, at)->span, code, "%s", msg);
    return false;
}

/* 정수 v가 타입 t의 범위 안인가 (부호 있는 타입은 v를 int64_t로 본다) */
static bool int_fits(TypeId t, uint64_t v) {
    int64_t lo;
    uint64_t hi;
    type_int_range(t, &lo, &hi);
    if (type_is_unsigned(t)) return v <= hi;
    int64_t x = (int64_t)v;
    return x >= lo && (x < 0 || (uint64_t)x <= hi);
}

static uint64_t digits(const char *s) {
    uint64_t v;
    lex_int_value(s, &v);
    return v;
}

static bool const_int_op(Checker *c, NodeId at, TokenKind op, TypeId t, uint64_t a, uint64_t b, uint64_t *out) {
    bool un = type_is_unsigned(t), over = false;
    if ((op == TK_SLASH || op == TK_PERCENT) && b == 0)
        return const_fail(c, at, "T0036", "division by zero in a constant");
    if (un) {
        uint64_t r = 0;
        switch (op) {
        case TK_PLUS: over = __builtin_add_overflow(a, b, &r); break;
        case TK_MINUS: over = __builtin_sub_overflow(a, b, &r); break;
        case TK_STAR: over = __builtin_mul_overflow(a, b, &r); break;
        case TK_SLASH: r = a / b; break;
        default: r = a % b; break;
        }
        *out = r;
    } else {
        int64_t x = (int64_t)a, y = (int64_t)b, r = 0;
        switch (op) {
        case TK_PLUS: over = __builtin_add_overflow(x, y, &r); break;
        case TK_MINUS: over = __builtin_sub_overflow(x, y, &r); break;
        case TK_STAR: over = __builtin_mul_overflow(x, y, &r); break;
        default:
            if (x == INT64_MIN && y == -1) over = true;
            else r = op == TK_SLASH ? x / y : x % y;
            break;
        }
        *out = (uint64_t)r;
    }
    if (over || !int_fits(t, *out)) {
        diag_error(c->diags, nd(c, at)->span, "T0036", "this constant overflows '%s'", ts(c, t));
        return false;
    }
    return true;
}

/* 이미 타입 검사한 식 e의 값. 상수가 아닌 것이 있으면 T0034 */
static bool const_eval(Checker *c, NodeId e, ConstValue *out) {
    const Node *n = nd(c, e);
    TypeId t = c->expr_type[e];
    memset(out, 0, sizeof *out);
    if (t == T_ERROR) return false;
    switch (n->kind) {
    case N_INT: out->bits = digits(sym(c, n->name)); return true;
    case N_CHAR: out->bits = (uint8_t)sym(c, n->name)[0]; return true;
    case N_FLOAT: {
        char buf[128];
        size_t k = 0;
        for (const char *s = sym(c, n->name); *s && k + 1 < sizeof buf; s++)
            if (*s != '_') buf[k++] = *s;
        buf[k] = 0;
        out->f = strtod(buf, NULL);
        return true;
    }
    case N_BOOL: out->bits = n->flags ? 1 : 0; return true;
    case N_STR: out->str = n->name; return true;
    case N_NAME:
        if (decl(c, decl_of(c, e))->kind == D_CONST) return const_decl_value(c, decl_of(c, e), out);
        break;
    case N_FIELD_ACCESS:
        if (decl(c, decl_of(c, e))->kind == D_ENUM_VALUE) {
            const Decl *v = decl(c, decl_of(c, e));
            out->bits = (uint64_t)resolved_enum_index(c->res, v->owner, v->name);
            return true;
        }
        break;
    case N_UNARY: {
        ConstValue a;
        if (n->flags == TK_MINUS && nd(c, n->a)->kind == N_INT) { /* -128: 리터럴 범위는 이미 확인했다 */
            out->bits = 0u - digits(sym(c, nd(c, n->a)->name));
            return true;
        }
        if (!const_eval(c, n->a, &a)) return false;
        if (n->flags == TK_BANG) {
            out->bits = !a.bits;
        } else if (n->flags == TK_TILDE) {
            out->bits = ~a.bits;
            if (type_is_unsigned(t)) { /* 타입 폭으로 자른다 */
                int64_t lo;
                uint64_t hi;
                type_int_range(t, &lo, &hi);
                out->bits &= hi;
            }
        } else if (t == T_FLOAT) {
            out->f = -a.f;
        } else if (!const_int_op(c, e, TK_MINUS, t, 0, a.bits, &out->bits)) {
            return false;
        }
        return true;
    }
    case N_BINARY: {
        TokenKind op = (TokenKind)n->flags;
        ConstValue a, b;
        if (!const_eval(c, n->a, &a) || !const_eval(c, n->b, &b)) return false;
        TypeId ot = c->expr_type[n->a];
        if (op == TK_ANDAND || op == TK_OROR) {
            out->bits = op == TK_ANDAND ? (a.bits && b.bits) : (a.bits || b.bits);
            return true;
        }
        if (op == TK_AMP || op == TK_PIPE || op == TK_CARET) {
            out->bits = op == TK_AMP ? a.bits & b.bits : op == TK_PIPE ? a.bits | b.bits : a.bits ^ b.bits;
            return true;
        }
        if (op == TK_SHL || op == TK_SHR) {
            int64_t lo;
            uint64_t hi;
            type_int_range(ot, &lo, &hi);
            unsigned width = hi == UINT8_MAX || hi == INT8_MAX ? 8 : hi == UINT16_MAX || hi == INT16_MAX ? 16
                           : hi == UINT32_MAX || hi == INT32_MAX ? 32 : 64;
            TypeId ct = c->expr_type[n->b];
            bool neg = !type_is_unsigned(ct) && (int64_t)b.bits < 0;
            if (neg || b.bits >= width) {
                diag_error(c->diags, nd(c, n->b)->span, "T0036", "shift count must be 0 to %u for '%s'", width - 1,
                           ts(c, ot));
                return false;
            }
            if (op == TK_SHL) {
                uint64_t r = a.bits << b.bits;
                if (width < 64) {
                    r &= (UINT64_C(1) << width) - 1;
                    if (!type_is_unsigned(ot) && (r >> (width - 1))) r |= ~((UINT64_C(1) << width) - 1); /* 부호 확장 */
                }
                out->bits = r;
            } else {
                out->bits = type_is_unsigned(ot) ? a.bits >> b.bits : (uint64_t)((int64_t)a.bits >> b.bits);
            }
            return true;
        }
        if (op == TK_PLUS || op == TK_MINUS || op == TK_STAR || op == TK_SLASH || op == TK_PERCENT) {
            if (ot != T_FLOAT) return const_int_op(c, e, op, ot, a.bits, b.bits, &out->bits);
            if (op == TK_SLASH && b.f == 0.0) return const_fail(c, e, "T0036", "division by zero in a constant");
            out->f = op == TK_PLUS ? a.f + b.f : op == TK_MINUS ? a.f - b.f : op == TK_STAR ? a.f * b.f : a.f / b.f;
            return true;
        }
        int cmp; /* a와 b의 비교: 음수, 0, 양수 */
        if (ot == T_FLOAT) cmp = a.f < b.f ? -1 : a.f > b.f;
        else if (ot == T_STR) cmp = a.str != b.str; /* 같은 문자열은 같은 Sym */
        else if (type_is_integer(ot) && !type_is_unsigned(ot)) cmp = (int64_t)a.bits < (int64_t)b.bits ? -1 : (int64_t)a.bits > (int64_t)b.bits;
        else cmp = a.bits < b.bits ? -1 : a.bits > b.bits;
        switch (op) {
        case TK_EQEQ: out->bits = cmp == 0; break;
        case TK_NOTEQ: out->bits = cmp != 0; break;
        case TK_LT: out->bits = cmp < 0; break;
        case TK_LTEQ: out->bits = cmp <= 0; break;
        case TK_GT: out->bits = cmp > 0; break;
        default: out->bits = cmp >= 0; break;
        }
        return true;
    }
    default: break;
    }
    return const_fail(c, e, "T0034",
                      "a constant can only use literals, other constants, enum values and operators");
}

/* const d의 값: 처음이면 타입을 검사하고 계산한다. 서로를 참조하면 T0035 */
static bool const_decl_value(Checker *c, DeclId d, ConstValue *out) {
    if (c->const_state[d] == 2) {
        *out = c->consts[d];
        return out->ok;
    }
    const Node *n = nd(c, decl(c, d)->node);
    if (c->const_state[d] == 1) {
        diag_error(c->diags, n->span, "T0035", "constant '%s' depends on itself", sym(c, n->name));
        memset(out, 0, sizeof *out);
        return false;
    }
    if (c->const_depth >= 1000) {
        diag_error(c->diags, n->span, "T0035",
                   "constant '%s' is at the end of a chain of more than 1000 constants; declare them in order", sym(c, n->name));
        memset(out, 0, sizeof *out);
        return false;
    }
    c->const_depth++;
    c->const_state[d] = 1;
    TypeId t = c->decl_type[d];
    ConstValue v = {0};
    if (t != T_ERROR) {
        TypeKind k = kind_of(c, t);
        if (!type_is_numeric(t) && t != T_BOOL && t != T_STR && k != TY_ENUM) {
            diag_error(c->diags, nd(c, n->a)->span, "T0034", "a constant can be a number, 'bool', 'str' or an enum, not '%s'",
                       ts(c, t));
        } else {
            NodeId save = c->func;
            c->func = 0;
            TypeId vt = expr(c, n->b, t, 0);
            c->func = save;
            if (expect(c, n->b, vt, t) && vt != T_ERROR) v.ok = const_eval(c, n->b, &v);
        }
    }
    c->consts[d] = v;
    c->const_state[d] = 2;
    c->const_depth--;
    *out = v;
    return v.ok;
}

/* ---------- 항목 ---------- */

static void function(Checker *c, NodeId fn) {
    const Node *f = nd(c, fn);
    c->func = fn;
    c->ret = c->decl_type[decl_of(c, fn)];
    stmt(c, f->b);
    TypeId want = kind_of(c, c->ret) == TY_FAIL_UNION ? type_info(&c->tt, c->ret)->elem : c->ret;
    if (want != T_VOID && want != T_ERROR && !terminates(c, f->b))
        diag_error(c->diags, f->span, "T0018", "'%s' must return a '%s' on every path; add a 'return' at the end",
                   sym(c, f->name), ts(c, want));
}

/* 필드를 따라 (배열은 건너뛰고) st에 다시 닿으면 참 */
/* 구조체가 필드를 통해 자기 자신을 품는지: 필드 그래프의 강한 연결 요소(Tarjan, 반복형)를 한 번 구한다.
 * 필드마다 탐색하면 구조체·필드 수의 제곱 이상으로 느려지고, 재귀는 긴 사슬에서 스택이 넘친다.
 * 반환: DeclId(구조체) → 요소 번호 (구조체가 아니면 0). 호출한 쪽이 free한다. */
static uint32_t *struct_components(Checker *c) {
    size_t n = c->res->decl_count;
    uint32_t *start = bbn_calloc(n + 1, sizeof *start);
    for (DeclId d = 1; d < n; d++) {
        const Decl *dl = decl(c, d);
        if (dl->kind == D_FIELD && kind_of(c, c->decl_type[d]) == TY_STRUCT) start[dl->owner + 1]++;
    }
    for (size_t i = 0; i < n; i++) start[i + 1] += start[i];
    DeclId *adj = bbn_malloc((start[n] ? start[n] : 1) * sizeof *adj);
    uint32_t *fill = bbn_calloc(n ? n : 1, sizeof *fill);
    for (DeclId d = 1; d < n; d++) {
        const Decl *dl = decl(c, d);
        if (dl->kind == D_FIELD && kind_of(c, c->decl_type[d]) == TY_STRUCT)
            adj[start[dl->owner] + fill[dl->owner]++] = type_info(&c->tt, c->decl_type[d])->decl;
    }
    uint32_t *index = bbn_calloc(n ? n : 1, sizeof *index), *low = bbn_calloc(n ? n : 1, sizeof *low);
    uint32_t *comp = bbn_calloc(n ? n : 1, sizeof *comp);
    DeclId *stack = bbn_malloc((n ? n : 1) * sizeof *stack);
    DeclId *frame = bbn_malloc((n ? n : 1) * sizeof *frame);
    uint32_t *edge = fill; /* 다시 쓴다: 정점마다 다음에 볼 간선 */
    memset(edge, 0, (n ? n : 1) * sizeof *edge);
    uint32_t counter = 0, ncomp = 0;
    size_t sp = 0, fp = 0;
    for (DeclId s = 1; s < n; s++) {
        if (decl(c, s)->kind != D_STRUCT || index[s]) continue;
        index[s] = low[s] = ++counter;
        stack[sp++] = s;
        frame[fp++] = s;
        while (fp) {
            DeclId v = frame[fp - 1];
            if (start[v] + edge[v] < start[v + 1]) {
                DeclId w = adj[start[v] + edge[v]++];
                if (!index[w]) {
                    index[w] = low[w] = ++counter;
                    stack[sp++] = w;
                    frame[fp++] = w;
                } else if (!comp[w] && index[w] < low[v]) {
                    low[v] = index[w]; /* 아직 스택에 있는 정점 */
                }
                continue;
            }
            if (low[v] == index[v]) {
                ncomp++;
                DeclId w;
                do {
                    w = stack[--sp];
                    comp[w] = ncomp;
                } while (w != v);
            }
            fp--;
            if (fp && low[v] < low[frame[fp - 1]]) low[frame[fp - 1]] = low[v];
        }
    }
    free(start), free(adj), free(fill), free(index), free(low), free(stack), free(frame);
    return comp;
}

static void declarations(Checker *c) {
    const Resolved *r = c->res;
    Sym drop = intern(c->in, "Drop", 4);
    for (DeclId d = 1; d < r->decl_count; d++) {
        const Decl *dl = decl(c, d);
        if (dl->kind == D_FIELD || dl->kind == D_PARAM || dl->kind == D_FUNC || dl->kind == D_METHOD)
            c->decl_type[d] = type_of_node(c, nd(c, dl->node)->a);
        else if (dl->kind == D_ENUM_VALUE)
            c->decl_type[d] = type_enum(&c->tt, dl->owner);
        else if (dl->kind == D_CONST)
            c->decl_type[d] = type_of_node(c, nd(c, dl->node)->a);
    }
    uint32_t *comp = struct_components(c);
    for (DeclId d = 1; d < r->decl_count; d++) {
        const Decl *dl = decl(c, d);
        const Node *n = nd(c, dl->node);
        if (dl->kind == D_METHOD && dl->name == drop &&
            (!(n->flags & MF_MUT) || c->decl_type[d] != T_VOID || n->count != 0))
            diag_error(c->diags, n->span, "T0026", "'Drop' must be 'mut void Drop()'");
        if (dl->kind == D_FIELD && kind_of(c, c->decl_type[d]) == TY_STRUCT) {
            DeclId target = type_info(&c->tt, c->decl_type[d])->decl;
            if (comp[target] == comp[dl->owner])
                diag_error(c->diags, n->span, "T0028", "'%s' contains itself through '%s'; use an array like '%s[]'",
                           sym(c, decl(c, dl->owner)->name), sym(c, dl->name), ts(c, c->decl_type[d]));
        }
    }
    free(comp);
    if (r->main_func) {
        const Node *m = nd(c, r->main_func);
        TypeId t = c->decl_type[decl_of(c, r->main_func)];
        TypeId rt = kind_of(c, t) == TY_FAIL_UNION ? type_info(&c->tt, t)->elem : t;
        bool ok = m->count == 0 && (rt == T_VOID || rt == T_INT);
        if (!ok)
            diag_error(c->diags, m->span, "T0021",
                       "'Main' must be 'void Main()' or 'int Main()' (the exit code), optionally with '| Fail'");
    }
}

Typed *types_file(Arena *arena, const Ast *ast, const Resolved *res, const SourceMap *sm, Interner *in,
                  Diags *diags) {
    Checker c = {0};
    c.ast = ast;
    c.res = res;
    c.sm = sm;
    c.in = in;
    c.diags = diags;
    c.expr_type = arena_alloc(arena, ast->node_count * sizeof *c.expr_type);
    c.decl_type = arena_alloc(arena, res->decl_count * sizeof *c.decl_type);
    c.callee = arena_alloc(arena, ast->node_count * sizeof *c.callee);
    c.case_value = arena_alloc(arena, ast->node_count * sizeof *c.case_value);
    type_table_init(&c.tt, res, in, intern(in, "Drop", 4));
    c.tt.decl_type = c.decl_type;

    declarations(&c);
    c.consts = arena_alloc(arena, res->decl_count * sizeof *c.consts);
    memset(c.consts, 0, res->decl_count * sizeof *c.consts);
    c.const_state = bbn_calloc(res->decl_count ? res->decl_count : 1, 1);
    for (DeclId d = 1; d < res->decl_count; d++) {
        ConstValue v;
        if (res->decls[d].kind == D_CONST) const_decl_value(&c, d, &v);
    }
    /* const_state는 함수 검사가 끝난 뒤 푼다: 정수 match 갈래의 const 값을 읽는다 (모두 계산이 끝나 상태 2) */
    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        const Node *item = ast_node(ast, it);
        if (item->kind == N_FUNC) {
            if (!(item->flags & FF_EXTERN)) function(&c, it);
        } else {
            for (uint32_t j = 0; j < item->count; j++) {
                NodeId m = ast_child(ast, item, j);
                if (ast_node(ast, m)->kind == N_METHOD) function(&c, m);
            }
        }
    }

    /* 결과는 아레나로 옮긴다. 소유·Drop 여부는 지금 모두 계산해 둔다 (뒤 단계는 읽기만 한다). */
    for (DeclId d = 1; d < res->decl_count; d++) {
        if (res->decls[d].kind != D_STRUCT) continue;
        TypeId st = type_struct(&c.tt, d);
        type_is_owned(&c.tt, st);
        type_has_drop(&c.tt, st);
    }
    TypeTable *tt = arena_alloc(arena, sizeof *tt);
    *tt = c.tt;
    tt->types.items = arena_alloc(arena, c.tt.types.len * sizeof *tt->types.items);
    memcpy(tt->types.items, c.tt.types.items, c.tt.types.len * sizeof *tt->types.items);
    tt->types.cap = tt->types.len;
    tt->owned_cache = arena_alloc(arena, res->decl_count);
    memcpy(tt->owned_cache, c.tt.owned_cache, res->decl_count);
    tt->drop_cache = arena_alloc(arena, res->decl_count);
    memcpy(tt->drop_cache, c.tt.drop_cache, res->decl_count);
    for (int k = 0; k < 3; k++) {
        tt->index[k] = arena_alloc(arena, (c.tt.index_cap[k] ? c.tt.index_cap[k] : 1) * sizeof *tt->index[k]);
        if (c.tt.index_cap[k]) memcpy(tt->index[k], c.tt.index[k], c.tt.index_cap[k] * sizeof *tt->index[k]);
    }
    type_table_free(&c.tt);
    for (int i = 0; i < 4; i++) buf_free(&c.names[i]);
    free(c.const_state);

    Typed *t = arena_alloc(arena, sizeof *t);
    t->table = tt;
    t->expr_type = c.expr_type;
    t->decl_type = c.decl_type;
    t->callee = c.callee;
    t->consts = c.consts;
    t->case_value = c.case_value;
    t->node_count = ast->node_count;
    t->decl_count = res->decl_count;
    return t;
}

TypeId typed_expr(const Typed *t, NodeId node) {
    return node < t->node_count ? t->expr_type[node] : T_ERROR;
}

uint64_t typed_case_value(const Typed *t, NodeId node) {
    return node < t->node_count ? t->case_value[node] : 0;
}

const ConstValue *typed_const(const Typed *t, DeclId d) {
    static const ConstValue none = {0};
    return d < t->decl_count ? &t->consts[d] : &none;
}

DeclId typed_callee(const Typed *t, NodeId call) {
    return call < t->node_count ? t->callee[call] : 0;
}

TypeId typed_decl(const Typed *t, DeclId d) {
    return d < t->decl_count ? t->decl_type[d] : T_ERROR;
}
