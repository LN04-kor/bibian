/* lex: 원본 → 토큰. 줄바꿈 규칙(설계 6.1)에 따라 NEWLINE 토큰을 넣는다. */
#ifndef BBN_LEX_H
#define BBN_LEX_H

#include "base/base.h"

typedef enum {
#define TOK(name, text) TK_##name,
#define KW(name, text) TK_##name,
#define PUNCT(name, text) TK_##name,
#include "lex/tokens.def"
#undef TOK
#undef KW
#undef PUNCT
    TK_COUNT
} TokenKind;

typedef struct {
    TokenKind kind;
    Span span;
    /* NAME: 이름, INT·FLOAT: 원문('_' 포함), CHAR·STR: 이스케이프를 푼 값, 그 밖: 0 */
    Sym sym;
} Token;

typedef struct {
    Token *items; /* 아레나에 있다. 마지막은 항상 TK_EOF */
    size_t len;
} TokenList;

TokenList lex_file(Arena *arena, const SourceMap *sm, uint32_t file, Interner *in, Diags *diags);

/* 덤프 이름 ("NAME", "ARROW" 등) */
const char *token_kind_name(TokenKind k);
/* 키워드·기호의 철자, 그 밖은 NULL */
const char *token_kind_text(TokenKind k);
/* 정수 리터럴 원문(10진, 0x 16진, 0b 2진, '_' 포함)의 값. uint64를 넘으면 false */
bool lex_int_value(const char *s, uint64_t *out);

/* 한 줄에 토큰 하나: "<line>:<col> <KIND> [값]" */
void lex_dump(const TokenList *toks, const SourceMap *sm, const Interner *in, Buf *out);

#endif
