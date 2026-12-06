/* install: bbnc self install / self uninstall (설계: docs/superpowers/specs/2026-12-06-bbnc-self-install-design.md)
 *
 * 설치가 바꾼 것은 <prefix>/bin/.bibian-install에 적고, uninstall은 거기 적힌 것만 되돌린다.
 * POSIX: 셸 설정 파일에 표시 붙은 블록(install_text.c), fish는 conf.d/bibian.fish 파일 하나.
 * Windows: 사용자 PATH(HKCU\Environment)와, 필요하면 사용자 BBN_CC. */
#include "driver/install.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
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


static char *sdup(const char *s) {
    size_t n = strlen(s);
    char *r = bbn_malloc(n + 1);
    memcpy(r, s, n + 1);
    return r;
}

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

static char *block_body(const char *bin, const char *cc) {
    char *qb = sh_quote(bin);
    size_t n = strlen(qb) * 2 + 128 + (cc ? strlen(cc) * 4 + 64 : 0);
    char *body = bbn_malloc(n);
    int k = snprintf(body, n, "case \":$PATH:\" in *:%s:*) ;; *) export PATH=%s:\"$PATH\" ;; esac\n", qb, qb);
    if (cc) {
        char *qc = sh_quote(cc);
        snprintf(body + k, n - (size_t)k, "[ -n \"${BBN_CC:-}\" ] || export BBN_CC=%s\n", qc);
        free(qc);
    }
    free(qb);
    return body;
}

static char *fish_body(const char *bin, const char *cc) {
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
    size_t cap = strlen(q) * 2 + 256 + (cc ? strlen(cc) * 2 + 64 : 0);
    char *body = bbn_malloc(cap);
    int k = snprintf(body, cap, "# bibian: added by 'bbnc self install', removed by 'bbnc self uninstall'\n"
                                "if not contains -- %s $PATH\n    set -gx PATH %s $PATH\nend\n",
                     q, q);
    if (cc) snprintf(body + k, cap - (size_t)k, "set -q BBN_CC; or set -gx BBN_CC %s\n", cc);
    free(q);
    return body;
}

