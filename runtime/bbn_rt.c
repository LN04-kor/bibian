/* bibian 런타임: bbnc가 생성하는 C 파일 앞에 그대로 붙는다 (빌드 때 bbnc 안에 문자열로 들어간다).
 * 생성 프로그램 종료 코드: 0 정상, 1 Main이 Fail을 반환, 101 런타임 오류. */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BBN_FN static __attribute__((unused))

/* 콘솔: Windows에서는 입력·출력 코드 페이지를 UTF-8로 바꾸고, 끝날 때(정상 종료, Ctrl+C) 되돌린다.
 * 비정상 종료 때는 창이 UTF-8로 남을 수 있다. 다른 OS에서는 아무것도 하지 않는다. */
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
static UINT bbn_rt_cp_out, bbn_rt_cp_in;
static void bbn_rt_console_restore(void) {
    if (bbn_rt_cp_out) SetConsoleOutputCP(bbn_rt_cp_out);
    if (bbn_rt_cp_in) SetConsoleCP(bbn_rt_cp_in);
}
static BOOL WINAPI bbn_rt_console_ctrl(DWORD type) {
    (void)type;
    bbn_rt_console_restore();
    return FALSE; /* 기본 처리(종료)를 계속한다 */
}
BBN_FN void bbn_rt_console_init(void) {
    bbn_rt_cp_out = GetConsoleOutputCP();
    bbn_rt_cp_in = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    atexit(bbn_rt_console_restore);
    SetConsoleCtrlHandler(bbn_rt_console_ctrl, TRUE);
}
#else
BBN_FN void bbn_rt_console_init(void) {}
#endif

/* 문자열: cap < 0이면 리터럴(정적 버퍼)이라 해제하지 않는다 */
typedef struct {
    char *ptr;
    int64_t len;
    int64_t cap;
} bbn_str;

/* 가변 배열: 원소 타입은 생성 코드가 안다 */
typedef struct {
    void *ptr;
    int64_t len;
    int64_t cap;
} bbn_arr;

__attribute__((noreturn, unused, format(printf, 2, 3))) static void bbn_panic(const char *where, const char *fmt, ...) {
    fflush(stdout);
    fprintf(stderr, "%s: runtime error: ", where);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(101);
}

__attribute__((noreturn, unused)) static void bbn_oom(void) {
    fflush(stdout);
    fputs("runtime error: out of memory\n", stderr);
    exit(101);
}

BBN_FN void *bbn_alloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) bbn_oom();
    return p;
}

BBN_FN void bbn_str_free(bbn_str *s) {
    if (s->cap > 0) free(s->ptr);
    *s = (bbn_str){0};
}

BBN_FN bbn_str bbn_str_copy(const bbn_str *s) {
    if (s->len == 0) return (bbn_str){0};
    char *p = bbn_alloc((size_t)s->len);
    memcpy(p, s->ptr, (size_t)s->len);
    return (bbn_str){p, s->len, s->len};
}

BBN_FN bbn_str bbn_str_from(const char *a, size_t na, const char *b, size_t nb, const char *c, size_t nc) {
    size_t n = na + nb + nc;
    char *p = bbn_alloc(n);
    memcpy(p, a, na);
    memcpy(p + na, b, nb);
    memcpy(p + na + nb, c, nc);
    return (bbn_str){p, (int64_t)n, (int64_t)n};
}

BBN_FN bool bbn_str_eq(bbn_str a, bbn_str b) {
    return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0);
}

BBN_FN uint8_t bbn_byte_at(const bbn_str *s, int64_t i, const char *where) {
    if (i < 0 || i >= s->len)
        bbn_panic(where, "index %lld out of range for length %lld", (long long)i, (long long)s->len);
    return (uint8_t)s->ptr[i];
}

BBN_FN void *bbn_index(bbn_arr *a, int64_t i, size_t size, const char *where) {
    if (i < 0 || i >= a->len)
        bbn_panic(where, "index %lld out of range for length %lld", (long long)i, (long long)a->len);
    return (char *)a->ptr + (size_t)i * size;
}

BBN_FN void bbn_arr_push(bbn_arr *a, const void *v, size_t size) {
    if (a->len == a->cap) {
        int64_t cap = a->cap ? a->cap * 2 : 4;
        if ((uint64_t)cap > (uint64_t)PTRDIFF_MAX / size) bbn_oom();
        void *p = realloc(a->ptr, (size_t)cap * size);
        if (!p) bbn_oom();
        a->ptr = p;
        a->cap = cap;
    }
    memcpy((char *)a->ptr + (size_t)a->len * size, v, size);
    a->len++;
}

