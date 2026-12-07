/* 이름 해석. 규칙은 resolve.h 머리말에 있다. */
#include "resolve/resolve.h"

#include <string.h>

#include "std/std.h"

typedef struct {
    Sym name;
    DeclId decl;
    uint32_t prev; /* 같은 이름의 바깥 지역 바인딩 (stack 번호 + 1, 없으면 0) */
} Binding;

typedef struct {
    DeclId module;
    int std_index; /* std 모듈 번호 (std/std.h) */
    NodeId use;    /* N_USE */
    NodeId list;   /* N_USE_LIST, 없으면 0 (전체) */
} UseInfo;

typedef struct {
    const Ast *ast;
    const SourceMap *sm;
    Interner *in;
    Diags *diags;
    Vec(Decl) decls;
    DeclId *decl_of;
    NodeId *loop_of;
    Vec(Binding) globals; /* 내장 + 구조체 + 함수 (제안 찾기용 목록) */
    DeclId *global_of;    /* Sym → 전역 선언. 전역 찾기를 O(1)로 (선형 탐색은 함수 수의 제곱) */
    uint32_t global_cap;
    Vec(Binding) stack;   /* 멤버, 매개변수, 지역 (안쪽이 뒤) */
    uint32_t *local_top;  /* Sym → 가장 안쪽 지역 바인딩 (stack 번호 + 1). 지역 찾기를 O(1)로
                           * (선형 탐색은 한 함수 안 지역 수의 제곱) */
    uint32_t local_cap;
    Vec(NodeId) loops;    /* 반복 노드, 안쪽이 뒤 */
    Vec(DeclId) members;  /* 구조체 멤버 선언 (구조체마다 연속 구간) */
    uint32_t *member_start, *member_count; /* DeclId(구조체) → members 구간 */
    DeclId builtin_decl[BI_COUNT];
    Vec(UseInfo) uses;
    /* 제안(did you mean) 색인: 전역 이름에서 글자를 0~2개 지운 변형의 해시 → 전역 번호.
     * 모든 전역과 편집 거리를 재면 오류마다 O(전역 수)라 미정의 이름이 많으면 제곱 시간이 된다 (대칭 삭제 방식). */
    struct SuggestEntry {
        uint64_t hash;
        uint32_t global;
        uint32_t next; /* 0이면 끝, 아니면 entries 번호 + 1 */
    } *sug_entries;
    size_t sug_len, sug_cap;
    uint32_t *sug_heads; /* 해시 → 첫 항목 번호 + 1 */
    size_t sug_mask;
    size_t sug_indexed; /* 색인에 넣은 전역 수 */
    struct Suggest *sug_query; /* 찾는 중인 질의 (variants 콜백용) */
    uint32_t *sug_seen;        /* 전역 → 마지막으로 잰 질의 번호 (같은 후보를 두 번 재지 않게) */
    size_t sug_seen_cap;
    uint32_t sug_stamp;
} Resolver;

static const char *const BUILTIN_NAMES[BI_COUNT] = {
    [BI_PRINT] = "Print", [BI_PRINTLN] = "PrintLn", [BI_TOSTR] = "ToStr",
    [BI_TOINT] = "ToInt", [BI_TOI8] = "ToI8",       [BI_TOI16] = "ToI16",     [BI_TOI32] = "ToI32",
    [BI_TOI64] = "ToI64", [BI_TOU8] = "ToU8",       [BI_TOU16] = "ToU16",     [BI_TOU32] = "ToU32",
    [BI_TOU64] = "ToU64", [BI_TOFLOAT] = "ToFloat", [BI_INT] = "int",         [BI_I8] = "i8",
    [BI_I16] = "i16",     [BI_I32] = "i32",         [BI_I64] = "i64",         [BI_U8] = "u8",
    [BI_U16] = "u16",     [BI_U32] = "u32",         [BI_U64] = "u64",         [BI_FLOAT] = "float",
    [BI_BOOL] = "bool",   [BI_STR] = "str",
};

_Static_assert(BI_TOFLOAT - BI_TOINT == BI_FLOAT - BI_INT, "conversions must line up with types");

static int std_module_of_name(const char *name);
static const UseInfo *use_by_name(Resolver *r, Sym name);
static bool module_call(Resolver *r, NodeId id);

bool builtin_is_type(Builtin b) {
    return b >= BI_INT && b <= BI_STR;
}

bool builtin_is_conversion(Builtin b) {
    return b >= BI_TOINT && b <= BI_TOFLOAT;
}

Builtin builtin_conversion_target(Builtin conv) {
    return builtin_is_conversion(conv) ? (Builtin)(BI_INT + (conv - BI_TOINT)) : BI_NONE;
}

Builtin builtin_conversion_for(Builtin type) {
    return type >= BI_INT && type <= BI_FLOAT ? (Builtin)(BI_TOINT + (type - BI_INT)) : BI_NONE;
}

