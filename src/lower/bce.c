/* bce: 증명되는 배열 인덱싱의 범위 검사를 생략한다. 문법은 바꾸지 않는다.
 *
 * 생략 근거는 세 가지뿐이다. 모두 프로그램이 이미 실행해 통과한 사실이다.
 * - 앞에서 통과한 범위 검사: xs[i]가 성공했으면 그 뒤로 0 <= i < xs.Len()
 * - 비교 조건: if (i < n) 안, 그리고 loop range의 반복 조건 (i < 끝)
 * - Len() 결과: int n = xs.Len() 뒤로 n <= xs.Len()
 * 사실은 배열 길이가 바뀔 수 있는 곳에서 버린다: Push·Pop·Resize·Clear·Insert·RemoveAt,
 * 배열(또는 배열을 품은 구조체)에 대입·이동, mut·이동 인자로 넘김, 그리고 사용자 함수 호출.
 * 사용자 함수는 "길이를 바꿀 수 있는 필드" 요약으로 본다 (함수 포인터·전역 변수가 없어서 정확히 셀 수 있다).
 *
 * 정수 값은 절대 범위 [lo, hi]와 상대 범위 anchor + [slo, shi]로 적는다 (anchor는 int 칸, 0은 상수 0).
 * 산술은 넘침 검사를 통과한 뒤의 값이므로 실제 값과 같다. 범위 계산이 넘치면 모른다(무한)로 둔다.
 * 생략 판단은 명령을 실행하기 전 상태로만 한다. C는 한 문장 안 계산 순서를 정하지 않으므로
 * 같은 명령의 다른 검사에 기대지 않는다. */
#include "lower/lower.h"

#include <stdlib.h>
#include <string.h>

#define INF INT64_MAX
#define NINF INT64_MIN
#define MAXF 8

typedef struct {
    SlotId slot;
    DeclId self_field;
    uint32_t n;
    DeclId f[MAXF];
} Path;

typedef struct {
    int64_t lo, hi;
    bool rel;
    SlotId anchor; /* 0: 상수 0 */
    int64_t slo, shi;
    bool haslen; /* 값이 lenof.Len()이다 */
    Path lenof;
} Info;

/* 비교의 한쪽: 정수 상수, int 칸, 그 밖 */
enum { OPD_OTHER, OPD_CONST, OPD_SLOT };
typedef struct {
    uint8_t kind;
    SlotId s;
    int64_t c;
} Opd;

/* 비교 하나: x op y */
typedef struct {
    int op;
    Opd x, y;
    bool ylen; /* y는 ya.Len() 값이다: 참이면 길이 사실로 바꿀 수 있다 */
    Path ya;
} Atom;

#define MAXA 6
#define OP_FACT (-1) /* 비교가 아니라 길이 사실: ya.Len() > x + y.c (갈래 하나에서만 성립한 사실을 bool 칸에 묶어 둔다) */
/* bool 칸이 참이면 t가, 거짓이면 f가 성립한다. tvac: 이 칸은 참일 수 없다 (거짓도 같다).
 * a || b, a && b는 bool 임시 칸과 if로 펴지므로 이 꼴로 가드를 따라간다. */
typedef struct {
    bool tvac, fvac;
    uint8_t nt, nf;
    Atom t[MAXA], f[MAXA];
} Cond;

typedef struct {
    Path a;
    SlotId anchor;
    int64_t k; /* a.Len() > anchor + k */
} Fact;

/* 상태는 희소하게 둔다: 아는 것이 있는 칸만 적고, 개수에 상한을 둔다 (가장 오래된 것부터 잊는다).
 * 잊는 것은 언제나 안전하다 (검사를 덜 지울 뿐). 큰 함수에서 분기마다 상태를 복사해도 비용이 일정하다. */
#define MAX_IENT 192
#define MAX_CENT 24
#define MAX_FACT 64

typedef struct {
    SlotId s;
    uint32_t age;
    Info in;
} IEnt;

typedef struct {
    SlotId s;
    uint32_t age;
    Cond c;
} CEnt;

typedef struct {
    bool dead;
    Vec(IEnt) ie; /* 칸 번호 순 */
    Vec(CEnt) ce;
    Vec(Fact) facts;
    Atom entry[MAXA]; /* 이 갈래에 들어오며 성립한 비교 */
    uint8_t nentry;
} State;

typedef Vec(DeclId) DeclSet;

typedef struct {
    Arena *arena;
    Ir *ir;
    IrFunc *f;
    uint32_t nslots;
    uint32_t *func_of; /* DeclId → 함수 번호 + 1 */
    uint32_t ndecls;
    DeclSet *sum;  /* 함수마다: 길이를 바꿀 수 있는 필드 */
    bool *sum_all; /* 모르는 호출이 있다: 모든 사실을 버린다 */
    uint64_t *psum; /* 함수마다: 값이나 길이를 바꿀 수 있는 mut 매개변수 (비트 i-1 = 칸 i, 비트 63 = 64번째 이후 전부) */
    bool changed;
    uint32_t tick;
} Bce;

/* ---------- 작은 도구 ---------- */

static int64_t add_lo(int64_t a, int64_t b) {
    if (a == NINF || b == NINF || a == INF || b == INF) return NINF;
    int64_t r;
    if (__builtin_add_overflow(a, b, &r)) return NINF;
    return r;
}

static int64_t add_hi(int64_t a, int64_t b) {
    if (a == INF || b == INF || a == NINF || b == NINF) return INF;
    int64_t r;
    if (__builtin_add_overflow(a, b, &r)) return INF;
    return r;
}

static int64_t neg_b(int64_t a) { /* 경계 부호 바꾸기: 무한은 반대 무한 */
    if (a == INF) return NINF;
    if (a == NINF) return INF;
    return -a;
}

static int64_t mul_b(int64_t a, int64_t c, bool lo) { /* c >= 0 */
    if (c == 0) return 0;
    if (a == INF || a == NINF) return a;
    int64_t r;
    if (__builtin_mul_overflow(a, c, &r)) return lo ? NINF : INF;
    return r;
}

static int64_t min64(int64_t a, int64_t b) { return a < b ? a : b; }
static int64_t max64(int64_t a, int64_t b) { return a > b ? a : b; }

static Info top(void) {
    Info i = {0};
    i.lo = NINF;
    i.hi = INF;
    return i;
}


static void set_add(DeclSet *s, DeclId d, bool *changed) {
    for (size_t i = 0; i < s->len; i++)
        if (s->items[i] == d) return;
    vec_push(s, d);
    if (changed) *changed = true;
}

static bool set_has(const DeclSet *s, DeclId d) {
    for (size_t i = 0; i < s->len; i++)
        if (s->items[i] == d) return true;
    return false;
}

static const TypeInfo *tinfo(Bce *b, TypeId t) { return type_info(b->ir->typed->table, t); }

static bool int_slot(Bce *b, const IrVal *v) {
    return v->kind == V_PLACE && v->place.slot && v->place.nproj == 0 && v->type == T_INT &&
           b->f->slots.items[v->place.slot].type == T_INT;
}

