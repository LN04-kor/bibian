/* types 모듈 안에서만 쓰는 정의 */
#ifndef BBN_TYPES_INTERNAL_H
#define BBN_TYPES_INTERNAL_H

#include "types/types.h"

struct TypeTable {
    Vec(TypeInfo) types;
    const Resolved *res;
    const Interner *in;
    Sym drop_sym; /* "Drop" */
    /* 구조체 DeclId → 계산 결과 캐시. 0 모름, 1 거짓, 2 참, 3 계산 중 */
    uint8_t *owned_cache, *drop_cache;
    const TypeId *decl_type; /* 필드 타입을 보기 위해 (check.c가 채운다) */
    TypeId *index[3];        /* 배열, 구조체, 실패 합 타입 찾기 표 (type_table.c) */
    uint32_t index_cap[3];
};

void type_table_init(TypeTable *tt, const Resolved *res, const Interner *in, Sym drop_sym);
void type_table_free(TypeTable *tt);
TypeId type_array(TypeTable *tt, TypeId elem);
TypeId type_struct(TypeTable *tt, DeclId decl);
TypeId type_enum(TypeTable *tt, DeclId decl);
TypeId type_fail_union(TypeTable *tt, TypeId elem);
bool type_is_numeric(TypeId id);
bool type_is_integer(TypeId id);
bool type_is_unsigned(TypeId id);
/* 정수 타입의 범위 (부호 없는 타입의 최솟값은 0) */
void type_int_range(TypeId id, int64_t *min, uint64_t *max);
/* 내장 타입 이름 → TypeId (타입이 아니면 T_ERROR) */
TypeId type_of_builtin(Builtin b);
/* 구조체의 멤버 선언 (없으면 0) */
DeclId struct_member(const TypeTable *tt, DeclId st, Sym name);

/* 내장 메서드: 받는 값 타입과 이름으로 찾는다. 찾으면 true와 함께 서명을 채운다. */
typedef struct {
    TypeId ret;
    int param_count; /* 0, 1, 2 */
    TypeId param;    /* 첫 인자 */
    TypeId param2;   /* 둘째 인자 */
} BuiltinMethod;
/* ==로 비교할 수 있는 원소 타입 (배열 Contains, IndexOf) */
bool type_has_eq(TypeTable *tt, TypeId t);
bool builtin_method(TypeTable *tt, TypeId recv, const char *name, BuiltinMethod *out);

#endif
