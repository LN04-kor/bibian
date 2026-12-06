/* install_text 단위 테스트: 셸 설정 블록, PATH 목록, 설치 기록. 실패하면 위치를 출력하고 1로 끝난다. */
#include "driver/install_text.h"
#include "driver/cc_fix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                               \
        }                                                                             \
    } while (0)

#define CHECK_STR(got, want)                                                                    \
    do {                                                                                        \
        const char *g_ = (got), *w_ = (want);                                                   \
        if (strcmp(g_, w_) != 0) {                                                              \
            fprintf(stderr, "%s:%d: got [%s]\n  want [%s]\n", __FILE__, __LINE__, g_, w_);      \
            failures++;                                                                         \
        }                                                                                       \
    } while (0)

static const char BODY[] = "export PATH=\"$HOME/.local/bin:$PATH\"\n";
#define BLOCK "# >>> bibian >>>\nexport PATH=\"$HOME/.local/bin:$PATH\"\n# <<< bibian <<<\n"

static int count(const char *s, const char *needle) {
    int n = 0;
    for (const char *p = strstr(s, needle); p; p = strstr(p + 1, needle)) n++;
    return n;
}

static void test_rc_add(void) {
    char *r = rc_block_add("a\n", BODY);
    CHECK_STR(r, "a\n\n" BLOCK);
    free(r);
    /* 마지막 줄바꿈이 없으면 빈 줄 없이 붙인다: "a"와 "a\n"이 같은 결과가 되면 원상복구가 안 된다 */
    r = rc_block_add("a", BODY);
    CHECK_STR(r, "a\n" BLOCK);
    free(r);
    r = rc_block_add("", BODY);
    CHECK_STR(r, BLOCK);
    free(r);
    r = rc_block_add("a\r\n", BODY);
    CHECK_STR(r, "a\r\n\r\n# >>> bibian >>>\r\nexport PATH=\"$HOME/.local/bin:$PATH\"\r\n# <<< bibian <<<\r\n");
    free(r);
    char *once = rc_block_add("a\n", BODY);
    char *twice = rc_block_add(once, BODY);
    CHECK_STR(twice, once);
    CHECK(count(twice, "# >>> bibian >>>") == 1);
    free(once);
    free(twice);
}

static void test_rc_roundtrip(void) {
    const char *inputs[] = {"", "a", "a\n", "a\r\n", "x\n\ny\n", "# >>> bibian\nkeep\n"};
    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        char *added = rc_block_add(inputs[i], BODY);
        bool found = false;
        char *back = rc_block_remove(added, &found);
        CHECK(found);
        CHECK_STR(back, inputs[i]);
        free(added);
        free(back);
    }
    bool found = true;
    char *same = rc_block_remove("no block\n", &found);
    CHECK(!found);
    CHECK_STR(same, "no block\n");
    free(same);
}

/* 검토 지적: 블록 뒤에 다른 줄이 붙었거나, 끝 표시가 지워진 경우 */
static void test_rc_review(void) {
    bool found;
    char *added = rc_block_add("orig", BODY);
    size_t n = strlen(added);
    char *more = malloc(n + 32);
    memcpy(more, added, n);
    strcpy(more + n, "export FOO=1\n");
    char *back = rc_block_remove(more, &found);
    CHECK(found);
    CHECK_STR(back, "orig\nexport FOO=1\n");
    free(back);
    free(more);
    free(added);

    back = rc_block_remove("a\n" BLOCK "b\n", &found);
    CHECK_STR(back, "a\nb\n");
    free(back);

    /* 끝 표시 없는 시작 표시 뒤에 정상 블록: 정상 블록만 지운다 */
    back = rc_block_remove("a\n# >>> bibian >>>\nuser\n\n" BLOCK, &found);
    CHECK(found);
    CHECK_STR(back, "a\n# >>> bibian >>>\nuser\n");
    free(back);
    /* 시작 표시만 있으면 손대지 않는다 */
    back = rc_block_remove("a\n# >>> bibian >>>\nuser\n", &found);
    CHECK(!found);
    CHECK_STR(back, "a\n# >>> bibian >>>\nuser\n");
    free(back);
}

static void test_path_list(void) {
    bool ch = true;
    char *r = path_list_add("C:\\A;%USERPROFILE%\\bin", "c:\\a\\", &ch);
    CHECK_STR(r, "C:\\A;%USERPROFILE%\\bin");
    CHECK(!ch);
    free(r);
    r = path_list_add("", "C:\\B", &ch);
    CHECK_STR(r, "C:\\B");
    CHECK(ch);
    free(r);
    r = path_list_add("C:\\A;", "C:\\B", &ch);
    CHECK_STR(r, "C:\\A;C:\\B");
    CHECK(ch);
    free(r);
    r = path_list_remove("C:\\A;C:\\B;", "c:\\b", &ch);
    CHECK_STR(r, "C:\\A");
    CHECK(ch);
    free(r);
    r = path_list_remove("C:\\A;%X%", "C:\\B", &ch);
    CHECK_STR(r, "C:\\A;%X%");
    CHECK(!ch);
    free(r);
}