/* 자리의 앞 n단계가 필드만으로 된 길이면 Path로 */
static bool path_of(const IrPlace *p, uint32_t n, Path *out) {
    if (n > MAXF) return false;
    memset(out, 0, sizeof *out);
    out->slot = p->slot;
    out->self_field = p->slot ? 0 : p->self_field;
    for (uint32_t i = 0; i < n; i++) {
        if (p->proj[i].kind != PJ_FIELD) return false;
        out->f[out->n++] = p->proj[i].field;
    }
    return true;
}

static bool path_prefix(const Path *pre, const Path *full) {
    if (pre->slot != full->slot || pre->self_field != full->self_field || pre->n > full->n) return false;
    for (uint32_t i = 0; i < pre->n; i++)
        if (pre->f[i] != full->f[i]) return false;
    return true;
}

static bool path_eq(const Path *a, const Path *b) { return a->n == b->n && path_prefix(a, b); }

/* ---------- 상태 ---------- */

static bool is_top(const Info *i) { return i->lo == NINF && i->hi == INF && !i->rel && !i->haslen; }

static IEnt *ie_find(State *st, SlotId s) {
    size_t lo = 0, hi = st->ie.len;
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (st->ie.items[m].s < s) lo = m + 1;
        else hi = m;
    }
    return lo < st->ie.len && st->ie.items[lo].s == s ? &st->ie.items[lo] : NULL;
}

static Info in_get(State *st, SlotId s) {
    IEnt *e = ie_find(st, s);
    return e ? e->in : top();
}

static void ie_remove(State *st, size_t i) {
    memmove(&st->ie.items[i], &st->ie.items[i + 1], (st->ie.len - i - 1) * sizeof *st->ie.items);
    st->ie.len--;
}

static void in_put(Bce *b, State *st, SlotId s, Info in) {
    IEnt *e = ie_find(st, s);
    if (is_top(&in)) {
        if (e) ie_remove(st, (size_t)(e - st->ie.items));
        return;
    }
    if (e) {
        e->in = in;
        e->age = ++b->tick;
        return;
    }
    if (st->ie.len >= MAX_IENT) { /* 가장 오래된 것을 잊는다 */
        size_t old = 0;
        for (size_t i = 1; i < st->ie.len; i++)
            if (st->ie.items[i].age < st->ie.items[old].age) old = i;
        ie_remove(st, old);
    }
    size_t at = 0;
    while (at < st->ie.len && st->ie.items[at].s < s) at++;
    IEnt n = {s, ++b->tick, in};
    vec_push(&st->ie, n);
    memmove(&st->ie.items[at + 1], &st->ie.items[at], (st->ie.len - 1 - at) * sizeof *st->ie.items);
    st->ie.items[at] = n;
}

static CEnt *ce_find(State *st, SlotId s) {
    for (size_t i = 0; i < st->ce.len; i++)
        if (st->ce.items[i].s == s) return &st->ce.items[i];
    return NULL;
}

static void ce_del(State *st, SlotId s) {
    CEnt *e = ce_find(st, s);
    if (!e) return;
    *e = st->ce.items[--st->ce.len];
}

static Cond *cd_put(Bce *b, State *st, SlotId s) {
    CEnt *e = ce_find(st, s);
    if (!e) {
        if (st->ce.len >= MAX_CENT) {
            size_t old = 0;
            for (size_t i = 1; i < st->ce.len; i++)
                if (st->ce.items[i].age < st->ce.items[old].age) old = i;
            st->ce.items[old] = st->ce.items[--st->ce.len];
        }
        CEnt n = {0};
        n.s = s;
        vec_push(&st->ce, n);
        e = &st->ce.items[st->ce.len - 1];
    }
    e->age = ++b->tick;
    memset(&e->c, 0, sizeof e->c);
    return &e->c;
}

static State st_new(void) {
    State s = {0};
    return s;
}

static State st_copy(const State *o) {
    State s = {0};
    s.dead = o->dead;
    for (size_t i = 0; i < o->ie.len; i++) vec_push(&s.ie, o->ie.items[i]);
    for (size_t i = 0; i < o->ce.len; i++) vec_push(&s.ce, o->ce.items[i]);
    for (size_t i = 0; i < o->facts.len; i++) vec_push(&s.facts, o->facts.items[i]);
    memcpy(s.entry, o->entry, sizeof s.entry);
    s.nentry = o->nentry;
    return s;
}

static void st_free(State *s) {
    vec_free(&s->ie);
    vec_free(&s->ce);
    vec_free(&s->facts);
}

static bool opd_same(const Opd *a, const Opd *b) {
    if (a->kind != b->kind || a->kind == OPD_OTHER) return false;
    return a->kind == OPD_CONST ? a->c == b->c : a->s == b->s;
}

static bool atom_same(const Atom *a, const Atom *b) {
    return a->op == b->op && opd_same(&a->x, &b->x) && opd_same(&a->y, &b->y) && a->ylen == b->ylen &&
           (!a->ylen || path_eq(&a->ya, &b->ya));
}

static void atoms_add(Atom *dst, uint8_t *n, const Atom *src, uint8_t ns) {
    for (uint8_t i = 0; i < ns && *n < MAXA; i++) {
        bool dup = false;
        for (uint8_t j = 0; j < *n; j++) dup = dup || atom_same(&dst[j], &src[i]);
        if (!dup) dst[(*n)++] = src[i];
    }
}

/* 한쪽 갈래: 그 갈래에서 칸이 vac(그 값일 수 없음)이면 다른 갈래의 함의 + 그 갈래 진입 비교 */
/* from에만 있는 길이 사실을 atom으로 (합치면 사라지므로 칸의 값에 묶어 둔다) */
static void facts_as_atoms(Atom *at, uint8_t *an, const State *from, const State *other) {
    for (size_t i = from->facts.len; i-- > 0 && *an < MAXA;) {
        const Fact *f = &from->facts.items[i];
        bool shared = false;
        for (size_t j = 0; j < other->facts.len && !shared; j++) {
            const Fact *g = &other->facts.items[j];
            shared = g->anchor == f->anchor && g->k <= f->k && path_eq(&g->a, &f->a);
        }
        if (shared) continue;
        Atom x = {0};
        x.op = OP_FACT;
        x.ylen = true;
        x.ya = f->a;
        if (f->anchor) {
            x.x.kind = OPD_SLOT;
            x.x.s = f->anchor;
        } else {
            x.x.kind = OPD_CONST;
        }
        x.y.kind = OPD_CONST;
        x.y.c = f->k;
        atoms_add(at, an, &x, 1);
    }
}

static void side_merge(Atom *at, uint8_t *an, bool *avac, const Atom *bt, uint8_t bn, bool bvac, const State *a,
                       const State *o) {
    if (*avac && bvac) return;
    if (*avac) {
        *an = 0;
        atoms_add(at, an, bt, bn);
        atoms_add(at, an, o->entry, o->nentry);
        facts_as_atoms(at, an, o, a);
        *avac = false;
        return;
    }
    if (bvac) {
        atoms_add(at, an, a->entry, a->nentry);
        facts_as_atoms(at, an, a, o);
        return;
    }
    uint8_t w = 0;
    for (uint8_t i = 0; i < *an; i++) {
        bool both = false;
        for (uint8_t j = 0; j < bn; j++) both = both || atom_same(&at[i], &bt[j]);
        if (both) at[w++] = at[i];
    }
    *an = w;
}