const char *builtin_name(Builtin b) {
    return b > BI_NONE && b < BI_COUNT ? BUILTIN_NAMES[b] : "";
}

const char *decl_kind_name(DeclKind k) {
    static const char *const names[] = {
        [D_NONE] = "none",     [D_STRUCT] = "struct", [D_FIELD] = "field",
        [D_FUNC] = "func",     [D_METHOD] = "method", [D_PARAM] = "param",
        [D_LOCAL] = "local",   [D_LOOP_VAR] = "loopvar", [D_BUILTIN] = "builtin", [D_MODULE] = "module",
    };
    return k <= D_MODULE ? names[k] : "?";
}

static const Node *node_at(Resolver *r, NodeId id) {
    return ast_node(r->ast, id);
}

static const Decl *decl_at(Resolver *r, DeclId id) {
    return &r->decls.items[id];
}

static DeclId new_decl(Resolver *r, DeclKind kind, Sym name, NodeId node, DeclId owner, Builtin bi) {
    Decl d = {kind, name, node, owner, bi};
    vec_push(&r->decls, d);
    DeclId id = (DeclId)(r->decls.len - 1);
    if (node) r->decl_of[node] = id;
    return id;
}

/* ---------- 찾기 ---------- */

static DeclId local_find(const Resolver *r, Sym name) {
    uint32_t top = name < r->local_cap ? r->local_top[name] : 0;
    return top ? r->stack.items[top - 1].decl : 0;
}

static void stack_push(Resolver *r, Sym name, DeclId decl) {
    if (name >= r->local_cap) {
        uint32_t cap = r->local_cap ? r->local_cap : 64;
        while (cap <= name) cap *= 2;
        r->local_top = bbn_realloc(r->local_top, cap * sizeof *r->local_top);
        memset(r->local_top + r->local_cap, 0, (cap - r->local_cap) * sizeof *r->local_top);
        r->local_cap = cap;
    }
    Binding b = {name, decl, r->local_top[name]};
    vec_push(&r->stack, b);
    r->local_top[name] = (uint32_t)r->stack.len;
}

/* 범위를 나간다: mark 뒤의 바인딩을 안쪽부터 걷어 낸다 */
static void stack_pop_to(Resolver *r, size_t mark) {
    while (r->stack.len > mark) {
        const Binding *b = &r->stack.items[--r->stack.len];
        r->local_top[b->name] = b->prev;
    }
}

static DeclId global_find(const Resolver *r, Sym name) {
    return name < r->global_cap ? r->global_of[name] : 0;
}

static void global_add(Resolver *r, Sym name, DeclId d) {
    if (name >= r->global_cap) {
        uint32_t cap = r->global_cap ? r->global_cap : 64;
        while (cap <= name) cap *= 2;
        r->global_of = bbn_realloc(r->global_of, cap * sizeof *r->global_of);
        memset(r->global_of + r->global_cap, 0, (cap - r->global_cap) * sizeof *r->global_of);
        r->global_cap = cap;
    }
    r->global_of[name] = d;
    Binding b = {name, d, 0};
    vec_push(&r->globals, b);
}

static DeclId lookup(Resolver *r, Sym name) {
    DeclId d = local_find(r, name);
    return d ? d : global_find(r, name);
}

/* 글자 바꿈 하나를 한 번으로 세는 편집 거리 (최적 문자열 정렬). 짧은 이름만 다룬다. */
static size_t edit_distance(const char *a, size_t n, const char *b, size_t m) {
    enum { MAX = 64 };
    if (n >= MAX || m >= MAX) return MAX;
    size_t d[MAX + 1][MAX + 1];
    for (size_t i = 0; i <= n; i++) d[i][0] = i;
    for (size_t j = 0; j <= m; j++) d[0][j] = j;
    for (size_t i = 1; i <= n; i++) {
        for (size_t j = 1; j <= m; j++) {
            size_t cost = a[i - 1] != b[j - 1];
            size_t best = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < best) best = d[i][j - 1] + 1;
            if (d[i - 1][j - 1] + cost < best) best = d[i - 1][j - 1] + cost;
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && d[i - 2][j - 2] + 1 < best)
                best = d[i - 2][j - 2] + 1;
            d[i][j] = best;
        }
    }
    return d[n][m];
}

static bool decl_is_type(const Decl *d) {
    return d->kind == D_STRUCT || (d->kind == D_BUILTIN && builtin_is_type(d->builtin));
}

enum { SUGGEST_MAX_LEN = 63, SUGGEST_DEPTH = 2 };

static uint64_t fnv(const char *s, size_t n) {
    uint64_t h = 1469598103934665603u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
    return h;
}

