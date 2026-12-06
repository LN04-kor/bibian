/* install: bbnc self install / self uninstall */
#ifndef BBN_INSTALL_H
#define BBN_INSTALL_H

#include <stdbool.h>

typedef struct {
    const char *prefix; /* NULL이면 sys_default_prefix() */
    bool yes;           /* 확인 질문에 모두 예 */
    bool modify_path;   /* PATH와 셸 설정 파일을 바꾼다 */
} InstallOptions;

/* 종료 코드: 0 성공, 1 실패 */
int install_run(const InstallOptions *o);
int uninstall_run(const InstallOptions *o);

#endif