/* a에 o를 합친다 (두 길 중 어느 쪽으로 와도 맞는 것만 남긴다) */
static void st_merge(State *a, State *o) {
    if (o->dead) return;
    if (a->dead) {
        st_free(a);
        *a = st_copy(o);
        return;
    }
    size_t w = 0, j = 0;
    for (size_t i = 0; i < a->ie.len; i++) {
        IEnt *xe = &a->ie.items[i];
        while (j < o->ie.len && o->ie.items[j].s < xe->s) j++;
        if (j >= o->ie.len || o->ie.items[j].s != xe->s) continue; /* 다른 쪽은 모른다 */
        Info *x = &xe->in;
        const Info *y = &o->ie.items[j].in;
        x->lo = min64(x->lo, y->lo);
        x->hi = max64(x->hi, y->hi);
        if (x->haslen && !(y->haslen && path_eq(&x->lenof, &y->lenof))) x->haslen = false;
        if (x->rel && y->rel && x->anchor == y->anchor) {
            x->slo = min64(x->slo, y->slo);
            x->shi = max64(x->shi, y->shi);
        } else {
            x->rel = false;
        }
        if (!is_top(x)) a->ie.items[w++] = *xe;
    }
    a->ie.len = w;
    w = 0;
    for (size_t i = 0; i < a->ce.len; i++) {
        CEnt *ce = &a->ce.items[i];
        CEnt *de = ce_find(o, ce->s);
        if (!de) continue;
        side_merge(ce->c.t, &ce->c.nt, &ce->c.tvac, de->c.t, de->c.nt, de->c.tvac, a, o);
        side_merge(ce->c.f, &ce->c.nf, &ce->c.fvac, de->c.f, de->c.nf, de->c.fvac, a, o);
        a->ce.items[w++] = *ce;
    }
    a->ce.len = w;
    w = 0;
    for (size_t i = 0; i < a->facts.len; i++) {
        Fact *f = &a->facts.items[i];
        bool keep = false;
        for (size_t k = 0; k < o->facts.len; k++) {
            const Fact *g = &o->facts.items[k];
            if (g->anchor == f->anchor && path_eq(&g->a, &f->a)) {
                f->k = min64(f->k, g->k);
                keep = true;
                break;
            }
        }
        if (keep) a->facts.items[w++] = *f;
    }
    a->facts.len = w;
}

static void add_fact(State *s, const Path *p, SlotId anchor, int64_t k) {
    if (k == NINF) return;
    for (size_t i = 0; i < s->facts.len; i++) {
        Fact *f = &s->facts.items[i];
        if (f->anchor == anchor && path_eq(&f->a, p)) {
            f->k = max64(f->k, k);
            return;
        }
    }
    if (s->facts.len >= MAX_FACT) { /* 가장 오래된 사실을 잊는다 */
        memmove(&s->facts.items[0], &s->facts.items[1], (s->facts.len - 1) * sizeof *s->facts.items);
        s->facts.len--;
    }
    Fact f = {*p, anchor, k};
    vec_push(&s->facts, f);
}

/* ---------- 죽이기 ---------- */

static bool opd_is(const Opd *o, SlotId s) { return o->kind == OPD_SLOT && o->s == s; }

static bool atom_uses(const Atom *a, SlotId s) {
    return opd_is(&a->x, s) || opd_is(&a->y, s) || (a->ylen && a->ya.slot == s);
}

static void atoms_drop(Atom *at, uint8_t *n, SlotId s) {
    uint8_t w = 0;
    for (uint8_t i = 0; i < *n; i++)
        if (!atom_uses(&at[i], s)) at[w++] = at[i];
    *n = w;
}

/* 칸 s의 값이 바뀌었다. keep_lo: 늘어나기만 하는 칸이라 아래 경계는 남는다 */
static void kill_slot(Bce *b, State *st, SlotId s, bool keep_lo) {
    Info n = top();
    if (keep_lo) n.lo = in_get(st, s).lo;
    in_put(b, st, s, n);
    ce_del(st, s);
    size_t w = 0;
    for (size_t i = 0; i < st->ie.len; i++) {
        Info *x = &st->ie.items[i].in;
        if (x->rel && x->anchor == s) x->rel = false;
        if (x->haslen && x->lenof.slot == s) x->haslen = false;
        if (!is_top(x)) st->ie.items[w++] = st->ie.items[i];
    }
    st->ie.len = w;
    for (size_t i = 0; i < st->ce.len; i++) {
        atoms_drop(st->ce.items[i].c.t, &st->ce.items[i].c.nt, s);
        atoms_drop(st->ce.items[i].c.f, &st->ce.items[i].c.nf, s);
    }
    atoms_drop(st->entry, &st->nentry, s);
    w = 0;
    for (size_t i = 0; i < st->facts.len; i++) {
        Fact *f = &st->facts.items[i];
        if (f->anchor == s || f->a.slot == s) continue;
        st->facts.items[w++] = *f;
    }
    st->facts.len = w;
}

/* 배열 길이가 바뀔 수 있는 길: PK_PATH는 p 아래 전부, PK_FIELDS는 set의 필드를 지나는 길, PK_ALL은 전부 */
enum { PK_PATH, PK_FIELDS, PK_ALL };

typedef struct {
    int kind;
    const Path *p;
    const DeclSet *set;
} PathKill;

static bool path_hit(const PathKill *k, const Path *a) {
    if (k->kind == PK_ALL) return true;
    if (k->kind == PK_PATH) return path_prefix(k->p, a);
    if (a->self_field && set_has(k->set, a->self_field)) return true;
    for (uint32_t j = 0; j < a->n; j++)
        if (set_has(k->set, a->f[j])) return true;
    return false;
}

static void atoms_drop_path(Atom *at, uint8_t *n, const PathKill *k) {
    uint8_t w = 0;
    for (uint8_t i = 0; i < *n; i++)
        if (!(at[i].ylen && path_hit(k, &at[i].ya))) at[w++] = at[i];
    *n = w;
}

static void kill_paths(State *st, const PathKill *k) {
    if (k->kind == PK_FIELDS && !k->set->len) return;
    size_t w = 0;
    for (size_t i = 0; i < st->facts.len; i++) {
        Fact *f = &st->facts.items[i];
        if (path_hit(k, &f->a)) continue;
        st->facts.items[w++] = *f;
    }
    st->facts.len = w;
    w = 0;
    for (size_t i = 0; i < st->ie.len; i++) {
        Info *x = &st->ie.items[i].in;
        if (x->haslen && path_hit(k, &x->lenof)) x->haslen = false;
        if (!is_top(x)) st->ie.items[w++] = st->ie.items[i];
    }
    st->ie.len = w;
    for (size_t i = 0; i < st->ce.len; i++) {
        atoms_drop_path(st->ce.items[i].c.t, &st->ce.items[i].c.nt, k);
        atoms_drop_path(st->ce.items[i].c.f, &st->ce.items[i].c.nf, k);
    }
    atoms_drop_path(st->entry, &st->nentry, k);
}

