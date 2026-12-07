/* 타입 표: 같은 타입은 같은 TypeId를 받는다. */
#include "types/types_internal.h"

#include <string.h>

void type_table_init(TypeTable *tt, const Resolved *res, const Interner *in, Sym drop_sym) {
    memset(tt, 0, sizeof *tt);
    tt->res = res;
    tt->in = in;
    tt->drop_sym = drop_sym;
    for (int k = TY_ERROR; k <= TY_U64; k++) {
        TypeInfo t = {(TypeKind)k, 0, 0};
        vec_push(&tt->types, t);
    }
    tt->owned_cache = bbn_calloc(res->decl_count, 1);
    tt->drop_cache = bbn_calloc(res->decl_count, 1);
}

void type_table_free(TypeTable *tt) {
    vec_free(&tt->types);
    for (int k = 0; k < 3; k++) free(tt->index[k]);
    free(tt->owned_cache);
    free(tt->drop_cache);
}

/* 같은 타입 찾기: 종류마다 (원소 TypeId 또는 구조체 DeclId) → TypeId 표. 선형 탐색은 타입 수의 제곱. */
static TypeId *slot_of(TypeTable *tt, TypeKind kind, uint32_t key) {
    int k = kind == TY_ARRAY ? 0 : (kind == TY_STRUCT || kind == TY_ENUM) ? 1 : 2; /* 구조체·enum은 DeclId가 다르다 */
    if (key >= tt->index_cap[k]) {
        uint32_t cap = tt->index_cap[k] ? tt->index_cap[k] : 64;
        while (cap <= key) cap *= 2;
        tt->index[k] = bbn_realloc(tt->index[k], cap * sizeof *tt->index[k]);
        memset(tt->index[k] + tt->index_cap[k], 0, (cap - tt->index_cap[k]) * sizeof *tt->index[k]);
        tt->index_cap[k] = cap;
    }
    return &tt->index[k][key];
}

static TypeId intern_type(TypeTable *tt, TypeKind kind, TypeId elem, DeclId decl) {
    TypeId *slot = slot_of(tt, kind, (kind == TY_STRUCT || kind == TY_ENUM) ? decl : elem);
    if (*slot) return *slot;
    TypeInfo t = {kind, elem, decl};
    vec_push(&tt->types, t);
    *slot = (TypeId)(tt->types.len - 1);
    return *slot;
}

TypeId type_array(TypeTable *tt, TypeId elem) {
    return elem == T_ERROR ? T_ERROR : intern_type(tt, TY_ARRAY, elem, 0);
}

TypeId type_struct(TypeTable *tt, DeclId decl) {
    return intern_type(tt, TY_STRUCT, 0, decl);
}

TypeId type_enum(TypeTable *tt, DeclId decl) {
    return intern_type(tt, TY_ENUM, 0, decl);
}

TypeId type_fail_union(TypeTable *tt, TypeId elem) {
    return elem == T_ERROR ? T_ERROR : intern_type(tt, TY_FAIL_UNION, elem, 0);
}

uint32_t type_count(const TypeTable *tt) {
    return (uint32_t)tt->types.len;
}

const TypeInfo *type_info(const TypeTable *tt, TypeId id) {
    return &tt->types.items[id < tt->types.len ? id : 0];
}

bool type_is_integer(TypeId id) {
    return id == T_INT || id == T_U8 || (id >= T_I8 && id <= T_U64);
}

bool type_is_unsigned(TypeId id) {
    return id == T_U8 || id == T_U16 || id == T_U32 || id == T_U64;
}

bool type_is_numeric(TypeId id) {
    return type_is_integer(id) || id == T_FLOAT;
}

void type_int_range(TypeId id, int64_t *min, uint64_t *max) {
    switch (id) {
    case T_I8: *min = INT8_MIN, *max = INT8_MAX; break;
    case T_I16: *min = INT16_MIN, *max = INT16_MAX; break;
    case T_I32: *min = INT32_MIN, *max = INT32_MAX; break;
    case T_U8: *min = 0, *max = UINT8_MAX; break;
    case T_U16: *min = 0, *max = UINT16_MAX; break;
    case T_U32: *min = 0, *max = UINT32_MAX; break;
    case T_U64: *min = 0, *max = UINT64_MAX; break;
    default: *min = INT64_MIN, *max = INT64_MAX; break;
    }
}

