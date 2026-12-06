/* cc_fix: (doctor --fix) C 컴파일러 설치 계획과 실행. 찾기는 cc.h */
#ifndef BBN_CC_FIX_H
#define BBN_CC_FIX_H

#include <stdbool.h>


/* ---------- doctor --fix: 설치 계획 (순수 함수, 단위 테스트 대상) ---------- */

typedef enum { CC_OS_LINUX, CC_OS_MACOS, CC_OS_WINDOWS } CcOs;

typedef struct {
    CcOs os;
    bool apt, dnf, pacman, zypper, apk; /* Linux 패키지 관리자 */
    bool root, sudo, doas;              /* Linux: root인가, sudo/doas가 있는가 */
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