static void kill_path(State *st, const Path *p) {
    PathKill k = {PK_PATH, p, NULL};
    kill_paths(st, &k);
}

static void kill_fields(State *st, const DeclSet *set) {
    PathKill k = {PK_FIELDS, NULL, set};
    kill_paths(st, &k);
}

static void kill_all(State *st) {
    PathKill k = {PK_ALL, NULL, NULL};
    kill_paths(st, &k);
}

/* 자리 p 전체가 바뀌었다 (대입, 이동, mut 인자) */
static void kill_place(Bce *b, State *st, const IrPlace *p) {
    if (p->slot && p->nproj == 0) {
        kill_slot(b, st, p->slot, false);
        return;
    }
    Path path;
    if (path_of(p, p->nproj, &path)) kill_path(st, &path);
    /* 인덱스를 거친 자리(xs[i] = ...)는 xs의 길이를 바꾸지 않고, 그 안의 배열은 사실로 적지 않는다 */
}

/* ---------- 함수 요약 ---------- */

static IrFunc *find_func(Bce *b, DeclId d, uint32_t *idx) {
    if (d >= b->ndecls || !b->func_of[d]) return NULL;
    if (idx) *idx = b->func_of[d] - 1;
    return &b->ir->funcs.items[b->func_of[d] - 1];
}

static void mark_type(Bce *b, TypeId t, DeclSet *s, bool *changed, int depth) {
    if (depth > 16) return;
    const TypeInfo *ti = tinfo(b, t);
    if (ti->kind == TY_ARRAY) {
        mark_type(b, ti->elem, s, changed, depth + 1);
        return;
    }
    if (ti->kind != TY_STRUCT) return;
    uint32_t n;
    const DeclId *m = resolved_members(b->ir->res, ti->decl, &n);
    for (uint32_t i = 0; i < n; i++) {
        if (resolved_get(b->ir->res, m[i])->kind != D_FIELD) continue;
        bool before = set_has(s, m[i]);
        set_add(s, m[i], changed);
        if (!before) mark_type(b, typed_decl(b->ir->typed, m[i]), s, changed, depth + 1);
    }
}

/* 자리 p의 배열 길이(또는 p 안의 배열들)가 바뀔 수 있다 */
static void mark_place(Bce *b, const IrPlace *p, DeclSet *s, bool *changed) {
    if (!p->slot) set_add(s, p->self_field, changed);
    for (uint32_t i = 0; i < p->nproj; i++)
        if (p->proj[i].kind == PJ_FIELD) set_add(s, p->proj[i].field, changed);
    if (tinfo(b, p->type)->kind == TY_STRUCT) mark_type(b, p->type, s, changed, 0);
}

static bool type_has_arrays(Bce *b, TypeId t) {
    TypeKind k = tinfo(b, t)->kind;
    return k == TY_ARRAY || k == TY_STRUCT;
}

static bool method_keeps_len(const char *m) {
    static const char *keep[] = {"Len", "ByteLen", "ByteAt", "Contains", "IndexOf", "Sort", "Reverse"};
    for (size_t i = 0; i < sizeof keep / sizeof *keep; i++)
        if (strcmp(m, keep[i]) == 0) return true;
    return false;
}

static void summarize_block(Bce *b, uint32_t fi, const IrBlock *blk);

static uint64_t pbit(uint32_t i) { /* 매개변수 i번째(0부터) */
    return i < 63 ? (uint64_t)1 << i : (uint64_t)1 << 63;
}

/* 자리 p가 mut 매개변수에서 시작하고 인덱스를 거치지 않으면: 그 매개변수가 바뀔 수 있다 */
static void mark_param(Bce *b, uint32_t fi, const IrPlace *p) {
    if (!p->slot || p->slot > b->f->nparams || b->f->slots.items[p->slot].kind != SK_MUT_PARAM) return;
    for (uint32_t i = 0; i < p->nproj; i++)
        if (p->proj[i].kind == PJ_INDEX) return; /* 원소 쓰기: 부른 쪽이 적어 둔 길이 사실과 무관하다 */
    uint64_t bit = pbit(p->slot - 1);
    if (!(b->psum[fi] & bit)) {
        b->psum[fi] |= bit;
        b->changed = true;
    }
}

/* 사용자 함수 호출의 i번째 mut 인자가 바뀔 수 있는가 */
static bool arg_may_change(Bce *b, const IrInst *in, uint32_t i) {
    if (in->method || in->builtin != BI_NONE || !in->callee) return true;
    uint32_t ci;
    if (!find_func(b, in->callee, &ci) || b->sum_all[ci]) return true;
    return (b->psum[ci] & pbit(i)) != 0;
}

static void summarize_inst(Bce *b, uint32_t fi, const IrInst *in) {
    DeclSet *s = &b->sum[fi];
    bool *ch = &b->changed;
    if (in->has_dst && in->op != IR_FREE) {
        mark_param(b, fi, &in->dst);
        if (type_has_arrays(b, in->dst.type)) mark_place(b, &in->dst, s, ch);
    }
    if (in->op == IR_MOVE && in->a.kind == V_PLACE) {
        mark_param(b, fi, &in->a.place);
        mark_place(b, &in->a.place, s, ch);
    }
    if (in->op == IR_CALL) {
        for (uint32_t i = 0; i < in->nargs; i++)
            if ((in->args[i].move || (in->args[i].ref && arg_may_change(b, in, i))) && in->args[i].val.kind == V_PLACE) {
                mark_param(b, fi, &in->args[i].val.place);
                mark_place(b, &in->args[i].val.place, s, ch);
            }
        if (in->has_recv) mark_param(b, fi, &in->recv); /* 받는 쪽의 필드는 필드 요약이 다룬다. 내장 메서드는 아래에서 */
        if (in->method) {
            if (!method_keeps_len(sym_str(b->ir->in, in->method)) && in->has_recv) mark_place(b, &in->recv, s, ch);
        } else if (in->builtin == BI_NONE && in->callee) { /* 사용자 함수·메서드 */
            uint32_t ci;
            if (find_func(b, in->callee, &ci)) {
                for (size_t i = 0; i < b->sum[ci].len; i++) set_add(s, b->sum[ci].items[i], ch);
                if (b->sum_all[ci] && !b->sum_all[fi]) {
                    b->sum_all[fi] = true;
                    *ch = true;
                }
            } else if (!b->sum_all[fi]) {
                b->sum_all[fi] = true;
                *ch = true;
            }
        }
    }
    if (in->body) summarize_block(b, fi, in->body);
    if (in->alt) summarize_block(b, fi, in->alt);
    for (uint32_t i = 0; i < in->ncases; i++) summarize_block(b, fi, in->cases[i].body);
}

static void summarize_block(Bce *b, uint32_t fi, const IrBlock *blk) {
    for (size_t i = 0; i < blk->len; i++) summarize_inst(b, fi, &blk->items[i]);
}

/* ---------- 값 ---------- */

static Opd opd_of(Bce *b, const IrVal *v) {
    Opd o = {0};
    if (v->kind == V_INT && v->type == T_INT) {
        o.kind = OPD_CONST;
        o.c = (int64_t)v->bits;
    } else if (int_slot(b, v)) {
        o.kind = OPD_SLOT;
        o.s = v->place.slot;
    }
    return o;
}

