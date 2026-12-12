/* lower: AST → IR. 규칙은 lower.h 머리말에 있다. */
#include "lower/lower.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    Vec(SlotId) slots; /* 이 범위를 나갈 때 해제할 칸, 선언 순 */
} Scope;

typedef struct {
    Arena *arena;
    const Ast *ast;
    const Resolved *res;
    const Typed *typed;
    Interner *in;
    Ir *ir;
    IrFunc *f;
    IrBlock *cur;
    Vec(Scope) scopes;
    Vec(uint32_t) loops; /* 반복마다: 본문 범위가 시작하는 scopes 깊이 */
    uint32_t block_scope; /* 지역 변수를 넣을 범위 (문장 범위 바로 아래) */
    SlotId *slot_of;      /* DeclId → 지금 함수의 칸 */
    Sym push_sym;
    Sym insert_sym;
} Lower;

/* ---------- 도움 ---------- */

static const Node *nd(Lower *l, NodeId id) {
    return ast_node(l->ast, id);
}

static const Decl *decl(Lower *l, DeclId d) {
    return resolved_get(l->res, d);
}

static DeclId decl_of(Lower *l, NodeId id) {
    return resolved_decl(l->res, id);
}

static const TypeInfo *tinfo(Lower *l, TypeId t) {
    return type_info(l->typed->table, t);
}

static bool owned(Lower *l, TypeId t) {
    return t && type_is_owned(l->typed->table, t);
}

static void *alloc(Lower *l, size_t n) {
    return arena_alloc(l->arena, n ? n : 1);
}

static SlotId new_slot(Lower *l, TypeId t, Sym name, SlotKind kind) {
    IrSlot s = {t, name, kind};
    vec_push(&l->f->slots, s);
    return (SlotId)(l->f->slots.len - 1);
}

static void scope_add(Lower *l, uint32_t scope, SlotId s) {
    if (!owned(l, l->f->slots.items[s].type)) return;
    if (l->f->slots.items[s].kind == SK_PARAM || l->f->slots.items[s].kind == SK_MUT_PARAM) return;
    vec_push(&l->scopes.items[scope].slots, s);
}

static SlotId new_temp(Lower *l, TypeId t) {
    SlotId s = new_slot(l, t, 0, SK_TEMP);
    scope_add(l, (uint32_t)l->scopes.len - 1, s);
    return s;
}

/* 해제하지 않는 임시 칸 (반환 값, 실패 메시지) */
static SlotId new_raw_temp(Lower *l, TypeId t) {
    return new_slot(l, t, 0, SK_TEMP);
}

static void emit(Lower *l, IrInst *in) {
    vec_push(l->cur, *in);
}

static IrPlace slot_place(Lower *l, SlotId s) {
    IrPlace p = {0};
    p.slot = s;
    p.type = l->f->slots.items[s].type;
    return p;
}

static IrVal place_val(IrPlace p) {
    IrVal v = {0};
    v.kind = V_PLACE;
    v.type = p.type;
    v.place = p;
    return v;
}

static bool is_temp_place(Lower *l, const IrVal *v) {
    return v->kind == V_PLACE && v->place.slot && v->place.nproj == 0 &&
           l->f->slots.items[v->place.slot].kind == SK_TEMP;
}

static IrPlace to_place(Lower *l, IrVal v, Span sp) {
    if (v.kind == V_PLACE) return v.place;
    SlotId t = new_temp(l, v.type);
    IrInst in = {0};
    in.op = IR_SET;
    in.span = sp;
    in.has_dst = true;
    in.dst = slot_place(l, t);
    in.a = v;
    emit(l, &in);
    return slot_place(l, t);
}

static IrPlace add_proj(Lower *l, IrPlace base, IrProj pj) {
    IrProj *ps = alloc(l, (base.nproj + 1) * sizeof *ps);
    if (base.nproj) memcpy(ps, base.proj, base.nproj * sizeof *ps);
    ps[base.nproj] = pj;
    base.proj = ps;
    base.nproj++;
    base.type = pj.type;
    return base;
}

static DeclId field_decl(Lower *l, TypeId st, Sym name) {
    uint32_t n;
    const DeclId *m = resolved_members(l->res, tinfo(l, st)->decl, &n);
    for (uint32_t i = 0; i < n; i++)
        if (decl(l, m[i])->kind == D_FIELD && decl(l, m[i])->name == name) return m[i];
    return 0;
}

/* ---------- 범위와 정리 ---------- */

static void push_scope(Lower *l) {
    Scope s = {0};
    vec_push(&l->scopes, s);
}

