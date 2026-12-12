/* std::fs: 파일. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h).
 * 경로는 UTF-8이다. Windows에서는 UTF-16으로 바꿔 넓은 문자 API를 부른다 (ANSI 코드 페이지를 거치지 않는다). */

#if defined(_WIN32)
/* UTF-8 경로 → 새 UTF-16 문자열 (호출자가 free) */
BBN_FN wchar_t *bbn_fs_wpath(bbn_str path) {
    int n = path.len ? MultiByteToWideChar(CP_UTF8, 0, path.ptr, (int)path.len, NULL, 0) : 0;
    wchar_t *w = bbn_alloc(((size_t)n + 1) * sizeof *w);
    if (n) MultiByteToWideChar(CP_UTF8, 0, path.ptr, (int)path.len, w, n);
    w[n] = 0;
    return w;
}
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/* 새 C 문자열 (호출자가 free) */
BBN_FN char *bbn_fs_cpath(bbn_str path) {
    char *c = bbn_alloc((size_t)path.len + 1);
    if (path.len) memcpy(c, path.ptr, (size_t)path.len);
    c[path.len] = '\0';
    return c;
}

BBN_FN FILE *bbn_fs_open(bbn_str path, const char *mode) {
#if defined(_WIN32)
    wchar_t *w = bbn_fs_wpath(path), wm[4] = {0};
    for (int i = 0; i < 3 && mode[i]; i++) wm[i] = (wchar_t)mode[i];
    FILE *f = _wfopen(w, wm);
    free(w);
    return f;
#else
    char *c = bbn_fs_cpath(path);
    FILE *f = fopen(c, mode);
    free(c);
    return f;
#endif
}

/* 실패 이유: "<동작> '<경로>': <까닭>" */
BBN_FN bool bbn_fs_fail(bbn_str *err, const char *what, bbn_str path, const char *why) {
    char head[64];
    snprintf(head, sizeof head, "cannot %s '", what);
    char tail[96];
    snprintf(tail, sizeof tail, "': %s", why);
    *err = bbn_str_from(head, strlen(head), path.ptr ? path.ptr : "", (size_t)path.len, tail, strlen(tail));
    return false;
}

/* errno로 본 까닭 (C 라이브러리 함수: fopen 등. Windows의 _wfopen도 errno를 쓴다) */
BBN_FN const char *bbn_fs_why_errno(void) {
    switch (errno) {
    case ENOENT: return "no such file or folder";
    case EACCES:
    case EPERM: return "permission denied or in use";
    case EEXIST: return "already exists";
    case ENOTEMPTY: return "folder is not empty";
    case ENOTDIR: return "not a folder";
    case EISDIR: return "is a folder";
    case ENOSPC: return "disk is full";
    default: return "system error";
    }
}

#if defined(_WIN32)
/* GetLastError로 본 까닭 (Win32 API) */
BBN_FN const char *bbn_fs_why(void) {
    switch (GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_NAME: return "no such file or folder";
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION: return "permission denied or in use";
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS: return "already exists";
    case ERROR_DIR_NOT_EMPTY: return "folder is not empty";
    case ERROR_DIRECTORY: return "not a folder";
    case ERROR_DISK_FULL: return "disk is full";
    default: return "system error";
    }
}
#else
BBN_FN const char *bbn_fs_why(void) {
    return bbn_fs_why_errno();
}
#endif

