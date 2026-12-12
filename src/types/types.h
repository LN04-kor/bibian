/* 타입 검사 (Spec 6.2, 6.4, 6.7, 6.8, 6.10).
 *
 * 규칙 요약:
 *   - 암묵 변환 없음. ToType(x, int)처럼 ToType만 변환한다 (타입 이름은 호출할 수 없다).
 *   - 정수 리터럴은 int, u8 자리에서 그 타입을 따르고, 그 밖에서는 int다. float 자리에는 1.0을 쓴다.
 *     문자 리터럴은 u8, 실수 리터럴은 float.
 *   - 소유 타입: str, T[], Fail, 그리고 Drop이 있거나 소유 타입 필드를 가진 구조체.
 *   - `| Fail` 호출에는 try가 필요하고, 실패하지 않는 호출의 try는 오류. 한 식에 try는 하나.
 *     or 없는 try는 `| Fail` 함수 안에서만. `or { }`는 문장이나 대입의 값으로만.
 *   - 소유 값을 돌려주는 호출은 `<-`로 받는다. `<-`는 소유 타입에만, 변수나 호출에서만.
 *   - Drop이 있는 값(또는 그런 값을 품은 값)은 `=`로 복사할 수 없다.
 *   - 반복 변수는 읽기 전용.
 *   - const는 컴파일할 때 계산한다: 리터럴, 다른 const, enum 값, 연산자만. 넘침·0 나누기는 컴파일 오류.
 *     const는 리터럴처럼 다룬다: 대입·이동·free의 대상이 아니다.
 *   - enum 값은 ==, != 로만 비교하고, ToType(x, int)로 순서 번호를 얻는다. match는 enum만 받고 모든 값을 다뤄야 한다
 *     (else가 있으면 나머지). 갈래의 값 이름은 대상 enum에서 찾는다.
 * 이동 상태, 빌림, mut 검사는 own 단계가 한다. */
#ifndef BBN_TYPES_H
#define BBN_TYPES_H

#include "resolve/resolve.h"

typedef uint32_t TypeId;

typedef enum {
    TY_ERROR, /* 오류 뒤 연쇄 진단을 막는 자리표시 */
    TY_INT,
    TY_U8,
    TY_BOOL,
    TY_FLOAT,
    TY_STR,
    TY_VOID,
    TY_FAIL,       /* 내장 Fail */
    TY_I8,
    TY_I16,
    TY_I32,
    TY_U16,
    TY_U32,
    TY_U64,
    TY_ARRAY,      /* elem */
    TY_STRUCT,     /* decl */
    TY_FAIL_UNION, /* elem: 성공 값 타입 (T | Fail) */
    TY_ENUM,       /* decl. 값은 선언 순서 번호 (C에서는 uint32_t) */
} TypeKind;

/* 고정 번호: TypeId는 같은 TypeKind 값이다 (TY_ERROR..TY_FAIL). */
/* T_INT는 int이자 i64다. */
enum { T_ERROR = TY_ERROR, T_INT, T_U8, T_BOOL, T_FLOAT, T_STR, T_VOID, T_FAIL, T_I8, T_I16, T_I32, T_U16, T_U32, T_U64 };

typedef struct {
    TypeKind kind;
    TypeId elem; /* TY_ARRAY, TY_FAIL_UNION */
    DeclId decl; /* TY_STRUCT, TY_ENUM */
} TypeInfo;

typedef struct TypeTable TypeTable;

/* const의 값 (컴파일할 때 계산). 정수·enum은 bits (부호 있으면 2의 보수), float는 f, bool은 bits, str은 str */
typedef struct {
    bool ok; /* 계산에 성공했다 (오류가 있으면 false) */
    uint64_t bits;
    double f;
    Sym str;
} ConstValue;

typedef struct {
    const TypeTable *table;
    TypeId *expr_type; /* NodeId → 식의 타입 (try는 풀린 타입). 식이 아니면 0 */
    TypeId *decl_type; /* DeclId → 변수·매개변수·필드의 타입, 함수·메서드는 반환 타입 */
    DeclId *callee;    /* NodeId(N_CALL, N_METHOD_CALL) → 부른 함수·메서드·내장 함수 선언 */
    ConstValue *consts; /* DeclId(D_CONST) → 값 */
    uint64_t *case_value; /* NodeId(정수 match의 갈래 값) → 값 (부호 있으면 2의 보수) */
    size_t node_count;
    uint32_t decl_count;
} Typed;

Typed *types_file(Arena *arena, const Ast *ast, const Resolved *res, const SourceMap *sm, Interner *in,
                  Diags *diags);

TypeId typed_expr(const Typed *t, NodeId node);
TypeId typed_decl(const Typed *t, DeclId decl);
DeclId typed_callee(const Typed *t, NodeId call);
/* const 선언의 값 (const가 아니면 ok가 false인 값) */
const ConstValue *typed_const(const Typed *t, DeclId decl);
/* 정수 match 갈래 값 노드의 값 */
uint64_t typed_case_value(const Typed *t, NodeId node);

const TypeInfo *type_info(const TypeTable *tt, TypeId id);
/* TypeId는 0..type_count-1 */
uint32_t type_count(const TypeTable *tt);
/* int, u8, i8..u64 */
bool type_is_integer(TypeId id);
bool type_is_unsigned(TypeId id);
bool type_is_owned(const TypeTable *tt, TypeId id);
/* 구조체에 `mut void Drop()`이 있거나, 그런 값을 필드·원소로 품고 있으면 참 */
bool type_has_drop(const TypeTable *tt, TypeId id);
/* "int", "Student", "int[]", "int | Fail" */
void type_string(const TypeTable *tt, const Interner *in, TypeId id, Buf *out);

/* 한 줄에 하나, 위치 순: "<L:C> <KIND> [이름·연산자] : <타입>" (식, 그리고 선언 노드) */
void types_dump(const Typed *t, const Resolved *res, const Ast *ast, const SourceMap *sm, const Interner *in,
                Buf *out);

/* 받는 값을 바꾸는 내장 메서드 이름 (변수·필드·원소에만 부를 수 있다. own이 수정으로 본다) */
bool builtin_method_mutates(const char *name);

#endif