static void emit_free(Lower *l, SlotId s) {
    IrInst in = {0};
    in.op = IR_FREE;
    in.has_dst = true;
    in.dst = slot_place(l, s);
    emit(l, &in);
}

static void pop_scope(Lower *l, bool emit_frees) {
    Scope *s = &l->scopes.items[l->scopes.len - 1];
    if (emit_frees)
        for (size_t i = s->slots.len; i-- > 0;) emit_free(l, s->slots.items[i]);
    vec_free(&s->slots);
    l->scopes.len--;
}

/* 깊이 depth 이상의 범위를 나갈 때 해제할 칸. 실패로 나가면 '<-' 매개변수는 뺀다. */
static void cleanup(Lower *l, uint32_t depth, bool failing, IrInst *in) {
    Vec(SlotId) out = {0};
    for (size_t k = l->scopes.len; k-- > depth;) {
        Scope *s = &l->scopes.items[k];
        for (size_t i = s->slots.len; i-- > 0;) {
            SlotId id = s->slots.items[i];
            if (failing && l->f->slots.items[id].kind == SK_MOVE_PARAM) continue;
            vec_push(&out, id);
        }
    }
    in->nfrees = (uint32_t)out.len;
    in->frees = alloc(l, out.len * sizeof *in->frees);
    if (out.len) memcpy(in->frees, out.items, out.len * sizeof *in->frees);
    vec_free(&out);
}

static IrBlock *new_block(Lower *l) {
    (void)l;
    return bbn_calloc(1, sizeof(IrBlock));
}

/* ---------- 식 ---------- */

static IrVal lower_expr(Lower *l, NodeId id);
static void lower_stmt(Lower *l, NodeId id);
static void lower_block_stmts(Lower *l, NodeId blk);

static IrVal int_val(TypeId t, uint64_t bits) {
    IrVal v = {0};
    v.kind = V_INT;
    v.type = t;
    v.bits = bits;
    return v;
}

static uint64_t parse_uint(const char *s) {
    uint64_t v;
    lex_int_value(s, &v); /* 범위는 types가 확인했다 */
    return v;
}

static double parse_float(const char *s) {
    char buf[128];
    size_t n = 0;
    for (; *s && n + 1 < sizeof buf; s++)
        if (*s != '_') buf[n++] = *s;
    buf[n] = '\0';
    return strtod(buf, NULL);
}

static IrPlace lower_place(Lower *l, NodeId id);

/* const: 컴파일할 때 계산한 값을 리터럴처럼 */
static IrVal const_val(Lower *l, NodeId id) {
    const ConstValue *c = typed_const(l->typed, decl_of(l, id));
    IrVal v = {0};
    v.type = typed_expr(l->typed, id);
    if (v.type == T_FLOAT) {
        v.kind = V_FLOAT;
        v.f = c->f;
    } else if (v.type == T_BOOL) {
        v.kind = V_BOOL;
        v.bits = c->bits;
    } else if (v.type == T_STR) {
        v.kind = V_STR;
        v.str = c->str;
    } else {
        v.kind = V_INT;
        v.bits = c->bits;
    }
    return v;
}

/* Color.Red: 선언 순서 번호 */
static IrVal enum_val(Lower *l, NodeId id) {
    const Decl *v = decl(l, decl_of(l, id));
    int k = resolved_enum_index(l->res, v->owner, v->name);
    return int_val(typed_expr(l->typed, id), (uint64_t)(k < 0 ? 0 : k));
}

/* 값을 칸에 넣는다. move: '<-'. 소유 값의 임시 칸은 언제나 옮긴다 (복사하지 않는다). */
static void store(Lower *l, IrPlace dst, IrVal v, bool move, Span sp) {
    IrInst in = {0};
    in.span = sp;
    in.has_dst = true;
    in.dst = dst;
    in.a = v;
    if (v.kind == V_PLACE && owned(l, v.type)) in.op = (move || is_temp_place(l, &v)) ? IR_MOVE : IR_COPY;
    else in.op = IR_SET;
    emit(l, &in);
}

static IrArg arg_for(Lower *l, NodeId value, bool takes) {
    IrArg a = {0};
    a.val = lower_expr(l, value);
    if (takes && a.val.kind == V_PLACE) a.move = true;
    return a;
}

/* 리터럴 칸과 Push: 소유 값의 자리면 옮긴다 (own이 '<-'를 강제했다), 리터럴은 그대로 */
static IrArg slot_arg(Lower *l, NodeId value) {
    IrArg a = {0};
    a.val = lower_expr(l, value);
    if (a.val.kind == V_PLACE && owned(l, a.val.type)) a.move = true;
    return a;
}

