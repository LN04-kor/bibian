/* cc: C 컴파일러 찾기와 실패 분류 */
#include "driver/cc.h"

#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/proc.h"
#include "driver/sys.h"

static char *dup_str(const char *s) {
    size_t n = strlen(s);
    char *r = bbn_malloc(n + 1);
    memcpy(r, s, n + 1);
    return r;
}

char *cc_find(void) {
    const char *env = getenv("BBN_CC");
    if (env && *env) {
        proc_use_tool_dir(env);
        return dup_str(env);
    }
#if defined(_WIN32)
    const char *root = getenv("MSYS2_ROOT");
    if (!root || !*root) root = "C:\\msys64";
    size_t n = strlen(root);
    char *gcc = bbn_malloc(n + 32);
    snprintf(gcc, n + 32, "%s\\ucrt64\\bin\\gcc.exe", root);
    if (sys_exists(gcc)) {
        proc_use_tool_dir(gcc);
        return gcc;
    }
    free(gcc);
#endif
    static const char *const names[] = {"cc", "gcc", "clang"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        char *p = sys_which(names[i]);
        if (p) {
            free(p);
            return dup_str(names[i]);
        }
    }
    return NULL;
}

static bool has(const char *text, const char *needle) { return text && strstr(text, needle) != NULL; }

static bool has_any(const char *text, const char *const *needles) {
    for (; *needles; needles++)
        if (has(text, *needles)) return true;
    return false;
}

/* 생성한 C 파일(main.c)의 줄을 가리키는 오류가 있는가: "main.c:<숫자>:" 뒤 같은 줄에 "error" */
static bool generated_c_error(const char *text) {
    for (const char *p = text; p && (p = strstr(p, "main.c:")) != NULL; p++) {
        const char *q = p + 7;
        if (*q < '0' || *q > '9') continue;
        const char *eol = strchr(q, '\n');
        size_t len = eol ? (size_t)(eol - q) : strlen(q);
        for (size_t i = 0; i + 5 <= len; i++)
            if (memcmp(q + i, "error", 5) == 0) return true;
    }
    return false;
}

static const char *const NO_SPACE[] = {"No space left on device", "Disk quota exceeded",
                                       "not enough space on the disk", NULL};
static const char *const CRASHED[] = {"internal compiler error", "Killed signal terminated", "out of memory",
                                      "virtual memory exhausted", "Cannot allocate memory", NULL};
static const char *const TOOLCHAIN[] = {"cannot find 'ld'", "cannot execute '", "installation problem",
                                        "cannot find crt", "cannot find -l", "error while loading shared libraries",
                                        "unable to find a linker", "linker 'ld' not found", NULL};
static const char *const WRITE[] = {"cannot open output file", "can't open output file", "Permission denied",
                                    "Text file busy", "Read-only file system",
                                    "ld: open() failed" /* macOS ld (Xcode 15+) */, NULL};
static const char *const OPTION[] = {"unrecognized command-line option", "unrecognized command line option",
                                     "unknown argument", "unrecognized option", "invalid argument '-std", NULL};
static const char *const UNRESOLVED[] = {"undefined reference to", "Undefined symbols", "unresolved external symbol",
                                         NULL};

CcFail cc_classify(int start_rc, int os_error, const char *stderr_text, bool ran_output, int run_os_error) {
    (void)os_error;
    if (ran_output) {
#if defined(_WIN32)
        switch (run_os_error) {
        case 4551: /* ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION (Smart App Control, WDAC) */
        case 225:  /* ERROR_VIRUS_INFECTED */
        case 1260: /* ERROR_ACCESS_DISABLED_BY_POLICY */
        case 5:    /* ERROR_ACCESS_DENIED */
            return CC_FAIL_BLOCKED;
        }
#else
        switch (run_os_error) {
        case 1:  /* EPERM */
        case 8:  /* ENOEXEC */
        case 13: /* EACCES: noexec로 마운트된 임시 폴더 */
            return CC_FAIL_NOEXEC;
        }
#endif
        return CC_FAIL_UNKNOWN;
    }
    if (start_rc == -1) return CC_FAIL_MISSING;
#if defined(_WIN32)
    if (start_rc == (int)0xC0000135u) return CC_FAIL_TOOLCHAIN; /* STATUS_DLL_NOT_FOUND */
    if (start_rc < 0) return CC_FAIL_CRASHED;                   /* NTSTATUS 예외 코드 */
#else
    if (start_rc > 128) return CC_FAIL_CRASHED; /* 128 + 신호 */
#endif
    const char *t = stderr_text;
    if (has(t, "xcrun: error") || has(t, "xcode-select")) return CC_FAIL_XCODE;
    if ((has(t, ".h: No such file or directory") || has(t, ".h' file not found")) && has(t, "fatal error"))
        return CC_FAIL_HEADERS;
    if (has_any(t, NO_SPACE)) return CC_FAIL_NO_SPACE;
    if (has_any(t, CRASHED)) return CC_FAIL_CRASHED;
    if (has_any(t, TOOLCHAIN)) return CC_FAIL_TOOLCHAIN;
    if (has_any(t, WRITE)) return CC_FAIL_WRITE;
    if (has_any(t, OPTION)) return CC_FAIL_OPTION;
    if (generated_c_error(t) || has_any(t, UNRESOLVED)) return CC_FAIL_BUG;
    return CC_FAIL_UNKNOWN;
}

