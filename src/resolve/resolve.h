/* 이름 해석: 이름이 쓰인 자리마다 그 이름의 선언을 찾는다.
 *
 * 규칙 (Spec 6.3, 계획 작업 5):
 *   - 구조체와 함수는 파일 어디서나 보인다. 지역 이름은 선언 다음부터 블록 끝까지 보인다.
 *   - 가리기 금지: 보이는 이름과 같은 이름을 새로 선언할 수 없다 (같은 블록 중복 포함).
 *     구조체 멤버도 전역 이름·내장 이름과 겹칠 수 없다 (메서드 안에서 멤버를 접두사 없이 부르기 때문).
 *   - 메서드 안에서 자기 구조체의 필드와 메서드는 이름만으로 쓴다.
 *   - `.` 뒤의 필드·메서드 이름과 구조체 리터럴의 필드 이름은 받는 값의 타입이 정하므로 types 단계가 푼다.
 *   - break/continue는 가장 안쪽 반복에 연결된다. 범위 반복의 시작·끝 값에서는 반복 변수가 보이지 않는다.
 *   - 라이브러리 함수는 use 한 모듈 이름을 붙여서만 부른다 (io::PrintLn). std 함수는 std_attach가 붙인
 *     본문 없는 N_FUNC(FF_EXTERN)이고 전역 이름이 아니다. Print, PrintLn만 내장(Builtin)이다. use에 { 목록 }이 있으면
 *     목록의 함수만 부를 수 있다. 자동으로 보이는 라이브러리 함수는 없다 (Spec 6.11).
 *   - 파일 라이브러리 (use "lib/geo.bbn", modules_load가 읽어 붙였다): 파일마다 전역 이름 공간이 따로다.
 *     다른 파일의 이름은 geo::F(...), geo::Point로만 쓰고, pub인 것만 보인다. Main은 실행한 파일에만 있다. */
#ifndef BBN_RESOLVE_H
#define BBN_RESOLVE_H

#include "parse/ast.h"

typedef uint32_t DeclId; /* 0은 "없음" */

typedef enum {
    D_NONE,
    D_STRUCT,
    D_FIELD,
    D_FUNC,
    D_METHOD,
    D_PARAM,
    D_LOCAL,    /* N_VAR */
    D_LOOP_VAR, /* loop range(int i = a until b)의 i (N_RANGE_VAR), 읽기 전용 */
    D_BUILTIN,
    D_MODULE, /* use std::io 의 io (N_USE). 값과 다른 이름 공간 */
    D_ENUM,       /* N_ENUM. 타입이다 */
    D_ENUM_VALUE, /* N_ENUM_VALUE, owner: enum. Color.Red로만 쓴다 (전역 이름이 아니다) */
    D_CONST,      /* N_CONST. 값은 types가 컴파일할 때 계산한다 */
} DeclKind;

typedef enum {
    BI_NONE,
    /* 함수 */
    BI_PRINT,
    BI_PRINTLN,
    BI_EPRINT, /* io::EPrint, EPrintLn: 표준 오류로 */
    BI_EPRINTLN,
    BI_MIN, /* Min(a, b), Max(a, b): 같은 숫자 타입 둘 */
    BI_MAX,
    BI_ABS, /* Abs(x): 부호 있는 정수, float */
    BI_CLAMP, /* Clamp(x, lo, hi): 같은 숫자 타입 셋 */
    BI_TOTYPE, /* ToType(값, 타입): 사용자가 쓰는 유일한 변환. types가 아래 BI_TO...중 하나로 정한다 */
    BI_TOSTR,  /* 숫자·bool → str (내부용, 이름으로 부를 수 없다) */
    /* 변환 (BI_TOINT..BI_TOFLOAT, 순서는 아래 타입과 같다). 내부용, 이름으로 부를 수 없다 */
    BI_TOINT,
    BI_TOI8,
    BI_TOI16,
    BI_TOI32,
    BI_TOI64,
    BI_TOU8,
    BI_TOU16,
    BI_TOU32,
    BI_TOU64,
    BI_TOFLOAT,
    /* 타입 (BI_INT..BI_STR). int와 i64는 같은 타입이다 */
    BI_INT,
    BI_I8,
    BI_I16,
    BI_I32,
    BI_I64,
    BI_U8,
    BI_U16,
    BI_U32,
    BI_U64,
    BI_FLOAT,
    BI_BOOL,
    BI_STR,
    BI_COUNT
} Builtin;

