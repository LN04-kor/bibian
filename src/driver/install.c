/* install: bbnc setup / bbnc uninstall (설계: docs/superpowers/specs/2026-12-06-cli-install-design.md)
 *
 * 설치가 바꾼 것은 <prefix>/bin/.bibian-install에 적고, uninstall은 거기 적힌 것만 되돌린다.
 * POSIX: 셸 설정 파일에 표시 붙은 블록(install_text.c), fish는 conf.d/bibian.fish 파일 하나.
 * Windows: 사용자 PATH(HKCU\Environment). BBN_CC는 저장하지 않는다(bbnc가 실행마다 MSYS2 gcc를 찾는다). */
#include "driver/install.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/cc.h"
#include "driver/cc_fix.h"
#include "driver/install_text.h"
#include "driver/proc.h"
#include "driver/sys.h"

#define RECORD_NAME ".bibian-install"

typedef struct {
    char *prefix, *bin, *exe, *record;
} Paths;

static char *cat3(const char *a, const char *b, const char *c) {
    size_t an = strlen(a), bn = strlen(b), cn = strlen(c);
    char *r = bbn_malloc(an + bn + cn + 1);
    memcpy(r, a, an);
    memcpy(r + an, b, bn);
    memcpy(r + an + bn, c, cn + 1);
    return r;
}

static char *path_join(const char *dir, const char *name) {
    char sep[2] = {sys_sep(), '\0'};
    size_t n = strlen(dir);
    if (n && (dir[n - 1] == '/' || dir[n - 1] == '\\')) sep[0] = '\0';
    return cat3(dir, sep, name);
}

static bool paths_init(const InstallOptions *o, Paths *p) {
    memset(p, 0, sizeof *p);
    char *raw = o->prefix ? NULL : sys_default_prefix();
    const char *given = o->prefix ? o->prefix : raw;
    if (!given) {
        fputs("error: cannot tell the default install folder; use --prefix <dir>\n", stderr);
        return false;
    }
    p->prefix = sys_absolute(given);
    free(raw);
    if (!p->prefix) {
        fprintf(stderr, "error: bad folder '%s'\n", given);
        return false;
    }
    /* 끝의 구분자 정리 */
    size_t n = strlen(p->prefix);
    while (n > 1 && (p->prefix[n - 1] == '/' || p->prefix[n - 1] == '\\') && p->prefix[n - 2] != ':')
        p->prefix[--n] = '\0';
    p->bin = path_join(p->prefix, "bin");
    p->exe = cat3(p->bin, sys_sep() == '/' ? "/bbnc" : "\\bbnc", proc_exe_suffix());
    p->record = path_join(p->bin, RECORD_NAME);
    return true;
}

static void paths_free(Paths *p) {
    free(p->prefix);
    free(p->bin);
    free(p->exe);
    free(p->record);
}

static void record_load(const char *path, InstallRecord *r) {
    char *text;
    size_t len;
    memset(r, 0, sizeof *r);
    if (os_read_file(path, &text, &len) != 0) return;
    if (!record_read(text, r)) fprintf(stderr, "warning: ignoring unreadable install record %s\n", path);
    free(text);
}

static int record_save(const char *path, const InstallRecord *r) {
    char *text = record_write(r);
    int rc = sys_write_file(path, text, strlen(text));
    free(text);
    return rc;
}

#if !defined(_WIN32)
static char *sdup(const char *s) {
    size_t n = strlen(s);
    char *r = bbn_malloc(n + 1);
    memcpy(r, s, n + 1);
    return r;
}
#endif

