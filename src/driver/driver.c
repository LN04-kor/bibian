/* driver: 명령줄 해석과 단계 연결 */
#include "driver/driver.h"

#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "lex/lex.h"
#include "modules/modules.h"
#include "parse/parse.h"
#include "resolve/resolve.h"
#include "types/types.h"
#include "own/own.h"
#include "lower/lower.h"
#include "emit_c/emit_c.h"
#include "driver/cc.h"
#include "driver/doctor.h"
#include "driver/install.h"
#include "driver/proc.h"
#include "driver/sys.h"
#include "driver/toolchain.h"
#include "std/std.h"

typedef enum {
    ACT_CHECK,
    ACT_RUN,
    ACT_BUILD,
    ACT_EMIT_C,
    ACT_DUMP_TOKENS,
    ACT_DUMP_AST,
    ACT_DUMP_RESOLVE,
    ACT_DUMP_TYPES,
    ACT_DUMP_IR,
    ACT_REPORT_COPIES,
    ACT_DOCTOR,
    ACT_SETUP,
    ACT_UNINSTALL,
    ACT_TOOLCHAIN,
} Action;

typedef struct {
    Action action;
    const char *input;
    const char *output; /* build -o */
    char *default_output; /* build: -o가 없을 때 파일 이름에서 만든 것 */
    int prog_argc;      /* run 파일 인자... */
    char **prog_argv;
    bool yes; /* -y */
    bool fix; /* doctor --fix */
    /* setup, uninstall */
    const char *prefix;
    bool no_modify_path;
    bool installer;
    bool no_install_cc;
    bool from_stdin; /* check --stdin: 내용은 표준 입력, 경로는 파일 인자 (편집기의 저장 안 한 내용) */
    bool json;  /* check --json: 진단을 표준 출력에 JSON으로 (편집기용) */
    bool pause; /* run --pause: 파일 연결용. 파일의 폴더에서 실행하고 끝나면 Enter를 기다린다 */
} Options;

/* ---------- 도움말 ---------- */

static const char HELP_MAIN[] =
    "bbnc " BBN_VERSION " - the bibian compiler\n"
    "\n"
    "usage: bbnc <command> [arguments]\n"
    "\n"
    "commands:\n"
    "  run <file.bbn> [args...]     compile and run; args go to the program\n"
    "  build <file.bbn> [-o <out>]  make an executable (default name: the file name)\n"
    "  check <file.bbn>             check for errors only, make nothing\n"
    "  copies <file.bbn>            list every deep copy and move in the file\n"
    "  doctor [--fix]               check that bbnc and the C compiler work (--fix: install what is missing)\n"
    "  setup                        install this bbnc for this user (PATH, C compiler check)\n"
    "  uninstall                    remove bbnc and undo what setup changed\n"
    "  toolchain                      install, list and run Bibian versions\n"
    "  help [command]               show help for a command ('help dev' for compiler developers)\n"
    "  version                      print the version\n"
    "\n"
    "example:\n"
    "  bbnc run hello.bbn\n"
    "\n"
    "bbnc turns bibian into C and compiles it with a C compiler (gcc or clang).\n"
    "Set BBN_CC to choose the compiler. Docs: https://github.com/ln04-kor/bibian\n";

static const char HELP_DEV[] =
    "compiler developer commands:\n"
    "  emit-c <file.bbn>                          print the generated C\n"
    "  dump <tokens|ast|resolve|types|ir> <file>  print one stage of the compiler\n"
    "\n"
    "environment:\n"
    "  BBN_CC      C compiler (default: cc, on Windows gcc)\n"
    "  BBN_CFLAGS  extra C compiler flags, added after -std=c11 -O1 (run) or -O2 (build)\n"
    "              tests use: -Wall -Wextra -Werror (asan: -fsanitize=address,undefined)\n"
    "\n"
    "exit codes:\n"
    "  bbnc: 0 ok, 1 errors in the program, 2 bad command line, 3 out of memory\n"
    "  run:  the program's own code; a bibian program exits 1 when Main fails, 101 on a runtime error\n"
    "\n"
    "diagnostics: <file>:<line>:<col>: error[CODE]: message (codes: docs/ERRORS.md)\n"
    "tests, build: tools/dev.sh help (Windows: tools\\dev.ps1 help)\n";

typedef struct {
    const char *name;
    Action action;
    const char *usage;
    const char *help;
} Command;