/* 호출 명령을 채운다 (내보내지는 않는다). 돌려주는 타입이 void가 아니면 임시 칸을 dst로 */
static void build_call(Lower *l, NodeId id, IrInst *in, bool keep_temp) {
    const Node *n = nd(l, id);
    memset(in, 0, sizeof *in);
    in->op = IR_CALL;
    in->span = n->span;
    DeclId callee = typed_callee(l->typed, id);
    const Decl *cd = decl(l, callee);
    const Node *fn = NULL;
    if (cd->kind == D_BUILTIN) {
        in->builtin = cd->builtin;
        in->callee = callee;
    } else if (cd->kind == D_FUNC || cd->kind == D_METHOD) {
        in->callee = callee;
        fn = nd(l, cd->node);
    }
    if (n->kind == N_METHOD_CALL && cd->kind != D_BUILTIN && cd->kind != D_FUNC) { /* io.F는 받는 값이 모듈 */
        IrVal r = lower_expr(l, n->a);
        in->has_recv = true;
        in->recv = to_place(l, r, nd(l, n->a)->span);
        if (!fn) in->method = n->name; /* 내장 메서드 */
    } else if (n->kind == N_CALL && cd->kind == D_METHOD) {
        in->recv_self = true;
    }
    in->nargs = n->count;
    if (in->builtin == BI_TOTYPE) { /* ToType(x, T): 타입에 맞는 변환 하나로, 인자는 값 하나 */
        const Decl *td = decl(l, decl_of(l, nd(l, ast_child(l->ast, n, 1))->a));
        in->builtin = td->builtin == BI_STR ? BI_TOSTR : builtin_conversion_for(td->builtin);
        in->nargs = 1;
    }
    in->args = alloc(l, in->nargs * sizeof *in->args);
    /* Push(v), Insert(i, v): 소유 값은 배열로 옮긴다 */
    int slot = !in->method ? -1 : in->method == l->push_sym ? 0 : in->method == l->insert_sym ? 1 : -1;
    for (uint32_t i = 0; i < in->nargs; i++) {
        const Node *a = nd(l, ast_child(l->ast, n, i));
        uint32_t pf = fn && i < fn->count ? nd(l, ast_child(l->ast, fn, i))->flags : 0;
        if (pf & PF_MUT) { /* F(mut x): x의 주소 */
            IrArg ra = {0};
            ra.val = place_val(lower_place(l, a->a));
            ra.ref = true;
            in->args[i] = ra;
            continue;
        }
        in->args[i] = (int)i == slot ? slot_arg(l, a->a) : arg_for(l, a->a, (pf & PF_MOVE) != 0);
    }
    TypeId rt = typed_expr(l->typed, id);
    if (tinfo(l, rt)->kind == TY_FAIL_UNION) rt = tinfo(l, rt)->elem;
    if (rt && rt != T_VOID && rt != T_ERROR) {
        SlotId t = keep_temp ? new_temp(l, rt) : new_raw_temp(l, rt);
        in->has_dst = true;
        in->dst = slot_place(l, t);
    }
}

static IrVal call_result(Lower *l, const IrInst *in) {
    if (!in->has_dst) {
        IrVal v = {0};
        v.type = T_VOID;
        return v;
    }
    return place_val(in->dst);
}

/* try F() [or v]. 식 자리 (or 블록은 문장에서 다룬다) */
static IrVal lower_try(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    IrInst in;
    build_call(l, n->a, &in, true);
    in.span = n->span;
    in.err = new_raw_temp(l, T_STR);
    if (!n->b) {
        in.fail = FAIL_PROPAGATE;
        cleanup(l, 0, true, &in);
    } else {
        in.fail = FAIL_HANDLE;
        in.alt = new_block(l);
        IrBlock *save = l->cur;
        l->cur = in.alt;
        push_scope(l);
        emit_free(l, in.err);
        IrVal v = lower_expr(l, n->b);
        store(l, in.dst, v, false, nd(l, n->b)->span);
        pop_scope(l, true);
        l->cur = save;
    }
    IrVal r = call_result(l, &in);
    emit(l, &in);
    return r;
}