/* 사용자가 바꾼 설정이 있으면 알려 준다. 오류가 그 설정 때문일 수 있다. */
static void explain_overrides(FILE *out) {
    const char *cc = getenv("BBN_CC");
    const char *flags = getenv("BBN_CFLAGS");
    if (cc && *cc) fprintf(out, "  note: BBN_CC is set to '%s'; try again without it to use the default compiler\n", cc);
    if (flags && *flags) fprintf(out, "  note: BBN_CFLAGS is set to '%s'; try again without it\n", flags);
}

static bool overridden(void) {
    const char *cc = getenv("BBN_CC");
    const char *flags = getenv("BBN_CFLAGS");
    return (cc && *cc) || (flags && *flags);
}

void cc_explain(CcFail f, const char *cc, FILE *out) {
    switch (f) {
    case CC_FAIL_MISSING:
        fprintf(out,
                "error: C compiler '%s' was not found\n"
                "  run 'bbnc doctor --fix' to install one, or set BBN_CC to a working C compiler\n",
                cc);
        break;
    case CC_FAIL_HEADERS:
        fprintf(out,
                "error: the C compiler '%s' cannot find the C standard library headers\n"
                "  run 'bbnc doctor --fix' to install them\n",
                cc);
        break;
    case CC_FAIL_TOOLCHAIN:
        fprintf(out,
                "error: the C compiler '%s' is not installed completely (a part of it is missing)\n"
                "  run 'bbnc doctor --fix', or reinstall the C compiler\n",
                cc);
        break;
    case CC_FAIL_WRITE:
        fputs("error: cannot write the compiled program\n"
              "  check that the output folder exists, that you can write to it,\n"
              "  and that the program is not still running\n",
              out);
        break;
    case CC_FAIL_NO_SPACE:
        fputs("error: the disk is full; free some space and try again\n", out);
        break;
    case CC_FAIL_XCODE:
        fputs("error: the Xcode command line tools are not installed\n"
              "  run: xcode-select --install\n",
              out);
        break;
    case CC_FAIL_CRASHED:
        fprintf(out,
                "error: the C compiler '%s' stopped abnormally (it crashed or ran out of memory)\n"
                "  close other programs and try again; if it keeps happening, update the C compiler\n",
                cc);
        break;
    case CC_FAIL_OPTION:
        fprintf(out, "error: the C compiler '%s' does not accept an option bbnc gave it\n", cc);
        if (!overridden())
            fputs("  bbnc needs a C11 compiler (gcc 4.9+ or clang 3.5+); run 'bbnc doctor'\n", out);
        break;
    case CC_FAIL_BLOCKED:
        fputs("error: the compiled program was blocked from running\n"
              "  a security feature (Smart App Control or antivirus) may have stopped it\n",
              out);
        break;
    case CC_FAIL_NOEXEC:
        fputs("error: the compiled program could not be started\n"
              "  the temporary folder may not allow running programs (mounted noexec);\n"
              "  set TMPDIR to another folder, or use 'bbnc build' and run the program yourself\n",
              out);
        break;
    case CC_FAIL_UNKNOWN:
        fprintf(out,
                "error: the C compiler '%s' failed, and bbnc cannot tell why\n"
                "  read the compiler output above (if any), check that the disk is not full,\n"
                "  and run 'bbnc doctor' to check the setup\n",
                cc);
        break;
    case CC_FAIL_BUG:
        if (overridden()) {
            fprintf(out, "error: the C compiler '%s' rejected the C that bbnc generated\n", cc);
        } else {
            fprintf(out,
                    "error: the C compiler '%s' rejected the C that bbnc generated; this is a bbnc bug\n"
                    "  please report it with the output of 'bbnc doctor'\n",
                    cc);
        }
        break;
    }
    /* 사용자 설정이 원인일 수 있는 분류에만 붙인다 */
    if (f == CC_FAIL_HEADERS || f == CC_FAIL_TOOLCHAIN || f == CC_FAIL_CRASHED || f == CC_FAIL_OPTION ||
        f == CC_FAIL_UNKNOWN || f == CC_FAIL_BUG)
        explain_overrides(out);
}
