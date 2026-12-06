/* install_text: 설치에 쓰는 순수 문자열 변환 */
#include "driver/install_text.h"

#include <stdlib.h>
#include <string.h>

#include "base/base.h"

/* ---------- 늘어나는 문자열 ---------- */

typedef struct {
    char *p;
    size_t n, cap;
} Str;

static void str_addn(Str *s, const char *p, size_t n) {
    if (s->n + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap : 64;
        while (cap < s->n + n + 1) cap *= 2;
        s->p = bbn_realloc(s->p, cap);
        s->cap = cap;
    }
    memcpy(s->p + s->n, p, n);
    s->n += n;
    s->p[s->n] = '\0';
}

static void str_add(Str *s, const char *p) { str_addn(s, p, strlen(p)); }

static char *str_done(Str *s) {
    if (!s->p) str_addn(s, "", 0);
    return s->p;
}

static char *dup_n(const char *p, size_t n) {
    char *r = bbn_malloc(n + 1);
    memcpy(r, p, n);
    r[n] = '\0';
    return r;
}

static char *dup(const char *p) { return dup_n(p, strlen(p)); }

/* ---------- 셸 설정 블록 ---------- */

/* 줄 시작에서 line(줄 전체)을 찾는다. 찾으면 줄 시작 위치 */
static const char *find_line(const char *text, const char *line) {
    size_t n = strlen(line);
    for (const char *p = text; (p = strstr(p, line)) != NULL; p++) {
        bool at_start = p == text || p[-1] == '\n';
        bool at_end = p[n] == '\0' || p[n] == '\n' || (p[n] == '\r' && p[n + 1] == '\n');
        if (at_start && at_end) return p;
    }
    return NULL;
}

static const char *line_end(const char *p) {
    const char *e = strchr(p, '\n');
    return e ? e + 1 : p + strlen(p);
}

char *rc_block_remove(const char *text, bool *found) {
    /* 첫 끝 표시와, 그 앞에서 가장 가까운 시작 표시를 짝으로 본다 (끝 표시가 지워진 옛 블록은 건드리지 않는다) */
    const char *e = find_line(text, RC_BLOCK_END);
    const char *b = NULL;
    for (const char *p = text; e && (p = find_line(p, RC_BLOCK_BEGIN)) != NULL && p < e; p = line_end(p)) b = p;
    *found = b && e;
    if (!*found) return dup(text);
    const char *after = line_end(e);
    const char *cut = b;
    /* 블록이 파일 끝에 있을 때만 rc_block_add가 넣은 앞쪽 줄바꿈 하나도 지운다.
     * 뒤에 다른 줄이 붙었으면 블록 줄만 지운다 (앞줄과 뒷줄이 한 줄로 붙지 않게). */
    if (*after == '\0') {
        if (cut - text >= 2 && cut[-2] == '\r' && cut[-1] == '\n') cut -= 2;
        else if (cut > text && cut[-1] == '\n') cut -= 1;
    }
    Str s = {0};
    if (cut > text) str_addn(&s, text, (size_t)(cut - text));
    str_add(&s, after);
    return str_done(&s);
}

char *rc_legacy_remove(const char *text, bool *found) {
    static const char *const marks[] = {"# bibian: bbnc PATH", "# bibian: bbnc C compiler"};
    Str s = {0};
    *found = false;
    size_t blank_at = (size_t)-1; /* 출력에 넣어 둔 바로 앞 빈 줄의 위치 */
    for (const char *p = text; *p;) {
        const char *e = line_end(p);
        size_t n = (size_t)(e - p);
        bool legacy = false;
        for (size_t k = 0; k < 2; k++) {
            const char *m = strstr(p, marks[k]);
            if (m && m < e) legacy = true;
        }
        if (legacy) {
            *found = true;
            if (blank_at != (size_t)-1) { /* 옛 설치가 넣은 앞쪽 빈 줄 */
                s.n = blank_at;
                s.p[s.n] = '\0';
            }
            blank_at = (size_t)-1;
        } else {
            bool blank = n == 0 || (n == 1 && p[0] == '\n') || (n == 2 && p[0] == '\r' && p[1] == '\n');
            blank_at = blank ? s.n : (size_t)-1;
            str_addn(&s, p, n);
        }
        p = e;
    }
    return str_done(&s);
}

char *rc_block_add(const char *text, const char *body) {
    bool found;
    char *base = rc_block_remove(text, &found);
    const char *eol = strstr(base, "\r\n") ? "\r\n" : "\n";
    Str s = {0};
    str_add(&s, base);
    if (base[0]) str_add(&s, eol);
    str_add(&s, RC_BLOCK_BEGIN);
    str_add(&s, eol);
    for (const char *p = body; *p;) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        if (n && p[n - 1] == '\r') n--;
        str_addn(&s, p, n);
        str_add(&s, eol);
        p = nl ? nl + 1 : p + strlen(p);
    }
    str_add(&s, RC_BLOCK_END);
    str_add(&s, eol);
    free(base);
    return str_done(&s);
}

