/* doctor: bbnc가 동작하는 데 필요한 것 점검 (bbnc doctor [--fix]) */
#ifndef BBN_DOCTOR_H
#define BBN_DOCTOR_H

#include <stdbool.h>

/* 점검 화면을 출력한다. fix면 빠진 C 컴파일러를 설치한다(yes면 묻지 않음).
 * 종료 코드: 모두 정상 0, 빠진 것이 있으면 1 */
int doctor_run(bool fix, bool yes);

/* 작은 bibian 프로그램을 이 bbnc로 컴파일하고 실행해 본다. 성공 0.
 * 실패하면 *detail에 한 줄 이유(bbn_malloc, 호출자가 free) */
int doctor_smoke(char **detail);

#endif
