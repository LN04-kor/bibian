/* 소유 검사: 이동, 빌림, mut, 실패 안전, 깊은 복사 경고. 규칙은 own.h 머리말에 있다. */
#include "own/own.h"

#include <string.h>

enum { LIVE, MOVED, FREED };
enum { WHY_CERTAIN, WHY_BRANCH, WHY_ITERATION };

typedef struct {
    uint8_t st, why;
    NodeId at;      /* 옮기거나 해제한 자리 */
    NodeId changed; /* <- 매개변수: 처음 바꾼 자리 (실패 안전 검사) */
} Var;

typedef struct {
    Var *v;
    bool reachable;
} State;

typedef Vec(State) StateVec;

typedef struct {
    StateVec breaks, conts;
} LoopCtx;

typedef struct {
    const Ast *ast;
    const Resolved *res;
    const Typed *typed;
    const SourceMap *sm;
    const Interner *in;
    Diags *diags;
    uint32_t nvars;  /* 지금 함수가 추적하는 변수 수 */
    uint32_t *slot;  /* DeclId → 지금 함수의 상태 칸 + 1 (0 = 이 함수 것이 아님) */
    Vec(DeclId) vars; /* 지금 함수의 변수, 칸 순서 */
    Vec(NodeId) walk; /* 변수 모으기용 작업 목록 */
    State cur;
    Vec(LoopCtx *) loops;
    uint8_t *reported;  /* NodeId → 이미 알림 */
    /* 지금 함수 */
    NodeId fn;
    bool fn_mut;          /* mut 메서드 */
    NodeId *copy_init;    /* 칸 → '='로 깊은 복사해 초기화한 값 (없으면 0) */
    uint8_t *modified;    /* 칸 → 바꾸거나 옮기거나 해제한 적 있음 */
} Own;

/* ---------- 상태 ---------- */

static State st_copy(Own *o, const State *s) {
    State r = {bbn_malloc(o->nvars * sizeof *r.v), s->reachable};
    memcpy(r.v, s->v, o->nvars * sizeof *r.v);
    return r;
}

static void st_free(State *s) {
    free(s->v);
    s->v = NULL;
}

static void st_assign(Own *o, State *dst, const State *src) {
    memcpy(dst->v, src->v, o->nvars * sizeof *dst->v);
    dst->reachable = src->reachable;
}

/* dst에 src를 합친다. 한쪽에서만 옮겨졌으면 why로 표시한다. */
static void st_merge(Own *o, State *dst, const State *src, uint8_t why) {
    if (!src->reachable) return;
    if (!dst->reachable) {
        st_assign(o, dst, src);
        return;
    }
    for (uint32_t i = 0; i < o->nvars; i++) {
        Var *a = &dst->v[i];
        const Var *b = &src->v[i];
        if (!a->changed) a->changed = b->changed;
        if (a->st == LIVE && b->st == LIVE) continue;
        if (a->st != LIVE && b->st != LIVE) continue;
        if (a->st == LIVE) *a = *b;
        if (a->why == WHY_CERTAIN) a->why = why;
    }
}

/* ---------- 도움 함수 ---------- */

static const Node *nd(Own *o, NodeId id) {
    return ast_node(o->ast, id);
}

static DeclId decl_of(Own *o, NodeId id) {
    return resolved_decl(o->res, id);
}

static const Decl *decl(Own *o, DeclId d) {
    return resolved_get(o->res, d);
}

static bool trackable(Own *o, DeclId d) {
    DeclKind k = decl(o, d)->kind;
    return d && (k == D_LOCAL || k == D_PARAM || k == D_LOOP_VAR);
}

/* 상태 벡터는 함수 하나의 변수만 담는다. 전체 선언 수로 잡으면 함수마다 초기화와 분기 복사가
 * 파일 전체 크기에 비례해 컴파일 시간이 함수 수의 제곱으로 늘어난다. */
static bool tracked(Own *o, DeclId d) {
    return d && o->slot[d] != 0;
}

static Var *var(Own *o, State *s, DeclId d) {
    return &s->v[o->slot[d] - 1];
}

static void report_moved(Own *o, NodeId at, DeclId d) {
    if (o->reported[at]) return;
    o->reported[at] = 1;
    const Var *v = var(o, &o->cur, d);
    uint32_t line, col;
    source_line_col(o->sm, nd(o, v->at)->span, &line, &col);
    const char *suffix = v->why == WHY_BRANCH      ? " (moved in one branch)"
                         : v->why == WHY_ITERATION ? " (moved in a previous iteration)"
                                                   : "";
    diag_error(o->diags, nd(o, at)->span, "O0001", "'%s' was %s at %u:%u and cannot be used; assign a new value first%s",
               sym_str(o->in, decl(o, d)->name), v->st == FREED ? "freed" : "moved", line, col, suffix);
}

static void error_once(Own *o, NodeId at, const char *code, const char *msg) {
    if (o->reported[at]) return;
    o->reported[at] = 1;
    diag_error(o->diags, nd(o, at)->span, code, "%s", msg);
}

