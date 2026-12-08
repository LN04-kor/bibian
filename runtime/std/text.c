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
__attribute__((unused)) static int64_t bbn_text_find(bbn_str s, bbn_str part) {
    if (part.len == 0) return 0;
    for (int64_t i = 0; i + part.len <= s.len; i++)
        if (s.ptr[i] == part.ptr[0] && memcmp(s.ptr + i, part.ptr, (size_t)part.len) == 0) return i;
    return -1;
}

//bbn bool Contains(str s, str part)
BBN_FN bool bbn_std_text_Contains(const char *bbn_where, bbn_str s, bbn_str part) {
    (void)bbn_where;
    return bbn_text_find(s, part) >= 0;
}

//bbn int Find(str s, str part)
/* 처음 나오는 바이트 위치. 없으면 실행 중 오류 (먼저 Contains로 확인한다) */
BBN_FN int64_t bbn_std_text_Find(const char *bbn_where, bbn_str s, bbn_str part) {
    int64_t i = bbn_text_find(s, part);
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
