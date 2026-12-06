/* cc_fix: bbnc가 쓸 C 컴파일러 찾기와 (doctor --fix) 설치 제안 */
#ifndef BBN_CC_FIX_H
#define BBN_CC_FIX_H

#include <stdbool.h>

/* 쓸 수 있는 C 컴파일러를 찾는다: BBN_CC, 기본(cc, Windows gcc), 그다음 대안
 * (POSIX gcc, clang / Windows MSYS2 UCRT64 gcc.exe). 찾으면 경로나 이름(bbn_malloc), 없으면 NULL.
 * *persist: BBN_CC 없이는 bbnc가 그 컴파일러를 고르지 못하므로 사용자 설정으로 남겨야 하면 true. */
char *cc_find(bool *persist);

/* 설치 중 C 컴파일러 준비. 찾으면 "C compiler: ..."를 출력하고 0.
 * *persist_cc: 사용자 BBN_CC로 남겨야 할 값 (bbn_malloc, 필요 없으면 NULL). 이 프로세스의 BBN_CC도 맞춘다.
 * 없으면 설치를 제안하고(yes면 묻지 않음) 그래도 없으면 1. */
int cc_ensure(bool yes, char **persist_cc);

/* ---------- doctor --fix: 설치 계획 (순수 함수, 단위 테스트 대상) ---------- */

typedef enum { CC_OS_LINUX, CC_OS_MACOS, CC_OS_WINDOWS } CcOs;

typedef struct {
    CcOs os;
    bool apt, dnf, pacman, zypper, apk; /* Linux 패키지 관리자 */
    bool root, sudo;                    /* Linux: root인가, sudo가 있는가 */
    bool winget;                        /* Windows */
    const char *msys_bash;              /* Windows: <MSYS2>\usr\bin\bash.exe (설치 전이어도 예정 경로) */
    bool msys_installed;                /* Windows: msys_bash가 있다 */
} CcProbe;

#define CC_MAX_STEPS 3
#define CC_MAX_ARGS 10

typedef struct {
    int nsteps;
    const char *steps[CC_MAX_STEPS][CC_MAX_ARGS]; /* NULL로 끝나는 argv. 문자열은 리터럴이나 probe 소유 */
    bool msys_env;      /* Windows pacman 단계: MSYSTEM=UCRT64로 실행 */
    bool rerun_after;   /* macOS: 설치 창을 띄우기만 한다. 끝나면 다시 실행해야 한다 */
    const char *manual; /* nsteps == 0: 사람이 할 일 */
} CcPlan;

CcPlan cc_plan(const CcProbe *probe);

/* doctor --fix: 계획을 보여 주고 묻고(yes면 묻지 않음) 실행한다. 실행한 뒤 컴파일러를 찾으면 0 */
int cc_fix_run(bool yes);

#endif
