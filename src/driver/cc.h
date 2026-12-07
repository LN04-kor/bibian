/* cc: bbnc가 쓸 C 컴파일러 찾기와 실패 분류 */
#ifndef BBN_CC_H
#define BBN_CC_H

#include <stdbool.h>
#include <stdio.h>

/* 찾는 순서: BBN_CC → (Windows) <MSYS2_ROOT 또는 C:\msys64>\ucrt64\bin\gcc.exe → cc, gcc, clang.
 * 찾은 이름이나 경로(bbn_malloc). BBN_CC가 있으면 찾지 못해도 그 값을 돌려준다(오류에 이름이 나오게).
 * 없으면 NULL. 전체 경로면 proc_use_tool_dir로 자식 PATH 앞에 그 폴더를 붙인다. */
char *cc_find(void);

typedef enum {
    CC_FAIL_MISSING,   /* 컴파일러를 실행할 수 없다 */
    CC_FAIL_HEADERS,   /* C 표준 라이브러리 헤더가 없다 */
    CC_FAIL_TOOLCHAIN, /* 컴파일러 설치가 깨졌다 (ld, cc1, crt1.o, libc, DLL 없음) */
    CC_FAIL_WRITE,     /* 출력 파일을 쓸 수 없다 (권한, 폴더 없음, 폴더 이름, 사용 중) */
    CC_FAIL_NO_SPACE,  /* 디스크가 가득 찼다 */
    CC_FAIL_XCODE,     /* macOS: 명령줄 도구가 없다 */
    CC_FAIL_CRASHED,   /* 컴파일러가 비정상 종료 (신호, 메모리 부족, internal compiler error) */
    CC_FAIL_OPTION,    /* 컴파일러가 옵션을 거부 (BBN_CFLAGS, 오래된 컴파일러, C 컴파일러가 아님) */
    CC_FAIL_BLOCKED,   /* Windows: 만든 프로그램 실행이 보안 기능에 막혔다 */
    CC_FAIL_NOEXEC,    /* POSIX: 만든 프로그램을 시작할 수 없다 (noexec 임시 폴더 등) */
    CC_FAIL_UNKNOWN,   /* 원인을 가릴 근거가 없다. 버그라고 단정하지 않는다 */
    CC_FAIL_BUG,       /* 컴파일러가 생성한 C(main.c)를 가리키는 오류를 냈다: bbnc 버그 */
} CcFail;

/* start_rc: 컴파일러 proc_run_capture 결과(-1 시작 실패), os_error: 그때의 OS 오류,
 * stderr_text: 컴파일러 표준 오류, ran_output: 컴파일은 성공했고 결과 실행을 시작하지 못했다,
 * run_os_error: 그때의 OS 오류 (Windows GetLastError, POSIX errno).
 * 원칙: 버그는 근거(생성한 main.c를 가리키는 진단, 정의되지 않은 심볼)가 있을 때만. 나머지는 환경 쪽이거나 UNKNOWN. */
CcFail cc_classify(int start_rc, int os_error, const char *stderr_text, bool ran_output, int run_os_error);

/* 분류에 맞는 오류 메시지 (영어, 여러 줄). BBN_CC·BBN_CFLAGS가 있으면 그 사실도 덧붙인다. */
void cc_explain(CcFail f, const char *cc, FILE *out);

#endif
