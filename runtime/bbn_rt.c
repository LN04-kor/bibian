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
static void bbn_rt_console_restore(void) {}
#endif

/* 런타임 오류와 os::Exit의 즉시 종료. 출력을 비우고 콘솔을 되돌린 뒤 _Exit로 끝낸다.
 * exit()가 아닌 이유: 열린 블록의 메모리를 해제하지 않고 끝나므로, exit()의 atexit 단계에서
 * 도는 누수 검사기(LeakSanitizer)가 의도된 미해제를 누수로 보고해 출력과 종료 코드를 바꾼다. */
__attribute__((noreturn, unused)) static void bbn_rt_quit(int code) {
    fflush(stdout);
    fflush(stderr);
    bbn_rt_console_restore();
    _Exit(code);
}

/* main의 인자 (std::os Args가 읽는다) */
static int bbn_rt_argc;
static char **bbn_rt_argv;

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
    bbn_rt_quit(101);
}

__attribute__((noreturn, unused)) static void bbn_oom(void) {
    fflush(stdout);
    fputs("runtime error: out of memory\n", stderr);
    bbn_rt_quit(101);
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

/* xs.Sort()의 비교 함수: 정수는 폭별, float는 NaN을 맨 뒤로, str은 바이트 순서 (짧은 쪽이 앞) */
#define BBN_CMP(name, T)                                                                                               \
    static __attribute__((unused)) int bbn_cmp_##name(const void *pa, const void *pb) {                               \
        T a = *(const T *)pa, b = *(const T *)pb;                                                                      \
        return (a > b) - (a < b);                                                                                      \
    }
BBN_CMP(s8, int8_t)
BBN_CMP(s16, int16_t)
BBN_CMP(s32, int32_t)
BBN_CMP(s64, int64_t)
BBN_CMP(u8, uint8_t)
BBN_CMP(u16, uint16_t)
BBN_CMP(u32, uint32_t)
BBN_CMP(u64, uint64_t)

BBN_FN int bbn_cmp_f0(const void *pa, const void *pb) {
    double a = *(const double *)pa, b = *(const double *)pb;
    if (a != a) return b != b ? 0 : 1;
    if (b != b) return -1;
    return (a > b) - (a < b);
}

BBN_FN int bbn_cmp_str0(const void *pa, const void *pb) {
    const bbn_str *a = pa, *b = pb;
    int64_t n = a->len < b->len ? a->len : b->len;
    int c = n ? memcmp(a->ptr, b->ptr, (size_t)n) : 0;
    if (c) return c < 0 ? -1 : 1;
    return (a->len > b->len) - (a->len < b->len);
}

/* s.Append(x): 모자라면 두 배로 다시 할당한다. 리터럴(cap < 0)이면 먼저 힙으로 복사한다.
 * x가 s 자신의 버퍼를 가리켜도 된다 (s.Append(s)). */
BBN_FN void bbn_str_append(bbn_str *s, bbn_str x) {
    if (x.len == 0) return;
    if (x.len > INT64_MAX - s->len) bbn_oom();
    int64_t need = s->len + x.len;
    if (s->cap < need) {
        int64_t cap = s->cap > 0 ? s->cap : 16;
        while (cap < need) cap = cap > INT64_MAX / 2 ? need : cap * 2;
        if ((uint64_t)cap > (uint64_t)PTRDIFF_MAX) bbn_oom();
        char *p;
        if (s->cap > 0) {
            uintptr_t base = (uintptr_t)s->ptr, at = (uintptr_t)x.ptr;
            bool inside = at >= base && at < base + (uintptr_t)s->cap;
            p = realloc(s->ptr, (size_t)cap);
            if (!p) bbn_oom();
            if (inside) x.ptr = p + (at - base);
        } else {
            p = bbn_alloc((size_t)cap);
            if (s->len) memcpy(p, s->ptr, (size_t)s->len);
        }
        s->ptr = p;
        s->cap = cap;
    }
    memmove(s->ptr + s->len, x.ptr, (size_t)x.len);
    s->len = need;
}

/* s.Append(n): 정수를 10진 숫자로 바로 붙인다 (임시 문자열 없음) */
BBN_FN void bbn_str_append_i(bbn_str *s, int64_t v) {
    char buf[24];
    int n = snprintf(buf, sizeof buf, "%lld", (long long)v);
    bbn_str_append(s, (bbn_str){buf, n, -1});
}
BBN_FN void bbn_str_append_u(bbn_str *s, uint64_t v) {
    char buf[24];
    int n = snprintf(buf, sizeof buf, "%llu", (unsigned long long)v);
    bbn_str_append(s, (bbn_str){buf, n, -1});
}