static IrVal lower_logic(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    SlotId t = new_temp(l, T_BOOL);
    IrVal a = lower_expr(l, n->a);
    store(l, slot_place(l, t), a, false, n->span);
    IrInst in = {0};
    in.op = IR_IF;
    in.span = n->span;
    in.a = place_val(slot_place(l, t));
    IrBlock *rhs = new_block(l);
    IrBlock *save = l->cur;
    l->cur = rhs;
    push_scope(l);
    IrVal b = lower_expr(l, n->b);
    store(l, slot_place(l, t), b, false, n->span);
    pop_scope(l, true);
    l->cur = save;
    if (n->flags == TK_ANDAND) {
        in.body = rhs;
    } else { /* ||: 거짓일 때만 오른쪽 */
        in.body = new_block(l);
        in.alt = rhs;
    }
    emit(l, &in);
    return place_val(slot_place(l, t));
}

static IrVal lower_expr(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    TypeId t = typed_expr(l->typed, id);
    IrVal v = {0};
    v.type = t;
    switch (n->kind) {
    case N_INT: return int_val(t, parse_uint(sym_str(l->in, n->name)));
    case N_CHAR: return int_val(T_U8, (uint8_t)sym_str(l->in, n->name)[0]);
    case N_FLOAT:
        v.kind = V_FLOAT;
        v.f = parse_float(sym_str(l->in, n->name));
        return v;
    case N_BOOL:
        v.kind = V_BOOL;
        v.bits = n->flags ? 1 : 0;
        return v;
    case N_STR:
        v.kind = V_STR;
        v.str = n->name;
        return v;
    case N_FIELD_ACCESS:
        if (decl(l, decl_of(l, id))->kind == D_ENUM_VALUE) return enum_val(l, id);
        return place_val(lower_place(l, id));
    case N_NAME:
        if (decl(l, decl_of(l, id))->kind == D_CONST) return const_val(l, id);
        return place_val(lower_place(l, id));
    case N_INDEX: return place_val(lower_place(l, id));
    case N_UNARY:
        if (n->flags == TK_MINUS && nd(l, n->a)->kind == N_INT)
            return int_val(t, 0u - parse_uint(sym_str(l->in, nd(l, n->a)->name)));
        {
            IrVal a = lower_expr(l, n->a);
            SlotId dst = new_temp(l, t);
            IrInst in = {0};
            in.op = n->flags == TK_BANG || n->flags == TK_TILDE ? IR_NOT : IR_NEG;
            in.span = n->span;
            in.has_dst = true;
            in.dst = slot_place(l, dst);
            in.a = a;
            emit(l, &in);
            return place_val(in.dst);
        }
    case N_BINARY: {
        if (n->flags == TK_ANDAND || n->flags == TK_OROR) return lower_logic(l, id);
        IrVal a = lower_expr(l, n->a);
        IrVal b = lower_expr(l, n->b);
        SlotId dst = new_temp(l, t);
        IrInst in = {0};
        in.op = IR_BIN;
        in.span = n->span;
        in.binop = (int)n->flags;
        in.has_dst = true;
        in.dst = slot_place(l, dst);
        in.a = a;
        in.b = b;
        emit(l, &in);
        return place_val(in.dst);
    }
    case N_CALL:
    case N_METHOD_CALL: {
        IrInst in;
        build_call(l, id, &in, true);
        IrVal r = call_result(l, &in);
        emit(l, &in);
        return r;
    }
    case N_TRY: return lower_try(l, id);
    case N_ARRAY_LIT: {
        IrInst in = {0};
        in.op = IR_ARRAY;
        in.span = n->span;
        in.nargs = n->count;
        in.args = alloc(l, n->count * sizeof *in.args);
        for (uint32_t i = 0; i < n->count; i++) in.args[i] = slot_arg(l, nd(l, ast_child(l->ast, n, i))->a);
        in.has_dst = true;
        in.dst = slot_place(l, new_temp(l, t));
        emit(l, &in);
        return place_val(in.dst);
    }
    case N_STRUCT_LIT: {
        uint32_t nm;
        const DeclId *mem = resolved_members(l->res, tinfo(l, t)->decl, &nm);
        IrInst in = {0};
        in.op = IR_STRUCT;
        in.span = n->span;
        in.args = alloc(l, nm * sizeof *in.args);
        /* 값은 쓴 순서대로 계산하고, 필드 선언 순서로 놓는다 */
        uint32_t nf = 0;
        for (uint32_t k = 0; k < nm; k++)
            if (decl(l, mem[k])->kind == D_FIELD) nf++;
        IrArg *by_field = alloc(l, nf * sizeof *by_field);
        for (uint32_t i = 0; i < n->count; i++) {
            const Node *fi = nd(l, ast_child(l->ast, n, i));
            uint32_t idx = 0;
            for (uint32_t k = 0; k < nm; k++) {
                if (decl(l, mem[k])->kind != D_FIELD) continue;
                if (decl(l, mem[k])->name == fi->name) break;
                idx++;
            }
            if (idx < nf) by_field[idx] = slot_arg(l, fi->a);
        }
        in.args = by_field;
        in.nargs = nf;
        in.has_dst = true;
        in.dst = slot_place(l, new_temp(l, t));
        emit(l, &in);
        return place_val(in.dst);
    }
    default: return v;
    }
}