static Info opd_info(State *st, const Opd *o) {
    if (o->kind == OPD_CONST) {
        Info i = top();
        i.lo = i.hi = o->c;
        i.rel = true;
        i.anchor = 0;
        i.slo = i.shi = o->c;
        return i;
    }
    if (o->kind == OPD_SLOT) {
        Info i = in_get(st, o->s);
        if (!i.rel) {
            i.rel = true;
            i.anchor = o->s;
            i.slo = i.shi = 0;
        }
        return i;
    }
    return top();
}

static Info val_info(Bce *b, State *st, const IrVal *v) {
    Opd o = opd_of(b, v);
    return opd_info(st, &o);
}

static Info bin_info(Bce *b, State *st, const IrInst *in) {
    if (in->dst.type != T_INT) return top();
    Info x = val_info(b, st, &in->a), y = val_info(b, st, &in->b), r = top();
    switch (in->binop) {
    case 0: /* loop range의 넘침 없는 + 1 */
    case TK_PLUS: {
        r.lo = add_lo(x.lo, y.lo);
        r.hi = add_hi(x.hi, y.hi);
        bool yb = y.lo != NINF || y.hi != INF, xb = x.lo != NINF || x.hi != INF;
        if (x.rel && x.anchor && yb) {
            r.rel = true;
            r.anchor = x.anchor;
            r.slo = add_lo(x.slo, y.lo);
            r.shi = add_hi(x.shi, y.hi);
        } else if (y.rel && y.anchor && xb) {
            r.rel = true;
            r.anchor = y.anchor;
            r.slo = add_lo(y.slo, x.lo);
            r.shi = add_hi(y.shi, x.hi);
        }
        break;
    }
    case TK_MINUS:
        r.lo = add_lo(x.lo, neg_b(y.hi));
        r.hi = add_hi(x.hi, neg_b(y.lo));
        if (x.rel && y.rel && x.anchor == y.anchor) { /* (a + p) - (a + q) */
            r.lo = max64(r.lo, add_lo(x.slo, neg_b(y.shi)));
            r.hi = min64(r.hi, add_hi(x.shi, neg_b(y.slo)));
        }
        if (x.rel && x.anchor) {
            r.rel = true;
            r.anchor = x.anchor;
            r.slo = add_lo(x.slo, neg_b(y.hi));
            r.shi = add_hi(x.shi, neg_b(y.lo));
        }
        break;
    case TK_STAR:
        if (y.lo == y.hi && y.lo != NINF && y.lo >= 0) {
            r.lo = mul_b(x.lo, y.lo, true);
            r.hi = mul_b(x.hi, y.lo, false);
        } else if (x.lo == x.hi && x.lo != NINF && x.lo >= 0) {
            r.lo = mul_b(y.lo, x.lo, true);
            r.hi = mul_b(y.hi, x.lo, false);
        } else if (x.lo >= 0 && y.lo >= 0) { /* 둘 다 0 이상: 아래 경계끼리 곱이 아래 경계 */
            r.lo = mul_b(x.lo, y.lo, true);
            if (r.lo == NINF) r.lo = 0;
            r.hi = x.hi == INF || y.hi == INF ? INF : mul_b(x.hi, y.hi, false);
        }
        break;
    default: break;
    }
    if (r.rel && (r.slo == NINF && r.shi == INF)) r.rel = false;
    return r;
}

static bool is_cmp(int op) {
    return op == TK_LT || op == TK_LTEQ || op == TK_GT || op == TK_GTEQ || op == TK_EQEQ || op == TK_NOTEQ;
}

static int negate(int op) {
    switch (op) {
    case TK_LT: return TK_GTEQ;
    case TK_LTEQ: return TK_GT;
    case TK_GT: return TK_LTEQ;
    case TK_GTEQ: return TK_LT;
    case TK_EQEQ: return TK_NOTEQ;
    default: return TK_EQEQ;
    }
}

/* x <= y + d */
static void refine_upper(Bce *b, State *st, const Opd *x, const Opd *y, int64_t d) {
    if (x->kind != OPD_SLOT) return;
    Info yi = opd_info(st, y);
    Info xi = in_get(st, x->s);
    xi.hi = min64(xi.hi, add_hi(yi.hi, d));
    if (yi.rel && yi.anchor && yi.anchor != x->s) {
        int64_t h = add_hi(yi.shi, d);
        if (xi.rel && xi.anchor == yi.anchor) xi.shi = min64(xi.shi, h);
        else if (!xi.rel) {
            xi.rel = true;
            xi.anchor = yi.anchor;
            xi.slo = NINF;
            xi.shi = h;
        }
    }
    in_put(b, st, x->s, xi);
}

/* x >= y + d */
static void refine_lower(Bce *b, State *st, const Opd *x, const Opd *y, int64_t d) {
    if (x->kind != OPD_SLOT) return;
    Info yi = opd_info(st, y);
    Info xi = in_get(st, x->s);
    xi.lo = max64(xi.lo, add_lo(yi.lo, d));
    in_put(b, st, x->s, xi);
}

static int mirror(int op) {
    switch (op) {
    case TK_LT: return TK_GT;
    case TK_LTEQ: return TK_GTEQ;
    case TK_GT: return TK_LT;
    case TK_GTEQ: return TK_LTEQ;
    default: return op;
    }
}

static void refine(Bce *b, State *st, int op, const Opd *x, const Opd *y) {
    switch (op) {
    case TK_LT: refine_upper(b, st, x, y, -1); refine_lower(b, st, y, x, 1); break;
    case TK_LTEQ: refine_upper(b, st, x, y, 0); refine_lower(b, st, y, x, 0); break;
    case TK_GT: refine(b, st, TK_LT, y, x); break;
    case TK_GTEQ: refine(b, st, TK_LTEQ, y, x); break;
    case TK_EQEQ: refine(b, st, TK_LTEQ, x, y); refine(b, st, TK_LTEQ, y, x); break;
    default: break;
    }
}

/* x < ya.Len() + d 꼴이 참이면: ya.Len() > x - d */
static void learn_len(State *st, const Path *a, const Opd *x, int64_t d) {
    if (x->kind == OPD_SLOT) add_fact(st, a, x->s, d);
    Info i = opd_info(st, x);
    if (i.rel) add_fact(st, a, i.anchor, add_lo(i.slo, d));
    if (i.lo != NINF) add_fact(st, a, 0, add_lo(i.lo, d));
}

static void apply_atom(Bce *b, State *st, const Atom *at) {
    if (at->op == OP_FACT) {
        add_fact(st, &at->ya, at->x.kind == OPD_SLOT ? at->x.s : 0, at->y.c);
        return;
    }
    refine(b, st, at->op, &at->x, &at->y);
    if (!at->ylen) return;
    if (at->op == TK_LT) learn_len(st, &at->ya, &at->x, 0);
    else if (at->op == TK_LTEQ || at->op == TK_EQEQ) learn_len(st, &at->ya, &at->x, -1);
}

/* ---------- 인덱싱 ---------- */

