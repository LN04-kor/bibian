/* std::text: 문자열 다루기. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). */

/* 조각 하나를 새 문자열로 배열 끝에 */
__attribute__((unused)) static void bbn_text_add(bbn_arr *out, const char *p, int64_t n) {
    bbn_str piece = bbn_str_from(p, (size_t)n, "", 0, "", 0);
    bbn_arr_push(out, &piece, sizeof piece);
}

//bbn str[] Split(str s, str sep)
BBN_FN bbn_arr bbn_std_text_Split(const char *bbn_where, bbn_str s, bbn_str sep) {
    if (sep.len == 0) bbn_panic(bbn_where, "Split separator is empty");
    bbn_arr out = {0};
    int64_t start = 0, i = 0;
    while (i + sep.len <= s.len) {
        if (memcmp(s.ptr + i, sep.ptr, (size_t)sep.len) == 0) {
            if (i > start) bbn_text_add(&out, s.ptr + start, i - start); /* 빈 조각은 버린다 */
            i += sep.len;
            start = i;
        } else {
            i++;
        }
    }
    if (s.len > start) bbn_text_add(&out, s.ptr + start, s.len - start);
    return out;
}

/* s 안에서 part가 처음 나오는 바이트 위치, 없으면 -1 (내부용) */
__attribute__((unused)) static int64_t bbn_text_find(bbn_str s, bbn_str part, int64_t from) {
    if (part.len == 0) return from;
    for (int64_t i = from; i <= s.len - part.len; i++)
        if (s.ptr[i] == part.ptr[0] && memcmp(s.ptr + i, part.ptr, (size_t)part.len) == 0) return i;
    return -1;
}

//bbn bool Contains(str s, str part)
BBN_FN bool bbn_std_text_Contains(const char *bbn_where, bbn_str s, bbn_str part) {
    (void)bbn_where;
    return bbn_text_find(s, part, 0) >= 0;
}

//bbn int Find(str s, str part)
/* 처음 나오는 바이트 위치. 없으면 실행 중 오류 (먼저 Contains로 확인한다) */
BBN_FN int64_t bbn_std_text_Find(const char *bbn_where, bbn_str s, bbn_str part) {
    int64_t i = bbn_text_find(s, part, 0);
    if (i < 0) bbn_panic(bbn_where, "Find did not find the text; check 'text::Contains' first");
    return i;
}

//bbn str Join(str[] parts, str sep)
BBN_FN bbn_str bbn_std_text_Join(const char *bbn_where, bbn_arr parts, bbn_str sep) {
    (void)bbn_where;
    const bbn_str *p = parts.ptr;
    int64_t n = 0;
    for (int64_t i = 0; i < parts.len; i++) n += p[i].len + (i ? sep.len : 0);
    if (n == 0) return (bbn_str){0};
    char *out = bbn_alloc((size_t)n);
    int64_t at = 0;
    for (int64_t i = 0; i < parts.len; i++) {
        if (i && sep.len) memcpy(out + at, sep.ptr, (size_t)sep.len), at += sep.len;
        if (p[i].len) memcpy(out + at, p[i].ptr, (size_t)p[i].len), at += p[i].len;
    }
    return (bbn_str){out, n, n};
}

//bbn str Trim(str s)
/* 앞뒤의 공백, 탭, 줄바꿈('\r', '\n')을 뗀 새 문자열 */
BBN_FN bbn_str bbn_std_text_Trim(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    int64_t a = 0, b = s.len;
    while (a < b && (s.ptr[a] == ' ' || s.ptr[a] == '\t' || s.ptr[a] == '\r' || s.ptr[a] == '\n')) a++;
    while (b > a && (s.ptr[b - 1] == ' ' || s.ptr[b - 1] == '\t' || s.ptr[b - 1] == '\r' || s.ptr[b - 1] == '\n')) b--;
    if (a == b) return (bbn_str){0};
    return bbn_str_from(s.ptr + a, (size_t)(b - a), "", 0, "", 0);
}

//bbn str Replace(str s, str old, str new)
/* old를 모두 new로 바꾼 새 문자열. old가 비어 있으면 실행 중 오류 */
BBN_FN bbn_str bbn_std_text_Replace(const char *bbn_where, bbn_str s, bbn_str old, bbn_str new) {
    if (old.len == 0) bbn_panic(bbn_where, "Replace text to find is empty");
    bbn_str out = {0};
    int64_t start = 0, i = 0;
    while (i + old.len <= s.len) {
        if (memcmp(s.ptr + i, old.ptr, (size_t)old.len) == 0) {
            bbn_str_append(&out, (bbn_str){s.ptr + start, i - start, -1});
            bbn_str_append(&out, new);
            i += old.len;
            start = i;
        } else {
            i++;
        }
    }
    bbn_str_append(&out, (bbn_str){s.ptr + start, s.len - start, -1});
    return out;
}