/* s[0..n)에서 글자를 depth개까지 지운 변형마다 fn(해시)를 부른다 (같은 변형이 여러 번 나올 수 있다) */
typedef void (*VariantFn)(Resolver *r, uint64_t hash, uint32_t global);
static void variants(Resolver *r, const char *s, size_t n, int depth, size_t from, VariantFn fn, uint32_t global) {
    fn(r, fnv(s, n), global);
    if (depth == 0 || n == 0) return;
    char buf[SUGGEST_MAX_LEN + 1];
    for (size_t i = from; i < n; i++) {
        memcpy(buf, s, i);
        memcpy(buf + i, s + i + 1, n - i - 1);
        variants(r, buf, n - 1, depth - 1, i, fn, global);
    }
}

/* 글자를 정확히 depth개 지운 변형만 (질의를 가까운 것부터 찾기 위해) */
static void variants_exact(Resolver *r, const char *s, size_t n, int depth, size_t from, VariantFn fn) {
    if (depth == 0) {
        fn(r, fnv(s, n), 0);
        return;
    }
    char buf[SUGGEST_MAX_LEN + 1];
    for (size_t i = from; i < n; i++) {
        memcpy(buf, s, i);
        memcpy(buf + i, s + i + 1, n - i - 1);
        variants_exact(r, buf, n - 1, depth - 1, i, fn);
    }
}

static void index_add(Resolver *r, uint64_t hash, uint32_t global) {
    if (r->sug_len == r->sug_cap) {
        r->sug_cap = r->sug_cap ? r->sug_cap * 2 : 1024;
        r->sug_entries = bbn_realloc(r->sug_entries, r->sug_cap * sizeof *r->sug_entries);
    }
    size_t slot = (size_t)hash & r->sug_mask;
    r->sug_entries[r->sug_len] = (struct SuggestEntry){hash, global, r->sug_heads[slot]};
    r->sug_heads[slot] = (uint32_t)++r->sug_len;
}

/* 새로 생긴 전역을 색인에 넣는다. 머리 표는 항목 수에 맞춰 다시 만든다. */
static void index_update(Resolver *r) {
    if (r->sug_indexed == r->globals.len) return;
    size_t want = 1024;
    while (want < r->globals.len * 64) want *= 2;
    if (want - 1 > r->sug_mask) {
        free(r->sug_heads);
        r->sug_heads = bbn_calloc(want, sizeof *r->sug_heads);
        r->sug_mask = want - 1;
        for (size_t i = 0; i < r->sug_len; i++) {
            size_t slot = (size_t)r->sug_entries[i].hash & r->sug_mask;
            r->sug_entries[i].next = r->sug_heads[slot];
            r->sug_heads[slot] = (uint32_t)(i + 1);
        }
    }
    for (; r->sug_indexed < r->globals.len; r->sug_indexed++) {
        Sym c = r->globals.items[r->sug_indexed].name;
        size_t m = sym_len(r->in, c);
        if (m > SUGGEST_MAX_LEN) continue;
        variants(r, sym_str(r->in, c), m, SUGGEST_DEPTH, 0, index_add, (uint32_t)r->sug_indexed);
    }
}

typedef struct Suggest {
    const char *s;
    size_t n;
    bool want_type;
    Sym best;
    size_t best_d;
    bool best_global;
    uint32_t best_index;
} Suggest;

/* 후보 하나를 재 본다. 이름 길이의 1/3을 넘게 다르면 다른 이름으로 본다
 * ('i' → 'n', 'Point' → 'int' 같은 제안을 막는다). */
static bool consider(Resolver *r, Suggest *q, const Binding *b, size_t *dist_out) {
    size_t m = sym_len(r->in, b->name);
    size_t gap = q->n > m ? q->n - m : m - q->n;
    if (gap >= q->best_d) return false; /* 길이 차이만으로도 지금 최선보다 멀다 */
    if (q->want_type != decl_is_type(decl_at(r, b->decl))) return false;
    size_t dist = edit_distance(q->s, q->n, sym_str(r->in, b->name), m);
    if (dist * 3 > (q->n > m ? q->n : m)) return false;
    *dist_out = dist;
    return true;
}

static void lookup_variant(Resolver *r, uint64_t hash, uint32_t unused) {
    (void)unused;
    Suggest *q = r->sug_query;
    for (uint32_t e = r->sug_heads[(size_t)hash & r->sug_mask]; e; e = r->sug_entries[e - 1].next) {
        const struct SuggestEntry *en = &r->sug_entries[e - 1];
        if (en->hash != hash || r->sug_seen[en->global] == r->sug_stamp) continue;
        r->sug_seen[en->global] = r->sug_stamp;
        size_t dist;
        if (!consider(r, q, &r->globals.items[en->global], &dist)) continue;
        /* 같은 거리면 지역이 이기고, 전역끼리는 나중에 선언한 것 (예전의 역순 선형 탐색과 같은 결과) */
        bool better = dist < q->best_d || (dist == q->best_d && q->best_global && en->global > q->best_index);
        if (better) {
            q->best_d = dist;
            q->best = r->globals.items[en->global].name;
            q->best_global = true;
            q->best_index = en->global;
        }
    }
}