static IrPlace lower_place(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    switch (n->kind) {
    case N_NAME: {
        DeclId d = decl_of(l, id);
        if (decl(l, d)->kind == D_CONST) return to_place(l, const_val(l, id), n->span);
        if (decl(l, d)->kind == D_FIELD) {
            IrPlace p = {0};
            p.self_field = d;
            p.type = typed_decl(l->typed, d);
            return p;
        }
        return slot_place(l, l->slot_of[d]);
    }
    case N_FIELD_ACCESS: {
        if (decl(l, decl_of(l, id))->kind == D_ENUM_VALUE) return to_place(l, enum_val(l, id), n->span);
        IrVal base = lower_expr(l, n->a);
        IrPlace bp = to_place(l, base, nd(l, n->a)->span);
        IrProj pj = {0};
        pj.kind = PJ_FIELD;
        pj.field = field_decl(l, base.type, n->name);
        pj.type = typed_expr(l->typed, id);
        return add_proj(l, bp, pj);
    }
    case N_INDEX: {
        IrVal base = lower_expr(l, n->a);
        IrPlace bp = to_place(l, base, nd(l, n->a)->span);
        IrVal *idx = alloc(l, sizeof *idx);
        *idx = lower_expr(l, n->b);
        IrProj pj = {0};
        pj.kind = PJ_INDEX;
        pj.index = idx;
        pj.span = n->span;
        pj.type = typed_expr(l->typed, id);
        return add_proj(l, bp, pj);
    }
    default: {
        IrVal v = lower_expr(l, id);
        return to_place(l, v, n->span);
    }
    }
}

/* ---------- 문장 ---------- */

/* 문장 하나: 임시 칸은 문장이 끝나면 해제한다 */
static void stmt_scope_begin(Lower *l) {
    push_scope(l);
}

static void stmt_scope_end(Lower *l) {
    pop_scope(l, true);
}

/* try F() or { } 문장, 또는 x = / x <- try F() or { } (target: 대입 왼쪽 노드, slot: 선언한 변수, 둘 다 0이면 문장).
 * 선언 T x <- try F() or { }도 여기로 온다: 블록은 반드시 빠져나가므로(T0037) x는 성공 경로에서만 값을 가진다. */
static void lower_try_block(Lower *l, NodeId try_id, NodeId target, SlotId slot, bool move, Span at) {
    const Node *n = nd(l, try_id);
    IrInst in;
    build_call(l, n->a, &in, true);
    in.span = n->span;
    in.err = new_raw_temp(l, T_STR);
    in.fail = FAIL_HANDLE;
    IrBlock *save = l->cur;
    if (target || slot) {
        in.body = new_block(l);
        l->cur = in.body;
        push_scope(l);
        IrPlace dst = target ? lower_place(l, target) : slot_place(l, slot); /* 왼쪽은 성공한 뒤에 계산 (기존 순서) */
        store(l, dst, call_result(l, &in), move, at);
        pop_scope(l, true);
    }
    in.alt = new_block(l);
    l->cur = in.alt;
    push_scope(l);
    if (n->count) { /* or (str why) { }: 이유를 블록의 지역 변수로 옮긴다. 블록 끝에서 해제 */
        NodeId var = ast_child(l->ast, n, 0);
        SlotId s = new_slot(l, T_STR, nd(l, var)->name, SK_LOCAL);
        l->slot_of[decl_of(l, var)] = s;
        scope_add(l, (uint32_t)l->scopes.len - 1, s);
        store(l, slot_place(l, s), place_val(slot_place(l, in.err)), true, nd(l, var)->span);
    } else {
        emit_free(l, in.err);
    }
    lower_block_stmts(l, n->c);
    pop_scope(l, true);
    l->cur = save;
    emit(l, &in);
}

static void lower_if(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    IrInst in = {0};
    in.op = IR_IF;
    in.span = n->span;
    in.a = lower_expr(l, n->a);
    IrBlock *save = l->cur;
    in.body = new_block(l);
    l->cur = in.body;
    lower_block_stmts(l, n->b);
    if (n->c) {
        in.alt = new_block(l);
        l->cur = in.alt;
        lower_block_stmts(l, n->c); /* else if: N_IF 문장 하나 */
    }
    l->cur = save;
    emit(l, &in);
}

