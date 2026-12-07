/* parse: 토큰 → AST (재귀 하강) */
#ifndef BBN_PARSE_H
#define BBN_PARSE_H

#include "parse/ast.h"

/* 오류는 diags에 모으고 끝까지 진행한다. 결과는 arena에 있다. */
Ast *parse_file(Arena *arena, const TokenList *toks, const Interner *in, Diags *diags);

/* std 시그니처 토큰(한 줄에 "<타입> <이름>(<매개변수>)" 하나)을 본문 없는 N_FUNC(FF_EXTERN, c = use)로
 * 읽어 ast의 N_FILE 목록 끝에 붙인다. ast의 배열은 arena에 새로 만든다. */
void parse_externs(Arena *arena, Ast *ast, const TokenList *toks, const Interner *in, Diags *diags, NodeId use);
/* 다른 .bbn 파일(use "geo.bbn")의 항목을 읽어 루트 N_FILE 목록 끝에 붙인다. 항목의 위치(span.file)가 파일을 가른다.
 * 파일마다 AST 전체를 복사하지 않도록 파서 하나를 끝까지 쓴다:
 *   begin → (file → 노드 보기·고치기)* → end (end가 ast를 새 배열로 바꾼다).
 * parse_more_node가 돌려준 주소는 다음 parse_more_file 전까지만 유효하다. */
typedef struct ParseMore ParseMore;
ParseMore *parse_more_begin(const Ast *ast, const Interner *in, Diags *diags);
void parse_more_file(ParseMore *m, const TokenList *toks);
size_t parse_more_item_count(const ParseMore *m);
NodeId parse_more_item(const ParseMore *m, size_t i);
Node *parse_more_node(ParseMore *m, NodeId id);
NodeId parse_more_child(const ParseMore *m, const Node *n, uint32_t i);
void parse_more_end(ParseMore *m, Arena *arena, Ast *ast);

#endif