/* 보이는 이름 중 가장 가까운 것 (없으면 0). want_type이면 타입만 본다. */
static Sym suggest(Resolver *r, Sym name, bool want_type) {
    Suggest q = {sym_str(r->in, name), sym_len(r->in, name), want_type, 0, 0, false, 0};
    size_t limit = q.n <= 4 ? 1 : 2;
    q.best_d = limit + 1;
    if (q.n > SUGGEST_MAX_LEN) return 0;
    /* 지역(멤버, 매개변수, 지역 변수): 함수 하나 분량이라 직접 잰다. 안쪽(뒤)부터. */
    for (size_t i = r->stack.len; i-- > 0;) {
        size_t dist;
        if (consider(r, &q, &r->stack.items[i], &dist) && dist < q.best_d) {
            q.best_d = dist;
            q.best = r->stack.items[i].name;
        }
    }
    index_update(r);
    if (r->sug_seen_cap < r->globals.len) {
        free(r->sug_seen);
        r->sug_seen_cap = r->globals.len * 2;
        r->sug_seen = bbn_calloc(r->sug_seen_cap, sizeof *r->sug_seen);
        r->sug_stamp = 0;
    }
    r->sug_stamp++;
    r->sug_query = &q;
    /* 거리 d인 후보는 질의에서 d개 이하를 지운 변형으로 반드시 만난다. 그래서 지운 개수 k를 늘려 가다가
     * 최선이 k+1 이하가 되면 멈춘다 (그보다 가까운 후보는 남아 있지 않다). 숫자가 붙은 이름이 많을 때
     * 2개를 지운 변형까지 가면 후보가 크게 늘어나는 것을 막는다. */
    for (size_t k = 0; k <= limit && q.best_d > k; k++) {
        if (q.n < k) break;
        variants_exact(r, q.s, q.n, (int)k, 0, lookup_variant);
        if (q.best_d <= k + 1) break;
    }
    r->sug_query = NULL;
    return q.best;
}

/* ---------- 선언 ---------- */

static Span decl_span(Resolver *r, DeclId id) {
    return node_at(r, decl_at(r, id)->node)->span;
}

/* 이미 보이는 이름이면 R0001을 내고 false */
static bool check_new_name(Resolver *r, Sym name, Span at) {
    DeclId old = lookup(r, name);
    if (!old) return true;
    const char *s = sym_str(r->in, name);
    if (decl_at(r, old)->kind == D_BUILTIN) {
        diag_error(r->diags, at, "R0001", "'%s' is a built-in name; choose another name", s);
    } else {
        uint32_t line, col;
        source_line_col(r->sm, decl_span(r, old), &line, &col);
        diag_error(r->diags, at, "R0001", "'%s' is already declared at %u:%u; choose another name", s, line,
                   col);
    }
    return false;
}

/* 지역 선언: 겹치지 않으면 스택에 넣는다. 겹쳐도 선언 자체는 만든다 (덤프와 뒤 단계용). */
static void declare_local(Resolver *r, DeclKind kind, NodeId node) {
    const Node *n = node_at(r, node);
    bool ok = check_new_name(r, n->name, n->span);
    DeclId id = new_decl(r, kind, n->name, node, 0, BI_NONE);
    if (ok) {
        stack_push(r, n->name, id);
    }
}

/* ---------- 이름을 쓰는 자리 ---------- */

static void resolve_node(Resolver *r, NodeId id);

static void unknown_name(Resolver *r, const Node *n, const char *code, const char *what, bool want_type) {
    Sym s = suggest(r, n->name, want_type);
    if (s)
        diag_error(r->diags, n->span, code, "unknown %s '%s'; did you mean '%s'?", what, sym_str(r->in, n->name),
                   sym_str(r->in, s));
    else
        diag_error(r->diags, n->span, code, "unknown %s '%s'", what, sym_str(r->in, n->name));
}

static void use_type(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    DeclId d = global_find(r, n->name);
    if (!d) {
        /* 지역 이름이면 타입이 아니라고 알려 준다 */
        if (lookup(r, n->name))
            diag_error(r->diags, n->span, "R0004", "'%s' is not a type", sym_str(r->in, n->name));
        else
            unknown_name(r, n, "R0004", "type", true);
        return;
    }
    if (!decl_is_type(decl_at(r, d))) {
        diag_error(r->diags, n->span, "R0004", "'%s' is not a type", sym_str(r->in, n->name));
        return;
    }
    r->decl_of[id] = d;
}