//bbn str | Fail ReadFile(str path)
BBN_FN bool bbn_std_fs_ReadFile(const char *bbn_where, bbn_str *bbn_out, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
    FILE *f = bbn_fs_open(path, "rb");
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
    FILE *f = bbn_fs_open(path, "wb");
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

//bbn u8[] | Fail ReadBytes(str path)
/* 파일 전체를 바이트 배열로 읽는다 (텍스트로 보지 않는다) */
BBN_FN bool bbn_std_fs_ReadBytes(const char *bbn_where, bbn_arr *bbn_out, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
    FILE *f = bbn_fs_open(path, "rb");
    if (!f) return bbn_fs_fail(bbn_err, "read", path, bbn_fs_why_errno());
    bbn_arr a = {0};
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) {
        if (a.len + (int64_t)n > a.cap) {
            int64_t cap = a.cap ? a.cap * 2 : 16384;
            while (cap < a.len + (int64_t)n) cap *= 2;
            void *p = realloc(a.ptr, (size_t)cap);
            if (!p) bbn_oom();
            a.ptr = p;
            a.cap = cap;
        }
        memcpy((char *)a.ptr + a.len, chunk, n);
        a.len += (int64_t)n;
    }
    bool bad = ferror(f) != 0;
    fclose(f);
    if (bad) {
        bbn_arr_free_raw(&a);
        return bbn_fs_fail(bbn_err, "read", path, "read failed");
    }
    *bbn_out = a;
    return true;
}

//bbn void | Fail WriteBytes(str path, u8[] data)
/* 바이트 배열로 파일을 만들거나 덮어쓴다 */
BBN_FN bool bbn_std_fs_WriteBytes(const char *bbn_where, bbn_str *bbn_err, bbn_str path, bbn_arr data) {
    (void)bbn_where;
    FILE *f = bbn_fs_open(path, "wb");
    if (!f) return bbn_fs_fail(bbn_err, "write", path, bbn_fs_why_errno());
    bool bad = data.len && fwrite(data.ptr, 1, (size_t)data.len, f) != (size_t)data.len;
    if (fclose(f) != 0) bad = true;
    if (bad) return bbn_fs_fail(bbn_err, "write", path, "write failed");
    return true;
}

//bbn void | Fail AppendFile(str path, str data)
/* 파일 끝에 붙인다. 없으면 만든다 */
BBN_FN bool bbn_std_fs_AppendFile(const char *bbn_where, bbn_str *bbn_err, bbn_str path, bbn_str data) {
    (void)bbn_where;
    FILE *f = bbn_fs_open(path, "ab");
    if (!f) return bbn_fs_fail(bbn_err, "append to", path, bbn_fs_why_errno());
    bool bad = data.len && fwrite(data.ptr, 1, (size_t)data.len, f) != (size_t)data.len;
    if (fclose(f) != 0) bad = true;
    if (bad) return bbn_fs_fail(bbn_err, "append to", path, "write failed");
    return true;
}

