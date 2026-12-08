/* std::os: 프로세스. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). */

//bbn void Exit(int code)
/* 출력 버퍼만 비우고 바로 끝낸다. 열린 블록의 해제와 Drop은 실행하지 않는다 (메모리는 운영체제가 회수한다).
 * 컴파일러는 이 호출 뒤를 도달할 수 없는 곳으로 본다 (types의 terminates). */
__attribute__((noreturn, unused)) static void bbn_std_os_Exit(const char *bbn_where, int64_t code) {
    if (code < 0 || code > 255) bbn_panic(bbn_where, "exit code %lld out of range (0 to 255)", (long long)code);
    fflush(stdout);
    fflush(stderr);
    exit((int)code);
}