/* 이름을 읽는다 */
static void use(Own *o, NodeId id) {
    DeclId d = decl_of(o, id);
    if (!tracked(o, d)) return;
    if (var(o, &o->cur, d)->st != LIVE) report_moved(o, id, d);
}

static void set_state(Own *o, DeclId d, uint8_t st, NodeId at) {
    if (!tracked(o, d)) return;
    Var *v = var(o, &o->cur, d);
    NodeId changed = v->changed;
    *v = (Var){st, WHY_CERTAIN, at, changed};
}

/* ---------- 빌림과 mut ---------- */

static bool is_move_param(Own *o, DeclId d) {
    const Decl *dl = decl(o, d);
    return dl->kind == D_PARAM && (nd(o, dl->node)->flags & PF_MOVE);
}

/* 빌린 매개변수: 표시 없음(읽기 전용)과 'mut' 모두. 옮기거나 해제하거나 그대로 돌려줄 수 없다 */
static bool is_borrowed(Own *o, DeclId d) {
    return decl(o, d)->kind == D_PARAM && !is_move_param(o, d);
}

/* 'mut T x' 매개변수: 부른 쪽의 값을 그 자리에서 바꾼다 (바꿀 수는 있지만 옮길 수는 없다) */
static bool is_mut_param(Own *o, DeclId d) {
    const Decl *dl = decl(o, d);
    return dl->kind == D_PARAM && (nd(o, dl->node)->flags & PF_MUT);
}

static bool owned(Own *o, TypeId t) {
    return t && type_is_owned(o->typed->table, t);
}

static Buf *tstr(Own *o, Buf *b, TypeId t) {
    b->len = 0;
    type_string(o->typed->table, o->in, t, b);
    buf_putc(b, '\0');
    return b;
}

static Span span_of(Own *o, NodeId id) {
    return nd(o, id)->span;
}

static const char *text_of(Own *o, NodeId id, int *len) {
    Span s = span_of(o, id);
    *len = (int)(s.hi - s.lo);
    return source_get(o->sm, s.file)->text + s.lo;
}

/* 필드·원소 사슬의 맨 아래 이름 (a.b[i].c → a). 이름이 아니면 0. */
static NodeId root_of(Own *o, NodeId e) {
    for (;;) {
        const Node *n = nd(o, e);
        if (n->kind == N_NAME) return e;
        if (n->kind == N_FIELD_ACCESS || n->kind == N_INDEX) e = n->a;
        else return 0;
    }
}

static const char *fn_name(Own *o) {
    return sym_str(o->in, nd(o, o->fn)->name);
}

/* 바뀐 지역 변수를 기록한다 (깊은 복사 경고, 실패 안전). */
static void note_change(Own *o, DeclId d, NodeId at) {
    if (!tracked(o, d)) return;
    o->modified[o->slot[d] - 1] = 1;
    Var *v = var(o, &o->cur, d);
    if (is_move_param(o, d) && !v->changed) v->changed = at;
}

/* target(또는 그 바탕 변수)을 바꾼다: 대입, mut 메서드, Push. */
static void modify(Own *o, NodeId target) {
    NodeId r = root_of(o, target);
    if (!r) return;
    DeclId d = decl_of(o, r);
    const Decl *dl = decl(o, d);
    if (is_borrowed(o, d) && !is_mut_param(o, d)) {
        Buf b = {0};
        TypeId t = typed_decl(o->typed, d);
        Buf ty = {0};
        tstr(o, &ty, t);
        if (owned(o, t))
            buf_printf(&b, "'%s' is borrowed and cannot be modified; declare it 'mut %s %s' to change the caller's value, "
                       "or take ownership with '%s %s <-'",
                       sym_str(o->in, dl->name), ty.data, sym_str(o->in, dl->name), ty.data, sym_str(o->in, dl->name));
        else
            buf_printf(&b, "parameter '%s' cannot be modified; declare it 'mut %s %s', or copy it into a local first, e.g. '%s m = %s'",
                       sym_str(o->in, dl->name), ty.data, sym_str(o->in, dl->name), ty.data, sym_str(o->in, dl->name));
        buf_putc(&b, '\0');
        error_once(o, r, "O0010", b.data);
        buf_free(&b);
        buf_free(&ty);
        return;
    }
    if (dl->kind == D_FIELD && !o->fn_mut) {
        Buf b = {0};
        buf_printf(&b, "'%s' is not a 'mut' method and cannot modify field '%s'; declare it 'mut'", fn_name(o),
                   sym_str(o->in, dl->name));
        buf_putc(&b, '\0');
        error_once(o, r, "O0013", b.data);
        buf_free(&b);
        return;
    }
    note_change(o, d, r);
}