static bool idx_simple(Bce *b, const IrVal *v) {
    return (v->kind == V_INT && v->type == T_INT) || int_slot(b, v);
}

static bool fact_covers(State *st, const Path *p, SlotId anchor, int64_t hi) {
    if (hi == INF) return false;
    for (size_t i = 0; i < st->facts.len; i++) {
        const Fact *f = &st->facts.items[i];
        if (!path_eq(&f->a, p)) continue;
        if (f->anchor == anchor && hi <= f->k) return true;
        /* 상수 인덱스: Len() > a + k 이고 a >= lo 이면 Len() > lo + k */
        if (anchor == 0 && f->anchor && hi <= add_lo(in_get(st, f->anchor).lo, f->k)) return true;
    }
    return false;
}

static bool prove(Bce *b, State *st, const Path *p, const IrVal *idx) {
    Info i = val_info(b, st, idx);
    bool lo_ok = i.lo >= 0;
    if (!lo_ok && i.rel) {
        int64_t alo = i.anchor ? in_get(st, i.anchor).lo : 0;
        lo_ok = add_lo(alo, i.slo) >= 0;
    }
    if (!lo_ok) return false;
    if (i.rel && fact_covers(st, p, i.anchor, i.shi)) return true;
    if (int_slot(b, idx) && fact_covers(st, p, idx->place.slot, 0)) return true;
    return fact_covers(st, p, 0, i.hi);
}

static void raise_lo(Bce *b, State *st, SlotId s, int64_t lo) {
    Info x = in_get(st, s);
    if (lo <= x.lo) return;
    x.lo = lo;
    in_put(b, st, s, x);
}

static void learn(Bce *b, State *st, const Path *p, const IrVal *idx) {
    Info i = val_info(b, st, idx);
    if (int_slot(b, idx)) {
        SlotId s = idx->place.slot;
        add_fact(st, p, s, 0);
        raise_lo(b, st, s, 0);
    }
    if (i.rel) {
        add_fact(st, p, i.anchor, i.slo);
        if (i.anchor && i.shi != INF) raise_lo(b, st, i.anchor, neg_b(i.shi));
    }
    if (i.lo != NINF) add_fact(st, p, 0, i.lo);
}

typedef struct {
    IrPlace *place;
    uint32_t j;
    bool elide;
} Site;

typedef Vec(Site) Sites;

static void collect(Bce *b, State *st, IrPlace *p, Sites *out) {
    for (uint32_t j = 0; j < p->nproj; j++) {
        if (p->proj[j].kind != PJ_INDEX) continue;
        Path path;
        const IrVal *idx = p->proj[j].index;
        if (!path_of(p, j, &path) || !idx_simple(b, idx)) continue;
        Site s = {p, j, prove(b, st, &path, idx)};
        vec_push(out, s);
    }
}

static void val_sites(Bce *b, State *st, IrVal *v, Sites *out) {
    if (v->kind == V_PLACE) collect(b, st, &v->place, out);
}

static void apply_sites(Bce *b, State *st, Sites *ss) {
    for (size_t i = 0; i < ss->len; i++) {
        Site *s = &ss->items[i];
        Path path;
        path_of(s->place, s->j, &path);
        if (s->elide) {
            IrProj *ps = arena_alloc(b->arena, s->place->nproj * sizeof *ps);
            memcpy(ps, s->place->proj, s->place->nproj * sizeof *ps);
            ps[s->j].unchecked = true;
            s->place->proj = ps;
        }
    }
    for (size_t i = 0; i < ss->len; i++) {
        Site *s = &ss->items[i];
        Path path;
        path_of(s->place, s->j, &path);
        learn(b, st, &path, s->place->proj[s->j].index);
    }
}

/* ---------- 흐름 ---------- */

static void run_block(Bce *b, State *st, IrBlock *blk);

typedef struct {
    uint8_t *slot; /* 0 없음, 1 늘어나기만, 2 아무 값 */
    Vec(SlotId) list; /* slot이 0이 아닌 칸 */
    Vec(SlotId) steps; /* 늘어나기만 하는 칸 s와 더하는 칸 t의 쌍 (s, t, s, t, ...): t가 반복 안에서 바뀌지 않고 0 이상이어야 한다 */
    Vec(Path) paths;
    DeclSet fields;
    bool all;
} Kills;

static void kills_slot(Kills *k, SlotId s, bool inc) {
    if (k->slot[s] == 0) vec_push(&k->list, s);
    if (inc) {
        if (k->slot[s] == 0) k->slot[s] = 1;
    } else {
        k->slot[s] = 2;
    }
}

static void kills_place(Bce *b, Kills *k, const IrPlace *p) {
    (void)b;
    if (p->slot && p->nproj == 0) {
        kills_slot(k, p->slot, false);
        return;
    }
    Path path;
    if (path_of(p, p->nproj, &path)) vec_push(&k->paths, path);
}

static void kills_block(Bce *b, Kills *k, const IrBlock *blk);

static void kills_inst(Bce *b, Kills *k, const IrInst *in) {
    if (in->has_dst) {
        bool inc = in->op == IR_BIN && (in->binop == TK_PLUS || in->binop == 0) && in->dst.slot && in->dst.nproj == 0 &&
                   in->a.kind == V_PLACE && in->a.place.slot == in->dst.slot && in->a.place.nproj == 0 &&
                   in->b.kind == V_INT && in->b.type == T_INT && (int64_t)in->b.bits > 0;
        if (inc) kills_slot(k, in->dst.slot, true);
        else kills_place(b, k, &in->dst);
    }
    if (in->op == IR_MOVE && in->a.kind == V_PLACE) kills_place(b, k, &in->a.place);
    if (in->op == IR_CALL) {
        for (uint32_t i = 0; i < in->nargs; i++)
            if ((in->args[i].move || (in->args[i].ref && arg_may_change(b, in, i))) && in->args[i].val.kind == V_PLACE)
                kills_place(b, k, &in->args[i].val.place);
        if (in->method) {
            if (!method_keeps_len(sym_str(b->ir->in, in->method)) && in->has_recv) kills_place(b, k, &in->recv);
        } else if (in->builtin == BI_NONE && in->callee) { /* 사용자 함수·메서드 */
            uint32_t ci;
            if (find_func(b, in->callee, &ci)) {
                for (size_t i = 0; i < b->sum[ci].len; i++) set_add(&k->fields, b->sum[ci].items[i], NULL);
                if (b->sum_all[ci]) k->all = true;
            } else {
                k->all = true;
            }
        }
        if (in->err) kills_slot(k, in->err, false);
    }
    for (uint32_t i = 0; i < in->nfrees; i++) kills_slot(k, in->frees[i], false);
    if (in->body) kills_block(b, k, in->body);
    if (in->alt) kills_block(b, k, in->alt);
    for (uint32_t i = 0; i < in->ncases; i++) kills_block(b, k, in->cases[i].body);
}

