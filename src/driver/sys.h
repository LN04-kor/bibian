/* sys: 설치에 필요한 운영체제 호출. 플랫폼 차이는 sys_posix.c, sys_win.c 안에만 둔다.
 * 경로는 모두 UTF-8이다 (Windows는 bbnc.manifest의 activeCodePage=UTF-8로 A 계열 API가 UTF-8을 받는다).
 * char*를 돌려주는 함수는 bbn_malloc으로 할당하며 호출자가 free한다. 실패하면 NULL. */
#ifndef BBN_SYS_H
#define BBN_SYS_H

#include <stdbool.h>
#include <stddef.h>

/* 지금 실행 중인 bbnc의 절대 경로 */
char *sys_self_path(void);
/* 사용자 홈 폴더 (POSIX $HOME, Windows %USERPROFILE%) */
char *sys_home(void);
/* 기본 설치 prefix: POSIX ~/.local, Windows %LOCALAPPDATA%\Programs\bibian */
char *sys_default_prefix(void);
/* 상대 경로를 현재 폴더 기준 절대 경로로 (파일이 없어도 된다) */
char *sys_absolute(const char *path);
/* 경로 구분자 ('/' 또는 '\\') */
char sys_sep(void);

bool sys_exists(const char *path);
bool sys_is_file(const char *path);
/* Visit directory entries. A missing directory is empty. Returns -1 on other failures. */
int sys_each_entry(const char *path, void (*visit)(const char *, void *), void *context);
/* 같은 파일인가 (둘 다 있어야 true) */
bool sys_same_file(const char *a, const char *b);
/* 폴더를 상위까지 만든다. 성공 0 */
int sys_mkdirs(const char *dir);
/* 파일 쓰기: 같은 폴더의 임시 파일에 쓰고 바꿔치기. 성공 0 */
int sys_write_file(const char *path, const char *data, size_t len);
/* 파일 지우기. 없으면 성공. 성공 0 */
int sys_remove(const char *path);

/* 실행 파일 복사: to와 같은 폴더의 임시 이름에 복사 → 실행 권한(0755) → macOS 격리 속성 제거 → to로 바꿔치기.
 * Windows에서 to가 실행 중이면 to를 to.old로 옮긴 뒤 바꿔치기한다. 성공 0 */
int sys_copy_exe(const char *from, const char *to);
/* 실행 파일 지우기. Windows에서 실행 중(자기 자신 포함)이면 .old로 옮기고, 이 프로세스가 끝난 뒤
 * 숨은 cmd가 그 파일과 빈 폴더 dirs(NULL로 끝남)를 지우게 한다. *deferred에 그 여부. 성공 0 */
int sys_remove_exe(const char *path, const char *const *dirs, bool *deferred);

/* PATH에서 실행 파일 찾기 (Windows는 .exe를 붙여 본다). 없으면 NULL */
char *sys_which(const char *name);
/* Search only PATH, including on Windows. */
char *sys_which_on_path(const char *name);

bool sys_stdin_is_tty(void);
/* POSIX: 유효 사용자가 root인가. Windows false */
bool sys_is_root(void);
/* question에 [y/N]을 붙여 묻는다. assume_yes면 묻지 않고 true(질문과 "yes (-y)"를 출력).
 * 표준 입력이 터미널이 아니면 묻지 않고 false. default_yes면 빈 입력을 yes로 본다([Y/n]). */
bool sys_ask(const char *question, bool assume_yes, bool default_yes);

/* Windows 사용자 환경 변수 (HKCU\Environment). 다른 플랫폼에서는 get NULL, set/unset -1.
 * set은 기존 값의 형식(REG_SZ/REG_EXPAND_SZ)을 유지하고, 새 값이면 '%'가 있을 때 REG_EXPAND_SZ.
 * 바꾼 뒤 WM_SETTINGCHANGE를 보내 새로 여는 터미널이 읽게 한다. */
/* get: 0 있음(*out = 값), 1 없음(*out = NULL), -1 읽기 실패. 실패를 "없음"으로 보면 PATH를 통째로 덮어쓰게 된다 */
int sys_user_env_get(const char *name, char **out);
int sys_user_env_set(const char *name, const char *value);
int sys_user_env_unset(const char *name);

/* 이 프로세스(와 자식 프로세스)의 환경 변수 설정 */
void sys_setenv(const char *name, const char *value);

/* 현재 폴더 바꾸기. 성공 0 */
int sys_chdir(const char *dir);
/* 콘솔 준비: Windows는 출력 코드 페이지를 UTF-8로 */
void sys_console_init(void);

#endif