/* 실패가 나갈 수 있는 자리: 바뀐 <- 매개변수가 있으면 O0020. */
static void fail_point(Own *o, NodeId at) {
    if (!o->cur.reachable || o->reported[at]) return;
    for (size_t i = 0; i < o->vars.len; i++) {
        DeclId d = o->vars.items[i];
        if (!is_move_param(o, d)) continue;
        NodeId ch = var(o, &o->cur, d)->changed;
        if (!ch) continue;
        uint32_t line, col;
        source_line_col(o->sm, span_of(o, ch), &line, &col);
        const char *s = sym_str(o->in, decl(o, d)->name);
        o->reported[at] = 1;
        diag_error(o->diags, span_of(o, at), "O0020",
                   "'%s' was changed at %u:%u and this can still fail; return Fail before changing '%s'", s, line,
                   col, s);
        return;
    }
}

/* ---------- 식 ---------- */

static void ex(Own *o, NodeId id);
static void stmt(Own *o, NodeId id);

static bool is_call(Own *o, NodeId id) {
    NodeKind k = nd(o, id)->kind;
    return k == N_CALL || k == N_METHOD_CALL;
}

/* const는 리터럴처럼 다룬다 (옮기거나 해제하는 자리가 아니다) */
static bool is_const(Own *o, NodeId id) {
    return nd(o, id)->kind == N_NAME && decl(o, decl_of(o, id))->kind == D_CONST;
}

/* `<-`로 넘기는 값: 변수면 옮긴다. 필드·원소는 O0004. */
static void move_operand(Own *o, NodeId v) {
    const Node *n = nd(o, v);
    if (n->kind == N_NAME && decl(o, decl_of(o, v))->kind == D_FIELD) {
        error_once(o, v, "O0004", "cannot move a field or element out; move the whole value");
        return;
    }
    if (n->kind == N_NAME) {
        DeclId d = decl_of(o, v);
        if (is_mut_param(o, d)) {
            Buf b = {0}, ty = {0};
            const char *s = sym_str(o->in, decl(o, d)->name);
            buf_printf(&b, "'%s' is a 'mut' parameter and cannot be moved; the caller still owns it. Copy it, e.g. '%s c = %s'",
                       s, tstr(o, &ty, typed_decl(o->typed, d))->data, s);
            buf_putc(&b, '\0');
            error_once(o, v, "O0021", b.data);
            buf_free(&b);
            buf_free(&ty);
            return;
        }
        if (is_borrowed(o, d)) {
            Buf b = {0}, ty = {0};
            const char *s = sym_str(o->in, decl(o, d)->name);
            buf_printf(&b, "'%s' is borrowed and cannot be moved; copy it first, e.g. '%s c = %s'", s,
                       tstr(o, &ty, typed_decl(o->typed, d))->data, s);
            buf_putc(&b, '\0');
            error_once(o, v, "O0012", b.data);
            buf_free(&b);
            buf_free(&ty);
            return;
        }
        use(o, v);
        note_change(o, d, v);
        set_state(o, d, MOVED, v);
        return;
    }
    if (n->kind == N_FIELD_ACCESS || n->kind == N_INDEX) {
        error_once(o, v, "O0004", "cannot move a field or element out; move the whole value");
        ex(o, v);
        return;
    }
    ex(o, v);
}

/* 'mut' 인자는 그 호출에서 그 값에 닿는 유일한 길이어야 한다: 같은 바탕 변수(a.b[i] → a)를 다른 인자나
 * 받는 값으로 함께 넘기면 O0025. 전역 변수가 없으므로 바탕 변수만 비교하면 된다.
 * 형제 메서드를 이름만으로 부르면(self를 넘김) 필드를 'mut'으로 함께 넘길 수 없다. */
static void check_mut_alias(Own *o, NodeId call, const Node *fn) {
    const Node *c = nd(o, call);
    bool any = false;
    for (uint32_t i = 0; i < c->count; i++)
        if (nd(o, ast_child(o->ast, c, i))->flags & AF_MUT) any = true;
    if (!any || !fn) return;
    DeclId recv = 0;
    bool self_recv = false;
    if (c->kind == N_METHOD_CALL) {
        NodeId r = root_of(o, c->a);
        recv = r ? decl_of(o, r) : 0;
    } else if (fn->kind == N_METHOD) {
        self_recv = true;
    }
    for (uint32_t i = 0; i < c->count; i++) {
        const Node *a = nd(o, ast_child(o->ast, c, i));
        if (!(a->flags & AF_MUT)) continue;
        NodeId r = root_of(o, a->a);
        if (!r) continue;
        DeclId d = decl_of(o, r);
        bool clash = (recv && recv == d) || (self_recv && decl(o, d)->kind == D_FIELD);
        for (uint32_t j = 0; !clash && j < c->count; j++) {
            if (j == i) continue;
            NodeId r2 = root_of(o, nd(o, ast_child(o->ast, c, j))->a);
            if (r2 && decl_of(o, r2) == d) clash = true;
        }
        if (clash) {
            Buf b = {0};
            const char *s = sym_str(o->in, decl(o, d)->name);
            if (self_recv && decl(o, d)->kind == D_FIELD)
                buf_printf(&b, "field '%s' cannot be passed as 'mut' to a method of the same value; that method "
                               "already reaches '%s' through the value", s, s);
            else
                buf_printf(&b, "'%s' is passed as 'mut' and is also reached by another argument of this call; "
                               "pass it only once (or copy the other one first)", s);
            buf_putc(&b, '\0');
            error_once(o, ast_child(o->ast, c, i), "O0025", b.data);
            buf_free(&b);
        }
    }
}