static void test_record(void) {
    InstallRecord r = {0};
    r.path_added = true;
    r.bbn_cc = "C:\\msys64\\ucrt64\\bin\\gcc.exe";
    const char *rcs[] = {"/home/김 철수/.bashrc", "/home/김 철수/.profile"};
    r.rc_files = (char **)rcs;
    r.n_rc = 2;
    r.fish_file = "/home/김 철수/.config/fish/conf.d/bibian.fish";
    char *text = record_write(&r);
    InstallRecord back;
    CHECK(record_read(text, &back));
    CHECK(back.path_added);
    CHECK_STR(back.bbn_cc, r.bbn_cc);
    CHECK(back.n_rc == 2);
    if (back.n_rc == 2) {
        CHECK_STR(back.rc_files[0], rcs[0]);
        CHECK_STR(back.rc_files[1], rcs[1]);
    }
    CHECK_STR(back.fish_file, r.fish_file);
    record_free(&back);
    free(text);

    InstallRecord empty = {0};
    text = record_write(&empty);
    CHECK(record_read(text, &back));
    CHECK(!back.path_added && !back.bbn_cc && back.n_rc == 0 && !back.fish_file);
    record_free(&back);
    free(text);
    CHECK(!record_read("garbage line\n", &back));
}

/* 계획 단계 하나를 "a b c" 문자열로 */
static void step_str(const CcPlan *p, int i, char *buf, size_t cap) {
    buf[0] = '\0';
    for (int k = 0; k < CC_MAX_ARGS && p->steps[i][k]; k++) {
        if (k) strncat(buf, " ", cap - strlen(buf) - 1);
        strncat(buf, p->steps[i][k], cap - strlen(buf) - 1);
    }
}

#define CHECK_STEP(plan, i, want)                    \
    do {                                             \
        char b_[512];                                \
        step_str(&(plan), (i), b_, sizeof b_);       \
        CHECK_STR(b_, want);                         \
    } while (0)

static void test_cc_plan(void) {
    CcProbe pr = {0};
    pr.os = CC_OS_LINUX;
    pr.apt = true;
    pr.root = true;
    CcPlan p = cc_plan(&pr);
    CHECK(p.nsteps == 2);
    CHECK_STEP(p, 0, "apt-get update");
    CHECK_STEP(p, 1, "apt-get install -y --no-install-recommends gcc libc6-dev");

    pr.root = false;
    pr.sudo = true;
    p = cc_plan(&pr);
    CHECK(p.nsteps == 2);
    CHECK_STEP(p, 0, "sudo apt-get update");
    CHECK_STEP(p, 1, "sudo apt-get install -y --no-install-recommends gcc libc6-dev");

    pr.sudo = false;
    p = cc_plan(&pr);
    CHECK(p.nsteps == 0 && p.manual && strstr(p.manual, "apt-get install -y --no-install-recommends gcc libc6-dev"));

    CcProbe apk = {0};
    apk.os = CC_OS_LINUX;
    apk.apk = true;
    apk.root = true;
    p = cc_plan(&apk);
    CHECK(p.nsteps == 1);
    CHECK_STEP(p, 0, "apk add gcc musl-dev");

    CcProbe dnf = {.os = CC_OS_LINUX, .dnf = true, .sudo = true};
    p = cc_plan(&dnf);
    CHECK_STEP(p, 0, "sudo dnf install -y gcc glibc-devel");
    CcProbe pac = {.os = CC_OS_LINUX, .pacman = true, .root = true};
    p = cc_plan(&pac);
    CHECK_STEP(p, 0, "pacman -S --needed --noconfirm gcc");
    CcProbe zyp = {.os = CC_OS_LINUX, .zypper = true, .root = true};
    p = cc_plan(&zyp);
    CHECK_STEP(p, 0, "zypper install -y gcc");

    CcProbe none = {.os = CC_OS_LINUX, .root = true};
    p = cc_plan(&none);
    CHECK(p.nsteps == 0 && p.manual && strstr(p.manual, "install gcc and the C library headers"));

    CcProbe mac = {.os = CC_OS_MACOS};
    p = cc_plan(&mac);
    CHECK(p.nsteps == 1 && p.rerun_after);
    CHECK_STEP(p, 0, "xcode-select --install");

    CcProbe win = {.os = CC_OS_WINDOWS, .winget = true, .msys_bash = "C:\\msys64\\usr\\bin\\bash.exe"};
    p = cc_plan(&win);
    CHECK(p.nsteps == 2 && p.msys_env);
    CHECK_STEP(p, 0, "winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements");
    CHECK_STEP(p, 1, "C:\\msys64\\usr\\bin\\bash.exe -lc pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc");

    win.msys_installed = true;
    win.winget = false;
    p = cc_plan(&win);
    CHECK(p.nsteps == 1);
    CHECK_STEP(p, 0, "C:\\msys64\\usr\\bin\\bash.exe -lc pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc");

    win.msys_installed = false;
    p = cc_plan(&win);
    CHECK(p.nsteps == 0 && p.manual && strstr(p.manual, "msys2.org"));
}

static void test_record_installer(void) {
    InstallRecord back;
    CHECK(record_read("bibian-install 1\npath=1\ninstaller=inno\n", &back));
    CHECK_STR(back.installer, "inno");
    record_free(&back);
    InstallRecord r = {0};
    r.installer = "inno";
    char *text = record_write(&r);
    CHECK(strstr(text, "installer=inno\n") != NULL);
    free(text);
    CHECK(record_read("bibian-install 1\npath=1\n", &back));
    CHECK(back.installer == NULL);
    record_free(&back);
}

int main(void) {
    test_rc_add();
    test_rc_roundtrip();
    test_rc_review();
    test_path_list();
    test_record();
    test_record_installer();
    test_cc_plan();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    puts("install_text: ok");
    return 0;
}
