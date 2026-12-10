/* sys: Windows. bbnc.manifest의 activeCodePage=UTF-8 덕분에 A 계열 API가 UTF-8 경로를 받는다
 * (Windows 10 1903 이상). 레지스트리 값도 A 계열로 읽고 쓰면 UTF-8로 변환된다. */
#if defined(_WIN32)

#include "driver/sys.h"

#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "base/base.h"

static char *sdup(const char *s) {
    size_t n = strlen(s);
    char *r = bbn_malloc(n + 1);
    memcpy(r, s, n + 1);
    return r;
}

static char *join(const char *a, const char *b) {
    size_t an = strlen(a), bn = strlen(b);
    char *r = bbn_malloc(an + bn + 2);
    memcpy(r, a, an);
    size_t k = an;
    if (k == 0 || (r[k - 1] != '\\' && r[k - 1] != '/')) r[k++] = '\\';
    memcpy(r + k, b, bn + 1);
    return r;
}

static char *env_dup(const char *name) {
    const char *v = getenv(name);
    return v && *v ? sdup(v) : NULL;
}

bool sys_is_file(const char *path) {
    DWORD attrs = GetFileAttributesA(path);
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

int sys_each_entry(const char *path, void (*visit)(const char *, void *), void *context) {
    char *pattern = join(path, "*");
    WIN32_FIND_DATAA entry;
    HANDLE dir = FindFirstFileA(pattern, &entry);
    DWORD error = dir == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    free(pattern);
    if (dir == INVALID_HANDLE_VALUE)
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
    do {
        visit(entry.cFileName, context);
    } while (FindNextFileA(dir, &entry));
    error = GetLastError();
    return FindClose(dir) && error == ERROR_NO_MORE_FILES ? 0 : -1;
}

char sys_sep(void) { return '\\'; }

char *sys_self_path(void) {
    char buf[32768];
    DWORD n = GetModuleFileNameA(NULL, buf, sizeof buf);
    if (n == 0 || n >= sizeof buf) return NULL;
    return sdup(buf);
}

char *sys_home(void) { return env_dup("USERPROFILE"); }

char *sys_default_prefix(void) {
    char *l = env_dup("LOCALAPPDATA");
    if (!l) return NULL;
    char *r = join(l, "Programs\\bibian");
    free(l);
    return r;
}

char *sys_absolute(const char *path) {
    char buf[32768];
    DWORD n = GetFullPathNameA(path, sizeof buf, buf, NULL);
    if (n == 0 || n >= sizeof buf) return NULL;
    return sdup(buf);
}

bool sys_exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

bool sys_same_file(const char *a, const char *b) {
    HANDLE x = CreateFileA(a, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);
    HANDLE y = CreateFileA(b, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);
    bool same = false;
    BY_HANDLE_FILE_INFORMATION ix, iy;
    if (x != INVALID_HANDLE_VALUE && y != INVALID_HANDLE_VALUE && GetFileInformationByHandle(x, &ix) &&
        GetFileInformationByHandle(y, &iy))
        same = ix.dwVolumeSerialNumber == iy.dwVolumeSerialNumber && ix.nFileIndexHigh == iy.nFileIndexHigh &&
               ix.nFileIndexLow == iy.nFileIndexLow;
    if (x != INVALID_HANDLE_VALUE) CloseHandle(x);
    if (y != INVALID_HANDLE_VALUE) CloseHandle(y);
    return same;
}

int sys_mkdirs(const char *dir) {
    char *p = sdup(dir);
    size_t start = (p[0] && p[1] == ':') ? 3 : 1; /* C:\ 다음부터 */
    if (p[0] == '\\' && p[1] == '\\') start = 2;  /* \\server\share */
    for (size_t i = start; p[i]; i++) {
        if (p[i] != '\\' && p[i] != '/') continue;
        char c = p[i];
        p[i] = '\0';
        if (!CreateDirectoryA(p, NULL) && GetLastError() != ERROR_ALREADY_EXISTS && !sys_exists(p)) {
            /* \\server\share 같은 앞부분은 만들 수 없어도 넘어간다 */
        }
        p[i] = c;
    }
    int rc = (CreateDirectoryA(p, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) ? 0 : -1;
    free(p);
    return rc;
}

static char *temp_name(const char *path) {
    size_t n = strlen(path) + 32;
    char *t = bbn_malloc(n);
    snprintf(t, n, "%s.tmp-%lu", path, (unsigned long)GetCurrentProcessId());
    return t;
}

static int write_new(const char *path, const char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int rc = fwrite(data, 1, len, f) == len ? 0 : -1;
    if (fclose(f) != 0) rc = -1;
    return rc;
}

int sys_write_file(const char *path, const char *data, size_t len) {
    char *tmp = temp_name(path);
    int rc = write_new(tmp, data, len);
    if (rc == 0 && !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) rc = -1;
    if (rc != 0) DeleteFileA(tmp);
    free(tmp);
    return rc;
}

int sys_remove(const char *path) {
    if (DeleteFileA(path)) return 0;
    DWORD e = GetLastError();
    return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? 0 : -1;
}

/* 실행 중이라 지울 수 없는 path를 path.old로 옮긴다 (실행 중인 파일도 이름은 바꿀 수 있다) */
static int move_aside(const char *path, char **old_out) {
    size_t n = strlen(path) + 8;
    char *old = bbn_malloc(n);
    snprintf(old, n, "%s.old", path);
    DeleteFileA(old);
    int rc = MoveFileExA(path, old, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
    if (rc == 0 && old_out) *old_out = old;
    else free(old);
    return rc;
}

int sys_copy_exe(const char *from, const char *to) {
    char *data;
    size_t len;
    if (os_read_file(from, &data, &len) != 0) return -1;
    char *tmp = temp_name(to);
    int rc = write_new(tmp, data, len);
    free(data);
    if (rc == 0 && !MoveFileExA(tmp, to, MOVEFILE_REPLACE_EXISTING)) {
        /* to가 실행 중이면 바꿔치기가 안 된다: 옆으로 옮기고 다시 */
        rc = (move_aside(to, NULL) == 0 && MoveFileExA(tmp, to, MOVEFILE_REPLACE_EXISTING)) ? 0 : -1;
    }
    if (rc != 0) DeleteFileA(tmp);
    free(tmp);
    return rc;
}

/* 이 프로세스가 끝난 뒤 file과 빈 폴더들을 지우는 숨은 cmd를 띄운다 */
static void delete_after_exit(const char *file, const char *const *dirs) {
    size_t cap = strlen(file) + 256;
    for (const char *const *d = dirs; d && *d; d++) cap += strlen(*d) + 32;
    char *cmd = bbn_malloc(cap);
    int k = snprintf(cmd, cap, "cmd.exe /d /c ping -n 4 127.0.0.1 >nul & del /f /q \"%s\"", file);
    for (const char *const *d = dirs; d && *d; d++) k += snprintf(cmd + k, cap - (size_t)k, " & rmdir \"%s\"", *d);
    snprintf(cmd + k, cap - (size_t)k, " 2>nul");
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    free(cmd);
}

int sys_remove_exe(const char *path, const char *const *dirs, bool *deferred) {
    *deferred = false;
    if (sys_remove(path) == 0) return 0;
    char *old = NULL;
    if (move_aside(path, &old) != 0) return -1;
    delete_after_exit(old, dirs);
    free(old);
    *deferred = true;
    return 0;
}

char *sys_which(const char *name) {
    char buf[32768];
    if (SearchPathA(NULL, name, ".exe", sizeof buf, buf, NULL)) return sdup(buf);
    return NULL;
}

char *sys_which_on_path(const char *name) {
    const char *path = getenv("PATH");
    if (!path || !*path) return NULL;
    char buf[32768];
    DWORD n = SearchPathA(path, name, ".exe", sizeof buf, buf, NULL);
    return n && n < sizeof buf ? sdup(buf) : NULL;
}

bool sys_stdin_is_tty(void) { return _isatty(_fileno(stdin)) != 0; }

bool sys_is_root(void) { return false; }

bool sys_ask(const char *question, bool assume_yes, bool default_yes) {
    const char *hint = default_yes ? "[Y/n]" : "[y/N]";
    if (assume_yes) {
        printf("%s %s yes (-y)\n", question, hint);
        return true;
    }
    if (!sys_stdin_is_tty()) {
        printf("%s %s no (not a terminal; run with -y to accept)\n", question, hint);
        return false;
    }
    printf("%s %s ", question, hint);
    fflush(stdout);
    char line[64];
    if (!fgets(line, sizeof line, stdin)) return false;
    if (line[0] == '\n' || line[0] == '\r' || line[0] == '\0') return default_yes;
    return line[0] == 'y' || line[0] == 'Y';
}

/* ---------- 사용자 환경 변수 ---------- */

static HKEY open_env(REGSAM access) {
    HKEY k;
    return RegOpenKeyExA(HKEY_CURRENT_USER, "Environment", 0, access, &k) == ERROR_SUCCESS ? k : NULL;
}

static void broadcast_env(void) {
    DWORD_PTR result;
    SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM) "Environment", SMTO_ABORTIFHUNG, 5000,
                        &result);
}

int sys_user_env_get(const char *name, char **out) {
    *out = NULL;
    HKEY k = open_env(KEY_READ);
    if (!k) return -1;
    int result = -1;
    DWORD type, size = 0;
    LONG rc = RegQueryValueExA(k, name, NULL, &type, NULL, &size);
    if (rc == ERROR_FILE_NOT_FOUND) {
        result = 1;
    } else if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        for (int tries = 0; tries < 4; tries++) { /* 두 호출 사이에 값이 커지면 ERROR_MORE_DATA */
            char *buf = bbn_malloc((size_t)size + 2);
            DWORD got = size;
            rc = RegQueryValueExA(k, name, NULL, &type, (BYTE *)buf, &got);
            if (rc == ERROR_SUCCESS) {
                buf[got] = '\0'; /* NUL로 끝나지 않는 값도 있다 */
                *out = buf;
                result = 0;
                break;
            }
            free(buf);
            if (rc != ERROR_MORE_DATA) break;
            size = got > size ? got : size * 2;
        }
    }
    RegCloseKey(k);
    return result;
}

