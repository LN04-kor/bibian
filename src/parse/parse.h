/* parse: 토큰 → AST (재귀 하강) */
#ifndef BBN_PARSE_H
#define BBN_PARSE_H

#include "parse/ast.h"

/* 오류는 diags에 모으고 끝까지 진행한다. 결과는 arena에 있다. */
Ast *parse_file(Arena *arena, const TokenList *toks, const Interner *in, Diags *diags);

/* std 시그니처 토큰(한 줄에 "<타입> <이름>(<매개변수>)" 하나)을 본문 없는 N_FUNC(FF_EXTERN, c = use)로
 * 읽어 ast의 N_FILE 목록 끝에 붙인다. ast의 배열은 arena에 새로 만든다. */
void parse_externs(Arena *arena, Ast *ast, const TokenList *toks, const Interner *in, Diags *diags, NodeId use);

#endif
