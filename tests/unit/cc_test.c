/* cc 단위 테스트: C 컴파일러 실패 분류. 실패하면 위치를 출력하고 1로 끝난다. */
#include "driver/cc.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                               \
        }                                                                             \
    } while (0)

static void test_classify(void) {
    /* 컴파일러 시작 실패 */
    CHECK(cc_classify(-1, 2, "", false, 0) == CC_FAIL_MISSING);
    /* 출력 파일 쓰기 실패 */
    CHECK(cc_classify(1, 0, "/usr/bin/ld: cannot open output file /x/y: Permission denied\n", false, 0) ==
          CC_FAIL_WRITE);
    CHECK(cc_classify(1, 0, "ld: can't open output file for writing: a.out, errno=13", false, 0) == CC_FAIL_WRITE);
    /* macOS xcrun 껍데기 */
    CHECK(cc_classify(1, 0, "xcrun: error: invalid active developer path (/Library/Developer/CommandLineTools)\n",
                      false, 0) == CC_FAIL_XCODE);
    CHECK(cc_classify(1, 0, "note: run xcode-select --install\n", false, 0) == CC_FAIL_XCODE);
    /* 헤더 없는 gcc */
    CHECK(cc_classify(1, 0, "main.c:1:10: fatal error: stdio.h: No such file or directory\n", false, 0) ==
          CC_FAIL_HEADERS);
    /* 컴파일 성공 뒤 실행이 막힘 */
#if defined(_WIN32)
    CHECK(cc_classify(0, 0, "", true, 4551) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 225) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 1260) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 5) == CC_FAIL_BLOCKED);
    /* MSYS2 DLL을 못 찾는 gcc (STATUS_DLL_NOT_FOUND) */
    CHECK(cc_classify((int)0xC0000135u, 0, "", false, 0) == CC_FAIL_TOOLCHAIN);
    /* 접근 위반으로 죽은 컴파일러 (0xC0000005) */
    CHECK(cc_classify((int)0xC0000005u, 0, "", false, 0) == CC_FAIL_CRASHED);
#else
    /* noexec 임시 폴더: EACCES(13), EPERM(1), ENOEXEC(8) */
    CHECK(cc_classify(0, 0, "", true, 13) == CC_FAIL_NOEXEC);
    CHECK(cc_classify(0, 0, "", true, 1) == CC_FAIL_NOEXEC);
    CHECK(cc_classify(0, 0, "", true, 8) == CC_FAIL_NOEXEC);
    /* 신호로 죽은 컴파일러 (OOM killer의 SIGKILL = 128+9) */
    CHECK(cc_classify(137, 0, "", false, 0) == CC_FAIL_CRASHED);
#endif
    /* 출력 폴더 없음, 출력이 폴더 */
    CHECK(cc_classify(1, 0, "/usr/bin/ld: cannot open output file nodir/x: No such file or directory\n", false, 0) ==
          CC_FAIL_WRITE);
    CHECK(cc_classify(1, 0, "/usr/bin/ld: cannot open output file adir: Is a directory\n", false, 0) == CC_FAIL_WRITE);
    CHECK(cc_classify(1, 0, "ld: open() failed, errno=2 (No such file or directory) for 'nodir/x'\n", false, 0) ==
          CC_FAIL_WRITE);
    /* 디스크 가득 참 */
    CHECK(cc_classify(1, 0, "/usr/bin/ld: final link failed: No space left on device\n", false, 0) ==
          CC_FAIL_NO_SPACE);
    CHECK(cc_classify(1, 0, "Assembler messages:\nFatal error: can't write 3 bytes: Disk quota exceeded\n", false, 0) ==
          CC_FAIL_NO_SPACE);
    /* 메모리 부족, 컴파일러 자체 오류 */
    CHECK(cc_classify(1, 0, "gcc: fatal error: Killed signal terminated program cc1\n", false, 0) == CC_FAIL_CRASHED);
    CHECK(cc_classify(1, 0, "cc1: out of memory allocating 65536 bytes\n", false, 0) == CC_FAIL_CRASHED);
    CHECK(cc_classify(4, 0, "main.c:10:1: internal compiler error: Segmentation fault\n", false, 0) == CC_FAIL_CRASHED);
    /* 설치가 깨진 컴파일러 */
    CHECK(cc_classify(1, 0, "collect2: fatal error: cannot find 'ld'\ncompilation terminated.\n", false, 0) ==
          CC_FAIL_TOOLCHAIN);
    CHECK(cc_classify(1, 0, "cc: fatal error: cannot execute 'cc1': execvp: No such file or directory\n", false, 0) ==
          CC_FAIL_TOOLCHAIN);
    CHECK(cc_classify(1, 0, "/usr/bin/ld: cannot find crt1.o: No such file or directory\n", false, 0) ==
          CC_FAIL_TOOLCHAIN);
    CHECK(cc_classify(1, 0, "/usr/bin/ld: cannot find -lc: No such file or directory\n", false, 0) ==
          CC_FAIL_TOOLCHAIN);
    /* 컴파일러가 옵션을 거부 (BBN_CFLAGS, 오래된 컴파일러, C 컴파일러가 아님) */
    CHECK(cc_classify(1, 0, "cc: error: unrecognized command-line option '-fbogus'\n", false, 0) == CC_FAIL_OPTION);
    CHECK(cc_classify(1, 0, "clang: error: unknown argument: '-fbogus'\n", false, 0) == CC_FAIL_OPTION);
    /* 생성한 C를 가리키는 진단이 있을 때만 bbnc 버그 */
    CHECK(cc_classify(1, 0, "main.c:3:5: error: expected ';' before 'return'\n", false, 0) == CC_FAIL_BUG);
    CHECK(cc_classify(1, 0, "/usr/bin/ld: /tmp/ccX.o: in function `main':\nmain.c:(.text+0x5): undefined reference to `bbn_x'\n",
                      false, 0) == CC_FAIL_BUG);
    CHECK(cc_classify(1, 0, "Undefined symbols for architecture arm64:\n  \"_bbn_x\", referenced from:\n", false, 0) ==
          CC_FAIL_BUG);
    /* 근거 없는 실패는 버그라고 하지 않는다 */
    CHECK(cc_classify(1, 0, "", false, 0) == CC_FAIL_UNKNOWN);
    CHECK(cc_classify(1, 0, NULL, false, 0) == CC_FAIL_UNKNOWN);
    CHECK(cc_classify(2, 0, "Unknown option: -=\nusage: python3 [option] ...\n", false, 0) == CC_FAIL_UNKNOWN);
    CHECK(cc_classify(0, 0, "", true, 12345) == CC_FAIL_UNKNOWN);
}

int main(void) {
    test_classify();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    puts("cc: ok");
    return 0;
}
