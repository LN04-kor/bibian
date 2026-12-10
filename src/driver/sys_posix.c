/* sys: Linux, macOS */
#if !defined(_WIN32)
#define _XOPEN_SOURCE 700 /* realpath, lstat */
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif

#include "driver/sys.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "base/base.h"

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <sys/xattr.h>
#endif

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
    if (k == 0 || r[k - 1] != '/') r[k++] = '/';
    memcpy(r + k, b, bn + 1);
    return r;
}

bool sys_is_file(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int sys_each_entry(const char *path, void (*visit)(const char *, void *), void *context) {
    DIR *dir = opendir(path);
    if (!dir) return errno == ENOENT ? 0 : -1;
    struct dirent *entry;
    do {
        errno = 0;
        entry = readdir(dir);
        if (entry) visit(entry->d_name, context);
    } while (entry);
    int rc = errno ? -1 : 0;
    return closedir(dir) == 0 ? rc : -1;
}

char sys_sep(void) { return '/'; }

char *sys_self_path(void) {
    char buf[PATH_MAX];
#if defined(__APPLE__)
    uint32_t n = sizeof buf;
    if (_NSGetExecutablePath(buf, &n) != 0) return NULL;
    char real[PATH_MAX];
    return realpath(buf, real) ? sdup(real) : sdup(buf);
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return NULL;
    buf[n] = '\0';
    return sdup(buf);
#endif
}

char *sys_home(void) {
    const char *h = getenv("HOME");
    return h && *h ? sdup(h) : NULL;
}

char *sys_default_prefix(void) {
    char *h = sys_home();
    if (!h) return NULL;
    char *r = join(h, ".local");
    free(h);
    return r;
}

char *sys_absolute(const char *path) {
    if (path[0] == '/') return sdup(path);
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd)) return NULL;
    return join(cwd, path);
}

bool sys_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

bool sys_same_file(const char *a, const char *b) {
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

int sys_mkdirs(const char *dir) {
    char *p = sdup(dir);
    for (char *s = p + 1; *s; s++) {
        if (*s != '/') continue;
        *s = '\0';
        if (mkdir(p, 0755) != 0 && errno != EEXIST) {
            free(p);
            return -1;
        }
        *s = '/';
    }
    int rc = (mkdir(p, 0755) == 0 || errno == EEXIST) ? 0 : -1;
    free(p);
    return rc;
}

/* path와 같은 폴더의 임시 파일을 만들어 fd를 돌려준다. *tmp에 경로 */
static int temp_beside(const char *path, char **tmp) {
    size_t n = strlen(path);
    *tmp = bbn_malloc(n + 16);
    snprintf(*tmp, n + 16, "%s.tmp-XXXXXX", path);
    int fd = mkstemp(*tmp);
    if (fd < 0) {
        free(*tmp);
        *tmp = NULL;
    }
    return fd;
}

static int write_all(int fd, const char *data, size_t len) {
    while (len > 0) {
        ssize_t w = write(fd, data, len);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        data += w;
        len -= (size_t)w;
    }
    return 0;
}

int sys_write_file(const char *path, const char *data, size_t len) {
    /* 심볼릭 링크(dotfiles 관리 도구)는 유지하고 대상 파일을 바꾼다 */
    struct stat lst;
    char real[PATH_MAX];
    if (lstat(path, &lst) == 0 && S_ISLNK(lst.st_mode) && realpath(path, real)) path = real;
    char *tmp;
    int fd = temp_beside(path, &tmp);
    if (fd < 0) return -1;
    /* 기존 파일의 권한을 유지한다 (셸 설정 파일) */
    struct stat st;
    mode_t mode = stat(path, &st) == 0 ? (st.st_mode & 07777) : 0644;
    int rc = write_all(fd, data, len);
    if (fchmod(fd, mode) != 0) rc = -1;
    if (close(fd) != 0) rc = -1;
    if (rc == 0 && rename(tmp, path) != 0) rc = -1;
    if (rc != 0) unlink(tmp);
    free(tmp);
    return rc;
}

int sys_remove(const char *path) { return (unlink(path) == 0 || errno == ENOENT) ? 0 : -1; }

int sys_copy_exe(const char *from, const char *to) {
    char *data;
    size_t len;
    if (os_read_file(from, &data, &len) != 0) return -1;
    char *tmp;
    int fd = temp_beside(to, &tmp);
    if (fd < 0) {
        free(data);
        return -1;
    }
    int rc = write_all(fd, data, len);
    free(data);
    if (fchmod(fd, 0755) != 0) rc = -1;
    if (close(fd) != 0) rc = -1;
#if defined(__APPLE__)
    if (rc == 0) removexattr(tmp, "com.apple.quarantine", 0);
#endif
    if (rc == 0 && rename(tmp, to) != 0) rc = -1;
    if (rc != 0) unlink(tmp);
    free(tmp);
    return rc;
}

int sys_remove_exe(const char *path, const char *const *dirs, bool *deferred) {
    (void)dirs;
    *deferred = false;
    return sys_remove(path);
}

char *sys_which(const char *name) {
    if (strchr(name, '/')) return sys_exists(name) ? sdup(name) : NULL;
    const char *path = getenv("PATH");
    if (!path) return NULL;
    for (const char *p = path;;) {
        const char *c = strchr(p, ':');
        size_t n = c ? (size_t)(c - p) : strlen(p);
        if (n > 0) {
            char *dir = bbn_malloc(n + 1);
            memcpy(dir, p, n);
            dir[n] = '\0';
            char *full = join(dir, name);
            free(dir);
            if (access(full, X_OK) == 0) return full;
            free(full);
        }
        if (!c) break;
        p = c + 1;
    }
    return NULL;
}

char *sys_which_on_path(const char *name) { return sys_which(name); }

bool sys_stdin_is_tty(void) { return isatty(0) == 1; }

bool sys_is_root(void) { return geteuid() == 0; }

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
    if (line[0] == '\n' || line[0] == '\0') return default_yes;
    return line[0] == 'y' || line[0] == 'Y';
}

int sys_user_env_get(const char *name, char **out) {
    (void)name;
    *out = NULL;
    return 1;
}
int sys_user_env_set(const char *name, const char *value) {
    (void)name;
    (void)value;
    return -1;
}
int sys_user_env_unset(const char *name) {
    (void)name;
    return -1;
}
void sys_setenv(const char *name, const char *value) { setenv(name, value, 1); }
int sys_chdir(const char *dir) { return chdir(dir) == 0 ? 0 : -1; }
void sys_console_init(void) {}

#else
typedef int sys_posix_unused; /* ISO C: 빈 번역 단위 금지 */
#endif
