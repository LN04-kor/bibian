/* lower: 타입 검사를 마친 AST를 함수마다 명령 목록(IR)으로 바꾼다 (Spec 6.4~6.7).
 *
 * - 식은 세 주소 꼴로 편다. 호출 결과처럼 소유 값을 만드는 중간 값은 임시 칸에 담고,
 *   그 문장이 끝날 때 해제한다.
 * - 블록을 나가는 모든 길(끝, return, break, continue, 실패 전달)에 그 블록의 소유 칸을 선언 역순으로
 *   해제하는 명령을 넣는다. 이동된 칸은 NULL이라 해제는 아무것도 하지 않는다.
 * - 실패로 나가는 길에서는 '<-' 매개변수를 해제하지 않는다. 실패한 호출은 넘겨받은 값을 건드리지 않고
 *   호출한 쪽이 그대로 가진다 (Spec 6.7). 호출한 쪽은 성공했을 때만 넘긴 칸을 NULL로 만든다.
 * - '='는 IR_COPY(소유 타입이면 깊은 복사), '<-'는 IR_MOVE. 숨은 복사는 만들지 않는다. */
#ifndef BBN_LOWER_H
#define BBN_LOWER_H

#include "types/types.h"

typedef uint32_t SlotId; /* 0은 "없음" */

typedef enum {
    SK_LOCAL,
    SK_PARAM,      /* 빌린 매개변수: 해제하지 않는다 */
    SK_MOVE_PARAM, /* '<-' 매개변수 */
    SK_TEMP,
    SK_MUT_PARAM,  /* 'mut' 매개변수: C에서는 포인터, 해제하지 않는다 (부른 쪽이 주인) */
} SlotKind;

typedef struct {
    TypeId type;
    Sym name; /* 임시 칸은 0 */
    SlotKind kind;
} IrSlot;

typedef struct IrVal IrVal;

typedef enum { PJ_FIELD, PJ_INDEX } IrProjKind;

typedef struct {
    IrProjKind kind;
    DeclId field;        /* PJ_FIELD */
    const IrVal *index;  /* PJ_INDEX: int 값 */
    Span span;           /* PJ_INDEX: 범위 오류 위치 */
    bool unchecked;      /* PJ_INDEX: 범위 안이 증명되어 검사를 생략한다 (ir_elide_bounds) */
    TypeId type;         /* 이 단계까지의 타입 */
} IrProj;

/* 값이 사는 자리: 칸(또는 메서드 안의 self 필드) + 필드·원소 사슬 */
typedef struct {
    SlotId slot;
    DeclId self_field; /* slot이 0이면 self->필드 */
    uint32_t nproj;
    const IrProj *proj;
    TypeId type;
} IrPlace;

typedef enum { V_NONE, V_PLACE, V_INT, V_FLOAT, V_BOOL, V_STR } IrValKind;

struct IrVal {
    IrValKind kind;
    TypeId type;
    IrPlace place;  /* V_PLACE: 자리를 읽는다 (복사하지 않는 보기) */
    uint64_t bits;  /* V_INT (2의 보수), V_BOOL */
    double f;       /* V_FLOAT */
    Sym str;        /* V_STR: 바이트열 */
};

typedef enum {
    IR_SET,      /* dst = a. 소유 타입이면 dst의 옛 값을 먼저 해제한다. a는 칸이 아닌 값(리터럴)이나 소유하지 않는 값 */
    IR_COPY,     /* dst = 깊은 복사(a) */
    IR_MOVE,     /* dst = a; a = NULL (a는 자리) */
    IR_BIN,      /* dst = a <op> b, 정수는 넘침·0 나누기 검사 */
    IR_NEG,      /* dst = -a */
    IR_NOT,      /* dst = !a */
    IR_CALL,     /* 사용자 함수·메서드, 내장 함수·메서드 */
    IR_STRUCT,   /* dst = 구조체 값 (args: 필드 선언 순서) */
    IR_ARRAY,    /* dst = 배열 (args: 원소) */
    IR_FREE,     /* free(slot) */
    IR_IF,       /* if (a) body else alt */
    IR_LOOP,     /* for (;;) { body; 다음: alt } continue는 alt로 */
    IR_BREAK,
    IR_CONTINUE,
    IR_RETURN,   /* 성공 반환, a: 값 (없으면 V_NONE) */
    IR_FAIL,     /* 실패 반환, a: 메시지 str */
    IR_SWITCH,   /* match: a의 값에 맞는 갈래 하나 (cases). 갈래 안의 break는 바깥 반복에 걸린다 */
} IrOp;