static bool same_prefix(const char *a, const char *b, size_t n) {
    if (sys_sep() == '/') return strncmp(a, b, n) == 0;
    for (size_t i = 0; i < n; i++) { /* Windows: ASCII 대소문자 무시 */
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

/* 이 프로세스의 PATH에 dir가 이미 있는가 */
static bool on_path(const char *dir) {
    const char *path = getenv("PATH");
    if (!path) return false;
    char list_sep = sys_sep() == '/' ? ':' : ';';
    size_t dn = strlen(dir);
    while (dn > 1 && (dir[dn - 1] == '/' || dir[dn - 1] == '\\')) dn--;
    for (const char *p = path;;) {
        const char *c = strchr(p, list_sep);
        size_t n = c ? (size_t)(c - p) : strlen(p);
        while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) n--;
        if (n == dn && same_prefix(p, dir, n)) return true;
        if (!c) return false;
        p = c + 1;
    }
}

#if !defined(_WIN32)

/* ---------- POSIX: 셸 설정 파일 ---------- */

static char *read_or_empty(const char *path) {
    char *text;
    size_t len;
    if (os_read_file(path, &text, &len) == 0) return text;
    text = bbn_malloc(1);
    text[0] = '\0';
    return text;
}

/* sh용 작은따옴표 인용 */
static char *sh_quote(const char *s) {
    size_t n = strlen(s);
    char *r = bbn_malloc(n * 4 + 3), *q = r;
    *q++ = '\'';
    for (; *s; s++) {
        if (*s == '\'') {
            memcpy(q, "'\\''", 4);
            q += 4;
        } else {
            *q++ = *s;
        }
    }
    *q++ = '\'';
    *q = '\0';
    return r;
}

static char *block_body(const char *bin) {
    char *qb = sh_quote(bin);
    size_t n = strlen(qb) * 2 + 128;
    char *body = bbn_malloc(n);
    snprintf(body, n, "case \":$PATH:\" in *:%s:*) ;; *) export PATH=%s:\"$PATH\" ;; esac\n", qb, qb);
    free(qb);
    return body;
}

static char *fish_body(const char *bin) {
    /* fish의 작은따옴표 안에서는 \\ 와 \' 만 이스케이프 (sh의 '\'' 형태는 쓸 수 없다) */
    size_t n = strlen(bin);
    char *q = bbn_malloc(n * 2 + 3), *w = q;
    *w++ = '\'';
    for (const char *s = bin; *s; s++) {
        if (*s == '\'' || *s == '\\') *w++ = '\\';
        *w++ = *s;
    }
    *w++ = '\'';
    *w = '\0';
    size_t cap = strlen(q) * 2 + 256;
    char *body = bbn_malloc(cap);
    snprintf(body, cap, "# bibian: added by 'bbnc setup', removed by 'bbnc uninstall'\n"
                        "if not contains -- %s $PATH\n    set -gx PATH %s $PATH\nend\n",
             q, q);
    free(q);
    return body;
}

static int posix_add_path(const Paths *p, bool yes, InstallRecord *rec) {
    char *home = sys_home();
    if (!home) {
        fputs("error: HOME is not set; use --no-modify-path\n", stderr);
        return 1;
    }
    const char *names[] = {".bashrc", ".bash_profile", ".zshrc", ".profile"};
#if defined(__APPLE__)
    const char *default_rc = ".zshrc";
#else
    const char *default_rc = ".profile";
#endif
    char *files[4];
    size_t nf = 0;
    for (size_t i = 0; i < 4; i++) {
        char *f = path_join(home, names[i]);
        if (sys_exists(f) || strcmp(names[i], default_rc) == 0) files[nf++] = f;
        else free(f);
    }
    char *fish_dir = path_join(home, ".config/fish");
    char *fish_file = NULL;
    if (sys_exists(fish_dir)) fish_file = path_join(fish_dir, "conf.d/bibian.fish");

    printf("PATH: add %s in:\n", p->bin);
    for (size_t i = 0; i < nf; i++) printf("  %s\n", files[i]);
    if (fish_file) printf("  %s\n", fish_file);
    int rc = 0;
    if (!sys_ask("change these files?", yes, true)) {
        rc = 1;
        goto out;
    }
    char *body = block_body(p->bin);
    for (size_t i = 0; i < nf && rc == 0; i++) {
        char *old = read_or_empty(files[i]);
        bool legacy;
        char *clean = rc_legacy_remove(old, &legacy); /* 0.0.1-alpha.2 install.sh의 줄 */
        if (legacy) printf("removed the old bibian install lines from %s\n", files[i]);
        char *text = rc_block_add(clean, body);
        free(clean);
        if (sys_write_file(files[i], text, strlen(text)) != 0) {
            fprintf(stderr, "error: cannot write %s\n", files[i]);
            rc = 1;
        } else {
            bool known = false;
            for (size_t k = 0; k < rec->n_rc; k++) known |= strcmp(rec->rc_files[k], files[i]) == 0;
            if (!known) {
                rec->rc_files = bbn_realloc(rec->rc_files, (rec->n_rc + 1) * sizeof *rec->rc_files);
                rec->rc_files[rec->n_rc++] = sdup(files[i]);
            }
        }
        free(old);
        free(text);
    }
    free(body);
    if (rc == 0 && fish_file) {
        char *conf = path_join(fish_dir, "conf.d");
        char *fb = fish_body(p->bin);
        if (sys_mkdirs(conf) != 0 || sys_write_file(fish_file, fb, strlen(fb)) != 0) {
            fprintf(stderr, "error: cannot write %s\n", fish_file);
            rc = 1;
        } else {
            free(rec->fish_file);
            rec->fish_file = fish_file;
            fish_file = NULL;
        }
        free(fb);
        free(conf);
    }
out:
    for (size_t i = 0; i < nf; i++) free(files[i]);
    free(fish_dir);
    free(fish_file);
    free(home);
    return rc;
}

static void print_manual_path(const Paths *p) {
    char *qb = sh_quote(p->bin);
    printf("add this folder to PATH: %s\n  for example, add this line to your shell's startup file:\n"
           "  export PATH=%s:\"$PATH\"\n",
           p->bin, qb);
    free(qb);
}

static int posix_remove_path(InstallRecord *rec) {
    int rc = 0;
    for (size_t i = 0; i < rec->n_rc; i++) {
        char *old = read_or_empty(rec->rc_files[i]);
        bool found;
        char *text = rc_block_remove(old, &found);
        if (found) {
            if (sys_write_file(rec->rc_files[i], text, strlen(text)) != 0) {
                fprintf(stderr, "error: cannot write %s\n", rec->rc_files[i]);
                rc = 1;
            } else {
                printf("removed the bibian lines from %s\n", rec->rc_files[i]);
            }
        }
        free(old);
        free(text);
    }
    if (rec->fish_file && sys_exists(rec->fish_file)) {
        if (sys_remove(rec->fish_file) == 0) printf("removed %s\n", rec->fish_file);
        else rc = 1;
    }
    return rc;
}

#else

/* ---------- Windows: 사용자 PATH와 BBN_CC ---------- */

static int win_add_path(const Paths *p, bool yes, InstallRecord *rec) {
    char *cur = NULL;
    if (sys_user_env_get("Path", &cur) < 0) {
        fputs("error: cannot read your user environment variables; nothing was changed\n", stderr);
        return 1;
    }
    bool changed;
    char *next = path_list_add(cur ? cur : "", p->bin, &changed);
    int rc = 0;
    if (changed) {
        printf("PATH: add %s to your user PATH\n", p->bin);
        if (!sys_ask("change this setting?", yes, true)) {
            rc = 1;
        } else if (sys_user_env_set("Path", next) != 0) {
            fputs("error: cannot change your user PATH\n", stderr);
            rc = 1;
        } else {
            rec->path_added = true;
        }
    } else {
        printf("PATH: %s is already on your user PATH\n", p->bin);
    }
    free(cur);
    free(next);
    return rc;
}

static void print_manual_path(const Paths *p) {
    printf("add this folder to PATH: %s\n  (Settings > System > About > Advanced system settings > "
           "Environment Variables > User variables > Path)\n",
           p->bin);
}

static int win_remove_path(const Paths *p, InstallRecord *rec) {
    int rc = 0;
    if (rec->path_added) {
        char *cur;
        if (sys_user_env_get("Path", &cur) < 0) {
            fputs("error: cannot read your user PATH; it was not changed\n", stderr);
            return 1;
        }
        bool changed;
        char *next = path_list_remove(cur ? cur : "", p->bin, &changed);
        if (changed) {
            if (sys_user_env_set("Path", next) != 0) rc = 1;
            else printf("removed %s from your user PATH\n", p->bin);
        }
        free(cur);
        free(next);
    }
    if (rec->bbn_cc) {
        char *cur;
        sys_user_env_get("BBN_CC", &cur);
        if (cur && strcmp(cur, rec->bbn_cc) == 0) {
            if (sys_user_env_unset("BBN_CC") != 0) rc = 1;
            else puts("removed your user BBN_CC");
        }
        free(cur);
    }
    return rc;
}

#endif

/* ---------- setup ---------- */

/* C 컴파일러가 없으면 설치 계획을 보여 주고 설치한다. 실패해도 설치는 계속한다(smoke가 결과를 말한다). */
static void ensure_compiler(bool yes) {
    char *cc = cc_find();
    if (cc) {
        free(cc);
        return;
    }
    puts("C compiler: none found (bbnc turns bibian into C, so it needs one)");
    cc_fix_run(yes);
}

int setup_run(const InstallOptions *o) {
    Paths p;
    if (!paths_init(o, &p)) return 1;
    int rc = 1;
    char *self = sys_self_path();
    InstallRecord rec;
    record_load(p.record, &rec);
    if (!self) {
        fputs("error: cannot find this bbnc's own path\n", stderr);
        goto out;
    }
    printf("setting up bbnc %s in %s\n", BBN_VERSION, p.exe);

    if (sys_mkdirs(p.bin) != 0) {
        fprintf(stderr, "error: cannot create %s\n", p.bin);
        goto out;
    }
    if (o->installer || sys_same_file(self, p.exe)) {
        /* 설치기가 이미 복사했거나, 설치된 bbnc 자신이다 */
    } else if (sys_copy_exe(self, p.exe) != 0) {
        fprintf(stderr, "error: cannot copy bbnc to %s\n", p.exe);
        goto out;
    }
    if (o->installer) {
        free(rec.installer);
        size_t n = strlen("inno") + 1;
        rec.installer = bbn_malloc(n);
        memcpy(rec.installer, "inno", n);
    }

    bool path_ok = true;
    if (!o->modify_path) {
        print_manual_path(&p);
    } else if (on_path(p.bin)) {
        printf("PATH: %s is already on your PATH\n", p.bin);
    } else {
#if defined(_WIN32)
        int prc = win_add_path(&p, o->yes || o->installer, &rec);
#else
        int prc = posix_add_path(&p, o->yes || o->installer, &rec);
#endif
        if (prc != 0) {
            print_manual_path(&p);
            path_ok = false;
        }
    }
    if (record_save(p.record, &rec) != 0) {
        fprintf(stderr, "error: cannot write %s\n", p.record);
        goto out;
    }

    if (o->install_cc) ensure_compiler(o->yes);
    /* 설치된 bbnc가 실제로 컴파일하고 실행하는지 (점검 화면) */
    putchar('\n');
    char *doctor_argv[] = {p.exe, "doctor", NULL};
    int works = proc_run(doctor_argv) == 0;

    printf("\ninstalled: %s\n", p.exe);
    if (!works) puts("bbnc is installed, but it cannot compile programs yet; see the reason above, then run 'bbnc doctor --fix'");
    if (o->modify_path && path_ok) {
#if defined(_WIN32)
        puts("OPEN A NEW TERMINAL before using bbnc (this one does not see the new PATH yet), then run: bbnc help");
#else
        puts("open a new terminal (or log in again), then run: bbnc help");
#endif
    }
    rc = works && path_ok ? 0 : 1;
out:
    record_free(&rec);
    free(self);
    paths_free(&p);
    return rc;
}

/* ---------- uninstall ---------- */

int uninstall_run(const InstallOptions *o) {
    Paths p;
    if (!paths_init(o, &p)) return 1;
    int rc = 1;
    InstallRecord rec;
    record_load(p.record, &rec);
    bool has_exe = sys_exists(p.exe), has_record = sys_exists(p.record);
    if (!has_exe && !has_record) {
        printf("bbnc is not installed in %s\n", p.bin);
        rc = 0;
        goto out;
    }
#if defined(_WIN32)
    if (rec.installer && strcmp(rec.installer, "inno") == 0 && !o->installer) {
        char *unins = path_join(p.prefix, "unins000.exe");
        printf("bibian was installed by its Windows installer; starting %s\n", unins);
        char *argv[] = {unins, NULL};
        int urc = proc_run(argv);
        free(unins);
        rc = urc == 0 ? 0 : 1;
        goto out;
    }
#endif
    printf("uninstalling bbnc from %s\n", p.bin);
    if (!sys_ask("remove bbnc and undo its PATH settings?", o->yes, false)) goto out;

    int changes;
#if defined(_WIN32)
    changes = win_remove_path(&p, &rec);
#else
    changes = posix_remove_path(&rec);
#endif
    if (o->installer) {
        /* 파일은 설치기(Inno)가 지운다: 여기서는 설정과 기록만 되돌린다 */
        if (changes != 0) {
            fputs("error: some settings could not be undone (see above); the install record is kept\n", stderr);
            goto out;
        }
        sys_remove(p.record);
        puts("undid bbnc's settings; the installer removes the files");
        rc = 0;
        goto out;
    }
    bool deferred = false;
    const char *dirs[] = {p.bin, p.prefix, NULL};
    if (changes == 0) sys_remove(p.record); /* 바로 지울 수 없는 exe와 함께 폴더도 비게 */
    if (has_exe && sys_remove_exe(p.exe, dirs, &deferred) != 0) {
        fprintf(stderr, "error: cannot remove %s\n", p.exe);
        goto out;
    }
    if (changes != 0) {
        fputs("error: some settings could not be undone (see above); the install record is kept\n", stderr);
        goto out;
    }
    sys_remove(p.record);
    proc_remove_dir(p.bin);    /* 비었을 때만 지워진다 */
    proc_remove_dir(p.prefix); /* 기본 위치(...\Programs\bibian)는 비게 된다 */
    printf("removed %s%s\n", p.exe, deferred ? " (the running file is deleted a few seconds after this exits)" : "");
#if defined(_WIN32)
    {
        const char *root = getenv("MSYS2_ROOT");
        if (!root || !*root) root = "C:\\msys64";
        if (sys_exists(root))
            printf("MSYS2 was left in place (%s); remove it from Settings > Apps if you no longer need it\n", root);
    }
#endif
    rc = 0;
out:
    record_free(&rec);
    paths_free(&p);
    return rc;
}
