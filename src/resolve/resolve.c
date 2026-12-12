/* 이름 해석. 규칙은 resolve.h 머리말에 있다. */
#include "resolve/resolve.h"

#include <string.h>

#include "modules/modules.h"
#include "std/std.h"

typedef struct {
    Sym name;
    DeclId decl;
    uint32_t prev; /* 같은 이름의 바깥 지역 바인딩 (stack 번호 + 1, 없으면 0) */
} Binding;

typedef struct {
    DeclId module;
    int std_index;   /* std 모듈 번호 (std/std.h), 파일 라이브러리면 -1 */
    uint32_t target; /* 파일 라이브러리의 SourceMap 번호, std면 NO_FILE */
    uint32_t file;   /* use를 쓴 파일 (라이브러리 이름은 그 파일 안에서만 보인다) */
    NodeId use;      /* N_USE */
    NodeId list;     /* N_USE_LIST, 없으면 0 (전체) */
} UseInfo;

enum { NO_FILE = UINT32_MAX, BUILTIN_FILE = UINT32_MAX - 1, MODULE_NS = 1u << 31 };

/* 전역 이름표: (파일, 이름) → 선언. 파일마다 이름 공간이 따로다. 내장 이름은 BUILTIN_FILE. */
typedef struct {
    uint64_t key; /* 0이면 빈 칸 */
    DeclId decl;
} GlobalSlot;

typedef struct {
    const Ast *ast;
    const SourceMap *sm;
    Interner *in;
    Diags *diags;
    Vec(Decl) decls;
    DeclId *decl_of;
    NodeId *loop_of;
    Vec(Binding) globals; /* 내장 + 구조체 + 함수, 모든 파일 (제안 찾기용 목록) */
    GlobalSlot *gmap;     /* (파일, 이름) → 전역 선언. 전역 찾기를 O(1)로 (선형 탐색은 함수 수의 제곱) */
    size_t gmap_cap, gmap_len;
    uint32_t cur_file;  /* 지금 해석하는 항목의 파일 */
    uint32_t main_file; /* bbnc에 준 파일 */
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
    struct EnumSlot *enum_map; /* (enum, 값 이름) → 순서 번호 */
    size_t enum_map_cap, enum_map_len;
} Resolver;

static const char *const BUILTIN_NAMES[BI_COUNT] = {
    [BI_PRINT] = "Print", [BI_PRINTLN] = "PrintLn", [BI_EPRINT] = "EPrint", [BI_EPRINTLN] = "EPrintLn", [BI_MIN] = "Min", [BI_MAX] = "Max", [BI_ABS] = "Abs", [BI_CLAMP] = "Clamp", [BI_TOTYPE] = "ToType", [BI_TOSTR] = "ToStr",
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
static DeclId library_struct(Resolver *r, NodeId id, const Node *lib);
static DeclId library_const(Resolver *r, NodeId id);
static bool is_pub(Resolver *r, DeclId d);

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
        [D_ENUM] = "enum",     [D_ENUM_VALUE] = "enumvalue", [D_CONST] = "const",
    };
    return k <= D_CONST ? names[k] : "?";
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

static uint64_t gkey(uint32_t file, Sym name) {
    return ((uint64_t)file << 32 | name) + 1; /* 0은 빈 칸 */
}

static size_t gslot(const Resolver *r, uint64_t key) {
    uint64_t h = key * 0x9E3779B97F4A7C15u;
    size_t i = (size_t)(h >> 20) & (r->gmap_cap - 1);
    while (r->gmap[i].key && r->gmap[i].key != key) i = (i + 1) & (r->gmap_cap - 1);
    return i;
}

/* file 안의 전역 이름 (내장은 보지 않는다) */
static DeclId global_in(const Resolver *r, uint32_t file, Sym name) {
    if (!r->gmap_cap) return 0;
    const GlobalSlot *g = &r->gmap[gslot(r, gkey(file, name))];
    return g->key ? g->decl : 0;
}

/* 지금 파일에서 보이는 전역: 그 파일의 구조체·함수, 그다음 내장 */
static DeclId global_find(const Resolver *r, Sym name) {
    DeclId d = global_in(r, r->cur_file, name);
    return d ? d : global_in(r, BUILTIN_FILE, name);
}