/* match: 대상을 한 번 계산하고 IR_SWITCH 하나로. 갈래가 아무리 많아도 IR이 깊어지지 않는다 */
static void lower_match(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    TypeId t = typed_expr(l->typed, n->a);
    bool is_int = type_is_integer(t);
    DeclId en = is_int ? 0 : tinfo(l, t)->decl;
    IrInst in = {0};
    in.op = IR_SWITCH;
    in.cases_signed = is_int && !type_is_unsigned(t);
    in.span = n->span;
    in.a = lower_expr(l, n->a);
    in.ncases = n->count;
    in.cases = alloc(l, (n->count ? n->count : 1) * sizeof *in.cases);
    IrBlock *save = l->cur;
    for (uint32_t i = 0; i < n->count; i++) {
        const Node *arm = nd(l, ast_child(l->ast, n, i));
        IrCase *c = &in.cases[i];
        uint64_t *vals = alloc(l, (arm->count ? arm->count : 1) * sizeof *vals);
        for (uint32_t j = 0; j < arm->count; j++) {
            NodeId v = ast_child(l->ast, arm, j);
            if (is_int) {
                vals[j] = typed_case_value(l->typed, v);
                continue;
            }
            int k = resolved_enum_index(l->res, en, nd(l, v)->name);
            vals[j] = (uint64_t)(k < 0 ? 0 : k);
        }
        c->vals = vals;
        c->nvals = arm->count;
        c->is_default = (arm->flags & ARM_ELSE) || i + 1 == n->count;
        c->body = new_block(l);
        l->cur = c->body;
        lower_block_stmts(l, arm->b);
        l->cur = save;
    }
    emit(l, &in);
}

static void emit_break_if_not(Lower *l, IrVal cond, Span sp) {
    IrInst br = {0};
    br.op = IR_BREAK;
    br.span = sp;
    cleanup(l, l->loops.items[l->loops.len - 1], false, &br);
    IrInst in = {0};
    in.op = IR_IF;
    in.span = sp;
    in.a = cond;
    in.body = new_block(l);
    in.alt = new_block(l);
    vec_push(in.alt, br);
    emit(l, &in);
}

static void lower_while(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    IrInst in = {0};
    in.op = IR_LOOP;
    in.span = n->span;
    in.body = new_block(l);
    in.alt = new_block(l);
    IrBlock *save = l->cur;
    l->cur = in.body;
    vec_push(&l->loops, (uint32_t)l->scopes.len);
    bool infinite = nd(l, n->a)->kind == N_BOOL && nd(l, n->a)->flags;
    if (!infinite) {
        push_scope(l);
        IrVal c = lower_expr(l, n->a);
        emit_break_if_not(l, c, n->span);
        pop_scope(l, true);
    }
    lower_block_stmts(l, n->b);
    l->loops.len--;
    l->cur = save;
    emit(l, &in);
}

static void lower_range(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    const Node *var = nd(l, n->a);
    DeclId d = decl_of(l, n->a);
    TypeId t = typed_decl(l->typed, d);
    SlotId i = new_slot(l, t, var->name, SK_LOCAL);
    l->slot_of[d] = i;
    SlotId end = new_temp(l, t);
    store(l, slot_place(l, i), lower_expr(l, var->b), false, var->span);
    store(l, slot_place(l, end), lower_expr(l, n->b), false, nd(l, n->b)->span);

    IrInst in = {0};
    in.op = IR_LOOP;
    in.span = n->span;
    in.body = new_block(l);
    in.alt = new_block(l);
    IrBlock *save = l->cur;
    l->cur = in.body;
    vec_push(&l->loops, (uint32_t)l->scopes.len);
    {
        push_scope(l);
        SlotId c = new_temp(l, T_BOOL);
        IrInst cmp = {0};
        cmp.op = IR_BIN;
        cmp.span = n->span;
        cmp.binop = TK_LT;
        cmp.has_dst = true;
        cmp.dst = slot_place(l, c);
        cmp.a = place_val(slot_place(l, i));
        cmp.b = place_val(slot_place(l, end));
        emit(l, &cmp);
        emit_break_if_not(l, place_val(slot_place(l, c)), n->span);
        pop_scope(l, true);
    }
    lower_block_stmts(l, n->c);
    l->loops.len--;
    /* 다음: i < end였으므로 1을 더해도 넘치지 않는다. 넘침 검사 없는 더하기 (binop 0) */
    l->cur = in.alt;
    IrInst inc = {0};
    inc.op = IR_BIN;
    inc.span = n->span;
    inc.binop = 0;
    inc.has_dst = true;
    inc.dst = slot_place(l, i);
    inc.a = place_val(slot_place(l, i));
    inc.b = int_val(t, 1);
    emit(l, &inc);
    l->cur = save;
    emit(l, &in);
}