static const Command COMMANDS[] = {
    {"run", ACT_RUN, "bbnc run <file.bbn> [args...]",
     "Compiles the file and runs it. Everything after the file is passed to the program.\n"
     "The exit code is the program's own. Nothing is left behind (a temporary folder is used).\n"},
    {"build", ACT_BUILD, "bbnc build <file.bbn> [-o <out>]",
     "Makes an executable. Without -o it is named after the file (hello.bbn -> hello, hello.exe on Windows)\n"
     "and placed in the current folder.\n"},
    {"check", ACT_CHECK, "bbnc check [--json] [--stdin] <file.bbn>",
     "Checks the file and prints errors and warnings. Makes nothing. Exit code 0 if there are no errors.\n"
     "  --json  print them to standard output as one JSON object (for editors):\n"
     "          {\"diagnostics\": [{\"file\", \"line\", \"col\", \"endLine\", \"endCol\",\n"
     "                           \"severity\": \"error\"|\"warning\", \"code\", \"message\"}], \"hidden\": N}\n"
     "          lines and columns start at 1 (columns count characters); 'hidden' counts error lines\n"
     "          past the first 50\n"
     "  --stdin read the text from standard input instead of the file; the file path is still used\n"
     "          in messages and to find 'use \"x.bbn\"' files (editors send unsaved text this way)\n"},
    {"copies", ACT_REPORT_COPIES, "bbnc copies <file.bbn>",
     "Lists every deep copy ('=' on str, arrays, structs that own them) and move ('<-', returning a local):\n"
     "  hello.bbn:5:17: copy 'a' (Student)\n"
     "  hello.bbn:8:12: move 'a'\n"},
    {"doctor", ACT_DOCTOR, "bbnc doctor [--fix] [-y]",
     "Shows where bbnc is, whether it is on PATH, which C compiler it uses, and compiles and runs a small\n"
     "test program. Exit code 0 if everything works, 1 if something is missing.\n"
     "  --fix   install a missing C compiler (shows the commands and asks once)\n"
     "  -y      do not ask\n"},
    {"setup", ACT_SETUP, "bbnc setup [-y] [--prefix <dir>] [--no-modify-path] [--no-install-cc]",
     "Copies this bbnc to <dir>/bin, adds that folder to your PATH, offers to install a C compiler if\n"
     "there is none, then runs 'bbnc doctor'. Running it again with a newer bbnc updates the install.\n"
     "  -y                 do not ask (needed when not run from a terminal)\n"
     "  --prefix <dir>     install under <dir>/bin (default: ~/.local on Linux and macOS,\n"
     "                     %LOCALAPPDATA%\\Programs\\bibian on Windows)\n"
     "  --no-modify-path   do not change PATH or shell files; print what to add instead\n"
     "  --no-install-cc    do not offer to install a C compiler\n"},
    {"uninstall", ACT_UNINSTALL, "bbnc uninstall [-y] [--prefix <dir>]",
     "Removes bbnc and undoes exactly the PATH changes that setup made. A C compiler is left in place.\n"
     "  -y                 do not ask\n"
     "  --prefix <dir>     the folder given to setup\n"},
    {"toolchain", ACT_TOOLCHAIN, TOOLCHAIN_USAGE, TOOLCHAIN_HELP},
    {"emit-c", ACT_EMIT_C, "bbnc emit-c <file.bbn>", "Prints the generated C to standard output.\n"},
};

static const struct {
    const char *name;
    Action action;
} DUMPS[] = {
    {"tokens", ACT_DUMP_TOKENS}, {"ast", ACT_DUMP_AST}, {"resolve", ACT_DUMP_RESOLVE},
    {"types", ACT_DUMP_TYPES},   {"ir", ACT_DUMP_IR},
};

static const Command *find_command(const char *name) {
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++)
        if (strcmp(COMMANDS[i].name, name) == 0) return &COMMANDS[i];
    return NULL;
}

static int help(const char *topic) {
    if (!topic) {
        fputs(HELP_MAIN, stdout);
        return 0;
    }
    if (strcmp(topic, "dev") == 0 || strcmp(topic, "dump") == 0) {
        fputs(HELP_DEV, stdout);
        return 0;
    }
    const Command *c = find_command(topic);
    if (!c) {
        fprintf(stderr, "error: no help for '%s'; run 'bbnc help'\n", topic);
        return 2;
    }
    printf("usage: %s\n\n%s", c->usage, c->help);
    return 0;
}