int sys_user_env_set(const char *name, const char *value) {
    HKEY k = open_env(KEY_READ | KEY_WRITE);
    if (!k) return -1;
    DWORD type;
    if (RegQueryValueExA(k, name, NULL, &type, NULL, NULL) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ))
        type = strchr(value, '%') ? REG_EXPAND_SZ : REG_SZ;
    LONG rc = RegSetValueExA(k, name, 0, type, (const BYTE *)value, (DWORD)strlen(value) + 1);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS) return -1;
    broadcast_env();
    return 0;
}

int sys_user_env_unset(const char *name) {
    HKEY k = open_env(KEY_WRITE);
    if (!k) return -1;
    LONG rc = RegDeleteValueA(k, name);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS && rc != ERROR_FILE_NOT_FOUND) return -1;
    broadcast_env();
    return 0;
}

void sys_setenv(const char *name, const char *value) { _putenv_s(name, value); }

int sys_chdir(const char *dir) { return SetCurrentDirectoryA(dir) ? 0 : -1; }

static UINT console_cp_out, console_cp_in;
static void console_restore(void) {
    if (console_cp_out) SetConsoleOutputCP(console_cp_out);
    if (console_cp_in) SetConsoleCP(console_cp_in);
}
static BOOL WINAPI console_ctrl(DWORD type) {
    (void)type;
    console_restore();
    return FALSE;
}

void sys_console_init(void) {
    console_cp_out = GetConsoleOutputCP();
    console_cp_in = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    atexit(console_restore);
    SetConsoleCtrlHandler(console_ctrl, TRUE);
}

#else
typedef int sys_win_unused; /* ISO C: 빈 번역 단위 금지 */
#endif
