/* doctor: 점검 화면과 smoke 컴파일 */
#include "driver/doctor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/cc.h"
#include "driver/cc_fix.h"
#include "driver/proc.h"
#include "driver/sys.h"

static const char SMOKE_PROGRAM[] = "use std::io\n\nvoid Main() {\n    io::PrintLn(\"bibian ok\")\n}\n";

static char *read_all(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    Buf b = {0};
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, f)) > 0) buf_push(&b, chunk, got);
    fclose(f);
    if (!b.data) buf_putc(&b, '\0');
    return b.data;
}

static char *first_line(const char *text, const char *skip_prefix) {
    const char *p = text ? text : "";
    if (skip_prefix && strncmp(p, skip_prefix, strlen(skip_prefix)) == 0) p += strlen(skip_prefix);
    size_t n = strcspn(p, "\r\n");
    char *r = bbn_malloc(n + 1);
    memcpy(r, p, n);
    r[n] = '\0';
    return r;
}

/* 컴파일러 메시지 사이에서 bbnc 자신의 설명 줄("error: ...")을 고른다. 없으면 첫 줄 */
static char *explain_line(const char *text) {
    const char *p = text;
    while (p && *p) {
        if (strncmp(p, "error: ", 7) == 0) return first_line(p, "error: ");
        p = strchr(p, '\n');
        if (p) p++;
    }
    return first_line(text, "error: ");
}

int doctor_smoke(char **detail, bool *fixable) {
    *detail = NULL;
    if (fixable) *fixable = false;
    char dir[1024];
    if (proc_temp_dir(dir, sizeof dir) != 0) {
        *detail = first_line("cannot create a temporary folder", NULL);
        return 1;
    }
    char src[1100], out[1100], err[1100];
    snprintf(src, sizeof src, "%s/smoke.bbn", dir);
    snprintf(out, sizeof out, "%s/smoke.out", dir);
    snprintf(err, sizeof err, "%s/smoke.err", dir);
    int rc = 1;
    char *self = sys_self_path();
    if (!self || sys_write_file(src, SMOKE_PROGRAM, sizeof SMOKE_PROGRAM - 1) != 0) {
        *detail = first_line("cannot write a test program", NULL);
        goto done;
    }
    char *argv[] = {self, "run", src, NULL};
    int os_error = 0;
    int r = proc_run_redirect(argv, out, err, &os_error);
    char *o = read_all(out), *e = read_all(err);
    if (r == 0 && o && strncmp(o, "bibian ok", 9) == 0) {
        rc = 0;
    } else if (r < 0) {
        *detail = first_line("cannot run bbnc itself", NULL);
    } else {
        if (e && *e) {
            *detail = explain_line(e);
            if (fixable) {
                CcFail f = cc_classify(0, 0, e, false, 0);
                *fixable = f == CC_FAIL_HEADERS || f == CC_FAIL_TOOLCHAIN;
            }
        } else {
            *detail = first_line("the test program printed something unexpected", NULL);
        }
    }
    free(o);
    free(e);
done:
    free(self);
    proc_remove_file(src);
    proc_remove_file(out);
    proc_remove_file(err);
    proc_remove_dir(dir);
    return rc;
}

/* cc --version의 첫 줄. 실행할 수 없으면 NULL */
static char *cc_version(const char *cc) {
    char dir[1024];
    if (proc_temp_dir(dir, sizeof dir) != 0) return NULL;
    char out[1100];
    snprintf(out, sizeof out, "%s/version.out", dir);
    char *argv[] = {(char *)cc, "--version", NULL};
    int os_error = 0;
    int r = proc_run_redirect(argv, out, out, &os_error);
    char *text = read_all(out);
    proc_remove_file(out);
    proc_remove_dir(dir);
    char *line = (r == 0 && text) ? first_line(text, NULL) : NULL;
    free(text);
    return line;
}

static bool on_path(const char *self) {
    char *w = sys_which("bbnc");
    bool same = w && self && sys_same_file(w, self);
    free(w);
    return same;
}

/* 한 번 점검해서 출력한다. 모두 정상이면 true. *cc_ok에 컴파일러가 동작하는지 */
static bool check(bool *cc_ok, bool *fixable) {
    char *self = sys_self_path();
    printf("bbnc %s\n", BBN_VERSION);
    printf("location: %s\n", self ? self : "unknown");
    bool path_ok = on_path(self);
    printf("on PATH: %s\n", path_ok ? "yes" : "no");
    free(self);

    char *cc = cc_find();
    char *ver = cc ? cc_version(cc) : NULL;
    *cc_ok = ver != NULL;
    if (ver) printf("C compiler: %s (%s)\n", cc, ver);
    else if (cc && getenv("BBN_CC") && *getenv("BBN_CC")) printf("C compiler: not found (BBN_CC=%s)\n", cc);
    else puts("C compiler: not found");
    free(ver);
    free(cc);
    const char *flags = getenv("BBN_CFLAGS");
    if (flags && *flags) printf("BBN_CFLAGS: %s\n", flags);

    char *detail = NULL;
    int smoke = doctor_smoke(&detail, fixable);
    if (smoke == 0) puts("test program: ok");
    else printf("test program: failed: %s\n", detail ? detail : "unknown");
    free(detail);
    return smoke == 0;
}

int doctor_run(bool fix, bool yes) {
    bool cc_ok, fixable;
    bool ok = check(&cc_ok, &fixable);
    if (ok) {
        puts("everything works.");
        return 0;
    }
    if (!fix) {
        if (cc_ok && !fixable)
            puts("the C compiler runs but the test program failed; see the reason above.");
        else
            puts("run 'bbnc doctor --fix' to install what is missing.");
        return 1;
    }
    putchar('\n');
    if (cc_ok && !fixable) {
        puts("the C compiler runs but the test program failed; see the reason above.");
        return 1;
    }
    const char *env = getenv("BBN_CC");
    if (env && *env && !cc_ok) {
        printf("BBN_CC is set to '%s', but it cannot be run; fix or unset BBN_CC\n", env);
        return 1;
    }
    if (cc_fix_run(yes) != 0) return 1;
    putchar('\n');
    ok = check(&cc_ok, &fixable);
    puts(ok ? "everything works." : "run 'bbnc doctor --fix' to install what is missing.");
    return ok ? 0 : 1;
}