static int posix_add_path(const Paths *p, const char *cc, bool yes, InstallRecord *rec) {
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
    char *body = block_body(p->bin, cc);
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
        char *fb = fish_body(p->bin, cc);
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

static void print_manual_path(const Paths *p, const char *cc) {
    char *qb = sh_quote(p->bin);
    printf("add this folder to PATH: %s\n  for example, add this line to your shell's startup file:\n"
           "  export PATH=%s:\"$PATH\"\n",
           p->bin, qb);
    if (cc) printf("  and: export BBN_CC=%s\n", cc);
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

/* 0.0.1-alpha.2의 install.ps1이 남긴 표시 파일: 그때 넣은 PATH와 BBN_CC를 이번 설치 기록으로 넘긴다 */
static void win_adopt_legacy(const Paths *p, InstallRecord *rec) {
    char *path_marker = path_join(p->bin, ".bibian-path");
    char *cc_marker = path_join(p->bin, ".bibian-bbn-cc");
    if (sys_exists(path_marker)) {
        rec->path_added = true;
        sys_remove(path_marker);
    }
    if (sys_exists(cc_marker)) {
        char *cur;
        if (sys_user_env_get("BBN_CC", &cur) == 0 && !rec->bbn_cc) rec->bbn_cc = cur;
        else free(cur);
        sys_remove(cc_marker);
    }
    free(path_marker);
    free(cc_marker);
}

static int win_add_path(const Paths *p, const char *cc, bool yes, InstallRecord *rec) {
    win_adopt_legacy(p, rec);
    char *cur = NULL, *cur_cc = NULL;
    if (sys_user_env_get("Path", &cur) < 0 || sys_user_env_get("BBN_CC", &cur_cc) < 0) {
        fputs("error: cannot read your user environment variables; nothing was changed\n", stderr);
        free(cur);
        free(cur_cc);
        return 1;
    }
    bool changed;
    char *next = path_list_add(cur ? cur : "", p->bin, &changed);
    int rc = 0;
    bool set_cc = cc && !cur_cc;
    free(cur_cc);
    if (changed || set_cc) {
        if (changed) printf("PATH: add %s to your user PATH\n", p->bin);
        if (set_cc) printf("BBN_CC: set your user BBN_CC to %s\n", cc);
        if (!sys_ask("change these settings?", yes, true)) {
            rc = 1;
        } else {
            if (changed) {
                if (sys_user_env_set("Path", next) != 0) {
                    fputs("error: cannot change your user PATH\n", stderr);
                    rc = 1;
                } else {
                    rec->path_added = true;
                }
            }
            if (rc == 0 && set_cc) {
                if (sys_user_env_set("BBN_CC", cc) != 0) {
                    fputs("error: cannot set BBN_CC\n", stderr);
                    rc = 1;
                } else {
                    free(rec->bbn_cc);
                    rec->bbn_cc = sdup(cc);
                }
            }
        }
    } else {
        printf("PATH: %s is already on your user PATH\n", p->bin);
    }
    free(cur);
    free(next);
    return rc;
}

static void print_manual_path(const Paths *p, const char *cc) {
    printf("add this folder to PATH: %s\n  (Settings > System > About > Advanced system settings > "
           "Environment Variables > User variables > Path)\n",
           p->bin);
    if (cc) printf("  and set the user variable BBN_CC to %s\n", cc);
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

/* ---------- install ---------- */

int install_run(const InstallOptions *o) {
    Paths p;
    if (!paths_init(o, &p)) return 1;
    int rc = 1;
    char *self = sys_self_path();
    char *cc = NULL;
    InstallRecord rec;
    record_load(p.record, &rec);
    if (!self) {
        fputs("error: cannot find this bbnc's own path\n", stderr);
        goto out;
    }
    printf("installing bbnc %s to %s\n", BBN_VERSION, p.exe);

    if (cc_ensure(o->yes, &cc) != 0) {
        fputs("install stopped: bbnc needs a working C compiler. Install one, then run this again.\n", stderr);
        goto out;
    }

    if (sys_mkdirs(p.bin) != 0) {
        fprintf(stderr, "error: cannot create %s\n", p.bin);
        goto out;
    }
    if (sys_same_file(self, p.exe)) {
        puts("this bbnc is already the installed one; checking the settings only");
    } else if (sys_copy_exe(self, p.exe) != 0) {
        fprintf(stderr, "error: cannot copy bbnc to %s\n", p.exe);
        goto out;
    }

    /* 설치된 파일이 실제로 컴파일하고 실행하는지 */
    char *doctor_argv[] = {p.exe, "doctor", NULL};
    if (proc_run(doctor_argv) != 0) {
        fprintf(stderr, "install stopped: the installed bbnc does not work (see above). Try 'bbnc doctor --fix'.\n");
        goto out;
    }

    if (!o->modify_path) {
        print_manual_path(&p, cc);
    } else if (on_path(p.bin) && !cc) {
        printf("PATH: %s is already on your PATH\n", p.bin);
    } else {
#if defined(_WIN32)
        int prc = win_add_path(&p, cc, o->yes, &rec);
#else
        int prc = posix_add_path(&p, cc, o->yes, &rec);
#endif
        if (prc != 0) {
            print_manual_path(&p, cc);
            record_save(p.record, &rec);
            goto out;
        }
    }
    if (record_save(p.record, &rec) != 0) {
        fprintf(stderr, "error: cannot write %s\n", p.record);
        goto out;
    }
    printf("\ninstalled: %s\n", p.exe);
    if (o->modify_path) {
#if defined(_WIN32)
        puts("open a new terminal (this one does not see the new PATH yet), then run: bbnc help");
#else
        puts("open a new terminal, then run: bbnc help");
#endif
    }
    rc = 0;
out:
    record_free(&rec);
    free(cc);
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
    printf("uninstalling bbnc from %s\n", p.bin);
    if (!sys_ask("remove bbnc and undo its PATH settings?", o->yes, false)) goto out;

    int changes;
#if defined(_WIN32)
    changes = win_remove_path(&p, &rec);
#else
    changes = posix_remove_path(&rec);
#endif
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
    rc = 0;
out:
    record_free(&rec);
    paths_free(&p);
    return rc;
}