static void lower_return(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    IrInst in = {0};
    in.span = n->span;
    if (n->a && nd(l, n->a)->kind == N_FAIL_LIT) {
        in.op = IR_FAIL;
        in.a = lower_expr(l, nd(l, n->a)->a);
        cleanup(l, 0, true, &in);
        emit(l, &in);
        return;
    }
    in.op = IR_RETURN;
    if (n->a) {
        IrVal v = lower_expr(l, n->a);
        SlotId r = new_raw_temp(l, v.type);
        store(l, slot_place(l, r), v, v.kind == V_PLACE && owned(l, v.type), n->span);
        in.a = place_val(slot_place(l, r));
    }
    cleanup(l, 0, false, &in);
    emit(l, &in);
}

static void lower_jump(Lower *l, NodeId id, bool brk) {
    IrInst in = {0};
    in.op = brk ? IR_BREAK : IR_CONTINUE;
    in.span = nd(l, id)->span;
    cleanup(l, l->loops.items[l->loops.len - 1], false, &in);
    emit(l, &in);
}

static bool is_try_block(Lower *l, NodeId v) {
    return v && nd(l, v)->kind == N_TRY && nd(l, v)->c;
}

static void lower_stmt(Lower *l, NodeId id) {
    const Node *n = nd(l, id);
    if (n->kind == N_BLOCK) {
        lower_block_stmts(l, id);
        return;
    }
    stmt_scope_begin(l);
    switch (n->kind) {
    case N_VAR: {
        DeclId d = decl_of(l, id);
        SlotId s = new_slot(l, typed_decl(l->typed, d), n->name, SK_LOCAL);
        l->slot_of[d] = s;
        scope_add(l, l->block_scope, s);
        if (is_try_block(l, n->b)) {
            lower_try_block(l, n->b, 0, s, (n->flags & VF_MOVE) != 0, n->span);
            break;
        }
        IrVal v = lower_expr(l, n->b);
        store(l, slot_place(l, s), v, (n->flags & VF_MOVE) != 0, n->span);
        break;
    }
    case N_ASSIGN:
    case N_MOVE_ASSIGN:
        if (is_try_block(l, n->b)) {
            lower_try_block(l, n->b, n->a, 0, n->kind == N_MOVE_ASSIGN, n->span);
        } else {
            IrVal v = lower_expr(l, n->b);
            IrPlace dst = lower_place(l, n->a);
            store(l, dst, v, n->kind == N_MOVE_ASSIGN, n->span);
        }
        break;
    case N_IF: lower_if(l, id); break;
    case N_MATCH: lower_match(l, id); break;
    case N_LOOP_WHILE: lower_while(l, id); break;
    case N_LOOP_RANGE: {
        /* 반복 변수와 끝 값은 반복을 감싸는 범위에 둔다 */
        uint32_t bs = l->block_scope;
        l->block_scope = (uint32_t)l->scopes.len - 1;
        lower_range(l, id);
        l->block_scope = bs;
        break;
    }
    case N_BREAK: lower_jump(l, id, true); break;
    case N_CONTINUE: lower_jump(l, id, false); break;
    case N_RETURN: lower_return(l, id); break;
    case N_FREE: {
        IrInst in = {0};
        in.op = IR_FREE;
        in.span = n->span;
        in.has_dst = true;
        in.dst = lower_place(l, n->a);
        emit(l, &in);
        break;
    }
    case N_EXPR_STMT:
        if (is_try_block(l, n->a)) lower_try_block(l, n->a, 0, 0, false, n->span);
        else lower_expr(l, n->a);
        break;
    default: break;
    }
    stmt_scope_end(l);
}

static void lower_block_stmts(Lower *l, NodeId blk) {
    if (!blk) return;
    const Node *b = nd(l, blk);
    if (b->kind != N_BLOCK) {
        lower_stmt(l, blk);
        return;
    }
    uint32_t bs = l->block_scope;
    push_scope(l);
    l->block_scope = (uint32_t)l->scopes.len - 1;
    for (uint32_t i = 0; i < b->count; i++) lower_stmt(l, ast_child(l->ast, b, i));
    pop_scope(l, true);
    l->block_scope = bs;
}

/* ---------- 함수 ---------- */