/* F(mut x): 자리여야 하고, 바꿀 수 있어야 한다 (읽기 전용 매개변수, const, mut 아닌 메서드의 필드는 안 된다) */
static void mut_arg(Own *o, NodeId v) {
    NodeKind k = nd(o, v)->kind;
    if ((k != N_NAME && k != N_FIELD_ACCESS && k != N_INDEX) || is_const(o, v) || !root_of(o, v) ||
        is_const(o, root_of(o, v))) {
        error_once(o, v, "O0024", "'mut' needs a variable, field or element that can be changed");
        ex(o, v);
        return;
    }
    ex(o, v); /* 옮겨진 값이면 여기서 알린다 */
    modify(o, v);
}

static void args(Own *o, NodeId call) {
    const Node *c = nd(o, call);
    DeclId callee = typed_callee(o->typed, call);
    const Decl *cd = decl(o, callee);
    const Node *fn = (cd->kind == D_FUNC || cd->kind == D_METHOD) ? nd(o, cd->node) : NULL;
    check_mut_alias(o, call, fn);
    for (uint32_t i = 0; i < c->count; i++) {
        NodeId arg = ast_child(o->ast, c, i);
        const Node *a = nd(o, arg);
        bool marked = (a->flags & AF_MOVE) != 0;
        bool mut_marked = (a->flags & AF_MUT) != 0;
        bool takes = false, mut = false;
        const char *pname = "";
        if (fn && i < fn->count) {
            const Node *prm = nd(o, ast_child(o->ast, fn, i));
            takes = (prm->flags & PF_MOVE) != 0;
            mut = (prm->flags & PF_MUT) != 0;
            pname = sym_str(o->in, prm->name);
        } else if (!fn && cd->kind == D_BUILTIN) {
            pname = sym_str(o->in, cd->name);
        } else {
            ex(o, a->a); /* 개수가 틀린 호출: types가 알렸다 */
            continue;
        }
        if (mut || mut_marked) {
            if (mut && !mut_marked) {
                Buf b = {0};
                int len;
                const char *txt = text_of(o, a->a, &len);
                buf_printf(&b, "parameter '%s' is 'mut' and changes the argument; write 'mut %.*s'", pname, len, txt);
                buf_putc(&b, '\0');
                error_once(o, arg, "O0022", b.data);
                buf_free(&b);
                ex(o, a->a);
            } else if (!mut) {
                Buf b = {0};
                if (fn) buf_printf(&b, "parameter '%s' does not change its argument; remove 'mut'", pname);
                else buf_printf(&b, "'%s' does not change its arguments; remove 'mut'", pname);
                buf_putc(&b, '\0');
                error_once(o, arg, "O0023", b.data);
                buf_free(&b);
                ex(o, a->a);
            } else {
                mut_arg(o, a->a);
            }
            continue;
        }
        if (takes && !marked) {
            Buf b = {0};
            const Source *src = source_get(o->sm, a->span.file);
            Span vs = nd(o, a->a)->span;
            if (nd(o, a->a)->kind == N_NAME)
                buf_printf(&b, "parameter '%s' takes ownership; write '%s(<-%.*s)'", pname, sym_str(o->in, c->name),
                           (int)(vs.hi - vs.lo), src->text + vs.lo);
            else
                buf_printf(&b, "parameter '%s' takes ownership; write '<-' before the argument", pname);
            buf_putc(&b, '\0');
            error_once(o, arg, "O0002", b.data);
            buf_free(&b);
            ex(o, a->a);
        } else if (!takes && marked) {
            Buf b = {0};
            if (fn) buf_printf(&b, "parameter '%s' only borrows; remove '<-'", pname);
            else buf_printf(&b, "'%s' only borrows its arguments; remove '<-'", pname);
            buf_putc(&b, '\0');
            error_once(o, arg, "O0003", b.data);
            buf_free(&b);
            ex(o, a->a);
        } else if (takes) {
            NodeId v = a->a;
            if (nd(o, v)->kind == N_TRY) v = nd(o, v)->a;
            NodeKind k = nd(o, v)->kind;
            if ((k != N_NAME && k != N_FIELD_ACCESS && k != N_INDEX && !is_call(o, v)) || is_const(o, v)) {
                error_once(o, a->a, "O0006",
                           "'<-' moves from a variable or a call result; store the value in a variable first");
                ex(o, a->a);
            } else {
                move_operand(o, a->a);
            }
        } else {
            ex(o, a->a);
        }
    }
}

