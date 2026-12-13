/* 진단 수집과 출력 */
#include "base/base.h"

#include <string.h>

void diag_init(Diags *d) {
    memset(d, 0, sizeof *d);
}

void diag_free(Diags *d) {
    for (size_t i = 0; i < d->items.len; i++) free(d->items.items[i].msg);
    vec_free(&d->items);
    d->errors = d->warnings = 0;
}

static void add(Diags *d, DiagLevel level, Span span, const char *code, const char *fmt, va_list ap) {
    Buf b = {0};
    buf_vprintf(&b, fmt, ap);
    Diag x;
    memset(&x, 0, sizeof x);
    x.level = level;
    x.span = span;
    snprintf(x.code, sizeof x.code, "%s", code);
    x.msg = b.data ? b.data : calloc(1, 1);
    if (!x.msg) bbn_out_of_memory();
    x.seq = (uint32_t)d->items.len;
    vec_push(&d->items, x);
    if (level == DIAG_ERROR) d->errors++;
    else d->warnings++;
}

void diag_error(Diags *d, Span span, const char *code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    add(d, DIAG_ERROR, span, code, fmt, ap);
    va_end(ap);
}

void diag_warning(Diags *d, Span span, const char *code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    add(d, DIAG_WARNING, span, code, fmt, ap);
    va_end(ap);
}

int diag_error_count(const Diags *d) {
    return (int)d->errors;
}

static int cmp_diag(const void *pa, const void *pb) {
    const Diag *a = *(const Diag *const *)pa, *b = *(const Diag *const *)pb;
    if (a->span.file != b->span.file) return a->span.file < b->span.file ? -1 : 1;
    if (a->span.lo != b->span.lo) return a->span.lo < b->span.lo ? -1 : 1;
    return a->seq < b->seq ? -1 : (a->seq > b->seq);
}

/* JSON 문자열: 따옴표, 역슬래시, 제어 문자만 이스케이프 (UTF-8은 그대로) */
static void json_str(FILE *out, const char *s) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') fprintf(out, "\\%c", *p);
        else if (*p == '\n') fputs("\\n", out);
        else if (*p < 0x20) fprintf(out, "\\u%04x", *p);
        else fputc(*p, out);
    }
    fputc('"', out);
}

static void print_diags(const Diags *d, const SourceMap *sm, FILE *out, bool json) {
    size_t n = d->items.len;
    unsigned printed = 0;
    if (json) fputs("{\"diagnostics\": [", out);
    const Diag **order = bbn_malloc((n ? n : 1) * sizeof *order);
    for (size_t i = 0; i < n; i++) order[i] = &d->items.items[i];
    qsort(order, n, sizeof *order, cmp_diag);
    /* 우선순위 규칙 (packaging/docs/ERRORS.md 1절): 앞 단계에 오류가 있으면 뒤 단계는 돌지 않는다 (driver).
     * 남은 오류는 줄 순서로 보이되, 한 줄에는 가장 먼저 찾은 오류 하나만 보인다 (안쪽 식을 먼저 검사하므로
     * 보통 원인 쪽이 남고, 그 결과로 생긴 바깥 오류가 숨는다). 최대 BBN_MAX_ERRORS줄까지. 경고는 모두 보인다. */
    enum { BBN_MAX_ERRORS = 50 };
    uint32_t shown = 0, hidden = 0;
    size_t i = 0;
    while (i < n) {
        uint32_t line, col;
        source_line_col(sm, order[i]->span, &line, &col);
        /* 같은 파일·같은 줄의 진단 묶음 [i, j) */
        size_t j = i + 1;
        uint32_t first = order[i]->level == DIAG_ERROR ? order[i]->seq : UINT32_MAX;
        while (j < n && order[j]->span.file == order[i]->span.file) {
            uint32_t l2, c2;
            source_line_col(sm, order[j]->span, &l2, &c2);
            if (l2 != line) break;
            if (order[j]->level == DIAG_ERROR && order[j]->seq < first) first = order[j]->seq;
            j++;
        }
        bool has_error = first != UINT32_MAX;
        bool show_error = has_error && shown < BBN_MAX_ERRORS;
        if (has_error) {
            if (show_error) shown++;
            else hidden++;
        }
        for (size_t k = i; k < j; k++) {
            const Diag *x = order[k];
            if (x->level == DIAG_ERROR && (!show_error || x->seq != first)) continue;
            uint32_t l3, c3;
            source_line_col(sm, x->span, &l3, &c3);
            if (json) {
                uint32_t l4, c4;
                Span end = {x->span.file, x->span.hi, x->span.hi};
                source_line_col(sm, end, &l4, &c4);
                fputs(printed++ ? ",\n  {\"file\": " : "\n  {\"file\": ", out);
                json_str(out, source_get(sm, x->span.file)->path);
                fprintf(out, ", \"line\": %u, \"col\": %u, \"endLine\": %u, \"endCol\": %u, \"severity\": \"%s\", \"code\": ",
                        (unsigned)l3, (unsigned)c3, (unsigned)l4, (unsigned)c4, x->level == DIAG_ERROR ? "error" : "warning");
                json_str(out, x->code);
                fputs(", \"message\": ", out);
                json_str(out, x->msg);
                fputc('}', out);
                continue;
            }
            fprintf(out, "%s:%u:%u: %s[%s]: %s\n", source_get(sm, x->span.file)->path, (unsigned)l3, (unsigned)c3,
                    x->level == DIAG_ERROR ? "error" : "warning", x->code, x->msg);
        }
        i = j;
    }
    if (json) fprintf(out, "%s], \"hidden\": %u}\n", printed ? "\n" : "", (unsigned)hidden);
    else if (hidden) fprintf(out, "bbnc: %u more error line%s not shown\n", (unsigned)hidden, hidden == 1 ? "" : "s");
    free(order);
}

void diag_print(const Diags *d, const SourceMap *sm, FILE *out) {
    if (d->items.len) print_diags(d, sm, out, false);
}

void diag_print_json(const Diags *d, const SourceMap *sm, FILE *out) {
    print_diags(d, sm, out, true);
}