typedef struct {
    DeclKind kind;
    Sym name;
    NodeId node;  /* 선언 노드 (내장은 0) */
    DeclId owner; /* 필드·메서드: 구조체 */
    Builtin builtin;
} Decl;

typedef struct {
    Decl *decls; /* decls[0]은 D_NONE */
    uint32_t decl_count;
    DeclId *decl_of; /* NodeId → DeclId. 선언 노드는 자기 선언, 이름을 쓴 노드는 가리키는 선언 */
    NodeId *loop_of; /* NodeId → 반복 노드 (break, continue) */
    size_t node_count;
    NodeId main_func; /* Main 함수 (없으면 0) */
    DeclId *members;  /* 구조체 멤버(필드, 메서드), 구조체마다 선언 순서의 연속 구간 */
    uint32_t *member_start, *member_count; /* DeclId(구조체) → members 구간 */
    struct EnumSlot {
        uint64_t key;   /* (enum DeclId << 32 | 값 이름) + 1, 0은 빈 칸 */
        uint32_t index; /* 값의 순서 번호 */
    } *enum_map;        /* enum 값 찾기 O(1) (값이 많은 enum에서 선형 탐색은 제곱이 된다) */
    size_t enum_map_cap; /* 2의 거듭제곱 (0이면 enum 없음) */
} Resolved;

/* 이름을 쓰는 노드: N_NAME, N_CALL, N_STRUCT_LIT, N_TYPE_NAME, 그리고 모듈 함수 호출인 N_METHOD_CALL
 * (io::PrintLn: MCF_PATH인 N_METHOD_CALL, 받는 값 N_NAME은 모듈을 가리킨다).
 * enum 값 Color.Red, geo::Color.Red는 N_FIELD_ACCESS가 D_ENUM_VALUE를 가리킨다 (받는 쪽 이름은 D_ENUM).
 * match 갈래의 값 이름은 대상의 타입이 정하므로 types 단계가 푼다.
 * 선언 노드: N_STRUCT, N_FIELD, N_FUNC, N_METHOD, N_PARAM, N_VAR, N_RANGE_VAR, N_USE, N_ENUM, N_ENUM_VALUE, N_CONST.
 * 다른 파일의 const geo::MAX는 a에 라이브러리 이름이 붙은 N_NAME이다.
 * 오류가 있어도 결과를 돌려준다 (해석하지 못한 자리는 0). */
Resolved *resolve_file(Arena *arena, const Ast *ast, const SourceMap *sm, Interner *in, Diags *diags);

DeclId resolved_decl(const Resolved *r, NodeId node);
const Decl *resolved_get(const Resolved *r, DeclId id);
NodeId resolved_loop(const Resolved *r, NodeId node);
/* 구조체의 멤버 선언들, enum의 값 선언들 (*count개, 선언 순서). 둘 다 아니면 0개. */
const DeclId *resolved_members(const Resolved *r, DeclId st, uint32_t *count);
/* enum의 값 name의 순서 번호 (0부터). 없으면 -1 */
int resolved_enum_index(const Resolved *r, DeclId en, Sym name);
bool builtin_is_type(Builtin b);
bool builtin_is_conversion(Builtin b);
/* 변환 함수가 만드는 타입 (BI_TOI32 → BI_I32), 타입을 만드는 변환 함수 (BI_I32 → BI_TOI32, 없으면 BI_NONE) */
Builtin builtin_conversion_target(Builtin conv);
Builtin builtin_conversion_for(Builtin type);
const char *builtin_name(Builtin b);
const char *decl_kind_name(DeclKind k);

/* 한 줄에 하나, 위치 순:
 *   "<L:C> decl <kind> <이름>"            (필드·메서드는 "구조체.이름")
 *   "<L:C> <name|call|type|lit> <이름> -> <kind> <선언 이름> <L:C>" (내장은 "-> builtin")
 *   "<L:C> <break|continue> -> loop <L:C>" */
void resolve_dump(const Resolved *r, const Ast *ast, const SourceMap *sm, const Interner *in, Buf *out);

#endif
