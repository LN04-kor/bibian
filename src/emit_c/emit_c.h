/* emit_c: IR → C11 파일 하나 (런타임을 앞에 붙인다).
 *
 * - 생성 이름은 모두 bbn_ 접두사나 v<번호>, f_<필드>로 사용자 이름과 겹치지 않는다.
 * - 정수 연산은 넘침, 0 나누기, 배열·문자열 위치는 범위를 검사하고, 어기면
 *   "<path>:<line>:<col>: runtime error: <message>"를 쓰고 종료 코드 101로 끝난다.
 * - 소유 타입마다 해제(bbn_free_<T>)와 깊은 복사(bbn_copy_<T>) 함수를 만든다.
 *   Drop이 있는 구조체는 살아 있음 표시(bbn_live)를 품어, 옮겨진(0으로 채운) 값에는 Drop을 부르지 않는다.
 * - 생성 C는 -std=c11 -Wall -Werror로 경고 없이 컴파일된다 (GCC, Clang). */
#ifndef BBN_EMIT_C_H
#define BBN_EMIT_C_H

#include "lower/lower.h"

void emit_c(const Ir *ir, Buf *out);

#endif