static void use_value(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    DeclId d = lookup(r, n->name);
    if (!d) {
        if (use_by_name(r, n->name)) {
            const char *m = sym_str(r->in, n->name);
            diag_error(r->diags, n->span, "R0009", "'%s' is a library, not a value; call its functions like '%s::F(...)'",
                       m, m);
            return;
        }
        unknown_name(r, n, "R0002", "name", false);
        return;
    }
    const Decl *dl = decl_at(r, d);
    const char *s = sym_str(r->in, n->name);
    if (dl->kind == D_FUNC || dl->kind == D_METHOD || (dl->kind == D_BUILTIN && !builtin_is_type(dl->builtin))) {
        diag_error(r->diags, n->span, "R0009", "'%s' is a function, not a value; call it with '%s(...)'", s, s);
        return;
    }
    if (dl->kind == D_STRUCT) {
        diag_error(r->diags, n->span, "R0009", "'%s' is a struct, not a value; create it with '%s{...}'", s, s);
        return;
    }
    if (dl->kind == D_BUILTIN) {
        diag_error(r->diags, n->span, "R0009", "'%s' is a type, not a value", s);
        return;
    }
    r->decl_of[id] = d;
}

/* 타입 이름 호출: 숫자 타입이면 변환 함수를 안내한다 */
static void type_call(Resolver *r, const Node *n, Builtin b) {
    const char *s = sym_str(r->in, n->name);
    Builtin cb = builtin_conversion_for(b);
    const char *conv = cb ? BUILTIN_NAMES[cb] : NULL;
    if (conv)
        diag_error(r->diags, n->span, "R0005", "'%s' is a type, not a function; convert with '%s(x)'", s, conv);
    else
        diag_error(r->diags, n->span, "R0005", "'%s' is a type, not a function", s);
}

static void use_call(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    DeclId d = lookup(r, n->name);
    const char *s = sym_str(r->in, n->name);
    if (!d) {
        int m = std_module_of_name(s);
        if (m >= 0) {
            const char *mn = std_module_name(m);
            diag_error(r->diags, n->span, "R0002",
                       "unknown name '%s'; it is in 'std::%s': add 'use std::%s' and call '%s::%s(...)'", s, mn, mn, mn,
                       s);
        }
        else
            unknown_name(r, n, "R0002", "name", false);
    } else {
        const Decl *dl = decl_at(r, d);
        if (dl->kind == D_STRUCT)
            diag_error(r->diags, n->span, "R0005", "'%s' is a struct, not a function; create it with '%s{...}'", s,
                       s);
        else if (dl->kind == D_BUILTIN && builtin_is_type(dl->builtin))
            type_call(r, n, dl->builtin);
        else if (dl->kind == D_FUNC || dl->kind == D_METHOD || dl->kind == D_BUILTIN)
            r->decl_of[id] = d;
        else
            diag_error(r->diags, n->span, "R0005", "'%s' is not a function", s);
    }
    for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
}

static void use_struct_lit(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    DeclId d = lookup(r, n->name);
    if (!d)
        unknown_name(r, n, "R0004", "type", true);
    else if (decl_at(r, d)->kind != D_STRUCT)
        diag_error(r->diags, n->span, "R0006", "'%s' is not a struct", sym_str(r->in, n->name));
    else
        r->decl_of[id] = d;
    for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
}

/* ---------- 문장과 식 ---------- */

static void block(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
    stack_pop_to(r, mark);
}

static void loop_body(Resolver *r, NodeId loop, NodeId body) {
    vec_push(&r->loops, loop);
    resolve_node(r, body);
    r->loops.len--;
}

static void range_loop(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    const Node *var = node_at(r, n->a);
    resolve_node(r, var->a); /* 타입 */
    resolve_node(r, var->b); /* 시작 값과 끝 값은 반복 바깥에서 한 번 계산한다 */
    resolve_node(r, n->b);
    size_t mark = r->stack.len;
    declare_local(r, D_LOOP_VAR, n->a);
    loop_body(r, id, n->c);
    stack_pop_to(r, mark);
}

static void jump(Resolver *r, NodeId id, const char *word) {
    if (r->loops.len == 0) {
        diag_error(r->diags, node_at(r, id)->span, "R0008", "'%s' must be inside a loop", word);
        return;
    }
    r->loop_of[id] = r->loops.items[r->loops.len - 1];
}