/* ---------- PATH 목록 ---------- */

static size_t trim_slash(const char *p, size_t n) {
    while (n > 0 && (p[n - 1] == '\\' || p[n - 1] == '/')) n--;
    return n;
}

static bool same_dir(const char *a, size_t an, const char *b, size_t bn) {
    an = trim_slash(a, an);
    bn = trim_slash(b, bn);
    if (an != bn) return false;
    for (size_t i = 0; i < an; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

/* list에서 dir와 같은 항목을 빼고(skip) 다시 잇는다. 같은 항목 수를 *hits에 */
static char *rebuild(const char *list, const char *dir, bool skip, size_t *hits) {
    Str s = {0};
    *hits = 0;
    size_t dn = strlen(dir);
    for (const char *p = list; *p;) {
        const char *semi = strchr(p, ';');
        size_t n = semi ? (size_t)(semi - p) : strlen(p);
        if (n > 0) {
            bool same = same_dir(p, n, dir, dn);
            if (same) (*hits)++;
            if (!(same && skip)) {
                if (s.n) str_add(&s, ";");
                str_addn(&s, p, n);
            }
        }
        p = semi ? semi + 1 : p + n;
    }
    return str_done(&s);
}

char *path_list_add(const char *list, const char *dir, bool *changed) {
    size_t hits;
    char *r = rebuild(list, dir, false, &hits);
    *changed = hits == 0;
    if (!*changed) {
        free(r);
        return dup(list);
    }
    Str s = {r, strlen(r), strlen(r) + 1};
    if (s.n) str_add(&s, ";");
    str_add(&s, dir);
    return str_done(&s);
}

char *path_list_remove(const char *list, const char *dir, bool *changed) {
    size_t hits;
    char *r = rebuild(list, dir, true, &hits);
    *changed = hits > 0;
    if (!*changed) {
        free(r);
        return dup(list);
    }
    return r;
}

/* ---------- 설치 기록 ---------- */

#define RECORD_HEADER "bibian-install 1"

char *record_write(const InstallRecord *r) {
    Str s = {0};
    str_add(&s, RECORD_HEADER "\n");
    if (r->path_added) str_add(&s, "path=1\n");
    if (r->bbn_cc) {
        str_add(&s, "bbn_cc=");
        str_add(&s, r->bbn_cc);
        str_add(&s, "\n");
    }
    for (size_t i = 0; i < r->n_rc; i++) {
        str_add(&s, "rc=");
        str_add(&s, r->rc_files[i]);
        str_add(&s, "\n");
    }
    if (r->fish_file) {
        str_add(&s, "fish=");
        str_add(&s, r->fish_file);
        str_add(&s, "\n");
    }
    if (r->installer) {
        str_add(&s, "installer=");
        str_add(&s, r->installer);
        str_add(&s, "\n");
    }
    return str_done(&s);
}

void record_free(InstallRecord *r) {
    free(r->bbn_cc);
    for (size_t i = 0; i < r->n_rc; i++) free(r->rc_files[i]);
    free(r->rc_files);
    free(r->fish_file);
    free(r->installer);
    memset(r, 0, sizeof *r);
}

bool record_read(const char *text, InstallRecord *r) {
    memset(r, 0, sizeof *r);
    size_t hn = strlen(RECORD_HEADER);
    if (strncmp(text, RECORD_HEADER, hn) != 0 || (text[hn] != '\n' && text[hn] != '\r')) return false;
    for (const char *p = line_end(text); *p;) {
        const char *e = line_end(p);
        size_t n = (size_t)(e - p);
        while (n > 0 && (p[n - 1] == '\n' || p[n - 1] == '\r')) n--;
        const char *eq = memchr(p, '=', n);
        if (n == 0) {
            p = e;
            continue;
        }
        if (!eq) goto bad;
        size_t kn = (size_t)(eq - p);
        char *v = dup_n(eq + 1, n - kn - 1);
        if (kn == 4 && memcmp(p, "path", 4) == 0) {
            r->path_added = strcmp(v, "1") == 0;
            free(v);
        } else if (kn == 6 && memcmp(p, "bbn_cc", 6) == 0) {
            free(r->bbn_cc);
            r->bbn_cc = v;
        } else if (kn == 2 && memcmp(p, "rc", 2) == 0) {
            r->rc_files = bbn_realloc(r->rc_files, (r->n_rc + 1) * sizeof *r->rc_files);
            r->rc_files[r->n_rc++] = v;
        } else if (kn == 4 && memcmp(p, "fish", 4) == 0) {
            free(r->fish_file);
            r->fish_file = v;
        } else if (kn == 9 && memcmp(p, "installer", 9) == 0) {
            free(r->installer);
            r->installer = v;
        } else {
            free(v);
            goto bad;
        }
        p = e;
    }
    return true;
bad:
    record_free(r);
    return false;
}

