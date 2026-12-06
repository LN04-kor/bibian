/* parse: 토큰 → AST (재귀 하강) */
#ifndef BBN_PARSE_H
#define BBN_PARSE_H

#include "parse/ast.h"

/* 오류는 diags에 모으고 끝까지 진행한다. 결과는 arena에 있다. */
Ast *parse_file(Arena *arena, const TokenList *toks, const Interner *in, Diags *diags);

#endif