/* s.AppendByte(b) */
BBN_FN void bbn_str_append_byte(bbn_str *s, uint8_t b) {
    char c = (char)b;
    bbn_str_append(s, (bbn_str){&c, 1, -1});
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

/* 용량을 n 이상으로 (길이는 그대로) */
BBN_FN void bbn_arr_reserve(bbn_arr *a, int64_t n, size_t size) {
    if (n <= a->cap) return;
    if ((uint64_t)n > (uint64_t)PTRDIFF_MAX / size) bbn_oom();
    void *p = realloc(a->ptr, (size_t)n * size);
    if (!p) bbn_oom();
    a->ptr = p;
    a->cap = n;
}

/* xs.Insert(i, v): 0 <= i <= len, 뒤 원소를 한 칸씩 민다 */
BBN_FN void bbn_arr_insert(bbn_arr *a, int64_t i, const void *v, size_t size, const char *where) {
    if (i < 0 || i > a->len)
        bbn_panic(where, "index %lld out of range for 'Insert' into length %lld", (long long)i, (long long)a->len);
    bbn_arr_push(a, v, size);
    char *p = a->ptr;
    memmove(p + (size_t)(i + 1) * size, p + (size_t)i * size, (size_t)(a->len - 1 - i) * size);
    memcpy(p + (size_t)i * size, v, size);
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

/* f에 쓴다: 표준 출력(Print, PrintLn)과 표준 오류(EPrint, EPrintLn)가 같이 쓴다 */
BBN_FN void bbn_fprint_i(FILE *f, int64_t v) {
    fprintf(f, "%lld", (long long)v);
}

BBN_FN void bbn_fprint_u(FILE *f, uint64_t v) {
    fprintf(f, "%llu", (unsigned long long)v);
}

/* 실수 서식: 기본 소수점 아래 6자리(C의 %f), 끝의 0은 정리하되 소수점 아래 한 자리는 남긴다.
 * PrintLn과 ToStr이 같이 쓴다. buf는 512바이트 이상 */
BBN_FN void bbn_format_f(char *buf, size_t cap, double v) {
    snprintf(buf, cap, "%f", v);
    char *dot = strchr(buf, '.');
    if (dot) {
        char *end = buf + strlen(buf) - 1;
        while (end > dot + 1 && *end == '0') *end-- = '\0';
    }
}

BBN_FN void bbn_fprint_f(FILE *f, double v) {
    char buf[512];
    bbn_format_f(buf, sizeof buf, v);
    fputs(buf, f);
}

BBN_FN void bbn_fprint_b(FILE *f, bool v) {
    fputs(v ? "true" : "false", f);
}

BBN_FN void bbn_fprint_s(FILE *f, bbn_str s) {
    if (s.len) fwrite(s.ptr, 1, (size_t)s.len, f);
}

BBN_FN void bbn_print_i(int64_t v) { bbn_fprint_i(stdout, v); }
BBN_FN void bbn_print_u(uint64_t v) { bbn_fprint_u(stdout, v); }
BBN_FN void bbn_print_f(double v) { bbn_fprint_f(stdout, v); }
BBN_FN void bbn_print_b(bool v) { bbn_fprint_b(stdout, v); }
BBN_FN void bbn_print_s(bbn_str s) { bbn_fprint_s(stdout, s); }

/* ---------- 변환 ---------- */

/* ToStr */
BBN_FN bbn_str bbn_to_str_cstr(const char *buf) {
    return bbn_str_from(buf, strlen(buf), "", 0, "", 0);
}
BBN_FN bbn_str bbn_to_str_i(int64_t v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%lld", (long long)v);
    return bbn_to_str_cstr(buf);
}
BBN_FN bbn_str bbn_to_str_u(uint64_t v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%llu", (unsigned long long)v);
    return bbn_to_str_cstr(buf);
}
BBN_FN bbn_str bbn_to_str_f(double v) {
    char buf[512];
    bbn_format_f(buf, sizeof buf, v);
    return bbn_to_str_cstr(buf);
}
BBN_FN bbn_str bbn_to_str_b(bool v) {
    return bbn_to_str_cstr(v ? "true" : "false");
}

/* ToType(s, 숫자 타입): 실패할 수 있다 (| Fail). 앞뒤 공백(스페이스, 탭) 허용, 선택 부호, 10진 숫자.
 * 틀린 형식, 빈 문자열, 타입 범위 밖이면 false와 이유. */
BBN_FN bool bbn_parse_fail(bbn_str *err, bbn_str s, const char *ty, const char *what) {
    char buf[200];
    int64_t lo = 0, hi = s.len;
    while (lo < hi && (s.ptr[lo] == ' ' || s.ptr[lo] == '\t')) lo++;
    if (lo == hi) {
        snprintf(buf, sizeof buf, "cannot convert an empty string to '%s'", ty);
    } else {
        int n = s.len > 40 ? 40 : (int)s.len;
        while (n > 0 && n < s.len && ((unsigned char)s.ptr[n] & 0xC0) == 0x80) n--; /* UTF-8 글자 중간에서 자르지 않는다 */
        snprintf(buf, sizeof buf, "cannot convert \"%.*s%s\" to '%s': %s", n, s.ptr, s.len > 40 ? "..." : "", ty, what);
    }
    *err = bbn_str_from(buf, strlen(buf), "", 0, "", 0);
    return false;
}

BBN_FN void bbn_str_trim(bbn_str s, int64_t *lo, int64_t *hi) {
    int64_t a = 0, b = s.len;
    while (a < b && (s.ptr[a] == ' ' || s.ptr[a] == '\t')) a++;
    while (b > a && (s.ptr[b - 1] == ' ' || s.ptr[b - 1] == '\t')) b--;
    *lo = a;
    *hi = b;
}

/* 정수 타입 하나로: out은 size 바이트 정수. 부호 있으면 lo..hi, 없으면 0..uhi */
BBN_FN bool bbn_str_parse_int(void *out, int size, bool sign, int64_t lo, uint64_t uhi, bbn_str *err, bbn_str s,
                              const char *ty) {
    int64_t i, end;
    bbn_str_trim(s, &i, &end);
    bool neg = false;
    if (i < end && (s.ptr[i] == '+' || s.ptr[i] == '-')) neg = s.ptr[i++] == '-';
    if (i >= end) return bbn_parse_fail(err, s, ty, "not a decimal integer");
    uint64_t v = 0;
    bool over = false;
    for (; i < end; i++) {
        char c = s.ptr[i];
        if (c < '0' || c > '9') return bbn_parse_fail(err, s, ty, "not a decimal integer");
        uint64_t d = (uint64_t)(c - '0');
        if (v > (UINT64_MAX - d) / 10) over = true;
        else v = v * 10 + d;
    }
    uint64_t limit = !sign ? (neg ? 0 : uhi) : neg ? (uint64_t)(-(lo + 1)) + 1 : uhi;
    if (over || v > limit) {
        char what[96];
        if (sign) snprintf(what, sizeof what, "out of range (%lld to %llu)", (long long)lo, (unsigned long long)uhi);
        else snprintf(what, sizeof what, "out of range (0 to %llu)", (unsigned long long)uhi);
        return bbn_parse_fail(err, s, ty, what);
    }
    uint64_t bits = neg ? 0 - v : v;
    switch (size) {
    case 1: *(uint8_t *)out = (uint8_t)bits; break;
    case 2: *(uint16_t *)out = (uint16_t)bits; break;
    case 4: *(uint32_t *)out = (uint32_t)bits; break;
    default: *(uint64_t *)out = bits; break;
    }
    return true;
}

BBN_FN bool bbn_str_parse_float(double *out, bbn_str *err, bbn_str s) {
    int64_t lo, end;
    bbn_str_trim(s, &lo, &end);
    /* 형식: [+-] 숫자+ [. 숫자*] [(e|E) [+-] 숫자+]  또는 [+-] . 숫자+ ... (inf, nan은 받지 않는다) */
    int64_t i = lo;
    if (i < end && (s.ptr[i] == '+' || s.ptr[i] == '-')) i++;
    int64_t digits = 0;
    while (i < end && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++, digits++;
    if (i < end && s.ptr[i] == '.') {
        i++;
        while (i < end && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++, digits++;
    }
    if (digits == 0) return bbn_parse_fail(err, s, "float", "not a decimal number");
    if (i < end && (s.ptr[i] == 'e' || s.ptr[i] == 'E')) {
        i++;
        if (i < end && (s.ptr[i] == '+' || s.ptr[i] == '-')) i++;
        int64_t ed = 0;
        while (i < end && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++, ed++;
        if (ed == 0) return bbn_parse_fail(err, s, "float", "not a decimal number");
    }
    if (i != end) return bbn_parse_fail(err, s, "float", "not a decimal number");
    char small[64];
    char *buf = end - lo < (int64_t)sizeof small ? small : bbn_alloc((size_t)(end - lo) + 1);
    /* memcpy 대신 반복: 상수 문자열에서 gcc -O2가 도달할 수 없는 큰 버퍼 경로로 stringop-overread를 경고한다 */
    for (int64_t k = 0; k < end - lo; k++) buf[k] = s.ptr[lo + k];
    buf[end - lo] = '\0';
    double v = strtod(buf, NULL);
    if (buf != small) free(buf);
    if (v > 1.7976931348623157e308 || v < -1.7976931348623157e308)
        return bbn_parse_fail(err, s, "float", "out of range");
    *out = v;
    return true;
}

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

