/* std::os: 프로세스. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). */

#if defined(_WIN32)
#include <shellapi.h>
#endif

//bbn void Exit(int code)
/* 출력 버퍼만 비우고 바로 끝낸다. 열린 블록의 해제와 Drop은 실행하지 않는다 (메모리는 운영체제가 회수한다).
 * 컴파일러는 이 호출 뒤를 도달할 수 없는 곳으로 본다 (types의 terminates). */
__attribute__((noreturn, unused)) static void bbn_std_os_Exit(const char *bbn_where, int64_t code) {
    if (code < 0 || code > 255) bbn_panic(bbn_where, "exit code %lld out of range (0 to 255)", (long long)code);
    fflush(stdout);
    fflush(stderr);
    exit((int)code);
}

//bbn str[] Args()
/* 프로그램 이름을 뺀 명령줄 인자. Windows는 UTF-16 명령줄을 UTF-8로 바꾼다 */
BBN_FN bbn_arr bbn_std_os_Args(const char *bbn_where) {
    (void)bbn_where;
    bbn_arr out = {0};
#if defined(_WIN32)
    int n = 0;
    wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
    if (w) {
        for (int i = 1; i < n; i++) {
            int need = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, NULL, 0, NULL, NULL);
            bbn_str s = {0};
            if (need > 1) {
                char *buf = bbn_alloc((size_t)need);
                WideCharToMultiByte(CP_UTF8, 0, w[i], -1, buf, need, NULL, NULL);
                s = (bbn_str){buf, need - 1, need};
            }
            bbn_arr_push(&out, &s, sizeof s);
        }
        LocalFree(w);
        return out;
    }
#endif
    for (int i = 1; i < bbn_rt_argc; i++) {
        bbn_str s = bbn_rt_argv[i][0] ? bbn_str_from(bbn_rt_argv[i], strlen(bbn_rt_argv[i]), "", 0, "", 0) : (bbn_str){0};
        bbn_arr_push(&out, &s, sizeof s);
    }
    return out;
}