static void global_add(Resolver *r, uint32_t file, Sym name, DeclId d) {
    if ((r->gmap_len + 1) * 2 > r->gmap_cap) {
        GlobalSlot *old = r->gmap;
        size_t old_cap = r->gmap_cap;
        r->gmap_cap = old_cap ? old_cap * 2 : 256;
        r->gmap = bbn_calloc(r->gmap_cap, sizeof *r->gmap);
        for (size_t i = 0; i < old_cap; i++)
            if (old[i].key) r->gmap[gslot(r, old[i].key)] = old[i];
        free(old);
    }
    size_t i = gslot(r, gkey(file, name));
    if (!r->gmap[i].key) r->gmap_len++;
    r->gmap[i] = (GlobalSlot){gkey(file, name), d};
    if (file != BUILTIN_FILE && (file & MODULE_NS)) return; /* 라이브러리 이름은 제안 후보가 아니다 */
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
    return d->kind == D_STRUCT || d->kind == D_ENUM || (d->kind == D_BUILTIN && builtin_is_type(d->builtin));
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
    const Decl *bd = decl_at(r, b->decl);
    if (bd->kind != D_BUILTIN && bd->node && node_at(r, bd->node)->span.file != r->cur_file) return false;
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

static size_t enum_slot(const struct EnumSlot *map, size_t cap, uint64_t key) {
    size_t i = (size_t)((key * 0x9E3779B97F4A7C15u) >> 20) & (cap - 1);
    while (map[i].key && map[i].key != key) i = (i + 1) & (cap - 1);
    return i;
}

static int enum_lookup(const struct EnumSlot *map, size_t cap, DeclId en, Sym name) {
    if (!cap) return -1;
    uint64_t key = ((uint64_t)en << 32 | name) + 1;
    const struct EnumSlot *e = &map[enum_slot(map, cap, key)];
    return e->key ? (int)e->index : -1;
}

static void enum_add(Resolver *r, DeclId en, Sym name, uint32_t index) {
    if ((r->enum_map_len + 1) * 2 > r->enum_map_cap) {
        struct EnumSlot *old = r->enum_map;
        size_t old_cap = r->enum_map_cap;
        r->enum_map_cap = old_cap ? old_cap * 2 : 64;
        r->enum_map = bbn_calloc(r->enum_map_cap, sizeof *r->enum_map);
        for (size_t i = 0; i < old_cap; i++)
            if (old[i].key) r->enum_map[enum_slot(r->enum_map, r->enum_map_cap, old[i].key)] = old[i];
        free(old);
    }
    uint64_t key = ((uint64_t)en << 32 | name) + 1;
    r->enum_map[enum_slot(r->enum_map, r->enum_map_cap, key)] = (struct EnumSlot){key, index};
    r->enum_map_len++;
}

/* 해석 중인 enum의 값 순서 번호 (없으면 -1). 값은 단계 2에서 만든다 */
static int resolved_enum_index_r(Resolver *r, DeclId en, Sym name) {
    return enum_lookup(r->enum_map, r->enum_map_cap, en, name);
}

/* 안내 문구용: enum의 첫 값 이름 */
static const char *first_enum_value(Resolver *r, DeclId en) {
    if (!r->member_count || !r->member_count[en]) return "Value";
    return sym_str(r->in, decl_at(r, r->members.items[r->member_start[en]])->name);
}

static void use_type(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    if (n->a) { /* geo::Point */
        DeclId d = library_struct(r, id, node_at(r, n->a));
        if (d) r->decl_of[id] = d;
        return;
    }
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
    if (n->a) { /* geo::MAX */
        DeclId c = library_const(r, id);
        if (c) r->decl_of[id] = c;
        return;
    }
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
    if (dl->kind == D_ENUM) {
        diag_error(r->diags, n->span, "R0009", "'%s' is an enum, not a value; write one of its values like '%s.%s'", s,
                   s, first_enum_value(r, d));
        return;
    }
    if (dl->kind == D_BUILTIN) {
        diag_error(r->diags, n->span, "R0009", "'%s' is a type, not a value", s);
        return;
    }
    r->decl_of[id] = d;
}

/* 타입 이름 호출: 바꿀 수 있는 타입이면 ToType을 안내한다 */
static void type_call(Resolver *r, const Node *n, Builtin b) {
    const char *s = sym_str(r->in, n->name);
    if (builtin_conversion_for(b) || b == BI_STR)
        diag_error(r->diags, n->span, "R0005", "'%s' is a type, not a function; convert with 'ToType(x, %s)'", s, s);
    else
        diag_error(r->diags, n->span, "R0005", "'%s' is a type, not a function", s);
}

/* 0.0.4 전의 변환 함수 이름이면 바뀐 타입 이름 (ToInt → int, ToStr → str), 아니면 NULL */
static const char *old_conversion(const char *s) {
    if (strcmp(s, "ToStr") == 0) return "str";
    for (int b = BI_TOINT; b <= BI_TOFLOAT; b++)
        if (strcmp(BUILTIN_NAMES[b], s) == 0) return BUILTIN_NAMES[builtin_conversion_target((Builtin)b)];
    return NULL;
}

/* ToType(값, 타입): 두 번째 인자는 값이 아니라 타입 이름이다 */
static void totype_args(Resolver *r, const Node *n) {
    for (uint32_t i = 0; i < n->count; i++) {
        NodeId arg = ast_child(r->ast, n, i);
        if (i != 1) {
            resolve_node(r, arg);
            continue;
        }
        const Node *an = node_at(r, arg);
        const Node *v = node_at(r, an->a);
        bool plain = v->kind == N_NAME && !v->a && !(an->flags & AF_MOVE);
        DeclId d = plain ? lookup(r, v->name) : 0;
        DeclKind k = d ? decl_at(r, d)->kind : D_NONE;
        bool is_type = (k == D_BUILTIN && builtin_is_type(decl_at(r, d)->builtin)) || k == D_STRUCT || k == D_ENUM;
        if (!is_type) {
            if (plain && !d)
                unknown_name(r, v, "R0004", "type", true);
            else
                diag_error(r->diags, v->span, "R0004",
                           "the second argument of 'ToType' is a type, like 'ToType(x, int)'");
            continue;
        }
        r->decl_of[an->a] = d;
    }
}

static void use_call(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    DeclId d = lookup(r, n->name);
    const char *s = sym_str(r->in, n->name);
    if (!d) {
        int m = std_module_of_name(s);
        const UseInfo *lib = NULL;
        for (size_t i = 0; i < r->uses.len && !lib; i++) {
            const UseInfo *u = &r->uses.items[i];
            if (u->file != r->cur_file || u->target == NO_FILE) continue;
            DeclId g = global_in(r, u->target, n->name);
            if (g && decl_at(r, g)->kind == D_FUNC) lib = u;
        }
        bool used = false; /* 이 파일이 이미 use std::<m>을 했는가 */
        for (size_t i = 0; i < r->uses.len && m >= 0; i++)
            if (r->uses.items[i].file == r->cur_file && r->uses.items[i].std_index == m) used = true;
        if (m >= 0 && used) {
            const char *mn = std_module_name(m);
            diag_error(r->diags, n->span, "R0002", "unknown name '%s'; it is in 'std::%s': call '%s::%s(...)'", s, mn, mn,
                       s);
        } else if (m >= 0) {
            const char *mn = std_module_name(m);
            diag_error(r->diags, n->span, "R0002",
                       "unknown name '%s'; it is in 'std::%s': add 'use std::%s' and call '%s::%s(...)'", s, mn, mn, mn,
                       s);
        } else if (lib) {
            const char *ln = sym_str(r->in, decl_at(r, lib->module)->name);
            diag_error(r->diags, n->span, "R0002", "unknown name '%s'; it is in library '%s': call '%s::%s(...)'", s,
                       ln, ln, s);
        } else if (old_conversion(s)) {
            diag_error(r->diags, n->span, "R0002", "'%s' was replaced by 'ToType'; write 'ToType(x, %s)'", s,
                       old_conversion(s));
        } else
            unknown_name(r, n, "R0002", "name", false);
    } else {
        const Decl *dl = decl_at(r, d);
        if (dl->kind == D_BUILTIN && dl->builtin == BI_TOTYPE) {
            r->decl_of[id] = d;
            totype_args(r, n);
            return;
        }
        if (dl->kind == D_STRUCT)
            diag_error(r->diags, n->span, "R0005", "'%s' is a struct, not a function; create it with '%s{...}'", s,
                       s);
        else if (dl->kind == D_ENUM)
            diag_error(r->diags, n->span, "R0005", "'%s' is an enum, not a function; write a value like '%s.%s'", s, s,
                       first_enum_value(r, d));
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
    DeclId d = n->a ? library_struct(r, id, node_at(r, n->a)) : lookup(r, n->name);
    if (d && decl_at(r, d)->kind == D_ENUM) {
        diag_error(r->diags, n->span, "R0006", "'%s' is an enum, not a struct; write a value like '%s.%s'",
                   sym_str(r->in, n->name), sym_str(r->in, n->name), first_enum_value(r, d));
    } else if (n->a) {
        if (d) r->decl_of[id] = d;
    } else if (!d)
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

/* Color.Red, geo::Color.Red: 받는 쪽이 enum이면 값을 찾는다. enum 값 자리로 처리했으면 true */
static bool enum_value(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    const Node *base = node_at(r, n->a);
    DeclId en = 0;
    if (base->kind == N_NAME) {
        DeclId d = lookup(r, base->name);
        if (!d || decl_at(r, d)->kind != D_ENUM) return false;
        en = d;
        r->decl_of[n->a] = d;
    } else if (base->kind == N_TYPE_NAME) {
        use_type(r, n->a);
        en = r->decl_of[n->a];
        if (!en) return true;
        if (decl_at(r, en)->kind != D_ENUM) {
            diag_error(r->diags, base->span, "R0009", "'%s::%s' is not an enum; only enum values come after '.' here",
                       sym_str(r->in, node_at(r, base->a)->name), sym_str(r->in, base->name));
            return true;
        }
    } else {
        return false;
    }
    int k = resolved_enum_index_r(r, en, n->name);
    if (k >= 0) {
        r->decl_of[id] = r->members.items[r->member_start[en] + (uint32_t)k];
        return true;
    }
    /* 가장 가까운 값 이름 */
    const char *want = sym_str(r->in, n->name);
    size_t wn = sym_len(r->in, n->name), best_d = (size_t)-1;
    const char *best = NULL;
    for (uint32_t i = 0; i < r->member_count[en]; i++) {
        Sym v = decl_at(r, r->members.items[r->member_start[en] + i])->name;
        size_t m = sym_len(r->in, v);
        size_t dist = edit_distance(want, wn, sym_str(r->in, v), m);
        if (dist * 3 <= (wn > m ? wn : m) && dist < best_d) {
            best_d = dist;
            best = sym_str(r->in, v);
        }
    }
    const char *en_name = sym_str(r->in, decl_at(r, en)->name);
    if (best)
        diag_error(r->diags, n->span, "R0025", "enum '%s' has no value '%s'; did you mean '%s'?", en_name, want, best);
    else
        diag_error(r->diags, n->span, "R0025", "enum '%s' has no value '%s'", en_name, want);
    return true;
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
        if (n->count) { /* or (str why) { }: why는 블록 안에서만 보인다 */
            size_t mark = r->stack.len;
            declare_local(r, D_LOCAL, ast_child(r->ast, n, 0));
            resolve_node(r, n->c);
            stack_pop_to(r, mark);
        } else {
            resolve_node(r, n->c);
        }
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
    case N_FIELD_ACCESS:
        if (!enum_value(r, id)) resolve_node(r, n->a);
        break;
    case N_MATCH:
        resolve_node(r, n->a);
        for (uint32_t i = 0; i < n->count; i++) {
            NodeId arm = ast_child(r->ast, n, i);
            const Node *an = node_at(r, arm);
            /* 갈래 값: 이름 하나는 enum 값일 수도 있으므로 조용히 찾아 const일 때만 잇는다 (enum 값은 types가 대상 enum에서 찾는다).
             * geo::MAX, 숫자, 'w', -1은 보통 식처럼 푼다 */
            for (uint32_t j = 0; j < an->count; j++) {
                NodeId v = ast_child(r->ast, an, j);
                const Node *vn = node_at(r, v);
                if (vn->kind == N_NAME && !vn->a) {
                    DeclId d = lookup(r, vn->name);
                    if (d && decl_at(r, d)->kind == D_CONST) r->decl_of[v] = d;
                } else {
                    resolve_node(r, v);
                }
            }
            resolve_node(r, an->b);
        }
        break;
    default:
        resolve_node(r, n->a);
        resolve_node(r, n->b);
        resolve_node(r, n->c);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        break;
    }
}

/* ---------- 항목 ---------- */

/* pub 함수·구조체가 비공개 구조체를 밖에 드러내면 R0024 (밖에서는 그 타입의 이름을 쓸 수 없다) */
static void check_exposed(Resolver *r, NodeId type, const Node *owner, const char *what) {
    const Node *t = node_at(r, type);
    if (!type) return;
    if (t->kind == N_TYPE_ARRAY || t->kind == N_TYPE_FAIL) {
        check_exposed(r, t->a, owner, what);
        return;
    }
    if (t->kind != N_TYPE_NAME || t->a) return;
    DeclId d = r->decl_of[type];
    if (!d || (decl_at(r, d)->kind != D_STRUCT && decl_at(r, d)->kind != D_ENUM) || is_pub(r, d)) return;
    const char *s = sym_str(r->in, t->name);
    diag_error(r->diags, t->span, "R0024", "pub %s '%s' uses '%s', which is not pub; mark '%s %s' pub too", what,
               sym_str(r->in, owner->name), s, decl_at(r, d)->kind == D_ENUM ? "enum" : "struct", s);
}

static void const_decl(Resolver *r, NodeId id) {
    const Node *c = node_at(r, id);
    resolve_node(r, c->a);
    if (c->flags & F_PUB) check_exposed(r, c->a, c, "const");
    resolve_node(r, c->b);
}

static void function(Resolver *r, NodeId id) {
    const Node *fn = node_at(r, id);
    resolve_node(r, fn->a); /* 반환 타입 */
    if (fn->flags & F_PUB) check_exposed(r, fn->a, fn, "function");
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < fn->count; i++) {
        NodeId prm = ast_child(r->ast, fn, i);
        resolve_node(r, node_at(r, prm)->a);
        if (fn->flags & F_PUB) check_exposed(r, node_at(r, prm)->a, fn, "function");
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
        if (fn->kind == N_FUNC && (fn->flags & FF_EXTERN) && fn->name == name &&
            std_use_module(r->ast, r->in, fn->c) == u->std_index)
            return r->decl_of[it];
    }
    return 0;
}

/* 라이브러리 이름은 값·함수·타입과 다른 이름 공간에 있다 (io::F로만 쓴다). 이름으로 use를 찾는다 */
/* 라이브러리 이름표는 전역 이름표에 (파일 | MODULE_NS)로 넣는다. 값은 uses 번호 + 1 */
static const UseInfo *use_by_name(Resolver *r, Sym name) {
    DeclId i = global_in(r, r->cur_file | MODULE_NS, name);
    return i ? &r->uses.items[i - 1] : NULL;
}

static const char *std_alias_in_file(Resolver *r, int m);

/* std 모듈 이름을 썼는데 use가 없음. 'as'로 다른 이름을 붙였으면 그 이름을 알린다 */
static void unused_std(Resolver *r, Span at, const char *mod) {
    const char *alias = std_alias_in_file(r, std_module_find(mod));
    if (alias)
        diag_error(r->diags, at, "R0016", "'std::%s' is used as '%s' in this file; write '%s::...'", mod, alias, alias);
    else
        diag_error(r->diags, at, "R0016", "library '%s' is not used; add 'use std::%s' at the top", mod, mod);
}

/* 이 파일에서 std 모듈 m을 'as'로 다른 이름에 붙였으면 그 이름 (없으면 NULL) */
static const char *std_alias_in_file(Resolver *r, int m) {
    for (size_t i = 0; i < r->uses.len; i++) {
        const UseInfo *u = &r->uses.items[i];
        if (u->file == r->cur_file && u->std_index == m) return sym_str(r->in, decl_at(r, u->module)->name);
    }
    return NULL;
}

static void add_use(Resolver *r, UseInfo u) {
    vec_push(&r->uses, u);
    global_add(r, u.file | MODULE_NS, decl_at(r, u.module)->name, (DeclId)r->uses.len);
}

static const char *path_of(Resolver *r, uint32_t file) {
    return source_get(r->sm, file)->path;
}

static bool in_list(Resolver *r, const UseInfo *u, Sym name) {
    if (!u->list) return true;
    const Node *lst = node_at(r, u->list);
    for (uint32_t i = 0; i < lst->count; i++)
        if (node_at(r, ast_child(r->ast, lst, i))->name == name) return true;
    return false;
}

static bool is_pub(Resolver *r, DeclId d) {
    return (node_at(r, decl_at(r, d)->node)->flags & F_PUB) != 0;
}

/* 파일 라이브러리에서 이름 찾기: 없으면 R0012, pub이 아니면 R0020, 목록에 없으면 R0013. 쓸 수 있으면 선언 */
static DeclId library_find(Resolver *r, const UseInfo *u, Sym name, Span at, bool want_struct) {
    const char *mod = sym_str(r->in, decl_at(r, u->module)->name);
    const char *s = sym_str(r->in, name);
    DeclId d = global_in(r, u->target, name);
    DeclKind want = want_struct ? D_STRUCT : D_FUNC;
    if (d && want_struct && decl_at(r, d)->kind == D_ENUM) want = D_ENUM;
    if (!d || decl_at(r, d)->kind != want) {
        if (d && want_struct)
            diag_error(r->diags, at, "R0004", "'%s::%s' is a function, not a type", mod, s);
        else if (d)
            diag_error(r->diags, at, "R0005", "'%s::%s' is a struct, not a function; create it with '%s::%s{...}'",
                       mod, s, mod, s);
        else
            diag_error(r->diags, at, "R0012", "library '%s' (%s) has no %s '%s'", mod, path_of(r, u->target),
                       want_struct ? "struct" : "function", s);
        return 0;
    }
    if (!is_pub(r, d)) {
        diag_error(r->diags, at, "R0020", "'%s' is not pub in '%s'; mark it 'pub' there (or put it between 'pubSOF' and 'pubEOF')", s,
                   path_of(r, u->target));
        return 0;
    }
    if (!in_list(r, u, name)) {
        diag_error(r->diags, at, "R0013", "'%s' is not in the list of 'use \"%s\" { ... }'; add it to the list", s,
                   sym_str(r->in, node_at(r, ast_child(r->ast, node_at(r, u->use), 0))->name));
        return 0;
    }
    return d;
}

/* geo::Point (타입 또는 구조체 리터럴). lib는 라이브러리 이름 노드 */
static DeclId library_struct(Resolver *r, NodeId id, const Node *lib) {
    const Node *n = node_at(r, id);
    const UseInfo *u = use_by_name(r, lib->name);
    const char *mod = sym_str(r->in, lib->name);
    if (!u) {
        if (std_module_find(mod) >= 0)
            unused_std(r, lib->span, mod);
        else
            diag_error(r->diags, lib->span, "R0016", "unknown library '%s'; for your own file add 'use \"%s.bbn\"'", mod,
                       mod);
        return 0;
    }
    r->decl_of[n->a] = u->module;
    if (u->target == NO_FILE) {
        diag_error(r->diags, n->span, "R0004", "'std::%s' has no type '%s'", std_module_name(u->std_index),
                   sym_str(r->in, n->name));
        return 0;
    }
    return library_find(r, u, n->name, n->span, true);
}

/* geo::MAX (다른 파일의 const). 함수나 타입이면 쓰는 법을 알린다 */
static DeclId library_const(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    const Node *lib = node_at(r, n->a);
    const UseInfo *u = use_by_name(r, lib->name);
    const char *mod = sym_str(r->in, lib->name);
    const char *s = sym_str(r->in, n->name);
    if (!u) {
        if (std_module_find(mod) >= 0)
            unused_std(r, lib->span, mod);
        else
            diag_error(r->diags, lib->span, "R0016", "unknown library '%s'; for your own file add 'use \"%s.bbn\"'", mod,
                       mod);
        return 0;
    }
    r->decl_of[n->a] = u->module;
    if (u->target == NO_FILE) {
        if (std_find(r, u, n->name))
            diag_error(r->diags, n->span, "R0009", "'%s::%s' is a function; call it with '%s::%s(...)'", mod, s, mod, s);
        else
            diag_error(r->diags, n->span, "R0012", "'std::%s' has no function or constant '%s'",
                       std_module_name(u->std_index), s);
        return 0;
    }
    DeclId d = global_in(r, u->target, n->name);
    if (!d || decl_at(r, d)->kind != D_CONST) {
        if (d && decl_at(r, d)->kind == D_FUNC)
            diag_error(r->diags, n->span, "R0009", "'%s::%s' is a function; call it with '%s::%s(...)'", mod, s, mod, s);
        else if (d)
            diag_error(r->diags, n->span, "R0009", "'%s::%s' is a type, not a value", mod, s);
        else
            diag_error(r->diags, n->span, "R0012", "library '%s' (%s) has no constant '%s'", mod, path_of(r, u->target),
                       s);
        return 0;
    }
    if (!is_pub(r, d)) {
        diag_error(r->diags, n->span, "R0020",
                   "'%s' is not pub in '%s'; mark it 'pub' there (or put it between 'pubSOF' and 'pubEOF')", s,
                   path_of(r, u->target));
        return 0;
    }
    if (!in_list(r, u, n->name)) {
        diag_error(r->diags, n->span, "R0013", "'%s' is not in the list of 'use \"%s\" { ... }'; add it to the list", s,
                   sym_str(r->in, node_at(r, ast_child(r->ast, node_at(r, u->use), 0))->name));
        return 0;
    }
    return d;
}

/* use "geo.bbn": 파일은 modules_load가 읽었다 (못 읽었으면 이미 알렸다) */
static void use_file(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    uint32_t target = modules_use_file(r->ast, id);
    if (target == UINT32_MAX || !n->name) return;
    const char *name = sym_str(r->in, n->name);
    const UseInfo *old = use_by_name(r, n->name);
    if (old) {
        uint32_t line, col;
        source_line_col(r->sm, decl_span(r, old->module), &line, &col);
        diag_error(r->diags, n->span, "R0023",
                   "library name '%s' is already used at %u:%u; two libraries in one file need different names "
                   "(rename one with 'as', like 'use \"%s\" as other')",
                   name, line, col, sym_str(r->in, node_at(r, ast_child(r->ast, n, 0))->name));
        return;
    }
    DeclId d = new_decl(r, D_MODULE, n->name, id, 0, BI_NONE);
    UseInfo u = {d, -1, target, r->cur_file, id, n->b};
    add_use(r, u);
}

static void use_decl(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    if (n->flags & UF_FILE) {
        use_file(r, id);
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
        if (old->target == NO_FILE)
            diag_error(r->diags, n->span, "R0001", "'std::%s' is already used at %u:%u; keep one 'use' line",
                       std_module_name(m), line, col);
        else
            diag_error(r->diags, n->span, "R0023",
                       "library name '%s' is already used at %u:%u; two libraries in one file need different names "
                       "(rename one file)",
                       std_module_name(m), line, col);
        return;
    }
    DeclId d = new_decl(r, D_MODULE, n->name, id, 0, BI_NONE);
    UseInfo u = {d, m, NO_FILE, r->cur_file, id, n->b};
    add_use(r, u);
}

/* io::F(...)는 라이브러리 함수 호출이다. 옛 표기 io.F(...)는 고치는 법을 알린다. 처리했으면 true. */
static bool module_call(Resolver *r, NodeId id) {
    const Node *n = node_at(r, id);
    const Node *recv = node_at(r, n->a);
    if (recv->kind != N_NAME || recv->a) return false;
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
            unused_std(r, recv->span, mod);
        else
            diag_error(r->diags, recv->span, "R0016", "unknown library '%s'; for your own file add 'use \"%s.bbn\"'", mod,
                       mod);
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        return true;
    }
    r->decl_of[n->a] = u->module;
    if (u->target != NO_FILE) {
        DeclId d = library_find(r, u, n->name, n->span, false);
        if (d) r->decl_of[id] = d;
        for (uint32_t i = 0; i < n->count; i++) resolve_node(r, ast_child(r->ast, n, i));
        return true;
    }
    DeclId b = std_find(r, u, n->name);
    if (!b) {
        diag_error(r->diags, n->span, "R0012", "'std::%s' has no function '%s'", std_module_name(u->std_index), fn);
    } else if (u->list) {
        const Node *lst = node_at(r, u->list);
        bool ok = false;
        for (uint32_t i = 0; i < lst->count; i++)
            if (node_at(r, ast_child(r->ast, lst, i))->name == n->name) ok = true;
        if (ok)
            r->decl_of[id] = b;
        else
            diag_error(r->diags, n->span, "R0013",
                       "'%s' is not in the list of 'use std::%s { ... }'; add it to the list", fn,
                       std_module_name(u->std_index));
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
    if (ok) global_add(r, r->cur_file, n->name, id);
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

/* 멤버 이름 검사: 메서드 안에서는 멤버를 'self.' 없이 쓰므로 바깥(전역) 이름과도 겹치면 안 된다.
 * 겹친 상대가 전역이면 그 이유를 메시지에 적는다 (같은 이름의 자유 함수와 메서드를 둘 수 없는 이유). */
static bool check_member_name(Resolver *r, Sym name, Span at, DeclId owner) {
    DeclId old = lookup(r, name);
    if (!old) return true;
    const Decl *od = decl_at(r, old);
    if (od->kind == D_BUILTIN || od->owner == owner) return check_new_name(r, name, at);
    const char *what = od->kind == D_FUNC     ? "function"
                       : od->kind == D_STRUCT ? "struct"
                       : od->kind == D_ENUM   ? "enum"
                       : od->kind == D_CONST  ? "constant"
                                              : "name";
    uint32_t line, col;
    source_line_col(r->sm, decl_span(r, old), &line, &col);
    diag_error(r->diags, at, "R0001",
               "'%s' is already a top-level %s at %u:%u; members are used without 'self.' inside methods, "
               "so they cannot share a name with top-level names; rename one of them",
               sym_str(r->in, name), what, line, col);
    return false;
}

static void declare_members(Resolver *r, NodeId st) {
    const Node *s = node_at(r, st);
    DeclId owner = r->decl_of[st];
    r->member_start[owner] = (uint32_t)r->members.len;
    size_t mark = r->stack.len;
    for (uint32_t i = 0; i < s->count; i++) {
        NodeId m = ast_child(r->ast, s, i);
        const Node *mn = node_at(r, m);
        bool ok = check_member_name(r, mn->name, mn->span, owner); /* 같은 구조체 멤버, 전역, 내장과 비교 */
        DeclId id = new_decl(r, mn->kind == N_FIELD ? D_FIELD : D_METHOD, mn->name, m, owner, BI_NONE);
        if (ok) {
            stack_push(r, mn->name, id);
            vec_push(&r->members, id);
        }
    }
    stack_pop_to(r, mark);
    r->member_count[owner] = (uint32_t)r->members.len - r->member_start[owner];
}

/* enum 값: 같은 enum 안에서만 겹치면 안 된다 (Color.Red로만 쓰므로 다른 이름과는 겹쳐도 된다) */
static void declare_enum_values(Resolver *r, NodeId en) {
    const Node *e = node_at(r, en);
    DeclId owner = r->decl_of[en];
    if (!owner) return; /* 이름이 겹친 enum */
    r->member_start[owner] = (uint32_t)r->members.len;
    for (uint32_t i = 0; i < e->count; i++) {
        NodeId v = ast_child(r->ast, e, i);
        const Node *vn = node_at(r, v);
        int old = resolved_enum_index_r(r, owner, vn->name);
        DeclId id = new_decl(r, D_ENUM_VALUE, vn->name, v, owner, BI_NONE);
        if (old >= 0) {
            uint32_t line, col;
            source_line_col(r->sm, decl_span(r, r->members.items[r->member_start[owner] + (uint32_t)old]), &line, &col);
            diag_error(r->diags, vn->span, "R0001", "'%s' is already a value of '%s' at %u:%u", sym_str(r->in, vn->name),
                       sym_str(r->in, e->name), line, col);
            continue;
        }
        enum_add(r, owner, vn->name, (uint32_t)(r->members.len - r->member_start[owner]));
        vec_push(&r->members, id);
    }
    r->member_count[owner] = (uint32_t)r->members.len - r->member_start[owner];
}

static void struct_bodies(Resolver *r, NodeId st) {
    const Node *s = node_at(r, st);
    DeclId owner = r->decl_of[st];
    for (uint32_t i = 0; i < s->count; i++) {
        NodeId m = ast_child(r->ast, s, i);
        if (node_at(r, m)->kind == N_FIELD) {
            resolve_node(r, node_at(r, m)->a);
            if (s->flags & F_PUB) check_exposed(r, node_at(r, m)->a, s, "struct");
        }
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
        if (builtin_is_conversion((Builtin)b) || b == BI_TOSTR) continue; /* ToType(x, T)으로만 쓴다 */
        global_add(&r, BUILTIN_FILE, s, r.builtin_decl[b]);
    }

    /* 1. 전역 이름 (순서와 상관없이 보인다). 파일마다 이름 공간이 따로다. */
    const Node *file = ast_node(ast, ast->root);
    r.main_file = file->span.file;
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        NodeKind k = ast_node(ast, it)->kind;
        r.cur_file = ast_node(ast, it)->span.file;
        if (k == N_USE) use_decl(&r, it);
        else if (k == N_FUNC && (ast_node(ast, it)->flags & FF_EXTERN)) extern_decl(&r, it);
        else declare_global(&r, k == N_STRUCT ? D_STRUCT : k == N_ENUM ? D_ENUM : k == N_CONST ? D_CONST : D_FUNC, it);
    }

    /* 1-1. 파일 라이브러리의 허용 목록: 있는 이름이고 pub인지 */
    for (size_t i = 0; i < r.uses.len; i++) {
        const UseInfo *u = &r.uses.items[i];
        if (u->target == NO_FILE || !u->list) continue;
        const Node *lst = ast_node(ast, u->list);
        for (uint32_t j = 0; j < lst->count; j++) {
            const Node *itm = ast_node(ast, ast_child(ast, lst, j));
            DeclId d = global_in(&r, u->target, itm->name);
            if (!d || (decl_at(&r, d)->kind != D_FUNC && decl_at(&r, d)->kind != D_STRUCT &&
                       decl_at(&r, d)->kind != D_ENUM && decl_at(&r, d)->kind != D_CONST))
                diag_error(diags, itm->span, "R0012", "library '%s' (%s) has no function, struct, enum or const '%s'",
                           sym_str(in, decl_at(&r, u->module)->name), path_of(&r, u->target), sym_str(in, itm->name));
            else if (!is_pub(&r, d))
                diag_error(diags, itm->span, "R0020", "'%s' is not pub in '%s'; mark it 'pub' there (or put it between 'pubSOF' and 'pubEOF')",
                           sym_str(in, itm->name), path_of(&r, u->target));
        }
    }

    /* 2. 구조체 멤버 */
    size_t members_cap = r.decls.len;
    r.member_start = bbn_calloc(r.decls.len, sizeof *r.member_start);
    r.member_count = bbn_calloc(r.decls.len, sizeof *r.member_count);
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        r.cur_file = ast_node(ast, it)->span.file;
        if (ast_node(ast, it)->kind == N_STRUCT) declare_members(&r, it);
        else if (ast_node(ast, it)->kind == N_ENUM) declare_enum_values(&r, it);
    }

    /* 3. 본문 */
    for (uint32_t i = 0; i < file->count; i++) {
        NodeId it = ast_child(ast, file, i);
        NodeKind k = ast_node(ast, it)->kind;
        r.cur_file = ast_node(ast, it)->span.file;
        if (k == N_STRUCT) struct_bodies(&r, it);
        else if (k == N_FUNC && (ast_node(ast, it)->flags & FF_EXTERN)) extern_signature(&r, it);
        else if (k == N_CONST) const_decl(&r, it);
        else if (k != N_USE && k != N_ENUM) function(&r, it);
    }

    Resolved *res = arena_alloc(arena, sizeof *res);
    Sym main_sym = intern(in, "Main", 4);
    for (uint32_t i = 0; i < file->count; i++) { /* 가져온 파일에는 Main이 없어야 한다 */
        const Node *it = ast_node(ast, ast_child(ast, file, i));
        if (it->kind == N_FUNC && it->name == main_sym && it->span.file != r.main_file && !(it->flags & FF_EXTERN))
            diag_error(diags, it->span, "R0022",
                       "only the file you run can have 'Main'; remove it from '%s' or run that file instead",
                       path_of(&r, it->span.file));
    }
    r.cur_file = r.main_file;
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

    res->enum_map_cap = r.enum_map_cap;
    res->enum_map = arena_alloc(arena, (r.enum_map_cap ? r.enum_map_cap : 1) * sizeof *res->enum_map);
    if (r.enum_map_cap) memcpy(res->enum_map, r.enum_map, r.enum_map_cap * sizeof *res->enum_map);
    free(r.enum_map);
    free(r.decl_of);
    free(r.loop_of);
    free(r.member_start);
    free(r.member_count);
    vec_free(&r.decls);
    vec_free(&r.globals);
    free(r.gmap);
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

int resolved_enum_index(const Resolved *r, DeclId en, Sym name) {
    return enum_lookup(r->enum_map, r->enum_map_cap, en, name);
}

const DeclId *resolved_members(const Resolved *r, DeclId st, uint32_t *count) {
    if (st >= r->decl_count || (r->decls[st].kind != D_STRUCT && r->decls[st].kind != D_ENUM)) {
        *count = 0;
        return r->members;
    }
    *count = r->member_count[st];
    return r->members + r->member_start[st];
}