/* 구조체·배열 리터럴의 칸과 Push 인자: 이름 붙은 소유 값은 '<-'로만 넣는다 (복사·이동이 숨지 않게). */
static void slot_value(Own *o, NodeId v, bool marked, NodeId at) {
    TypeId t = typed_expr(o->typed, v);
    NodeKind k = nd(o, v)->kind;
    bool place = (k == N_NAME || k == N_FIELD_ACCESS || k == N_INDEX) && !is_const(o, v);
    int len;
    const char *txt = text_of(o, v, &len);
    if (marked) {
        if (t != T_ERROR && !owned(o, t)) {
            Buf b = {0}, ty = {0};
            buf_printf(&b, "'%s' does not own memory; remove '<-'", tstr(o, &ty, t)->data);
            buf_putc(&b, '\0');
            error_once(o, at, "O0008", b.data);
            buf_free(&b);
            buf_free(&ty);
            ex(o, v);
        } else if (place) {
            move_operand(o, v);
        } else if (is_call(o, v) || k == N_TRY) {
            ex(o, v);
        } else {
            error_once(o, at, "O0006", "'<-' moves from a variable or a call result; remove '<-' here");
            ex(o, v);
        }
        return;
    }
    if (place && owned(o, t)) {
        Buf b = {0};
        buf_printf(&b, "'%.*s' would be copied without '='; write '<-%.*s' to move it, or copy it into a variable first",
                   len, txt, len, txt);
        buf_putc(&b, '\0');
        error_once(o, at, "O0007", b.data);
        buf_free(&b);
    }
    ex(o, v);
}

/* 소유 값을 옮겨 받는 내장 메서드 인자의 위치: Push(v)는 0, Insert(i, v)는 1. 아니면 -1 */
static int slot_param(Own *o, NodeId call) {
    const Node *n = nd(o, call);
    if (n->kind != N_METHOD_CALL || typed_callee(o->typed, call)) return -1;
    TypeId r = typed_expr(o->typed, n->a);
    if (type_info(o->typed->table, r)->kind != TY_ARRAY) return -1;
    const char *m = sym_str(o->in, n->name);
    return strcmp(m, "Push") == 0 ? 0 : strcmp(m, "Insert") == 0 ? 1 : -1;
}

/* 받는 값을 바꾸는 내장 메서드 (Push, Append, Sort, Pop, RemoveAt, Insert, Clear, Resize, Reverse, AppendByte) */
static bool builtin_mutates(Own *o, NodeId call) {
    const Node *n = nd(o, call);
    if (n->kind != N_METHOD_CALL || typed_callee(o->typed, call)) return false;
    TypeId r = typed_expr(o->typed, n->a);
    if (type_info(o->typed->table, r)->kind != TY_ARRAY && r != T_STR) return false;
    return builtin_method_mutates(sym_str(o->in, n->name));
}

/* 호출이 받는 값을 바꾸는지: mut 메서드, 바꾸는 내장 메서드 */
static bool mutating_call(Own *o, NodeId call) {
    if (builtin_mutates(o, call)) return true;
    const Decl *cd = decl(o, typed_callee(o->typed, call));
    return cd->kind == D_METHOD && (nd(o, cd->node)->flags & MF_MUT);
}

/* try ... or: 실패 갈래는 호출 전 상태에서 시작한다. after_success는 성공 갈래 끝에 할 일(대입). */
static void try_or(Own *o, NodeId id, void (*after_success)(Own *, NodeId), NodeId ctx) {
    const Node *n = nd(o, id);
    State before = st_copy(o, &o->cur);
    ex(o, n->a);
    if (after_success) after_success(o, ctx);
    State success = st_copy(o, &o->cur);
    st_assign(o, &o->cur, &before);
    if (n->c) {
        if (n->count) set_state(o, decl_of(o, ast_child(o->ast, n, 0)), LIVE, ast_child(o->ast, n, 0));
        stmt(o, n->c);
    } else {
        ex(o, n->b);
        if (after_success) after_success(o, ctx);
    }
    st_merge(o, &o->cur, &success, WHY_BRANCH);
    st_free(&before);
    st_free(&success);
}

static void ex(Own *o, NodeId id) {
    if (!id) return;
    const Node *n = nd(o, id);
    switch (n->kind) {
    case N_NAME: use(o, id); break;
    case N_CALL:
        /* 메서드 안에서 이름만으로 부른 mut 형제 메서드 */
        if (mutating_call(o, id) && !o->fn_mut) {
            Buf b = {0};
            buf_printf(&b, "'%s' is not a 'mut' method and cannot call 'mut' method '%s'; declare it 'mut'",
                       fn_name(o), sym_str(o->in, n->name));
            buf_putc(&b, '\0');
            error_once(o, id, "O0013", b.data);
            buf_free(&b);
        }
        args(o, id);
        break;
    case N_METHOD_CALL:
        if (decl(o, decl_of(o, n->a))->kind == D_MODULE) {
            args(o, id);
            break;
        }
        ex(o, n->a);
        int slot = slot_param(o, id);
        if (slot >= 0) {
            for (uint32_t i = 0; i < n->count; i++) {
                const Node *a = nd(o, ast_child(o->ast, n, i));
                if ((int)i == slot) slot_value(o, a->a, (a->flags & AF_MOVE) != 0, ast_child(o->ast, n, i));
                else ex(o, a->a);
            }
        } else {
            args(o, id);
        }
        if (mutating_call(o, id)) modify(o, n->a);
        break;
    case N_TRY:
        if (n->b || n->c) {
            try_or(o, id, NULL, 0);
        } else {
            fail_point(o, id);
            ex(o, n->a);
        }
        break;
    case N_ARRAY_LIT:
        for (uint32_t i = 0; i < n->count; i++) {
            NodeId el = ast_child(o->ast, n, i);
            slot_value(o, nd(o, el)->a, (nd(o, el)->flags & AF_MOVE) != 0, el);
        }
        break;
    case N_STRUCT_LIT:
        for (uint32_t i = 0; i < n->count; i++) {
            NodeId fi = ast_child(o->ast, n, i);
            slot_value(o, nd(o, fi)->a, (nd(o, fi)->flags & FIF_MOVE) != 0, fi);
        }
        break;
    default:
        ex(o, n->a);
        ex(o, n->b);
        ex(o, n->c);
        for (uint32_t i = 0; i < n->count; i++) ex(o, ast_child(o->ast, n, i));
        break;
    }
}

