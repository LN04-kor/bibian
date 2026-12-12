/* AST: 노드 배열 + 인덱스. 노드 0은 "없음"이다.
 * 자식 목록은 ast->lists의 연속 구간 [list, list + count)에 NodeId로 들어 있다. */
#ifndef BBN_AST_H
#define BBN_AST_H

#include "base/base.h"
#include "lex/lex.h"

typedef uint32_t NodeId;

typedef enum {
    N_NONE,
    /* 항목 */
    N_FILE,   /* list: 항목 */
    N_USE,    /* name: 라이브러리 이름 (std::io의 io, "lib/geo.bbn"의 geo), list: N_USE_SEG, b: N_USE_LIST 또는 0,
                 flags: UF_FILE. 파일이면 list는 N_USE_SEG 하나(name: 경로 문자열),
                 c: 불러온 파일의 SourceMap 번호 + 1 (불러오지 못했으면 0, modules_load가 채운다) */
    N_USE_SEG,  /* name: 경로 낱말 (std, io) 또는 파일 경로 */
    N_USE_LIST, /* list: N_USE_ITEM */
    N_USE_ITEM, /* name: 허용할 함수 */
    N_STRUCT, /* name, list: N_FIELD, N_METHOD, flags: F_PUB */
    N_FIELD,  /* name, a: 타입 */
    N_ENUM,       /* name, list: N_ENUM_VALUE, flags: F_PUB */
    N_ENUM_VALUE, /* name */
    N_CONST,      /* name, a: 타입, b: 값 식 (컴파일할 때 계산한다), flags: F_PUB */
    N_FUNC,   /* name, a: 반환 타입, list: N_PARAM, b: 본문 N_BLOCK.
                 flags: FF_EXTERN면 본문이 std C에 있다 (b = 0, c: 그 함수를 들인 N_USE). F_PUB */
    N_METHOD, /* N_FUNC와 같음, flags: MF_MUT */
    N_PARAM,  /* name, a: 타입, flags: PF_MOVE */
    /* 타입 */
    N_TYPE_NAME,  /* name (int, str, Student ...), a: 라이브러리 이름 N_NAME (geo::Point) 또는 0 */
    N_TYPE_VOID,  /* void */
    N_TYPE_ARRAY, /* a: 원소 타입 */
    N_TYPE_FAIL,  /* a: 성공 값 타입 (T | Fail) */
    /* 문장 */
    N_BLOCK,       /* list: 문장 */
    N_VAR,         /* name, a: 타입, b: 초기값, flags: VF_MOVE (<-로 받음) */
    N_ASSIGN,      /* a: 대상, b: 값 */
    N_MOVE_ASSIGN, /* a: 대상, b: 값 */
    N_IF,          /* a: 조건, b: 참 블록, c: else (N_BLOCK 또는 N_IF, 없으면 0) */
    N_LOOP_WHILE,  /* a: 조건, b: 본문 */
    N_LOOP_RANGE,  /* a: N_RANGE_VAR, b: 끝 값 (포함하지 않음), c: 본문 */
    N_RANGE_VAR,   /* name, a: 타입, b: 시작 값. 반복 변수는 읽기 전용 */
    N_BREAK,
    N_CONTINUE,
    N_RETURN,    /* a: 값 (없으면 0) */
    N_FREE,      /* a: 대상 */
    N_EXPR_STMT, /* a: 호출 또는 try */
    N_MATCH,     /* a: 대상 식, list: N_MATCH_ARM (else는 맨 끝에 하나까지) */
    N_MATCH_ARM, /* list: N_NAME (값 이름, else면 비어 있음), b: 블록, flags: ARM_ELSE */
    /* 식 */
    N_NAME,        /* name, a: 라이브러리 이름 N_NAME (geo::MAX, 다른 파일의 const) 또는 0 */
    N_INT,         /* name: 원문 */
    N_FLOAT,       /* name: 원문 */
    N_CHAR,        /* name: 값 (1바이트) */
    N_STR,         /* name: 값 */
    N_BOOL,        /* flags: 0 또는 1 */
    N_CALL,        /* name: 함수 이름, list: N_ARG */
    N_METHOD_CALL, /* a: 받는 값, name: 메서드, list: N_ARG. flags: MCF_PATH면 io::F(...) (a는 라이브러리 이름 N_NAME) */
    N_ARG,         /* a: 값, flags: AF_MOVE */
    N_FIELD_ACCESS, /* a: 값, name: 필드. enum 값이면 a는 enum 이름 N_NAME 또는 N_TYPE_NAME (geo::Color.Red) */
    N_INDEX,       /* a: 배열, b: 위치 */
    N_BINARY,      /* flags: 연산자 TokenKind, a, b */
    N_UNARY,       /* flags: 연산자 TokenKind, a */
    N_ARRAY_LIT,   /* list: N_ARG (원소, flags: AF_MOVE) */
    N_STRUCT_LIT,  /* name: 타입 이름, list: N_FIELD_INIT, a: 라이브러리 이름 N_NAME (geo::Point{...}) 또는 0 */
    N_FIELD_INIT,  /* name: 필드, a: 값, flags: FIF_MOVE (name: <-v) */
    N_TRY,         /* a: 호출, b: or 값 식, c: or 블록 (try ... or { }),
                      list: or (str why) { }면 N_FAIL_VAR 하나, 아니면 비어 있음 */
    N_FAIL_VAR,    /* name: 실패 이유를 받는 변수 (str, or 블록 끝에서 해제) */
    N_FAIL_LIT,    /* a: 메시지 */
    N_KIND_COUNT
} NodeKind;

enum {
    MF_MUT = 1u << 0,
    PF_MOVE = 1u << 0,
    PF_MUT = 1u << 1, /* N_PARAM: 'mut T x' (부른 쪽의 값을 그 자리에서 바꾼다) */
    VF_MOVE = 1u << 0,
    AF_MOVE = 1u << 0,
    AF_MUT = 1u << 1, /* N_ARG: 'F(mut x)' */
    UF_FILE = 1u << 0,
    UF_ALIAS = 1u << 1, /* N_USE: 'as 이름'으로 라이브러리 이름(name)을 정했다 */
    FIF_MOVE = 1u << 0,
    FF_EXTERN = 1u << 1,
    F_PUB = 1u << 2, /* N_FUNC, N_STRUCT, N_ENUM, N_CONST: 다른 파일에서 쓸 수 있다 */
    ARM_ELSE = 1u << 0,
    MCF_PATH = 1u << 0,
};

typedef struct {
    NodeKind kind;
    Span span;
    uint32_t flags;
    Sym name;
    NodeId a, b, c;
    uint32_t list, count;
} Node;

typedef struct {
    Node *nodes; /* nodes[0]은 N_NONE */
    size_t node_count;
    NodeId *lists;
    size_t list_len;
    NodeId root; /* N_FILE */
} Ast;

static inline const Node *ast_node(const Ast *ast, NodeId id) {
    return &ast->nodes[id];
}

static inline NodeId ast_child(const Ast *ast, const Node *n, uint32_t i) {
    return ast->lists[n->list + i];
}

const char *node_kind_name(NodeKind k);

/* 들여쓰기 트리, 한 줄에 노드 하나: "<KIND> <line>:<col> [이름·값·표시]". 타입은 한 줄 문자열로 붙인다. */
void ast_dump(const Ast *ast, const SourceMap *sm, const Interner *in, Buf *out);
/* 타입 노드를 "Student|Fail", "int[]" 같은 문자열로 */
void ast_type_string(const Ast *ast, const Interner *in, NodeId type, Buf *out);

#endif
