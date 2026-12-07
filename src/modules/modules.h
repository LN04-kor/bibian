/* 사용자 라이브러리 파일 불러오기: use "geo.bbn"을 따라 .bbn 파일을 읽어 같은 AST에 붙인다.
 *
 * 규칙 (docs/superpowers/specs/2026-12-07-user-modules-design.md):
 *   - 경로는 use를 쓴 파일이 있는 폴더 기준이다. 구분자는 '/'만, 절대 경로는 안 된다. 끝은 '.bbn'.
 *   - 라이브러리 이름은 파일 이름에서 '.bbn'을 뺀 것이고 이름 규칙(영문, 숫자, '_')을 따라야 한다.
 *   - 같은 파일은 여러 곳에서 가져와도 한 번만 읽는다. 서로 가져오는 순환은 오류다.
 * 진단: R0017 읽을 수 없음, R0018 라이브러리 이름으로 쓸 수 없는 파일 이름, R0019 경로 형식, R0021 순환.
 * N_USE(UF_FILE)의 name에 라이브러리 이름, c에 불러온 파일 번호 + 1을 채운다. */
#ifndef BBN_MODULES_H
#define BBN_MODULES_H

#include "parse/ast.h"

void modules_load(Arena *arena, Ast *ast, SourceMap *sm, Interner *in, Diags *diags);

/* 불러온 파일의 번호 (N_USE의 c - 1). 불러오지 못했으면 UINT32_MAX */
uint32_t modules_use_file(const Ast *ast, NodeId use);

#endif