/* ---------- 문장 ---------- */

/* 대입 대상: 이름이면 다시 살린다. 필드·원소면 바탕 변수를 읽는다. */
static void revive_target(Own *o, NodeId stmt_id) {
    NodeId t = nd(o, stmt_id)->a;
    if (nd(o, t)->kind == N_NAME) set_state(o, decl_of(o, t), LIVE, t);
}

static void value_then_target(Own *o, NodeId id, bool move) {
    const Node *n = nd(o, id);
    if (nd(o, n->a)->kind != N_NAME) ex(o, n->a); /* a.f = v: a를 읽는다 */
    modify(o, n->a);
    NodeId v = n->b;
    if (nd(o, v)->kind == N_TRY && (nd(o, v)->b || nd(o, v)->c)) {
        try_or(o, v, revive_target, id);
        return;
    }
    if (move) move_operand(o, v);
    else ex(o, v);
    revive_target(o, id);
}

static void var_decl(Own *o, NodeId id) {
    const Node *n = nd(o, id);
    NodeId v = n->b;
    if (nd(o, v)->kind == N_TRY && (nd(o, v)->b || nd(o, v)->c)) try_or(o, v, NULL, 0);
    else if (n->flags & VF_MOVE) move_operand(o, v);
    else ex(o, v);
    DeclId d = decl_of(o, id);
    set_state(o, d, LIVE, id);
    NodeKind k = nd(o, v)->kind;
    if (!(n->flags & VF_MOVE) && tracked(o, d) && owned(o, typed_decl(o->typed, d)) &&
        (k == N_NAME || k == N_FIELD_ACCESS || k == N_INDEX) && !is_const(o, v))
        o->copy_init[o->slot[d] - 1] = v;
}

static bool is_true(Own *o, NodeId cond) {
    return cond && nd(o, cond)->kind == N_BOOL && nd(o, cond)->flags;
}

static void merge_all(Own *o, State *dst, StateVec *v, uint8_t why) {
    for (size_t i = 0; i < v->len; i++) st_merge(o, dst, &v->items[i], why);
}

static void clear_states(StateVec *v) {
    for (size_t i = 0; i < v->len; i++) st_free(&v->items[i]);
    v->len = 0;
}

/* 반복 한 바퀴: 조건(있으면)과 본문. 끝 상태는 o->cur, 조건이 거짓인 상태는 *at_cond. */
static void one_pass(Own *o, LoopCtx *ctx, NodeId cond, NodeId body, State *at_cond) {
    clear_states(&ctx->breaks);
    clear_states(&ctx->conts);
    ex(o, cond);
    st_assign(o, at_cond, &o->cur);
    stmt(o, body);
    merge_all(o, &o->cur, &ctx->conts, WHY_BRANCH);
}

static void loop(Own *o, NodeId cond, NodeId body, bool infinite) {
    LoopCtx *ctx = bbn_calloc(1, sizeof *ctx);
    vec_push(&o->loops, ctx);
    State entry = st_copy(o, &o->cur);
    State at_cond = st_copy(o, &o->cur);

    one_pass(o, ctx, cond, body, &at_cond); /* 첫 바퀴 */
    State next = st_copy(o, &entry);         /* 둘째 바퀴: 처음 ⊔ 한 바퀴 뒤 */
    st_merge(o, &next, &o->cur, WHY_ITERATION);
    st_assign(o, &o->cur, &next);
    one_pass(o, ctx, cond, body, &at_cond);

    /* 나가는 상태: 조건이 거짓인 때(무한 반복이면 없음)와 break들 */
    State out = st_copy(o, &at_cond);
    if (infinite) out.reachable = false;
    merge_all(o, &out, &ctx->breaks, WHY_BRANCH);
    st_assign(o, &o->cur, &out);

    st_free(&entry);
    st_free(&at_cond);
    st_free(&next);
    st_free(&out);
    clear_states(&ctx->breaks);
    clear_states(&ctx->conts);
    vec_free(&ctx->breaks);
    vec_free(&ctx->conts);
    free(ctx);
    o->loops.len--;
}