//bbn str Slice(str s, int from, int to)
/* 바이트 위치 [from, to)의 새 문자열. 범위 밖이거나 UTF-8 글자 중간을 자르면 실행 중 오류 */
BBN_FN bbn_str bbn_std_text_Slice(const char *bbn_where, bbn_str s, int64_t from, int64_t to) {
    if (from < 0 || to < from || to > s.len)
        bbn_panic(bbn_where, "Slice %lld to %lld out of range for length %lld", (long long)from, (long long)to,
                  (long long)s.len);
    if ((from < s.len && ((unsigned char)s.ptr[from] & 0xC0) == 0x80) ||
        (to < s.len && ((unsigned char)s.ptr[to] & 0xC0) == 0x80))
        bbn_panic(bbn_where, "Slice %lld to %lld cuts a character in the middle", (long long)from, (long long)to);
    if (from == to) return (bbn_str){0};
    return bbn_str_from(s.ptr + from, (size_t)(to - from), "", 0, "", 0);
}

/* ---------- 0.0.8 ---------- */

static int64_t bbn_text_find_from(const char *where, const char *name, bbn_str s, bbn_str part, int64_t from) {
    if (from < 0 || from > s.len)
        bbn_panic(where, "%s position %lld out of range for length %lld",
                  name, (long long)from, (long long)s.len);
    return bbn_text_find(s, part, from);
}

//bbn bool ContainsFrom(str s, str part, int from)
BBN_FN bool bbn_std_text_ContainsFrom(const char *bbn_where, bbn_str s, bbn_str part, int64_t from) {
    return bbn_text_find_from(bbn_where, "ContainsFrom", s, part, from) >= 0;
}

//bbn int FindFrom(str s, str part, int from)
/* 바이트 위치 from부터 찾는다. from이 0..길이 밖이거나 없으면 실행 중 오류 */
BBN_FN int64_t bbn_std_text_FindFrom(const char *bbn_where, bbn_str s, bbn_str part, int64_t from) {
    int64_t i = bbn_text_find_from(bbn_where, "FindFrom", s, part, from);
    if (i < 0)
        bbn_panic(bbn_where, "FindFrom did not find the text after %lld; check 'text::ContainsFrom' first",
                  (long long)from);
    return i;
}

//bbn int FindLast(str s, str part)
/* 마지막으로 나오는 바이트 위치. 없으면 실행 중 오류 */
BBN_FN int64_t bbn_std_text_FindLast(const char *bbn_where, bbn_str s, bbn_str part) {
    for (int64_t i = s.len - part.len; i >= 0; i--)
        if (part.len == 0 || memcmp(s.ptr + i, part.ptr, (size_t)part.len) == 0) return i;
    bbn_panic(bbn_where, "FindLast did not find the text; check 'text::Contains' first");
}

//bbn int Count(str s, str part)
/* 겹치지 않게 센다 ("aaa"에서 "aa"는 1). part가 비어 있으면 실행 중 오류 */
BBN_FN int64_t bbn_std_text_Count(const char *bbn_where, bbn_str s, bbn_str part) {
    if (part.len == 0) bbn_panic(bbn_where, "Count text to find is empty");
    int64_t n = 0;
    for (int64_t i = 0; i + part.len <= s.len;) {
        if (memcmp(s.ptr + i, part.ptr, (size_t)part.len) == 0) n++, i += part.len;
        else i++;
    }
    return n;
}

//bbn bool StartsWith(str s, str prefix)
BBN_FN bool bbn_std_text_StartsWith(const char *bbn_where, bbn_str s, bbn_str prefix) {
    (void)bbn_where;
    return prefix.len <= s.len && (prefix.len == 0 || memcmp(s.ptr, prefix.ptr, (size_t)prefix.len) == 0);
}

//bbn bool EndsWith(str s, str suffix)
BBN_FN bool bbn_std_text_EndsWith(const char *bbn_where, bbn_str s, bbn_str suffix) {
    (void)bbn_where;
    return suffix.len <= s.len &&
           (suffix.len == 0 || memcmp(s.ptr + s.len - suffix.len, suffix.ptr, (size_t)suffix.len) == 0);
}

BBN_FN bool bbn_text_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

//bbn str[] Fields(str s)
/* 공백(스페이스, 탭, 줄바꿈)이 이어진 곳마다 나눈다. 빈 조각은 없다 */
BBN_FN bbn_arr bbn_std_text_Fields(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    bbn_arr out = {0};
    int64_t i = 0;
    while (i < s.len) {
        while (i < s.len && bbn_text_space(s.ptr[i])) i++;
        int64_t start = i;
        while (i < s.len && !bbn_text_space(s.ptr[i])) i++;
        if (i > start) bbn_text_add(&out, s.ptr + start, i - start);
    }
    return out;
}