TypeId type_of_builtin(Builtin b) {
    switch (b) {
    case BI_INT:
    case BI_I64: return T_INT;
    case BI_I8: return T_I8;
    case BI_I16: return T_I16;
    case BI_I32: return T_I32;
    case BI_U8: return T_U8;
    case BI_U16: return T_U16;
    case BI_U32: return T_U32;
    case BI_U64: return T_U64;
    case BI_FLOAT: return T_FLOAT;
    case BI_BOOL: return T_BOOL;
    case BI_STR: return T_STR;
    default: return T_ERROR;
    }
}

const char *type_conversion_name(TypeId id) {
    switch (id) {
    case T_INT: return "ToInt";
    case T_I8: return "ToI8";
    case T_I16: return "ToI16";
    case T_I32: return "ToI32";
    case T_U8: return "ToU8";
    case T_U16: return "ToU16";
    case T_U32: return "ToU32";
    case T_U64: return "ToU64";
    case T_FLOAT: return "ToFloat";
    default: return NULL;
    }
}

DeclId struct_member(const TypeTable *tt, DeclId st, Sym name) {
    uint32_t n;
    const DeclId *m = resolved_members(tt->res, st, &n);
    for (uint32_t i = 0; i < n; i++)
        if (tt->res->decls[m[i]].name == name) return m[i];
    return 0;
}

/* 구조체 필드를 훑는 공통 계산. which: 0 소유, 1 Drop. 순환(자기 포함 오류)은 거짓으로 끊는다. */
static bool struct_flag(const TypeTable *tt, DeclId st, int which);

static bool flag(const TypeTable *tt, TypeId id, int which) {
    const TypeInfo *t = type_info(tt, id);
    switch (t->kind) {
    case TY_STR:
    case TY_FAIL: return which == 0;
    case TY_ARRAY: return which == 0 ? true : flag(tt, t->elem, which);
    case TY_FAIL_UNION: return flag(tt, t->elem, which);
    case TY_STRUCT: return struct_flag(tt, t->decl, which);
    default: return false;
    }
}

static bool struct_flag(const TypeTable *tt, DeclId st, int which) {
    uint8_t *cache = which == 0 ? tt->owned_cache : tt->drop_cache;
    if (cache[st] == 3) return false;
    if (cache[st]) return cache[st] == 2;
    cache[st] = 3;
    const Resolved *r = tt->res;
    bool result = false;
    uint32_t n;
    const DeclId *m = resolved_members(r, st, &n);
    for (uint32_t i = 0; i < n && !result; i++) {
        DeclId d = m[i];
        const Decl *dl = &r->decls[d];
        if (dl->kind == D_METHOD && dl->name == tt->drop_sym) result = true; /* Drop이 있으면 소유이자 Drop */
        else if (dl->kind == D_FIELD && tt->decl_type) result = flag(tt, tt->decl_type[d], which);
    }
    cache[st] = result ? 2 : 1;
    return result;
}

bool type_is_owned(const TypeTable *tt, TypeId id) {
    return flag(tt, id, 0);
}

bool type_has_drop(const TypeTable *tt, TypeId id) {
    return flag(tt, id, 1);
}

void type_string(const TypeTable *tt, const Interner *in, TypeId id, Buf *out) {
    const TypeInfo *t = type_info(tt, id);
    switch (t->kind) {
    case TY_ERROR: buf_puts(out, "?"); break;
    case TY_INT: buf_puts(out, "int"); break;
    case TY_U8: buf_puts(out, "u8"); break;
    case TY_I8: buf_puts(out, "i8"); break;
    case TY_I16: buf_puts(out, "i16"); break;
    case TY_I32: buf_puts(out, "i32"); break;
    case TY_U16: buf_puts(out, "u16"); break;
    case TY_U32: buf_puts(out, "u32"); break;
    case TY_U64: buf_puts(out, "u64"); break;
    case TY_BOOL: buf_puts(out, "bool"); break;
    case TY_FLOAT: buf_puts(out, "float"); break;
    case TY_STR: buf_puts(out, "str"); break;
    case TY_VOID: buf_puts(out, "void"); break;
    case TY_FAIL: buf_puts(out, "Fail"); break;
    case TY_ARRAY:
        type_string(tt, in, t->elem, out);
        buf_puts(out, "[]");
        break;
    case TY_STRUCT:
    case TY_ENUM: buf_puts(out, sym_str(in, tt->res->decls[t->decl].name)); break;
    case TY_FAIL_UNION:
        type_string(tt, in, t->elem, out);
        buf_puts(out, " | Fail");
        break;
    }
}
