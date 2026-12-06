/* 소유 검사 1: 이동 (Spec 6.4, 6.5, 6.7).
 *
 * 규칙:
 *   - 변수마다 상태 하나: 살아 있음 / 옮겨짐 / 해제됨.
 *     `b <- a`, `F(<-a)`는 a를 옮기고, `free(a)`는 a를 해제한다. 그 뒤 a를 쓰면 O0001.
 *     `=` 또는 `<-`로 새 값을 대입하면 다시 살아난다.
 *   - 분기: 갈래마다 따라간 뒤 합친다. 한쪽에서만 옮겨도 옮겨진 것으로 본다.
 *     return/break/continue로 끝난 갈래는 합치지 않는다.
 *   - 반복: 두 번 따라간다 (처음 상태, 처음 + 한 바퀴 뒤 상태). 두 번째에서만 나는 오류는
 *     "(moved in a previous iteration)"으로 알린다.
 *   - `try F(<-a) or ...`가 실패하면 a는 옮겨지지 않은 것으로 본다 (실패한 try는 흔적을 남기지 않는다).
 *   - 매개변수 `T s <-`와 호출 `F(<-a)`의 표시가 서로 달라야 하면 오류. `<-` 매개변수는 소유 타입만.
 *   - 필드·원소만 따로 옮길 수 없다.
 *   - 빌림 (작업 8): 표시 없는 매개변수는 읽기 전용 (대입, mut 메서드, Push: O0010), 옮기기·해제 금지 (O0012),
 *     빌린 값이나 필드·원소를 그대로 return하면 숨은 복사라 O0011.
 *   - mut: mut 아닌 메서드는 필드를 바꾸거나 mut 형제 메서드를 부를 수 없다 (O0013).
 *   - 리터럴 칸과 Push: 이름 붙은 소유 값은 '<-'로만 넣는다 (O0007), 소유하지 않는 값에 '<-'는 O0008.
 *   - 실패 안전: <- 매개변수를 바꾼 뒤 닿을 수 있는 return Fail / or 없는 try는 O0020.
 *   - 경고: '='로 깊은 복사해 만든 지역 변수를 한 번도 바꾸지 않으면 W0001. */
#ifndef BBN_OWN_H
#define BBN_OWN_H

#include "types/types.h"

void own_check(const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm, const Interner *in,
               Diags *diags);

/* bbnc copies: 깊은 복사('=')와 이동('<-', 지역 변수 return) 위치를 소스 순서로 한 줄씩 쓴다.
 * 형식: "<path>:<line>:<col>: copy 'a' (Student)" / "<path>:<line>:<col>: move 'a'" */
void report_copies(const Ast *ast, const Resolved *res, const Typed *typed, const SourceMap *sm,
                   const Interner *in, Buf *out);

#endif