/* s = s + c 가 넘침 검사 때문에 t = s + c; s = t 두 명령으로 펴진 꼴. 더하는 값이 칸이면 *step에 */
static bool inc_pair(Bce *b, const IrInst *def, const IrInst *set, SlotId *step) {
    if (set->op != IR_SET || !set->has_dst || !set->dst.slot || set->dst.nproj || set->dst.type != T_INT) return false;
    if (set->a.kind != V_PLACE || !set->a.place.slot || set->a.place.nproj) return false;
    if (def->op != IR_BIN || def->binop != TK_PLUS || !def->has_dst || def->dst.slot != set->a.place.slot ||
        def->dst.nproj)
        return false;
    SlotId s = set->dst.slot;
    const IrVal *x = &def->a, *y = &def->b;
    if (!(x->kind == V_PLACE && x->place.slot == s && x->place.nproj == 0)) {
        const IrVal *t = x;
        x = y;
        y = t;
    }
    if (!(x->kind == V_PLACE && x->place.slot == s && x->place.nproj == 0)) return false;
    if (y->kind == V_INT && y->type == T_INT && (int64_t)y->bits > 0) {
        *step = 0;
        return true;
    }
    if (int_slot(b, y) && y->place.slot != s) {
        *step = y->place.slot;
        return true;
    }
    return false;
}

static void kills_block(Bce *b, Kills *k, const IrBlock *blk) {
    for (size_t i = 0; i < blk->len; i++) {
        SlotId step;
        if (i > 0 && inc_pair(b, &blk->items[i - 1], &blk->items[i], &step)) {
            SlotId s = blk->items[i].dst.slot;
            kills_slot(k, s, true);
            if (step) {
                vec_push(&k->steps, s);
                vec_push(&k->steps, step);
            }
            continue;
        }
        kills_inst(b, k, &blk->items[i]);
    }
}

static void call_effects(Bce *b, State *st, const IrInst *in) {
    for (uint32_t i = 0; i < in->nargs; i++)
        if ((in->args[i].move || (in->args[i].ref && arg_may_change(b, in, i))) && in->args[i].val.kind == V_PLACE)
            kill_place(b, st, &in->args[i].val.place);
    if (in->method) {
        if (!method_keeps_len(sym_str(b->ir->in, in->method)) && in->has_recv) kill_place(b, st, &in->recv);
    } else if (in->builtin == BI_NONE && in->callee) { /* 사용자 함수·메서드 */
        uint32_t ci;
        if (find_func(b, in->callee, &ci) && !b->sum_all[ci]) kill_fields(st, &b->sum[ci]);
        else kill_all(st);
    }
    if (in->err) kill_slot(b, st, in->err, false);
}

static void cond_copy(Bce *b, State *st, SlotId dst, const Cond *src) {
    Cond c = *src; /* cd_put이 배열을 옮길 수 있으므로 먼저 복사한다 */
    *cd_put(b, st, dst) = c;
}