static bool ends_with(const char *s, const char *suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

/* hello.bbn, dir/hello.bbn -> hello (+ .exe) */
static char *output_name(const char *input) {
    const char *base = input;
    for (const char *p = input; *p; p++)
        if (*p == '/' || *p == '\\') base = p + 1;
    size_t n = strlen(base);
    if (ends_with(base, ".bbn")) n -= 4;
    const char *suffix = proc_exe_suffix();
    char *out = bbn_malloc(n + strlen(suffix) + 1);
    memcpy(out, base, n);
    strcpy(out + n, suffix);
    return out;
}

/* 성공 0, 명령줄 오류 2 (메시지는 이미 출력), 도움말·버전을 마침 -1 */
static int parse_options(int argc, char **argv, Options *o) {
    memset(o, 0, sizeof *o);
    if (argc < 2) {
        fputs(HELP_MAIN, stdout);
        return -1;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0) {
        int rc = help(argc > 2 ? argv[2] : NULL);
        return rc == 0 ? -1 : rc;
    }
    if (strcmp(cmd, "version") == 0 || strcmp(cmd, "--version") == 0) {
        printf("bbnc %s\n", BBN_VERSION);
        return -1;
    }
    int i = 2;
    if (strcmp(cmd, "dump") == 0) {
        if (argc < 3) {
            fputs("error: 'dump' needs a stage: tokens, ast, resolve, types or ir\n", stderr);
            return 2;
        }
        bool found = false;
        for (size_t k = 0; k < sizeof DUMPS / sizeof DUMPS[0]; k++) {
            if (strcmp(argv[2], DUMPS[k].name) == 0) {
                o->action = DUMPS[k].action;
                found = true;
            }
        }
        if (!found) {
            fprintf(stderr, "error: unknown stage '%s'; use tokens, ast, resolve, types or ir\n", argv[2]);
            return 2;
        }
        i = 3;
    } else {
        static const char *const reserved[] = {"new", "add", "remove", "update", "fetch", "test", "fmt"};
        for (size_t k = 0; k < sizeof reserved / sizeof reserved[0]; k++) {
            if (strcmp(cmd, reserved[k]) == 0) {
                fprintf(stderr, "error: '%s' is not available yet\n", cmd);
                return 2;
            }
        }
        const Command *c = find_command(cmd);
        if (!c) {
            if (ends_with(cmd, ".bbn"))
                fprintf(stderr, "error: a command comes first: 'bbnc run %s' or 'bbnc check %s'\n", cmd, cmd);
            else
                fprintf(stderr, "error: unknown command '%s'; run 'bbnc help'\n", cmd);
            return 2;
        }
        o->action = c->action;
        if (o->action == ACT_RUN && argc > 2 && strcmp(argv[2], "--pause") == 0) {
            o->pause = true;
            i = 3;
        }
    }
    if (o->action == ACT_TOOLCHAIN) return 0;
    if (o->action == ACT_SETUP || o->action == ACT_UNINSTALL) {
        for (; i < argc; i++) {
            const char *a = argv[i];
            if (strcmp(a, "-y") == 0 || strcmp(a, "--yes") == 0) {
                o->yes = true;
            } else if (strcmp(a, "--prefix") == 0) {
                if (i + 1 >= argc) {
                    fputs("error: '--prefix' needs a folder\n", stderr);
                    return 2;
                }
                o->prefix = argv[++i];
            } else if (strcmp(a, "--installer") == 0) {
                o->installer = true;
            } else if (o->action == ACT_SETUP && strcmp(a, "--no-install-cc") == 0) {
                o->no_install_cc = true;
            } else if (o->action == ACT_SETUP && strcmp(a, "--no-modify-path") == 0) {
                o->no_modify_path = true;
            } else if (a[0] == '-') {
                fprintf(stderr, "error: unknown option '%s'; run 'bbnc help %s'\n", a, cmd);
                return 2;
            } else {
                fprintf(stderr, "error: '%s' takes no file; remove '%s'\n", cmd, a);
                return 2;
            }
        }
        return 0;
    }
    if (o->action == ACT_DOCTOR) {
        for (; i < argc; i++) {
            const char *a = argv[i];
            if (strcmp(a, "--fix") == 0) o->fix = true;
            else if (strcmp(a, "-y") == 0 || strcmp(a, "--yes") == 0) o->yes = true;
            else if (a[0] == '-') {
                fprintf(stderr, "error: unknown option '%s'; run 'bbnc help doctor'\n", a);
                return 2;
            } else {
                fprintf(stderr, "error: 'doctor' takes no file; remove '%s'\n", a);
                return 2;
            }
        }
        return 0;
    }
    for (; i < argc; i++) {
        const char *a = argv[i];
        if (o->input && o->action == ACT_RUN) {
            /* run: 파일 뒤는 모두 프로그램 인자 */
            o->prog_argc = argc - i;
            o->prog_argv = argv + i;
            break;
        }
        if (o->action == ACT_CHECK && strcmp(a, "--json") == 0) {
            o->json = true;
            continue;
        }
        if (o->action == ACT_CHECK && strcmp(a, "--stdin") == 0) {
            o->from_stdin = true;
            continue;
        }
        if (o->action == ACT_BUILD && strcmp(a, "-o") == 0) {
            if (i + 1 >= argc) {
                fputs("error: '-o' needs an output path\n", stderr);
                return 2;
            }
            o->output = argv[++i];
            continue;
        }
        if (a[0] == '-' && a[1] != '\0') {
            fprintf(stderr, "error: unknown option '%s'; run 'bbnc help %s'\n", a, cmd);
            return 2;
        }
        if (o->input) {
            fprintf(stderr, "error: only one input file is supported; remove '%s'\n", a);
            return 2;
        }
        o->input = a;
    }
    if (!o->input) {
        fprintf(stderr, "error: no input file; usage: bbnc %s <file.bbn>\n", cmd);
        return 2;
    }
    if (o->action == ACT_BUILD && !o->output) o->output = o->default_output = output_name(o->input);
    return 0;
}

/* BBN_CFLAGS: 공백으로 나눈 추가 C 컴파일러 옵션 (개발·테스트용). 기본 -O1(run)/-O2(build) 뒤에 붙어 덮어쓸 수 있다. */
static size_t split_flags(char *s, char **dst, size_t cap) {
    size_t n = 0;
    while (s && *s && n < cap) {
        while (*s == ' ' || *s == '\t') *s++ = '\0';
        if (!*s) break;
        dst[n++] = s;
        while (*s && *s != ' ' && *s != '\t') s++;
    }
    return n;
}

/* build: C를 만들어 o->output으로 컴파일. run: 임시 폴더에 만들고 실행한 뒤 지운다.
 * 돌려주는 값: build는 0 또는 1, run은 프로그램의 종료 코드. */
static int build_and_run(const Ir *ir, const Options *o) {
    char dir[1024];
    if (proc_temp_dir(dir, sizeof dir) != 0) {
        fputs("error: cannot create a temporary directory\n", stderr);
        return 1;
    }
    char cfile[1100], exe[1100];
    snprintf(cfile, sizeof cfile, "%s/main.c", dir);
    snprintf(exe, sizeof exe, "%s/main%s", dir, proc_exe_suffix());
    const char *target = o->action == ACT_BUILD ? o->output : exe;

    Buf c = {0};
    emit_c(ir, &c);
    FILE *f = fopen(cfile, "wb");
    bool wrote = f && fwrite(c.data, 1, c.len, f) == c.len;
    if (f && fclose(f) != 0) wrote = false;
    buf_free(&c);
    int result = 1;
    char *cc_found = NULL;
    if (!wrote) {
        fprintf(stderr, "error: cannot write '%s'\n", cfile);
        goto done;
    }

    cc_found = cc_find();
    const char *cc = cc_found ? cc_found : proc_default_cc();
    const char *env_flags = getenv("BBN_CFLAGS");
    char *flags = NULL;
    if (env_flags) {
        size_t len = strlen(env_flags);
        flags = bbn_malloc(len + 1);
        memcpy(flags, env_flags, len + 1);
    }
    char *argv[80];
    size_t n = 0;
    argv[n++] = (char *)cc;
    argv[n++] = "-std=c11";
    /* run은 고쳐 보고 다시 돌리는 용도라 빌드 시간을 줄이는 -O1, build는 배포용이라 -O2.
     * Lantern Below(1.9k줄) 기준 -O1: 빌드 약 35% 단축, 실행 약 12% 느림. */
    argv[n++] = o->action == ACT_BUILD ? "-O2" : "-O1";
    n += split_flags(flags, argv + n, 70);
    argv[n++] = "-o";
    argv[n++] = (char *)target;
    argv[n++] = cfile;
    argv[n++] = "-lm"; /* std::math (sqrt, pow). gcc·clang 모두 받고, 쓰지 않으면 링크되지 않는다 */
    argv[n] = NULL;
    char errfile[1100];
    snprintf(errfile, sizeof errfile, "%s/cc.err", dir);
    int os_error = 0;
    int rc = proc_run_capture(argv, errfile, &os_error);
    free(flags);
    char *errtext = NULL;
    size_t errlen = 0;
    FILE *ef = fopen(errfile, "rb");
    if (ef) {
        Buf eb = {0};
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, ef)) > 0) buf_push(&eb, chunk, got);
        fclose(ef);
        errtext = eb.data; /* NUL로 끝난다 (비었으면 NULL) */
        errlen = eb.len;
    }
    proc_remove_file(errfile);
    if (errlen) {
        fwrite(errtext, 1, errlen, stderr);
        fflush(stderr);
    }
    if (rc != 0) {
        cc_explain(cc_classify(rc, os_error, errtext, false, 0), cc, stderr);
        free(errtext);
        goto done;
    }
    free(errtext);
    if (o->action == ACT_BUILD) {
        result = 0;
        goto done;
    }

    char **pargv = bbn_calloc((size_t)o->prog_argc + 2, sizeof *pargv);
    pargv[0] = exe;
    for (int i = 0; i < o->prog_argc; i++) pargv[i + 1] = o->prog_argv[i];
    int run_error = 0;
    result = proc_run_capture(pargv, NULL, &run_error);
    free(pargv);
    if (result < 0) {
        cc_explain(cc_classify(0, 0, NULL, true, run_error), cc, stderr);
        result = 1;
    }
    proc_remove_file(exe);

