/* std::fs: 파일. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). */

//bbn str | Fail ReadFile(str path)
BBN_FN bool bbn_std_fs_ReadFile(const char *bbn_where, bbn_str *bbn_out, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
    char *cpath = bbn_alloc((size_t)path.len + 1);
    memcpy(cpath, path.ptr, (size_t)path.len);
    cpath[path.len] = '\0';
    FILE *f = fopen(cpath, "rb");
    free(cpath);
    if (!f) {
        const char *why = errno == ENOENT ? "no such file '" : "cannot open '";
        *bbn_err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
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
        *bbn_err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
        return false;
    }
    *bbn_out = s;
    return true;
}

//bbn void | Fail WriteFile(str path, str data)
/* 파일을 만들거나 덮어쓴다 */
BBN_FN bool bbn_std_fs_WriteFile(const char *bbn_where, bbn_str *bbn_err, bbn_str path, bbn_str data) {
    (void)bbn_where;
    char *cpath = bbn_alloc((size_t)path.len + 1);
    memcpy(cpath, path.ptr, (size_t)path.len);
    cpath[path.len] = '\0';
    FILE *f = fopen(cpath, "wb");
    free(cpath);
    if (!f) {
        const char *why = errno == ENOENT ? "no such folder for '" : "cannot write '";
        *bbn_err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
        return false;
    }
    bool bad = data.len && fwrite(data.ptr, 1, (size_t)data.len, f) != (size_t)data.len;
    if (fclose(f) != 0) bad = true;
    if (bad) {
        const char *why = "cannot write '";
        *bbn_err = bbn_str_from(why, strlen(why), path.ptr, (size_t)path.len, "'", 1);
        return false;
    }
    return true;
}