static void resolve_node(Resolver *r, NodeId id) {
    if (!id) return;
    const Node *n = node_at(r, id);
    switch (n->kind) {
    case N_BLOCK: block(r, id); break;
    case N_VAR:
        resolve_node(r, n->a);
        resolve_node(r, n->b); /* 초기값 안에서는 아직 자기 이름이 보이지 않는다 */
        declare_local(r, D_LOCAL, id);
        break;
    case N_LOOP_WHILE:
        resolve_node(r, n->a);
        loop_body(r, id, n->b);
        break;
    case N_LOOP_RANGE: range_loop(r, id); break;
    case N_BREAK: jump(r, id, "break"); break;
    case N_CONTINUE: jump(r, id, "continue"); break;
    case N_RETURN:
        resolve_node(r, n->a);
        break;
    case N_TRY:
        resolve_node(r, n->a);
        resolve_node(r, n->b);
        resolve_node(r, n->c);
        break;
    case N_NAME: use_value(r, id); break;
    case N_CALL: use_call(r, id); break;
    case N_STRUCT_LIT: use_struct_lit(r, id); break;
    case N_METHOD_CALL:
        if (module_call(r, id)) break;
        resolve_node(r, n->a);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        break;
    case N_TYPE_NAME: use_type(r, id); break;
    default:
        resolve_node(r, n->a);
        resolve_node(r, n->b);
        resolve_node(r, n->c);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        break;
    }
}

/* ---------- 항목 ---------- */

static void function(Resolver *r, NodeId id) {
    const Node *fn = node_at(r, id);
    resolve_node(r, fn->a); /* 반환 타입 */
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < fn->count; i++) {
        NodeId prm = ast_child(r->ast, fn, i);
        resolve_node(r, node_at(r, prm)->a);
        declare_local(r, D_PARAM, prm);
    }
    resolve_node(r, fn->b);
    stack_pop_to(r, mark);
}

/* 이름이 속한 std 모듈 (intrinsic 또는 시그니처). 없으면 -1 */
static int std_module_of_name(const char *name) {
    for (int m = 0; m < std_module_count(); m++)
        if (std_has_function(m, name)) return m;
    return -1;
}

/* use u의 모듈에서 name인 함수: Print·PrintLn은 내장 선언, 그 밖은 std_attach가 붙인 외부 함수 선언. 없으면 0 */
static DeclId std_find(Resolver *r, const UseInfo *u, Sym name) {
    const char *s = sym_str(r->in, name);
    if (std_has_intrinsic(u->std_index, s)) {
        for (int b = BI_NONE + 1; b < BI_COUNT; b++)
            if (strcmp(BUILTIN_NAMES[b], s) == 0) return r->builtin_decl[b];
        return 0;
    }
    const Node *file = node_at(r, r->ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(r->ast, file, i);
        const Node *fn = node_at(r, it);
        if (fn->kind == N_FUNC && (fn->flags & FF_EXTERN) && fn->c == u->use && fn->name == name) return r->decl_of[it];
    }
    return 0;
}

/* 라이브러리 이름은 값·함수·타입과 다른 이름 공간에 있다 (io::F로만 쓴다). 이름으로 use를 찾는다 */
static const UseInfo *use_by_name(Resolver *r, Sym name) {
    for (size_t i = 0; i < r->uses.len; i++)
        if (decl_at(r, r->uses.items[i].module)->name == name) return &r->uses.items[i];
    return NULL;
}

static void use_decl(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    if (n->flags & UF_FILE) {
        diag_error(r->diags, n->span, "R0014", "using files is not supported yet (planned for v0.2)");
        return;
    }
    int m = std_use_module(r->ast, r->in, id);
    if (m < 0) {
        Buf avail = {0};
        for (int i = 0; i < std_module_count(); i++) buf_printf(&avail, "%sstd::%s", i ? ", " : "", std_module_name(i));
        buf_putc(&avail, '\0');
        diag_error(r->diags, n->span, "R0011", "unknown library; available: %s", avail.data);
        buf_free(&avail);
        return;
    }
    if (n->b) {
        const Node *lst = node_at(r, n->b);
        for (uint32_t i = 0; i < lst->count; i++) {
            const Node *it = node_at(r, ast_child(r->ast, lst, i));
            if (!std_has_function(m, sym_str(r->in, it->name)))
                diag_error(r->diags, it->span, "R0012", "'std::%s' has no function '%s'", std_module_name(m),
                           sym_str(r->in, it->name));
        }
    }
    const UseInfo *old = use_by_name(r, n->name);
    if (old) {
        uint32_t line, col;
        source_line_col(r->sm, decl_span(r, old->module), &line, &col);
        diag_error(r->diags, n->span, "R0001", "'std::%s' is already used at %u:%u; keep one 'use' line",
                   std_module_name(m), line, col);
        return;
    }
    DeclId d = new_decl(r, D_MODULE, n->name, id, 0, BI_NONE);
    UseInfo u = {d, m, id, n->b};
    vec_push(&r->uses, u);
}