done:
    free(cc_found);
    proc_remove_file(cfile);
    proc_remove_dir(dir);
    return result;
}

/* 파일 하나를 모든 단계로 처리하고 o->action을 한다. 돌려주는 값은 bbnc의 종료 코드 (run은 프로그램의 것). */
static int compile(const Options *op, SourceMap *sm, uint32_t file) {
    const Options o = *op;
    Diags diags;
    diag_init(&diags);
    Arena arena;
    arena_init(&arena);
    Interner in;
    interner_init(&in);
    Buf out = {0};
    int result = 0;

    /* 단계: lex → parse → resolve → types → own → lower → emit_c (뒤 단계는 다음 작업에서 붙는다).
     * 앞 단계에 오류가 있으면 다음 단계로 가지 않는다. */
    TokenList toks = lex_file(&arena, sm, file, &in, &diags);
    Ast *ast = NULL;
    if (o.action != ACT_DUMP_TOKENS && diag_error_count(&diags) == 0)
        ast = parse_file(&arena, &toks, &in, &diags);
    /* use "geo.bbn"으로 가져온 파일들을 읽어 같은 AST에 붙인다 */
    if (ast && o.action != ACT_DUMP_AST && diag_error_count(&diags) == 0) modules_load(&arena, ast, sm, &in, &diags);
    /* use한 std 모듈의 함수를 본문 없는 함수로 붙인다 (AST 덤프는 사용자 파일만 보인다) */
    if (ast && o.action != ACT_DUMP_AST && diag_error_count(&diags) == 0) std_attach(&arena, ast, sm, &in, &diags);
    Resolved *res = NULL;
    if (ast && o.action != ACT_DUMP_AST && diag_error_count(&diags) == 0)
        res = resolve_file(&arena, ast, sm, &in, &diags);
    Typed *typed = NULL;
    if (res && o.action != ACT_DUMP_RESOLVE && diag_error_count(&diags) == 0)
        typed = types_file(&arena, ast, res, sm, &in, &diags);
    if (typed && o.action != ACT_DUMP_TYPES && diag_error_count(&diags) == 0)
        own_check(ast, res, typed, sm, &in, &diags);
    Ir *ir = NULL;
    bool wants_ir = o.action == ACT_DUMP_IR || o.action == ACT_EMIT_C || o.action == ACT_RUN ||
                    o.action == ACT_BUILD;
    if (typed && wants_ir && diag_error_count(&diags) == 0) ir = lower_program(&arena, ast, res, typed, sm, &in);
    switch (o.action) {
    case ACT_CHECK:
        break;
    case ACT_DUMP_TOKENS:
        lex_dump(&toks, sm, &in, &out);
        break;
    case ACT_DUMP_AST:
        if (ast) ast_dump(ast, sm, &in, &out);
        break;
    case ACT_DUMP_RESOLVE:
        if (res) resolve_dump(res, ast, sm, &in, &out);
        break;
    case ACT_DUMP_TYPES:
        if (typed) types_dump(typed, res, ast, sm, &in, &out);
        break;
    case ACT_DUMP_IR:
        if (ir) ir_dump(ir, &out);
        break;
    case ACT_EMIT_C:
        if (ir) emit_c(ir, &out);
        break;
    case ACT_REPORT_COPIES:
        if (typed && diag_error_count(&diags) == 0) report_copies(ast, res, typed, sm, &in, &out);
        break;
    case ACT_RUN:
    case ACT_BUILD:
    case ACT_DOCTOR:
    case ACT_SETUP:
    case ACT_UNINSTALL:
    case ACT_TOOLCHAIN:
        break;
    }

    if (out.len) fwrite(out.data, 1, out.len, stdout);
    fflush(stdout);
    /* 경고만 있으면 계속한다. 진단은 프로그램 실행 전에 표준 오류로 */
    if (o.json) diag_print_json(&diags, sm, stdout);
    else diag_print(&diags, sm, stderr);
    fflush(stderr);
    if (result == 0 && diag_error_count(&diags) > 0) result = 1;
    if (result == 0 && ir && (o.action == ACT_RUN || o.action == ACT_BUILD)) result = build_and_run(ir, &o);
    ir_free(ir);
    buf_free(&out);
    interner_free(&in);
    arena_free(&arena);
    diag_free(&diags);
    return result;
}

