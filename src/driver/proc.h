/* proc: C 컴파일러와 생성된 프로그램 실행, 임시 폴더. 플랫폼 차이는 proc.c 안에만 둔다. */
#ifndef BBN_PROC_H
#define BBN_PROC_H

#include <stddef.h>

/* argv[0]을 PATH에서 찾아 실행하고 끝날 때까지 기다린다. 표준 입출력은 물려준다.
 * 종료 코드를 돌려준다. 시그널로 끝나면 128+번호, 실행 자체를 못 하면 -1. */
int proc_run(char *const argv[]);

/* proc_run과 같되 표준 오류를 stderr_path 파일로 받는다(NULL이면 물려준다).
 * 시작하지 못하면 -1이고 *os_error에 OS 오류 번호(POSIX errno, Windows GetLastError 값). */
int proc_run_capture(char *const argv[], const char *stderr_path, int *os_error);

/* proc_run_capture와 같되 표준 출력도 stdout_path 파일로 받는다(NULL이면 물려준다). */
int proc_run_redirect(char *const argv[], const char *stdout_path, const char *stderr_path, int *os_error);

/* 새 임시 폴더를 만들어 경로를 out에 쓴다. 성공 0, 실패 -1. */
int proc_temp_dir(char *out, size_t cap);

/* 파일 하나 지우기, 빈 폴더 지우기 (실패는 무시) */
void proc_remove_file(const char *path);
void proc_remove_dir(const char *path);

/* 실행 파일 확장자 ("" 또는 ".exe") */
const char *proc_exe_suffix(void);

/* Windows: 컴파일러를 전체 경로로 지정했으면(BBN_CC) 그 폴더를 자식 프로세스의 PATH 앞에 붙인다.
 * MSYS2 gcc는 cc1, as 등이 쓰는 DLL을 PATH에서 찾기 때문이다. 다른 플랫폼에서는 아무것도 하지 않는다. */
void proc_use_tool_dir(const char *tool);

/* 기본 C 컴파일러 이름 ("cc", Windows는 "gcc") */
const char *proc_default_cc(void);

#endif