/* io::F(...)는 라이브러리 함수 호출이다. 옛 표기 io.F(...)는 고치는 법을 알린다. 처리했으면 true. */
static bool module_call(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    const Node *recv = node_at(r, n->a);
    if (recv->kind != N_NAME) return false;
    const char *mod = sym_str(r->in, recv->name);
    const char *fn = sym_str(r->in, n->name);
    if (!(n->flags & MCF_PATH)) {
        /* 값이 아니고 라이브러리 이름이면: io.F → io::F */
        if (lookup(r, recv->name) || (!use_by_name(r, recv->name) && std_module_find(mod) < 0)) return false;
        diag_error(r->diags, n->span, "R0015", "'%s' is a library; write '%s::%s(...)'", mod, mod, fn);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        return true;
    }
    const UseInfo *u = use_by_name(r, recv->name);
    if (!u) {
        if (std_module_find(mod) >= 0)
            diag_error(r->diags, recv->span, "R0016", "library '%s' is not used; add 'use std::%s' at the top", mod,
                       mod);
        else
            diag_error(r->diags, recv->span, "R0016", "unknown library '%s'", mod);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        return true;
    }
    r->decl_of[n->a] = u->module;
    DeclId b = std_find(r, u, n->name);
    if (!b) {
        diag_error(r->diags, n->span, "R0012", "'std::%s' has no function '%s'", mod, fn);
    } else if (u->list) {
        const Node *lst = node_at(r, u->list);
        bool ok = false;
        for (uint32_t i = 0; i < lst->count; i++)
            if (node_at(r, ast_child(r->ast, lst, i))->name == n->name) ok = true;
        if (ok)
            r->decl_of[id] = b;
        else
            diag_error(r->diags, n->span, "R0013",
                       "'%s' is not in the list of 'use std::%s { ... }'; add it to the list", fn, mod);
    } else {
        r->decl_of[id] = b;
    }
    for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
    return true;
}

static void declare_global(Resolver *r, DeclKind kind, NodeId node) {
    const Node *n = node_at(r, node);
    bool ok = check_new_name(r, n->name, n->span);
    DeclId id = new_decl(r, kind, n->name, node, 0, BI_NONE);
    if (ok) global_add(r, n->name, id);
}

/* std 외부 함수: 선언은 만들되 전역 이름으로 넣지 않는다 (모듈 이름으로만 부른다) */
static void extern_decl(Resolver *r, NodeId id) {
    new_decl(r, D_FUNC, node_at(r, id)->name, id, 0, BI_NONE);
}

/* 외부 함수의 타입만 푼다. 매개변수는 이름 검사 없이 선언만 만든다 (사용자 이름과 겹쳐도 된다) */
static void extern_signature(Resolver *r, NodeId id) {
    const Node *fn = node_at(r, id);
    resolve_node(r, fn->a);
    for (uint32_t i = 0; i < fn->count; i++) {
        NodeId prm = ast_child(r->ast, fn, i);
        resolve_node(r, node_at(r, prm)->a);
        new_decl(r, D_PARAM, node_at(r, prm)->name, prm, 0, BI_NONE);
    }
}

static void declare_members(Resolver *r, NodeId st) {
    const Node *s = node_at(r, st);
    DeclId owner = r->decl_of[st];
    r->member_start[owner] = (uint32_t)r->members.len;
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < s->count; i++) {
        NodeId m = ast_child(r->ast, s, i);
        const Node *mn = node_at(r, m);
        bool ok = check_new_name(r, mn->name, mn->span); /* 같은 구조체 멤버, 전역, 내장과 비교 */
        DeclId id = new_decl(r, mn->kind == N_FIELD ? D_FIELD : D_METHOD, mn->name, m, owner, BI_NONE);
        if (ok) {
            stack_push(r, mn->name, id);
            vec_push(&r->members, id);
        }
    }
    stack_pop_to(r, mark);
    r->member_count[owner] = (uint32_t)r->members.len - r->member_start[owner];
}

static void struct_bodies(Resolver *r, NodeId st) {
    const Node *s = node_at(r, st);
    DeclId owner = r->decl_of[st];
    for (uint32_t i = 0; i < s->count; i++) {
        NodeId m = ast_child(r->ast, s, i);
        if (node_at(r, m)->kind == N_FIELD) resolve_node(r, node_at(r, m)->a);
    }
    /* 메서드 안에서는 멤버가 이름만으로 보인다 */
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < r->member_count[owner]; i++) {
        DeclId d = r->members.items[r->member_start[owner] + i];
        stack_push(r, decl_at(r, d)->name, d);
    }
    for (uint32_t i = 0; i < s->count; i++) {
        NodeId m = ast_child(r->ast, s, i);
        if (node_at(r, m)->kind == N_METHOD) function(r, m);
    }
    stack_pop_to(r, mark);
}