static void jump(Own *o, bool is_break) {
    if (o->loops.len == 0) return; /* resolve가 알렸다 */
    LoopCtx *ctx = o->loops.items[o->loops.len - 1];
    State s = st_copy(o, &o->cur);
    vec_push(is_break ? &ctx->breaks : &ctx->conts, s);
    o->cur.reachable = false;
}

static void block(Own *o, NodeId id) {
    const Node *n = nd(o, id);
    for (uint32_t i = 0; i < n->count; i++) stmt(o, ast_child(o->ast, n, i));
}

/* return: 지역 변수는 옮겨 나간다. 빌린 값이나 필드·원소를 돌려주면 숨은 복사가 되므로 O0011. */
static void ret(Own *o, NodeId id) {
    NodeId v = nd(o, id)->a;
    if (v && nd(o, v)->kind == N_FAIL_LIT) {
        ex(o, v);
        fail_point(o, id);
    } else if (v) {
        TypeId t = typed_expr(o->typed, v);
        NodeKind k = nd(o, v)->kind;
        NodeId r = (k == N_NAME || k == N_FIELD_ACCESS || k == N_INDEX) ? root_of(o, v) : 0;
        DeclId d = r ? decl_of(o, r) : 0;
        if (owned(o, t) && r && (k != N_NAME || is_borrowed(o, d) || decl(o, d)->kind == D_FIELD)) {
            Buf b = {0}, ty = {0};
            int len;
            const char *txt = text_of(o, v, &len);
            tstr(o, &ty, t);
            if (k == N_NAME && is_mut_param(o, d))
                buf_printf(&b, "'%.*s' is a 'mut' parameter and cannot be returned (the caller owns it); copy it first, e.g. '%s c = %.*s', and return 'c'",
                           len, txt, ty.data, len, txt);
            else if (k == N_NAME && is_borrowed(o, d))
                buf_printf(&b, "'%.*s' is borrowed and cannot be returned; copy it first, e.g. '%s c = %.*s', and return 'c'",
                           len, txt, ty.data, len, txt);
            else
                buf_printf(&b, "returning '%.*s' would copy it without '='; copy it first, e.g. '%s c = %.*s', and return 'c'",
                           len, txt, ty.data, len, txt);
            buf_putc(&b, '\0');
            error_once(o, v, "O0011", b.data);
            buf_free(&b);
            buf_free(&ty);
            ex(o, v);
        } else if (k == N_NAME && owned(o, t)) {
            use(o, v);
            note_change(o, d, v); /* 옮겨 나간다 */
        } else {
            ex(o, v);
        }
    }
    o->cur.reachable = false;
}

static void stmt(Own *o, NodeId id) {
    if (!id) return;
    const Node *n = nd(o, id);
    switch (n->kind) {
    case N_BLOCK: block(o, id); break;
    case N_VAR: var_decl(o, id); break;
    case N_ASSIGN: value_then_target(o, id, false); break;
    case N_MOVE_ASSIGN: value_then_target(o, id, true); break;
    case N_IF: {
        ex(o, n->a);
        State before = st_copy(o, &o->cur);
        stmt(o, n->b);
        State then_s = st_copy(o, &o->cur);
        st_assign(o, &o->cur, &before);
        stmt(o, n->c);
        st_merge(o, &o->cur, &then_s, WHY_BRANCH);
        st_free(&before);
        st_free(&then_s);
        break;
    }
    case N_MATCH: {
        /* 갈래 중 하나만 돈다 (빠짐없음은 types가 확인했다): 갈래마다 같은 시작 상태에서 돌고 합친다 */
        ex(o, n->a);
        State before = st_copy(o, &o->cur);
        State joined = st_copy(o, &o->cur);
        joined.reachable = false;
        for (uint32_t i = 0; i < n->count; i++) {
            st_assign(o, &o->cur, &before);
            stmt(o, nd(o, ast_child(o->ast, n, i))->b);
            st_merge(o, &joined, &o->cur, WHY_BRANCH);
        }
        if (n->count) st_assign(o, &o->cur, &joined);
        st_free(&before);
        st_free(&joined);
        break;
    }
    case N_LOOP_WHILE: loop(o, n->a, n->b, is_true(o, n->a)); break;
    case N_LOOP_RANGE: {
        const Node *var = nd(o, n->a);
        ex(o, var->b);
        ex(o, n->b);
        set_state(o, decl_of(o, n->a), LIVE, n->a);
        loop(o, 0, n->c, false);
        break;
    }
    case N_BREAK: jump(o, true); break;
    case N_CONTINUE: jump(o, false); break;
    case N_RETURN: ret(o, id); break;
    case N_FREE:
        if (nd(o, n->a)->kind == N_NAME && is_mut_param(o, decl_of(o, n->a))) {
            error_once(o, n->a, "O0012", "a 'mut' parameter cannot be freed; the caller owns it");
        } else if (nd(o, n->a)->kind == N_NAME && is_borrowed(o, decl_of(o, n->a))) {
            error_once(o, n->a, "O0012", "a borrowed parameter cannot be freed; its owner frees it");
        } else if (nd(o, n->a)->kind == N_NAME) {
            use(o, n->a);
            note_change(o, decl_of(o, n->a), n->a);
            set_state(o, decl_of(o, n->a), FREED, n->a);
        } else {
            ex(o, n->a);
        }
        break;
    case N_EXPR_STMT: ex(o, n->a); break;
    default: ex(o, id); break;
    }
}