//bbn void | Fail Remove(str path)
/* 파일이나 빈 폴더를 지운다 */
BBN_FN bool bbn_std_fs_Remove(const char *bbn_where, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
#if defined(_WIN32)
    wchar_t *w = bbn_fs_wpath(path);
    DWORD a = GetFileAttributesW(w);
    BOOL ok = a != INVALID_FILE_ATTRIBUTES && ((a & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryW(w) : DeleteFileW(w));
    free(w);
    if (!ok) return bbn_fs_fail(bbn_err, "remove", path, bbn_fs_why());
#else
    char *c = bbn_fs_cpath(path);
    int r = remove(c);
    if (r != 0 && errno == EEXIST) errno = ENOTEMPTY; /* 일부 시스템은 비지 않은 폴더에 EEXIST */
    free(c);
    if (r != 0) return bbn_fs_fail(bbn_err, "remove", path, bbn_fs_why());
#endif
    return true;
}

//bbn void | Fail Rename(str from, str to)
/* 이름을 바꾸거나 옮긴다. to에 파일이 있으면 덮어쓴다 */
BBN_FN bool bbn_std_fs_Rename(const char *bbn_where, bbn_str *bbn_err, bbn_str from, bbn_str to) {
    (void)bbn_where;
#if defined(_WIN32)
    wchar_t *a = bbn_fs_wpath(from), *b = bbn_fs_wpath(to);
    BOOL ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
    free(a);
    free(b);
    bool failed = !ok;
#else
    char *a = bbn_fs_cpath(from), *b = bbn_fs_cpath(to);
    bool failed = rename(a, b) != 0;
    free(a);
    free(b);
#endif
    if (failed) {
        const char *why = bbn_fs_why();
        char tail[160];
        snprintf(tail, sizeof tail, "' to '%.*s': %s", to.len > 100 ? 100 : (int)to.len, to.ptr ? to.ptr : "", why);
        const char *head = "cannot rename '";
        *bbn_err = bbn_str_from(head, strlen(head), from.ptr ? from.ptr : "", (size_t)from.len, tail, strlen(tail));
        return false;
    }
    return true;
}

//bbn void | Fail MakeDir(str path)
/* 폴더 하나를 만든다 (부모는 있어야 한다). 이미 있으면 실패 */
BBN_FN bool bbn_std_fs_MakeDir(const char *bbn_where, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
#if defined(_WIN32)
    wchar_t *w = bbn_fs_wpath(path);
    BOOL ok = CreateDirectoryW(w, NULL);
    free(w);
    if (!ok) return bbn_fs_fail(bbn_err, "make folder", path, bbn_fs_why());
#else
    char *c = bbn_fs_cpath(path);
    int r = mkdir(c, 0777);
    free(c);
    if (r != 0) return bbn_fs_fail(bbn_err, "make folder", path, bbn_fs_why());
#endif
    return true;
}

BBN_FN void bbn_fs_add_name(bbn_arr *out, const char *p, size_t n) {
    bbn_str s = bbn_str_from(p, n, "", 0, "", 0);
    bbn_arr_push(out, &s, sizeof s);
}

//bbn str[] | Fail ListDir(str path)
/* 폴더 안의 이름들 (".", ".." 뺌). 운영체제마다 순서가 달라서 바이트 순으로 정렬한다 */
BBN_FN bool bbn_std_fs_ListDir(const char *bbn_where, bbn_arr *bbn_out, bbn_str *bbn_err, bbn_str path) {
    (void)bbn_where;
    bbn_arr out = {0};
#if defined(_WIN32)
    bbn_str pat = bbn_str_from(path.ptr, (size_t)path.len, path.len ? "\\*" : "*", path.len ? 2 : 1, "", 0);
    wchar_t *w = bbn_fs_wpath(pat);
    bbn_str_free(&pat);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(w, &fd);
    free(w);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) { /* 빈 드라이브 루트 등: 이름이 없다 */
            *bbn_out = out;
            return true;
        }
        const char *why = bbn_fs_why();
        wchar_t *wp = bbn_fs_wpath(path);
        DWORD at = GetFileAttributesW(wp);
        free(wp);
        if (at != INVALID_FILE_ATTRIBUTES && !(at & FILE_ATTRIBUTE_DIRECTORY)) why = "not a folder";
        return bbn_fs_fail(bbn_err, "list folder", path, why);
    }
    do {
        const wchar_t *nm = fd.cFileName;
        if ((nm[0] == L'.' && nm[1] == 0) || (nm[0] == L'.' && nm[1] == L'.' && nm[2] == 0)) continue;
        int need = WideCharToMultiByte(CP_UTF8, 0, nm, -1, NULL, 0, NULL, NULL);
        if (need <= 1) continue;
        char *buf = bbn_alloc((size_t)need);
        WideCharToMultiByte(CP_UTF8, 0, nm, -1, buf, need, NULL, NULL);
        bbn_fs_add_name(&out, buf, (size_t)need - 1);
        free(buf);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    char *c = bbn_fs_cpath(path);
    DIR *d = opendir(c);
    free(c);
    if (!d) return bbn_fs_fail(bbn_err, "list folder", path, bbn_fs_why());
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *nm = e->d_name;
        if (strcmp(nm, ".") == 0 || strcmp(nm, "..") == 0) continue;
        bbn_fs_add_name(&out, nm, strlen(nm));
    }
    closedir(d);
#endif
    if (out.len > 1) bbn_sort_str0(out.ptr, out.len);
    *bbn_out = out;
    return true;
}