//bbn str[] Lines(str s)
/* "\n"마다 나누고 줄 끝의 "\r"을 뗀다. 빈 줄은 남기고, 마지막 "\n" 뒤에는 줄을 만들지 않는다 */
BBN_FN bbn_arr bbn_std_text_Lines(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    bbn_arr out = {0};
    int64_t start = 0;
    for (int64_t i = 0; i <= s.len; i++) {
        if (i < s.len && s.ptr[i] != '\n') continue;
        if (i == s.len && start == s.len) break;
        int64_t end = i;
        if (end > start && s.ptr[end - 1] == '\r') end--;
        if (end > start) bbn_text_add(&out, s.ptr + start, end - start);
        else {
            bbn_str empty = {0};
            bbn_arr_push(&out, &empty, sizeof empty);
        }
        start = i + 1;
    }
    return out;
}

//bbn str Repeat(str s, int n)
/* s를 n번 이은 새 문자열. n이 음수면 실행 중 오류 */
BBN_FN bbn_str bbn_std_text_Repeat(const char *bbn_where, bbn_str s, int64_t n) {
    if (n < 0) bbn_panic(bbn_where, "Repeat count %lld is negative", (long long)n);
    if (n == 0 || s.len == 0) return (bbn_str){0};
    if (s.len > INT64_MAX / n) bbn_oom();
    int64_t len = s.len * n;
    char *p = bbn_alloc((size_t)len);
    for (int64_t i = 0; i < n; i++) memcpy(p + i * s.len, s.ptr, (size_t)s.len);
    return (bbn_str){p, len, len};
}

BBN_FN bbn_str bbn_text_case(bbn_str s, bool upper) {
    if (s.len == 0) return (bbn_str){0};
    bbn_str out = bbn_str_from(s.ptr, (size_t)s.len, "", 0, "", 0);
    for (int64_t i = 0; i < out.len; i++) {
        char c = out.ptr[i];
        if (upper && c >= 'a' && c <= 'z') out.ptr[i] = (char)(c - 'a' + 'A');
        if (!upper && c >= 'A' && c <= 'Z') out.ptr[i] = (char)(c - 'A' + 'a');
    }
    return out;
}

//bbn str ToUpper(str s)
/* ASCII 글자만 바꾼다 (한글 등은 그대로) */
BBN_FN bbn_str bbn_std_text_ToUpper(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    return bbn_text_case(s, true);
}

//bbn str ToLower(str s)
BBN_FN bbn_str bbn_std_text_ToLower(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    return bbn_text_case(s, false);
}

/* UTF-8 글자 수: 이어지는 바이트(10xxxxxx)가 아닌 바이트 수 */
BBN_FN int64_t bbn_text_chars(bbn_str s) {
    int64_t n = 0;
    for (int64_t i = 0; i < s.len; i++) n += ((unsigned char)s.ptr[i] & 0xC0) != 0x80;
    return n;
}

//bbn int CharLen(str s)
BBN_FN int64_t bbn_std_text_CharLen(const char *bbn_where, bbn_str s) {
    (void)bbn_where;
    return bbn_text_chars(s);
}

BBN_FN bbn_str bbn_text_pad(const char *where, const char *name, bbn_str s, int64_t width, bool left) {
    if (width < 0) bbn_panic(where, "%s width %lld is negative", name, (long long)width);
    int64_t have = bbn_text_chars(s), add = width > have ? width - have : 0;
    int64_t len = s.len + add;
    if (len == 0) return (bbn_str){0};
    char *p = bbn_alloc((size_t)len);
    memset(left ? p : p + s.len, ' ', (size_t)add);
    if (s.len) memcpy(left ? p + add : p, s.ptr, (size_t)s.len);
    return (bbn_str){p, len, len};
}

//bbn str PadLeft(str s, int width)
/* 앞에 스페이스를 붙여 width 글자(UTF-8 글자 수)로. 이미 길면 그대로. width가 음수면 실행 중 오류 */
BBN_FN bbn_str bbn_std_text_PadLeft(const char *bbn_where, bbn_str s, int64_t width) {
    return bbn_text_pad(bbn_where, "PadLeft", s, width, true);
}

//bbn str PadRight(str s, int width)
BBN_FN bbn_str bbn_std_text_PadRight(const char *bbn_where, bbn_str s, int64_t width) {
    return bbn_text_pad(bbn_where, "PadRight", s, width, false);
}

//bbn str FormatFloat(float x, int digits)
/* 소수점 아래 digits(0..17)자리. 반올림은 C의 printf와 같다 (가장 가까운 값, 정확히 반이면 짝수 쪽) */
BBN_FN bbn_str bbn_std_text_FormatFloat(const char *bbn_where, double x, int64_t digits) {
    if (digits < 0 || digits > 17)
        bbn_panic(bbn_where, "FormatFloat digits %lld out of range (0 to 17)", (long long)digits);
    char buf[400];
    if (x != x) strcpy(buf, "nan");
    else snprintf(buf, sizeof buf, "%.*f", (int)digits, x);
    return bbn_str_from(buf, strlen(buf), "", 0, "", 0);
}