/* ---------- 항목 ---------- */

static void params(Own *o, NodeId fn) {
    const Node *f = nd(o, fn);
    for (uint32_t i = 0; i < f->count; i++) {
        NodeId p = ast_child(o->ast, f, i);
        const Node *pn = nd(o, p);
        TypeId t = typed_decl(o->typed, decl_of(o, p));
        if ((pn->flags & PF_MOVE) && t && !type_is_owned(o->typed->table, t)) {
            Buf b = {0};
            buf_putc(&b, '\'');
            type_string(o->typed->table, o->in, t, &b);
            buf_printf(&b, "' does not own memory; remove '<-' from parameter '%s'", sym_str(o->in, pn->name));
            buf_putc(&b, '\0');
            error_once(o, p, "O0005", b.data);
            buf_free(&b);
        }
    }
}

/* 함수 안에서 선언된 변수(매개변수, 지역, 반복 변수)에 상태 칸을 준다. 함수 크기에 비례한다. */
static void collect_vars(Own *o, NodeId fn) {
    o->vars.len = 0;
    o->walk.len = 0;
    vec_push(&o->walk, fn);
    while (o->walk.len) {
        NodeId id = o->walk.items[--o->walk.len];
        const Node *n = nd(o, id);
        if (n->kind == N_PARAM || n->kind == N_VAR || n->kind == N_RANGE_VAR || n->kind == N_FAIL_VAR) {
            DeclId d = decl_of(o, id);
            if (trackable(o, d) && !o->slot[d]) {
                vec_push(&o->vars, d);
                o->slot[d] = (uint32_t)o->vars.len;
            }
        }
        if (n->a) vec_push(&o->walk, n->a);
        if (n->b) vec_push(&o->walk, n->b);
        if (n->c) vec_push(&o->walk, n->c);
        for (uint32_t i = 0; i < n->count; i++) vec_push(&o->walk, ast_child(o->ast, n, i));
    }
    o->nvars = (uint32_t)o->vars.len;
    free(o->cur.v);
    o->cur.v = bbn_calloc(o->nvars ? o->nvars : 1, sizeof *o->cur.v);
}

static void function(Own *o, NodeId fn) {
    collect_vars(o, fn);
    o->fn = fn;
    o->fn_mut = nd(o, fn)->kind == N_METHOD && (nd(o, fn)->flags & MF_MUT);
    free(o->copy_init);
    free(o->modified);
    o->copy_init = bbn_calloc(o->nvars ? o->nvars : 1, sizeof *o->copy_init);
    o->modified = bbn_calloc(o->nvars ? o->nvars : 1, 1);
    for (uint32_t i = 0; i < o->nvars; i++) o->cur.v[i] = (Var){LIVE, WHY_CERTAIN, 0, 0};
    o->cur.reachable = true;
    params(o, fn);
    stmt(o, nd(o, fn)->b);
    /* 깊은 복사로 만든 뒤 한 번도 바꾸지 않은 지역 변수 */
    for (uint32_t i = 0; i < o->nvars; i++) {
        NodeId init = o->copy_init[i];
        if (!init || o->modified[i]) continue;
        int len;
        const char *txt = text_of(o, init, &len);
        diag_warning(o->diags, span_of(o, init), "W0001",
                     "'%s' is a deep copy that is never modified; use '%.*s' directly or pass it as an argument",
                     sym_str(o->in, decl(o, o->vars.items[i])->name), len, txt);
    }
    for (size_t i = 0; i < o->vars.len; i++) o->slot[o->vars.items[i]] = 0;
}

void own_check(const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm, const Interner *in,
               Diags *diags) {
    Own o = {0};
    o.ast = ast;
    o.res = res;
    o.typed = typed;
    o.sm = sm;
    o.in = in;
    o.diags = diags;
    o.slot = bbn_calloc(res->decl_count ? res->decl_count : 1, sizeof *o.slot);
    o.reported = bbn_calloc(ast->node_count, 1);

    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        const Node *item = ast_node(ast, it);
        if (item->kind == N_FUNC) {
            if (!(item->flags & FF_EXTERN)) function(&o, it);
        } else if (item->kind == N_STRUCT) {
            for (uint32_t j = 0; j < item->count; j++) {
                NodeId m = ast_child(ast, item, j);
                if (ast_node(ast, m)->kind == N_METHOD) function(&o, m);
            }
        }
    }
    free(o.cur.v);
    free(o.copy_init);
    free(o.modified);
    free(o.slot);
    vec_free(&o.vars);
    vec_free(&o.walk);
    free(o.reported);
    vec_free(&o.loops);
}
