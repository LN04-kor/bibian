/* 파서 내부 (parse 모듈 밖에서 쓰지 않는다)
 *
 * 오류 코드
 *   P0001 expected ')' after parameters          P0002 expected a field type
 *   P0003 expected '(' after 'if' / 'loop'        P0004 expected ')'
 *   P0005 expected a name                         P0006 expected '{'
 *   P0007 expected a type                         P0008 expected an expression
 *   P0009 expected end of statement               P0010 only calls and assignments can be statements
 *   P0011 'try' must be followed by a call        P0012 only names and methods can be called
 *   P0013 expected a declaration at top level     P0014 'else' must be on the same line as '}'
 *   P0015 expected ':' in struct literal          P0016 expected ']'
 *   P0017 expected a loop form                    P0018 'mut' can only mark a method
 *   P0019 loop range 형태                          P0020 'use' must come before other declarations
 *   P0021 empty use list                          P0022 'or e {' (write 'or (str e) {')
 *   P0023 nesting too deep (P_MAX_DEPTH)          P0024 '::' misuse / 'use std.io' (write std::io)
 *   P0025 'pub' misuse (멤버, 함수·구조체가 아닌 곳, 공개 영역 안의 use)
 *   P0026 pubSOF/pubEOF 짝·위치 (겹침, 짝 없는 pubEOF, 맨 바깥이 아님)   P0027 닫지 않은 pubSOF
 *   W0002 공개 영역 안의 pub (경고)
 */
#ifndef BBN_PARSE_INTERNAL_H
#define BBN_PARSE_INTERNAL_H

#include "parse/parse.h"

typedef struct {
    const Token *toks;
    size_t len, pos;
    Diags *diags;
    const Interner *in;
    Vec(Node) nodes;
    Vec(NodeId) lists;
    bool failed; /* 현재 문장·항목에서 이미 오류를 보고했으면 참 (연쇄 오류 막기) */
    uint32_t depth;   /* 지금 만드는 노드의 AST 깊이 (블록, 단항, 이항 사슬마다 1) */
    bool too_deep;    /* P0023을 이미 냈다 */
} Parser;

/* AST 깊이 한계. 뒤 단계(resolve, types, own, lower, emit_c)가 재귀로 AST를 걷기 때문에, 이보다 깊으면
 * 스택이 넘쳐 컴파일러가 죽는다. 1MB 스택(Windows 기본)에서 debug 빌드가 약 1500단계까지 버틴다.
 * 실행 파일의 스택은 8MB로 잡는다 (CMakeLists.txt). */
enum { P_MAX_DEPTH = 1000 };

/* 자식 모으기 (중첩되어도 되도록 각자 지역 Vec을 쓴다) */
typedef Vec(NodeId) NodeVec;

/* parser.c */
const Token *p_peek(const Parser *p, size_t ahead);
TokenKind p_kind(const Parser *p, size_t ahead);
bool p_at(const Parser *p, TokenKind k);
/* offset번째 토큰이 이름 word인가 (range, until 같은 문맥 낱말) */
bool p_at_word(const Parser *p, size_t offset, const char *word);
/* 공개 영역 표시 줄인가: 문맥 낱말 pubSOF / pubEOF 하나만 있는 줄. 1 = pubSOF, 2 = pubEOF, 0 = 아님 */
int p_at_pub_marker(const Parser *p);
const Token *p_advance(Parser *p);
bool p_eat(Parser *p, TokenKind k);
/* k가 아니면 code/msg 오류(현재 토큰 위치)를 내고 거짓 */
bool p_expect(Parser *p, TokenKind k, const char *code, const char *msg);
void p_error(Parser *p, Span at, const char *code, const char *fmt, ...) BBN_PRINTF(4, 5);
void p_skip_newlines(Parser *p);
NodeId p_node(Parser *p, NodeKind kind, Span span);
Node *p_get(Parser *p, NodeId id);
/* 자식 연결. 값 인자가 먼저 계산되므로 p_set_a(p, n, p_expr(p))처럼 써도 안전하다.
 * (p_get(p, n)->a = p_expr(p) 는 p_expr이 노드 배열을 늘리면 옛 주소에 쓰게 되어 안 된다) */
void p_set_a(Parser *p, NodeId id, NodeId v);
void p_set_b(Parser *p, NodeId id, NodeId v);
void p_set_c(Parser *p, NodeId id, NodeId v);
void p_set_list(Parser *p, NodeId id, const NodeVec *v);
Span p_join(Span a, Span b);
/* 중괄호 균형을 맞추며 depth 0의 NEWLINE 뒤(또는 '}' 앞)까지 건너뛴다 */
void p_sync_statement(Parser *p);

/* 깊이 하나 들어간다. 한계를 넘으면 P0023을 (한 번만) 내고 거짓. 성공하면 나올 때 p_leave. */
bool p_enter(Parser *p, Span at);
void p_leave(Parser *p);

/* parse_type.c */
bool p_at_type_start(const Parser *p);
NodeId p_type(Parser *p, bool allow_fail, bool allow_void);

/* parse_item.c */
NodeId p_item(Parser *p);
/* std 시그니처 한 줄: 본문 없는 N_FUNC (FF_EXTERN, c = use) */
NodeId p_extern_item(Parser *p, NodeId use);

/* parse_stmt.c */
NodeId p_block(Parser *p);

/* parse_expr.c */
NodeId p_expr(Parser *p);
/* '(' 다음부터 ')'까지 인자 목록 */
void p_args(Parser *p, NodeId call);

#endif