typedef enum { FAIL_NONE, FAIL_PROPAGATE, FAIL_HANDLE } IrFailMode;

typedef struct {
    IrVal val;
    bool move; /* 성공하면 val.place를 NULL로 */
    bool ref;  /* 'mut' 인자: val.place의 주소를 넘긴다 */
} IrArg;

typedef struct IrInst IrInst;
typedef Vec(IrInst) IrBlock;

typedef struct {
    const uint64_t *vals; /* enum 값 순서 번호, 정수 match는 값 (부호 있으면 2의 보수) */
    uint32_t nvals;
    bool is_default;      /* else, 또는 else 없는 match의 마지막 갈래 (빠짐없음은 types가 확인했다) */
    IrBlock *body;
} IrCase;

struct IrInst {
    IrOp op;
    Span span;
    bool has_dst;
    IrPlace dst;
    IrVal a, b;
    int binop; /* TokenKind */
    /* IR_CALL */
    DeclId callee;   /* 사용자 함수·메서드, 내장 함수 */
    Builtin builtin; /* 내장 함수 (BI_NONE이면 사용자 함수 또는 내장 메서드) */
    Sym method;      /* 내장 메서드 이름 (Push, Len, ByteLen, ByteAt) */
    bool has_recv;   /* 메서드: 받는 자리 */
    bool recv_self;  /* 메서드 안에서 이름만으로 부른 형제 메서드: self를 넘긴다 */
    IrPlace recv;
    IrArg *args;
    uint32_t nargs;
    IrFailMode fail;
    SlotId err;      /* 실패 메시지를 받을 칸 */
    /* 하위 블록: IR_IF (참, 거짓), IR_LOOP (본문, 다음), IR_CALL (성공 뒤, 실패 처리) */
    IrBlock *body, *alt;
    /* IR_SWITCH */
    IrCase *cases;
    uint32_t ncases;
    bool cases_signed; /* 정수 match에서 대상이 부호 있는 타입: case 값을 부호 있는 수로 쓴다 */
    /* 점프(break, continue, return, 실패) 전에 해제할 칸, 순서대로 */
    SlotId *frees;
    uint32_t nfrees;
};

typedef struct {
    NodeId node;
    DeclId decl;
    DeclId owner;    /* 메서드: 구조체 */
    bool is_method;
    bool fails;      /* ... | Fail */
    TypeId ret;      /* 성공 값 타입 (void면 T_VOID) */
    Vec(IrSlot) slots; /* slots.items[0]은 쓰지 않는다 */
    uint32_t nparams;  /* 칸 1..nparams가 매개변수 */
    IrBlock body;
} IrFunc;

typedef struct {
    Vec(IrFunc) funcs;
    const Ast *ast;
    const Resolved *res;
    const Typed *typed;
    const SourceMap *sm;
    const Interner *in;
    bool bce_verify; /* 생략한 검사를 남기고, 실패하면 BCE 판단 오류로 멈춘다 (BBN_BCE=verify) */
} Ir;

Ir *lower_program(Arena *arena, const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm,
                  Interner *in);
/* 증명되는 인덱싱의 범위 검사를 생략한다 (lower/bce.c). C를 만들기 직전에 한 번.
   local: 함수 하나 안의 사실만 쓴다 (사용자 함수 호출은 모든 사실을 버린다)
   full: 함수 요약으로 호출을 넘어서도 사실을 지킨다 */
typedef enum { BCE_OFF, BCE_LOCAL, BCE_FULL } BceLevel;
void ir_elide_bounds(Arena *arena, Ir *ir, BceLevel level);
void ir_free(Ir *ir);
void ir_dump(const Ir *ir, Buf *out);
/* 자리를 사람이 읽는 꼴로: a.b[t3].c */
void ir_place_string(const Ir *ir, const IrFunc *f, const IrPlace *p, Buf *out);

#endif