/* 명령 목록의 남는 용량을 돌려준다. IrInst가 커서(약 300바이트) 블록마다 기본 용량 8을 두면
 * 짧은 함수 하나에 2KB 넘게 남아 큰 파일에서 메모리가 몇 배로 는다. */
static void block_shrink(IrBlock *b) {
    for (size_t i = 0; i < b->len; i++) {
        if (b->items[i].body) block_shrink(b->items[i].body);
        if (b->items[i].alt) block_shrink(b->items[i].alt);
    }
    if (b->len && b->len < b->cap) {
        b->items = bbn_realloc(b->items, b->len * sizeof *b->items);
        b->cap = b->len;
    }
}

static void lower_function(Lower *l, NodeId fn, DeclId owner) {
    const Node *n = nd(l, fn);
    IrFunc f = {0};
    f.node = fn;
    f.decl = decl_of(l, fn);
    f.owner = owner;
    f.is_method = n->kind == N_METHOD;
    TypeId rt = typed_decl(l->typed, f.decl);
    f.fails = tinfo(l, rt)->kind == TY_FAIL_UNION;
    f.ret = f.fails ? tinfo(l, rt)->elem : rt;
    IrSlot none = {0};
    vec_push(&f.slots, none);
    vec_push(&l->ir->funcs, f);
    l->f = &l->ir->funcs.items[l->ir->funcs.len - 1];
    l->cur = &l->f->body;

    push_scope(l); /* 함수 범위: '<-' 매개변수 */
    for (uint32_t i = 0; i < n->count; i++) {
        NodeId p = ast_child(l->ast, n, i);
        DeclId d = decl_of(l, p);
        uint32_t pf = nd(l, p)->flags;
        SlotKind k = (pf & PF_MOVE) ? SK_MOVE_PARAM : (pf & PF_MUT) ? SK_MUT_PARAM : SK_PARAM;
        SlotId s = new_slot(l, typed_decl(l->typed, d), nd(l, p)->name, k);
        l->slot_of[d] = s;
        scope_add(l, 0, s);
    }
    l->f->nparams = n->count;
    l->block_scope = 0;
    lower_block_stmts(l, n->b);
    pop_scope(l, true);
    block_shrink(&l->f->body);
    if (l->f->slots.len < l->f->slots.cap) {
        l->f->slots.items = bbn_realloc(l->f->slots.items, l->f->slots.len * sizeof *l->f->slots.items);
        l->f->slots.cap = l->f->slots.len;
    }
}

Ir *lower_program(Arena *arena, const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm,
                  Interner *in) {
    Ir *ir = arena_alloc(arena, sizeof *ir);
    ir->ast = ast;
    ir->res = res;
    ir->typed = typed;
    ir->sm = sm;
    ir->in = in;
    Lower l = {0};
    l.arena = arena;
    l.ast = ast;
    l.res = res;
    l.typed = typed;
    l.in = in;
    l.ir = ir;
    l.slot_of = bbn_calloc(res->decl_count ? res->decl_count : 1, sizeof *l.slot_of);
    l.push_sym = intern(in, "Push", 4);
    l.insert_sym = intern(in, "Insert", 6);
    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        const Node *item = ast_node(ast, it);
        if (item->kind == N_FUNC) {
            if (!(item->flags & FF_EXTERN)) lower_function(&l, it, 0); /* 외부 함수 본문은 std C에 있다 */
        } else if (item->kind == N_STRUCT) {
            for (uint32_t j = 0; j < item->count; j++) {
                NodeId m = ast_child(ast, item, j);
                if (ast_node(ast, m)->kind == N_METHOD) lower_function(&l, m, decl_of(&l, it));
            }
        }
    }
    free(l.slot_of);
    vec_free(&l.scopes);
    vec_free(&l.loops);
    return ir;
}

/* ---------- 해제 ---------- */

static void block_free(IrBlock *b) {
    if (!b) return;
    for (size_t i = 0; i < b->len; i++) {
        IrInst *in = &b->items[i];
        if (in->body) {
            block_free(in->body);
            free(in->body);
        }
        if (in->alt) {
            block_free(in->alt);
            free(in->alt);
        }
        for (uint32_t k = 0; k < in->ncases; k++) { /* IR_SWITCH 갈래 (cases 배열은 아레나) */
            block_free(in->cases[k].body);
            free(in->cases[k].body);
        }
    }
    vec_free(b);
}

void ir_free(Ir *ir) {
    if (!ir) return;
    for (size_t i = 0; i < ir->funcs.len; i++) {
        block_free(&ir->funcs.items[i].body);
        vec_free(&ir->funcs.items[i].slots);
    }
    vec_free(&ir->funcs);
}
