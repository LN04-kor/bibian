/* std::time: 시간 재기와 기다리기. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). 날짜·달력·시간대는 다루지 않는다. */
#include <time.h>

//bbn int NowMs()
/* 정해지지 않은 어떤 시점부터 흐른 밀리초. 시스템 시계를 바꿔도 뒤로 가지 않는다 (단조 시계).
 * 두 값의 차이로 걸린 시간을 잰다. 날짜로 바꿀 수 없다. */
BBN_FN int64_t bbn_std_time_NowMs(const char *bbn_where) {
    (void)bbn_where;
#if defined(_WIN32)
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (int64_t)(now.QuadPart / freq.QuadPart * 1000 + now.QuadPart % freq.QuadPart * 1000 / freq.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

//bbn void Sleep(int ms)
/* ms 밀리초 이상 멈춘다 (운영체제가 더 늦게 깨울 수 있다). 0은 바로 돌아온다. 음수는 실행 중 오류 */
BBN_FN void bbn_std_time_Sleep(const char *bbn_where, int64_t ms) {
    if (ms < 0) bbn_panic(bbn_where, "'Sleep' takes 0 or more milliseconds, got %lld", (long long)ms);
    fflush(stdout);
#if defined(_WIN32)
    while (ms > 0) {
        DWORD step = ms > 0x7fffffff ? 0x7fffffff : (DWORD)ms;
        Sleep(step);
        ms -= step;
    }
#else
    struct timespec t = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000L};
    while (nanosleep(&t, &t) != 0 && errno == EINTR) {
    }
#endif
}
