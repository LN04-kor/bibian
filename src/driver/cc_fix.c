/* cc_fix: C 컴파일러 찾기와 설치 제안 */
#include "driver/cc_fix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/cc.h"
#include "driver/proc.h"
#include "driver/sys.h"

/* ---------- 설치 계획 ---------- */

static void add_step(CcPlan *p, const char *prefix, const char *const *args) {
    int k = 0;
    if (prefix) p->steps[p->nsteps][k++] = prefix;
    for (; *args; args++) p->steps[p->nsteps][k++] = *args;
    p->steps[p->nsteps][k] = NULL;
    p->nsteps++;
}

CcPlan cc_plan(const CcProbe *pr) {
    CcPlan p;
    memset(&p, 0, sizeof p);
    if (pr->os == CC_OS_MACOS) {
        static const char *const xs[] = {"xcode-select", "--install", NULL};
        add_step(&p, NULL, xs);
        p.rerun_after = true;
        return p;
    }
    if (pr->os == CC_OS_WINDOWS) {
        static const char *const wg[] = {"winget", "install", "--id", "MSYS2.MSYS2", "-e",
                                         "--accept-source-agreements", "--accept-package-agreements", NULL};
        if (!pr->msys_installed) {
            if (!pr->winget) {
                p.manual = "install MSYS2 from https://www.msys2.org (or install winget), then run 'bbnc doctor --fix' "
                           "again";
                return p;
            }
            add_step(&p, NULL, wg);
        }
        const char *pac[] = {pr->msys_bash, "-lc", "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc", NULL};
        add_step(&p, NULL, pac);
        p.msys_env = true;
        return p;
    }
    /* Linux */
    static const char *const apt_up[] = {"apt-get", "update", NULL};
    static const char *const apt_in[] = {"apt-get", "install", "-y", "--no-install-recommends", "gcc", "libc6-dev", NULL};
    static const char *const dnf[] = {"dnf", "install", "-y", "gcc", "glibc-devel", NULL};
    static const char *const pac[] = {"pacman", "-S", "--needed", "--noconfirm", "gcc", NULL};
    static const char *const zyp[] = {"zypper", "install", "-y", "gcc", NULL};
    static const char *const apk[] = {"apk", "add", "gcc", "musl-dev", NULL};
    const char *manual = NULL;
    if (pr->apt) manual = "run as root: apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev";
    else if (pr->dnf) manual = "run as root: dnf install -y gcc glibc-devel";
    else if (pr->pacman) manual = "run as root: pacman -S --needed --noconfirm gcc";
    else if (pr->zypper) manual = "run as root: zypper install -y gcc";
    else if (pr->apk) manual = "run as root: apk add gcc musl-dev";
    else {
        p.manual = "install gcc and the C library headers with your system's package manager, then run 'bbnc doctor' "
                   "again";
        return p;
    }
    if (!pr->root && !pr->sudo && !pr->doas) {
        p.manual = manual;
        return p;
    }
    const char *su = pr->root ? NULL : pr->sudo ? "sudo" : "doas";
    if (pr->apt) {
        add_step(&p, su, apt_up);
        add_step(&p, su, apt_in);
    } else if (pr->dnf) {
        add_step(&p, su, dnf);
    } else if (pr->pacman) {
        add_step(&p, su, pac);
    } else if (pr->zypper) {
        add_step(&p, su, zyp);
    } else {
        add_step(&p, su, apk);
    }
    return p;
}

#if !defined(__APPLE__)
static bool have(const char *name) {
    char *w = sys_which(name);
    free(w);
    return w != NULL;
}
#endif

/* probe가 쓰는 문자열(msys_bash)은 *owned에 (호출자가 free) */
static CcProbe probe_system(char **owned) {
    CcProbe pr;
    memset(&pr, 0, sizeof pr);
    *owned = NULL;
#if defined(_WIN32)
    pr.os = CC_OS_WINDOWS;
    pr.winget = have("winget");
    const char *root = getenv("MSYS2_ROOT");
    if (!root || !*root) root = "C:\\msys64";
    size_t n = strlen(root) + 32;
    *owned = bbn_malloc(n);
    snprintf(*owned, n, "%s\\usr\\bin\\bash.exe", root);
    pr.msys_bash = *owned;
    pr.msys_installed = sys_exists(*owned);
#elif defined(__APPLE__)
    pr.os = CC_OS_MACOS;
#else
    pr.os = CC_OS_LINUX;
    pr.apt = have("apt-get");
    pr.dnf = have("dnf");
    pr.pacman = have("pacman");
    pr.zypper = have("zypper");
    pr.apk = have("apk");
    pr.root = sys_is_root();
    pr.sudo = have("sudo");
    pr.doas = have("doas");
#endif
    return pr;
}

int cc_fix_run(bool yes) {
    char *owned;
    CcProbe pr = probe_system(&owned);
    CcPlan plan = cc_plan(&pr);
    int rc = 1;
    if (plan.nsteps == 0) {
        printf("to get a C compiler: %s\n", plan.manual);
        goto out;
    }
    if (plan.msys_env) puts("note: installing MSYS2 may show a Windows permission (UAC) prompt");
    puts("plan to install a C compiler:");
    for (int i = 0; i < plan.nsteps; i++) {
        fputs("  ", stdout);
        for (int k = 0; plan.steps[i][k]; k++) printf(k ? " %s" : "%s", plan.steps[i][k]);
        putchar('\n');
    }
    if (!sys_ask("run this now?", yes, false)) goto out;
    if (plan.msys_env) {
        sys_setenv("MSYSTEM", "UCRT64");
        sys_setenv("CHERE_INVOKING", "1");
    }
    for (int i = 0; i < plan.nsteps; i++) {
        int r = proc_run((char *const *)plan.steps[i]);
        if (r != 0) {
            printf("step failed (exit %d): %s\n", r, plan.steps[i][0]);
            if (plan.msys_env)
                puts("if MSYS2 was just installed, open 'MSYS2 UCRT64' once, run 'pacman -Syu', then try again");
            goto out;
        }
    }
    if (plan.rerun_after) {
        puts("finish the installer that just opened, then run this command again");
        goto out;
    }
    char *cc = cc_find();
    if (!cc) {
        puts("the C compiler is still not found");
        goto out;
    }
    printf("C compiler installed: %s\n", cc);
    free(cc);
    rc = 0;
out:
    free(owned);
    return rc;
}