static void run_inst(Bce *b, State *st, IrInst *in) {
    if (st->dead) return;
    /* 1. 이 명령의 인덱싱: 명령 전 상태로 판단 */
    Sites ss = {0};
    val_sites(b, st, &in->a, &ss);
    val_sites(b, st, &in->b, &ss);
    for (uint32_t i = 0; i < in->nargs; i++) val_sites(b, st, &in->args[i].val, &ss);
    if (in->has_recv) collect(b, st, &in->recv, &ss);
    if (in->has_dst && in->op != IR_FREE) collect(b, st, &in->dst, &ss);
    apply_sites(b, st, &ss);
    vec_free(&ss);

    bool dst_slot = in->has_dst && in->dst.slot && in->dst.nproj == 0;
    SlotId a_slot = in->a.kind == V_PLACE && in->a.place.slot && in->a.place.nproj == 0 ? in->a.place.slot : 0;

    /* 2. 값과 사실의 변화 */
    switch (in->op) {
    case IR_SET:
    case IR_COPY: {
        Info n = (in->dst.type == T_INT) ? val_info(b, st, &in->a) : top();
        CEnt *src = a_slot && a_slot != in->dst.slot ? ce_find(st, a_slot) : NULL;
        Cond sc;
        bool has_sc = src != NULL;
        if (src) sc = src->c;
        kill_place(b, st, &in->dst);
        if (dst_slot && in->dst.type == T_INT) {
            if (n.rel && n.anchor == in->dst.slot) n.rel = false;
            in_put(b, st, in->dst.slot, n);
        }
        if (dst_slot && in->dst.type == T_BOOL && in->op == IR_SET) {
            if (has_sc) {
                cond_copy(b, st, in->dst.slot, &sc);
            } else if (in->a.kind == V_BOOL) {
                Cond *c = cd_put(b, st, in->dst.slot);
                if (in->a.bits) c->fvac = true;
                else c->tvac = true;
            }
        }
        break;
    }
    case IR_MOVE:
        if (in->a.kind == V_PLACE) kill_place(b, st, &in->a.place);
        kill_place(b, st, &in->dst);
        break;
    case IR_BIN: {
        Info n = bin_info(b, st, in);
        bool cmp = is_cmp(in->binop) && in->a.type == T_INT && in->b.type == T_INT;
        Atom at = {0};
        if (cmp) {
            at.op = in->binop;
            at.x = opd_of(b, &in->a);
            at.y = opd_of(b, &in->b);
            Info ai = at.x.kind == OPD_SLOT ? in_get(st, at.x.s) : top();
            Info bi = at.y.kind == OPD_SLOT ? in_get(st, at.y.s) : top();
            if (ai.haslen && !bi.haslen) { /* xs.Len() > i  →  i < xs.Len() */
                Opd t = at.x;
                at.x = at.y;
                at.y = t;
                at.op = mirror(at.op);
                bi = ai;
            }
            if (bi.haslen) {
                at.ylen = true;
                at.ya = bi.lenof;
            }
        }
        kill_place(b, st, &in->dst);
        if (dst_slot) {
            if (in->dst.type == T_INT) {
                if (n.rel && n.anchor == in->dst.slot) n.rel = false;
                in_put(b, st, in->dst.slot, n);
            } else if (cmp && in->dst.type == T_BOOL && !opd_is(&at.x, in->dst.slot) && !opd_is(&at.y, in->dst.slot)) {
                Cond *c = cd_put(b, st, in->dst.slot);
                c->nt = c->nf = 1;
                c->t[0] = at;
                c->f[0] = at;
                c->f[0].op = negate(at.op);
            }
        }
        break;
    }
    case IR_NOT: {
        CEnt *src = a_slot ? ce_find(st, a_slot) : NULL;
        Cond n = {0};
        bool has = src != NULL && a_slot != in->dst.slot;
        if (has) {
            const Cond *c = &src->c;
            n.tvac = c->fvac;
            n.fvac = c->tvac;
            n.nt = c->nf;
            n.nf = c->nt;
            memcpy(n.t, c->f, sizeof n.t);
            memcpy(n.f, c->t, sizeof n.f);
        }
        kill_place(b, st, &in->dst);
        if (has && dst_slot) cond_copy(b, st, in->dst.slot, &n);
        break;
    }
    case IR_NEG:
    case IR_STRUCT:
    case IR_ARRAY:
    case IR_FREE:
        kill_place(b, st, &in->dst);
        break;
    case IR_CALL: {
        call_effects(b, st, in);
        if (in->has_dst) kill_place(b, st, &in->dst);
        if (in->method && in->has_recv) {
            const char *m = sym_str(b->ir->in, in->method);
            Path p;
            bool arr = tinfo(b, in->recv.type)->kind == TY_ARRAY && path_of(&in->recv, in->recv.nproj, &p);
            if (arr && strcmp(m, "Len") == 0 && dst_slot && in->dst.type == T_INT) {
                Info n = top();
                n.lo = 0;
                n.haslen = true;
                n.lenof = p;
                in_put(b, st, in->dst.slot, n);
                add_fact(st, &p, in->dst.slot, -1);
            } else if (arr && strcmp(m, "Resize") == 0 && in->nargs >= 1) {
                Info n = val_info(b, st, &in->args[0].val);
                if (n.rel) add_fact(st, &p, n.anchor, add_lo(n.slo, -1));
            }
        }
        if (in->body || in->alt) {
            State ok = st_copy(st), bad = st_copy(st);
            if (in->body) run_block(b, &ok, in->body);
            if (in->alt) run_block(b, &bad, in->alt);
            st_free(st);
            *st = ok;
            st_merge(st, &bad);
            st_free(&bad);
        }
        break;
    }
    case IR_IF: {
        State t = st_copy(st), f = st_copy(st);
        Atom entry[MAXA];
        uint8_t nentry = st->nentry;
        memcpy(entry, st->entry, sizeof entry);
        CEnt *ce = a_slot ? ce_find(st, a_slot) : NULL;
        if (a_slot && tinfo(b, in->a.type)->kind == TY_BOOL) { /* 함의를 모르는 bool 칸도 갈래 안에서는 참·거짓이 정해진다 */
            Cond c = {0};
            if (ce) c = ce->c;
            if (c.tvac) t.dead = true;
            if (c.fvac) f.dead = true;
            for (uint8_t i = 0; i < c.nt; i++) apply_atom(b, &t, &c.t[i]);
            for (uint8_t i = 0; i < c.nf; i++) apply_atom(b, &f, &c.f[i]);
            atoms_add(t.entry, &t.nentry, c.t, c.nt);
            atoms_add(f.entry, &f.nentry, c.f, c.nf);
            Cond ct = c, cf = c;
            ct.fvac = true; /* 이 갈래에서 a는 참 */
            ct.nf = 0;
            cf.tvac = true;
            cf.nt = 0;
            cond_copy(b, &t, a_slot, &ct);
            cond_copy(b, &f, a_slot, &cf);
        }
        run_block(b, &t, in->body);
        if (in->alt) run_block(b, &f, in->alt);
        /* 바깥 진입 비교로 돌아간다. 다만 어느 갈래에서든 지워진 것(길이를 바꾼 배열 등)은 되살리지 않는다 */
        uint8_t nkeep = 0;
        for (uint8_t i = 0; i < nentry; i++) {
            bool in_t = t.dead, in_f = f.dead;
            for (uint8_t j = 0; j < t.nentry && !in_t; j++) in_t = atom_same(&t.entry[j], &entry[i]);
            for (uint8_t j = 0; j < f.nentry && !in_f; j++) in_f = atom_same(&f.entry[j], &entry[i]);
            if (in_t && in_f) entry[nkeep++] = entry[i];
        }
        st_free(st);
        *st = t;
        st_merge(st, &f);
        st_free(&f);
        memcpy(st->entry, entry, sizeof entry);
        st->nentry = nkeep;
        break;
    }
    case IR_SWITCH: {
        State acc = st_copy(st);
        acc.dead = true;
        bool has_default = false;
        for (uint32_t i = 0; i < in->ncases; i++) {
            State c = st_copy(st);
            run_block(b, &c, in->cases[i].body);
            st_merge(&acc, &c);
            st_free(&c);
            if (in->cases[i].is_default) has_default = true;
        }
        if (!has_default) st_merge(&acc, st);
        st_free(st);
        *st = acc;
        break;
    }
    case IR_LOOP: {
        Kills k = {0};
        k.slot = bbn_calloc(b->nslots, 1);
        kills_inst(b, &k, in);
        for (size_t i = 0; i + 1 < k.steps.len; i += 2) { /* 더하는 칸이 반복 안에서 바뀌거나 음수일 수 있으면 증가로 보지 않는다 */
            SlotId s = k.steps.items[i], t = k.steps.items[i + 1];
            if (k.slot[t] || in_get(st, t).lo < 0) k.slot[s] = 2;
        }
        for (size_t i = 0; i < k.list.len; i++) {
            SlotId s = k.list.items[i];
            kill_slot(b, st, s, k.slot[s] == 1);
        }
        for (size_t i = 0; i < k.paths.len; i++) kill_path(st, &k.paths.items[i]);
        kill_fields(st, &k.fields);
        if (k.all) kill_all(st);
        free(k.slot);
        vec_free(&k.list);
        vec_free(&k.steps);
        vec_free(&k.paths);
        vec_free(&k.fields);
        /* 남은 것은 반복 어디서나 참이다 */
        State body = st_copy(st), next = st_copy(st);
        run_block(b, &body, in->body);
        if (in->alt) run_block(b, &next, in->alt);
        st_free(&body);
        st_free(&next);
        break;
    }
    case IR_BREAK:
    case IR_CONTINUE:
    case IR_RETURN:
    case IR_FAIL:
        st->dead = true;
        break;
    }
}

static void run_block(Bce *b, State *st, IrBlock *blk) {
    for (size_t i = 0; i < blk->len; i++) run_inst(b, st, &blk->items[i]);
}

void ir_elide_bounds(Arena *arena, Ir *ir, BceLevel level) {
    if (level == BCE_OFF) return;
    Bce b = {0};
    b.arena = arena;
    b.ir = ir;
    size_t nf = ir->funcs.len;
    b.ndecls = ir->res->decl_count + 1;
    b.func_of = bbn_calloc(b.ndecls, sizeof *b.func_of);
    for (size_t i = 0; i < nf; i++)
        if (ir->funcs.items[i].decl < b.ndecls) b.func_of[ir->funcs.items[i].decl] = (uint32_t)i + 1;
    b.sum = bbn_calloc(nf ? nf : 1, sizeof *b.sum);
    b.sum_all = bbn_calloc(nf ? nf : 1, sizeof *b.sum_all);
    b.psum = bbn_calloc(nf ? nf : 1, sizeof *b.psum);
    if (level == BCE_LOCAL) /* 요약 없이: 모든 사용자 함수를 '무엇이든 바꿀 수 있다'로 본다 */
        for (size_t i = 0; i < nf; i++) b.sum_all[i] = true;
    else {
        do {
            b.changed = false;
            for (size_t i = 0; i < nf; i++) {
                b.f = &ir->funcs.items[i];
                summarize_block(&b, (uint32_t)i, &b.f->body);
            }
        } while (b.changed);
    }
    for (size_t i = 0; i < nf; i++) {
        b.f = &ir->funcs.items[i];
        b.nslots = (uint32_t)b.f->slots.len;
        State st = st_new();
        run_block(&b, &st, &b.f->body);
        st_free(&st);
    }
    for (size_t i = 0; i < nf; i++) vec_free(&b.sum[i]);
    free(b.sum);
    free(b.sum_all);
    free(b.psum);
    free(b.func_of);
}
