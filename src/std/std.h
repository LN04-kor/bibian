/* std: 표준 라이브러리 모듈 표.
 *
 * 모듈 하나는 runtime/std/<모듈>.c 파일 하나다. 빌드가 그 파일들을 bbnc 안에 넣는다 (cmake/embed_std.cmake).
 * 파일 안의 "//bbn <시그니처>" 줄이 bibian 함수 머리이고, 바로 아래에 C 구현
 * bbn_std_<모듈>_<이름>(const char *bbn_where, ...)이 온다. "//bbn intrinsic <이름>"은 컴파일러 고유 함수
 * (Print, PrintLn)가 이 모듈에 속한다는 뜻이다. 규약은 docs/superpowers/specs/2026-12-07-std-modules-design.md 6절. */
#ifndef BBN_STD_H
#define BBN_STD_H

#include <stdbool.h>

#include "base/base.h"
#include "parse/ast.h"

int std_module_count(void);
/* 모듈 이름 (파일 이름에서 .c를 뗀 것, 예 "fs") */
const char *std_module_name(int m);
/* 모듈 C 소스 전체 (NUL로 끝난다) */
const char *std_module_source(int m);
/* 이름으로 찾는다. 없으면 -1 */
int std_module_find(const char *name);
/* intrinsic이 아닌 "//bbn " 줄의 시그니처를 한 줄씩(끝에 '\n') out에 붙인다 */
void std_signatures(int m, Buf *out);
/* "//bbn intrinsic <name>" 줄이 있는가 */
bool std_has_intrinsic(int m, const char *name);

/* intrinsic이거나 시그니처가 있는 함수 이름인가 */
bool std_has_function(int m, const char *name);

/* use std::<m> 노드가 가리키는 모듈 번호. std 모듈 use가 아니거나 없는 모듈이면 -1 */
int std_use_module(const Ast *ast, const Interner *in, NodeId use);

/* AST의 use std::<m>마다(모듈마다 한 번) 그 시그니처를 가상 파일 "<std::m>"로 읽어
 * 본문 없는 함수(N_FUNC, FF_EXTERN, c = 그 N_USE)로 AST 끝에 붙인다. 없는 모듈은 건너뛴다 (resolve가 알린다). */
void std_attach(Arena *arena, Ast *ast, SourceMap *sm, Interner *in, Diags *diags);

#endif