Resolved *resolve_file(Arena *arena, const Ast *ast, const SourceMap *sm, Interner *in, Diags *diags) {
    Resolver r = {0};
    r.ast = ast;
    r.sm = sm;
    r.in = in;
    r.diags = diags;
    r.decl_of = bbn_calloc(ast->node_count, sizeof *r.decl_of);
    r.loop_of = bbn_calloc(ast->node_count, sizeof *r.loop_of);
    new_decl(&r, D_NONE, 0, 0, 0, BI_NONE);

    for (int b = BI_NONE + 1; b < BI_COUNT; b++) {
        Sym s = intern(in, BUILTIN_NAMES[b], strlen(BUILTIN_NAMES[b]));
        r.builtin_decl[b] = new_decl(&r, D_BUILTIN, s, 0, 0, (Builtin)b);
        if (std_module_of_name(BUILTIN_NAMES[b]) >= 0) continue; /* 라이브러리 함수는 모듈 이름으로만 */
        global_add(&r, s, r.builtin_decl[b]);
    }

    /* 1. 전역 이름 (순서와 상관없이 보인다) */
    const Node *file = ast_node(ast, ast->root);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        NodeKind k = ast_node(ast, it)->kind;
        if (k == N_USE) use_decl(&r, it);
        else if (k == N_FUNC && (ast_node(ast, it)->flags & FF_EXTERN)) extern_decl(&r, it);
        else declare_global(&r, k == N_STRUCT ? D_STRUCT : D_FUNC, it);
    }

    /* 2. 구조체 멤버 */
    size_t members_cap = r.decls.len;
    r.member_start = bbn_calloc(r.decls.len, sizeof *r.member_start);
    r.member_count = bbn_calloc(r.decls.len, sizeof *r.member_count);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        if (ast_node(ast, it)->kind == N_STRUCT) declare_members(&r, it);
    }

    /* 3. 본문 */
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        NodeKind k = ast_node(ast, it)->kind;
        if (k == N_STRUCT) struct_bodies(&r, it);
        else if (k == N_FUNC && (ast_node(ast, it)->flags & FF_EXTERN)) extern_signature(&r, it);
        else if (k != N_USE) function(&r, it);
    }

    Resolved *res = arena_alloc(arena, sizeof *res);
    Sym main_sym = intern(in, "Main", 4);
    DeclId main = global_find(&r, main_sym);
    if (main && decl_at(&r, main)->kind == D_FUNC) {
        res->main_func = decl_at(&r, main)->node;
    } else {
        Span top = {file->span.file, 0, 0};
        diag_error(diags, top, "R0003", "program has no 'Main' function; add 'void Main() { }'");
    }

    res->decl_count = (uint32_t)r.decls.len;
    res->decls = arena_alloc(arena, r.decls.len * sizeof *res->decls);
    memcpy(res->decls, r.decls.items, r.decls.len * sizeof *res->decls);
    res->node_count = ast->node_count;
    res->decl_of = arena_alloc(arena, ast->node_count * sizeof *res->decl_of);
    memcpy(res->decl_of, r.decl_of, ast->node_count * sizeof *res->decl_of);
    res->loop_of = arena_alloc(arena, ast->node_count * sizeof *res->loop_of);
    memcpy(res->loop_of, r.loop_of, ast->node_count * sizeof *res->loop_of);

    size_t nstruct = r.decls.len; /* member_start가 잡힌 크기는 이보다 작을 수 있다 */
    res->members = arena_alloc(arena, (r.members.len ? r.members.len : 1) * sizeof *res->members);
    if (r.members.len) memcpy(res->members, r.members.items, r.members.len * sizeof *res->members);
    res->member_start = arena_alloc(arena, nstruct * sizeof *res->member_start);
    res->member_count = arena_alloc(arena, nstruct * sizeof *res->member_count);
    memset(res->member_start, 0, nstruct * sizeof *res->member_start);
    memset(res->member_count, 0, nstruct * sizeof *res->member_count);
    memcpy(res->member_start, r.member_start, members_cap * sizeof *res->member_start);
    memcpy(res->member_count, r.member_count, members_cap * sizeof *res->member_count);

    free(r.decl_of);
    free(r.loop_of);
    free(r.member_start);
    free(r.member_count);
    vec_free(&r.decls);
    vec_free(&r.globals);
    free(r.global_of);
    free(r.local_top);
    vec_free(&r.stack);
    vec_free(&r.loops);
    vec_free(&r.members);
    vec_free(&r.uses);
    free(r.sug_entries);
    free(r.sug_heads);
    free(r.sug_seen);
    return res;
}

DeclId resolved_decl(const Resolved *r, NodeId node) {
    return node < r->node_count ? r->decl_of[node] : 0;
}

const Decl *resolved_get(const Resolved *r, DeclId id) {
    return &r->decls[id < r->decl_count ? id : 0];
}

NodeId resolved_loop(const Resolved *r, NodeId node) {
    return node < r->node_count ? r->loop_of[node] : 0;
}

const DeclId *resolved_members(const Resolved *r, DeclId st, uint32_t *count) {
    if (st >= r->decl_count || r->decls[st].kind != D_STRUCT) {
        *count = 0;
        return r->members;
    }
    *count = r->member_count[st];
    return r->members + r->member_start[st];
}
