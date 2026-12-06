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

CcFail cc_classify(int start_rc, int os_error, const char *stderr_text, bool ran_output, int run_os_error) {
    (void)os_error;
    if (ran_output) {
        switch (run_os_error) {
        case 4551: /* ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION (Smart App Control, WDAC) */
        case 225:  /* ERROR_VIRUS_INFECTED */
        case 1260: /* ERROR_ACCESS_DISABLED_BY_POLICY */
        case 5:    /* ERROR_ACCESS_DENIED */
            return CC_FAIL_BLOCKED;
        default:
            return CC_FAIL_BUG;
        }
    }
    if (start_rc < 0) return CC_FAIL_MISSING;
    if (has(stderr_text, "xcrun: error") || has(stderr_text, "xcode-select")) return CC_FAIL_XCODE;
    if (has(stderr_text, "cannot open output file") || has(stderr_text, "can't open output file") ||
        has(stderr_text, "Permission denied"))
        return CC_FAIL_WRITE;
    if ((has(stderr_text, ".h: No such file or directory") || has(stderr_text, ".h' file not found")) &&
        has(stderr_text, "fatal error"))
        return CC_FAIL_HEADERS;
    return CC_FAIL_BUG;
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
    case CC_FAIL_WRITE:
        fputs("error: cannot write the compiled program; check that you can write to the output folder\n", out);
        break;
    case CC_FAIL_XCODE:
        fputs("error: the Xcode command line tools are not installed\n"
              "  run: xcode-select --install\n",
              out);
        break;
    case CC_FAIL_BLOCKED:
        fputs("error: the compiled program was blocked from running\n"
              "  a security feature (Smart App Control or antivirus) may have stopped it\n",
              out);
        break;
    case CC_FAIL_BUG:
        fprintf(out,
                "error: the C compiler '%s' failed on the generated C; this is a bbnc bug\n"
                "  please report it with the output of 'bbnc doctor'\n",
                cc);
        break;
    }
}
