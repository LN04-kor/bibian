/* install: bbnc setup / bbnc uninstall */
#ifndef BBN_INSTALL_H
#define BBN_INSTALL_H

#include <stdbool.h>

typedef struct {
    const char *prefix; /* NULL이면 sys_default_prefix() */
    bool yes;           /* 확인 질문에 모두 예 */
    bool modify_path;   /* PATH와 셸 설정 파일을 바꾼다 */
    bool installer;     /* Windows 설치기가 불렀다: 복사 생략, PATH 변경은 묻지 않음, 기록에 installer=inno, uninstall 넘김 안 함 */
    bool install_cc;    /* C 컴파일러가 없으면 설치를 제안한다 (--no-install-cc면 false) */
} InstallOptions;

/* 종료 코드: 0 성공, 1 실패 */
int setup_run(const InstallOptions *o);
int uninstall_run(const InstallOptions *o);

#endif
