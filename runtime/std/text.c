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
