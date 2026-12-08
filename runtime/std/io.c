/* std::io: 콘솔 입출력. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). Print, PrintLn은 가변 인자라 컴파일러 고유 함수다. */

//bbn intrinsic Print
//bbn intrinsic PrintLn

/* 한 줄 읽기 버퍼에 바이트를 더한다 */
__attribute__((unused))
static void bbn_io_push(bbn_str *s, const char *p, size_t n) {
    if (n == 0) return;
    if (s->len + (int64_t)n > s->cap) {
        int64_t cap = s->cap ? s->cap * 2 : 128;
        while (cap < s->len + (int64_t)n) cap *= 2;
        char *q = realloc(s->cap > 0 ? s->ptr : NULL, (size_t)cap);
        if (!q) bbn_oom();
        s->ptr = q;
        s->cap = cap;
    }
    memcpy(s->ptr + s->len, p, n);
    s->len += (int64_t)n;
}

#if defined(_WIN32)
/* 표준 입력이 콘솔이 아니면 false (호출자가 바이트로 읽는다). 콘솔이면 UTF-16으로 한 줄 읽어 UTF-8로 s에 넣고
 * true. *ok는 한 줄을 읽었는지 (입력 끝이면 false). 코드 페이지 65001 + 바이트 읽기는 비 ASCII가 깨지는 콘솔이 있다.
 * 줄 입력 모드를 잠시 켜고(Enter까지 읽기) 끝나면 되돌린다. 읽기 경계에서 갈린 서로게이트 쌍은 다음 읽기와 합친다. */
static bool bbn_io_console_line(HANDLE h, bbn_str *s, bool *ok) {
    DWORD mode;
    if (!GetConsoleMode(h, &mode)) return false;
    SetConsoleMode(h, mode | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
    *ok = false;
    bool any = false;
    wchar_t w[1025];
    DWORD carry = 0; /* w[0]에 남겨 둔 앞 읽기의 상위 서로게이트 수 (0 또는 1) */
    for (;;) {
        DWORD got = 0;
        if (!ReadConsoleW(h, w + carry, 1024, &got, NULL) || got == 0) break;
        any = true;
        got += carry;
        carry = 0;
        DWORD n = got;
        bool eol = false;
        for (DWORD i = 0; i < got; i++) {
            if (w[i] == L'\n') {
                n = i;
                eol = true;
                break;
            }
        }
        if (s->len == 0 && n > 0 && w[0] == 0x1A) break; /* 줄 첫머리 Ctrl+Z: 입력 끝 */
        if (!eol && n > 0 && w[n - 1] >= 0xD800 && w[n - 1] <= 0xDBFF) {
            n--; /* 짝이 다음 읽기에 있다 */
            carry = 1;
        }
        if (n > 0) {
            int need = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, NULL, 0, NULL, NULL);
            if (need > 0) {
                char *buf = bbn_alloc((size_t)need);
                WideCharToMultiByte(CP_UTF8, 0, w, (int)n, buf, need, NULL, NULL);
                bbn_io_push(s, buf, (size_t)need);
                free(buf);
            }
        }
        if (carry) w[0] = w[n];
        if (eol) {
            *ok = true;
            SetConsoleMode(h, mode);
            return true;
        }
    }
    *ok = any && s->len > 0;
    SetConsoleMode(h, mode);
    return true;
}
#endif

/* 한 줄을 s에 읽는다 (줄바꿈 빼고). 입력이 끝나 읽은 것이 없으면 false */
static bool bbn_io_read_line(bbn_str *s) {
    fflush(stdout);
    bool ok = false;
#if defined(_WIN32)
    if (!bbn_io_console_line(GetStdHandle(STD_INPUT_HANDLE), s, &ok))
#endif
    {
        char chunk[256];
        size_t n = 0;
        int c;
        while ((c = getc(stdin)) != EOF) {
            ok = true;
            if (c == '\n') break;
            chunk[n++] = (char)c;
            if (n == sizeof chunk) {
                bbn_io_push(s, chunk, n);
                n = 0;
            }
        }
        bbn_io_push(s, chunk, n);
    }
    if (!ok) {
        bbn_str_free(s);
        return false;
    }
    if (s->len > 0 && s->ptr[s->len - 1] == '\r') s->len--;
    return true;
}

/* AtEnd가 미리 읽어 둔 줄. 0: 없음, 1: bbn_io_next에 한 줄, 2: 입력이 끝났음 */
static int bbn_io_peeked;
static bbn_str bbn_io_next;

//bbn str Scan()
BBN_FN bbn_str bbn_std_io_Scan(const char *bbn_where) {
    if (bbn_io_peeked == 1) {
        bbn_str s = bbn_io_next;
        bbn_io_next = (bbn_str){0};
        bbn_io_peeked = 0;
        return s;
    }
    bbn_str s = {0};
    if (bbn_io_peeked == 2 || !bbn_io_read_line(&s)) bbn_panic(bbn_where, "no more input; check 'io::AtEnd()' first");
    return s;
}

//bbn bool AtEnd()
/* 다음 줄을 미리 읽어 본다 (입력을 기다릴 수 있다). 읽은 줄은 다음 Scan이 돌려준다. */
BBN_FN bool bbn_std_io_AtEnd(const char *bbn_where) {
    (void)bbn_where;
    if (bbn_io_peeked == 0) bbn_io_peeked = bbn_io_read_line(&bbn_io_next) ? 1 : 2;
    return bbn_io_peeked == 2;
}