/* run --pause: 창이 바로 닫히지 않게 */
static void pause_for_enter(void) {
    fputs("\nPress Enter to close.", stdout);
    fflush(stdout);
    char line[16];
    if (!fgets(line, sizeof line, stdin)) { /* 입력이 닫혔으면 그냥 끝낸다 */
    }
    putchar('\n');
}

int driver_run(int argc, char **argv) {
    sys_console_init();
    int delegated = toolchain_dispatch(argc, argv);
    if (delegated >= 0) return delegated;
    Options o;
    int rc = parse_options(argc, argv, &o);
    if (rc != 0) return rc < 0 ? 0 : rc;
    if (o.action == ACT_TOOLCHAIN) return toolchain_run(argc - 2, argv + 2);
    if (o.action == ACT_DOCTOR) return doctor_run(o.fix, o.yes);
    if (o.action == ACT_SETUP || o.action == ACT_UNINSTALL) {
        InstallOptions io = {o.prefix, o.yes, !o.no_modify_path, o.installer, !o.no_install_cc};
        return o.action == ACT_SETUP ? setup_run(&io) : uninstall_run(&io);
    }

    SourceMap sm;
    sourcemap_init(&sm);
    uint32_t file;
    if (o.from_stdin && source_load_stdin(&sm, o.input, &file) != 0) {
        fputs("error: cannot read standard input\n", stderr);
        sourcemap_free(&sm);
        return 2;
    }
    if (!o.from_stdin && source_load(&sm, o.input, &file) != 0) {
        size_t n = strlen(o.input);
        char *with_ext = bbn_malloc(n + 5);
        memcpy(with_ext, o.input, n);
        memcpy(with_ext + n, ".bbn", 5);
        FILE *probe = ends_with(o.input, ".bbn") ? NULL : fopen(with_ext, "rb");
        if (probe) {
            fclose(probe);
            fprintf(stderr, "error: cannot read '%s'; did you mean '%s'?\n", o.input, with_ext);
        } else {
            fprintf(stderr, "error: cannot read '%s'\n", o.input);
        }
        free(with_ext);
        sourcemap_free(&sm);
        free(o.default_output);
        if (o.pause) pause_for_enter();
        return 2;
    }
    if (o.pause) {
        /* 파일 연결로 실행: 프로그램이 자기 폴더의 파일을 상대 경로로 열 수 있게 */
        const char *slash = NULL;
        for (const char *q = o.input; *q; q++)
            if (*q == '/' || *q == '\\') slash = q;
        if (slash) {
            size_t dn = (size_t)(slash - o.input);
            char *dir = bbn_malloc(dn + 2);
            memcpy(dir, o.input, dn ? dn : 1);
            dir[dn ? dn : 1] = '\0';
            if (sys_chdir(dir) != 0) fprintf(stderr, "warning: cannot change to the folder '%s'\n", dir);
            free(dir);
        }
    }
    int result = compile(&o, &sm, file);
    if (o.pause) pause_for_enter();
    sourcemap_free(&sm);
    free(o.default_output);
    return result;
}
