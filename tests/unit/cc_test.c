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
    CHECK(cc_classify(0, 0, "", true, 4551) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 225) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 1260) == CC_FAIL_BLOCKED);
    CHECK(cc_classify(0, 0, "", true, 5) == CC_FAIL_BLOCKED);
    /* 그 밖 */
    CHECK(cc_classify(1, 0, "main.c:3:5: error: expected ';' before 'return'\n", false, 0) == CC_FAIL_BUG);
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
