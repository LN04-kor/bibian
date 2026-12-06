/* proc: 플랫폼별 프로세스 실행과 임시 폴더 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE /* macOS는 이것 없이 mkdtemp를 숨긴다 */
#endif
#endif

#include "driver/proc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)

#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <process.h>
#include <windows.h>

/* _spawnvp는 인자를 공백으로 이어 붙이므로 공백·따옴표가 있는 인자는 직접 감싼다
 * (CommandLineToArgvW 규칙). */
static char *quote_arg(const char *a) {
    if (*a && !strpbrk(a, " \t\"")) return NULL;
    size_t n = strlen(a);
    char *q = malloc(n * 2 + 3);
    if (!q) return NULL;
    char *p = q;
    *p++ = '"';
    size_t slashes = 0;
    for (const char *s = a;; s++) {
        if (*s == '\\') {
            slashes++;
            continue;
        }
        if (*s == '"' || *s == '\0') {
            /* 따옴표나 끝 앞의 역슬래시는 두 배로 */
            for (size_t k = 0; k < slashes * 2; k++) *p++ = '\\';
            slashes = 0;
            if (*s == '\0') break;
            *p++ = '\\';
            *p++ = '"';
            continue;
        }
        for (size_t k = 0; k < slashes; k++) *p++ = '\\';
        slashes = 0;
        *p++ = *s;
    }
    *p++ = '"';
    *p = '\0';
    return q;
}

static int spawn_wait(char *const argv[], int *os_error) {
    size_t n = 0;
    while (argv[n]) n++;
    char **q = calloc(n + 1, sizeof *q);
    char **own = calloc(n + 1, sizeof *own);
    if (!q || !own) {
        free(q);
        free(own);
        return -1;
    }
    for (size_t i = 0; i < n; i++) {
        own[i] = quote_arg(argv[i]);
        q[i] = own[i] ? own[i] : argv[i];
    }
    fflush(stdout);
    fflush(stderr);
    intptr_t rc = _spawnvp(_P_WAIT, argv[0], (const char *const *)q);
    if (rc < 0 && os_error) *os_error = (int)_doserrno;
    for (size_t i = 0; i < n; i++) free(own[i]);
    free(own);
    free(q);
    return rc < 0 ? -1 : (int)rc;
}

int proc_temp_dir(char *out, size_t cap) {
    char base[MAX_PATH + 1];
    DWORD len = GetTempPathA(sizeof base, base);
    if (len == 0 || len > MAX_PATH) return -1;
    for (unsigned i = 0; i < 1000; i++) {
        int w = snprintf(out, cap, "%sbbnc-%lu-%u", base, (unsigned long)GetCurrentProcessId(), i);
        if (w < 0 || (size_t)w >= cap) return -1;
        if (_mkdir(out) == 0) return 0;
    }
    return -1;
}

void proc_remove_dir(const char *path) {
    _rmdir(path);
}

const char *proc_exe_suffix(void) {
    return ".exe";
}

void proc_use_tool_dir(const char *tool) {
    const char *slash = NULL;
    for (const char *p = tool; *p; p++)
        if (*p == '\\' || *p == '/') slash = p;
    if (!slash) return;
    const char *old = getenv("PATH");
    size_t dlen = (size_t)(slash - tool), olen = old ? strlen(old) : 0;
    char *env = malloc(5 + dlen + 1 + olen + 1);
    if (!env) return;
    memcpy(env, "PATH=", 5);
    memcpy(env + 5, tool, dlen);
    env[5 + dlen] = ';';
    if (old) memcpy(env + 6 + dlen, old, olen);
    env[6 + dlen + olen] = '\0';
    _putenv(env); /* _putenv는 복사본을 저장한다 */
    free(env);
}

const char *proc_default_cc(void) {
    return "gcc";
}

#else

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int spawn_wait(char *const argv[], int *os_error) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid;
    int err = posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ);
    if (err != 0) {
        if (os_error) *os_error = err;
        return -1;
    }
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

int proc_temp_dir(char *out, size_t cap) {
    const char *base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    int w = snprintf(out, cap, "%s/bbnc-XXXXXX", base);
    if (w < 0 || (size_t)w >= cap) return -1;
    return mkdtemp(out) ? 0 : -1;
}

void proc_remove_dir(const char *path) {
    rmdir(path);
}

const char *proc_exe_suffix(void) {
    return "";
}

void proc_use_tool_dir(const char *tool) {
    (void)tool;
}

const char *proc_default_cc(void) {
    return "cc";
}

#endif

#if defined(_WIN32)
#define P_DUP _dup
#define P_DUP2 _dup2
#define P_CLOSE _close
#define P_OPEN_W(path) _open((path), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE)
#else
#define P_DUP dup
#define P_DUP2 dup2
#define P_CLOSE close
#define P_OPEN_W(path) open((path), O_WRONLY | O_CREAT | O_TRUNC, 0644)
#endif

/* fd를 path 파일로 돌리고 원래 fd 복사본을 돌려준다. 실패하면 -1 (돌리지 않음) */
static int redirect_fd(int target, const char *path) {
    if (!path) return -1;
    int fd = P_OPEN_W(path);
    if (fd < 0) return -1;
    int saved = P_DUP(target);
    P_DUP2(fd, target);
    P_CLOSE(fd);
    return saved;
}

static void restore_fd(int target, int saved) {
    if (saved < 0) return;
    P_DUP2(saved, target);
    P_CLOSE(saved);
}

int proc_run_redirect(char *const argv[], const char *stdout_path, const char *stderr_path, int *os_error) {
    if (os_error) *os_error = 0;
    fflush(stdout);
    fflush(stderr);
    int so = redirect_fd(1, stdout_path);
    int se = redirect_fd(2, stderr_path);
    int rc = spawn_wait(argv, os_error);
    restore_fd(2, se);
    restore_fd(1, so);
    return rc;
}

int proc_run_capture(char *const argv[], const char *stderr_path, int *os_error) {
    return proc_run_redirect(argv, NULL, stderr_path, os_error);
}

int proc_run(char *const argv[]) { return proc_run_capture(argv, NULL, NULL); }

void proc_remove_file(const char *path) {
    remove(path);
}