BBN_FN void bbn_arr_free_raw(bbn_arr *a) {
    free(a->ptr);
    *a = (bbn_arr){0};
}

BBN_FN bbn_arr bbn_arr_clone_raw(const bbn_arr *a, size_t size) {
    if (a->len == 0) return (bbn_arr){0};
    void *p = bbn_alloc((size_t)a->len * size);
    memcpy(p, a->ptr, (size_t)a->len * size);
    return (bbn_arr){p, a->len, a->len};
}

/* ---------- 출력 ---------- */

BBN_FN void bbn_print_i(int64_t v) {
    printf("%lld", (long long)v);
}

BBN_FN void bbn_print_u(uint64_t v) {
    printf("%llu", (unsigned long long)v);
}

/* 기본 소수점 아래 6자리(C의 %f), 끝의 0은 정리하되 소수점 아래 한 자리는 남긴다 */
BBN_FN void bbn_print_f(double v) {
    char buf[512];
    snprintf(buf, sizeof buf, "%f", v);
    char *dot = strchr(buf, '.');
    if (dot) {
        char *end = buf + strlen(buf) - 1;
        while (end > dot + 1 && *end == '0') *end-- = '\0';
    }
    fputs(buf, stdout);
}

BBN_FN void bbn_print_b(bool v) {
    fputs(v ? "true" : "false", stdout);
}

BBN_FN void bbn_print_s(bbn_str s) {
    if (s.len) fwrite(s.ptr, 1, (size_t)s.len, stdout);
}

/* ---------- 변환 ---------- */

BBN_FN int64_t bbn_conv_s(int64_t v, int64_t lo, int64_t hi, const char *ty, const char *where) {
    if (v < lo || v > hi) bbn_panic(where, "value %lld out of range for '%s'", (long long)v, ty);
    return v;
}

BBN_FN uint64_t bbn_conv_su(int64_t v, uint64_t hi, const char *ty, const char *where) {
    if (v < 0 || (uint64_t)v > hi) bbn_panic(where, "value %lld out of range for '%s'", (long long)v, ty);
    return (uint64_t)v;
}

BBN_FN int64_t bbn_conv_us(uint64_t v, int64_t hi, const char *ty, const char *where) {
    if (v > (uint64_t)hi) bbn_panic(where, "value %llu out of range for '%s'", (unsigned long long)v, ty);
    return (int64_t)v;
}

BBN_FN uint64_t bbn_conv_u(uint64_t v, uint64_t hi, const char *ty, const char *where) {
    if (v > hi) bbn_panic(where, "value %llu out of range for '%s'", (unsigned long long)v, ty);
    return v;
}

/* 실수 → 정수: 0 쪽으로 버린다. NaN이나 범위 밖은 런타임 오류 */
BBN_FN double bbn_conv_f(double v, double lo, double hi_excl, const char *ty, const char *where) {
    /* 0 쪽으로 버림. libm 없이: 2^52 이상의 double은 이미 정수다. */
    double t = v;
    if (v > -4503599627370496.0 && v < 4503599627370496.0) t = (double)(int64_t)v;
    if (t != t || t < lo || t >= hi_excl) bbn_panic(where, "value %g out of range for '%s'", v, ty);
    return t;
}

/* ---------- 파일 ---------- */

BBN_FN bool bbn_read_file(bbn_str *out, bbn_str *err, bbn_str path) {
    char *cpath = bbn_alloc((size_t)path.len + 1);
    memcpy(cpath, path.ptr, (size_t)path.len);
    cpath[path.len] = '\0';
    FILE *f = fopen(cpath, "rb");
    free(cpath);
    if (!f) {
        const char *why = errno == ENOENT ? "no such file '" : "cannot open '";
        *err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
        return false;
    }
    bbn_str s = {0};
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) {
        if (s.len + (int64_t)n > s.cap) {
            int64_t cap = s.cap ? s.cap * 2 : 16384;
            while (cap < s.len + (int64_t)n) cap *= 2;
            char *p = realloc(s.cap > 0 ? s.ptr : NULL, (size_t)cap);
            if (!p) bbn_oom();
            s.ptr = p;
            s.cap = cap;
        }
        memcpy(s.ptr + s.len, chunk, n);
        s.len += (int64_t)n;
    }
    bool bad = ferror(f) != 0;
    fclose(f);
    if (bad) {
        bbn_str_free(&s);
        const char *why = "cannot read '";
        *err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
        return false;
    }
    *out = s;
    return true;
}
