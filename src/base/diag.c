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

void diag_print(const Diags *d, const SourceMap *sm, FILE *out) {
    size_t n = d->items.len;
    if (n == 0) return;
    const Diag **order = bbn_malloc(n * sizeof *order);
    for (size_t i = 0; i < n; i++) order[i] = &d->items.items[i];
    qsort(order, n, sizeof *order, cmp_diag);
    for (size_t i = 0; i < n; i++) {
        const Diag *x = order[i];
        uint32_t line, col;
        source_line_col(sm, x->span, &line, &col);
        fprintf(out, "%s:%u:%u: %s[%s]: %s\n", source_get(sm, x->span.file)->path, (unsigned)line,
                (unsigned)col, x->level == DIAG_ERROR ? "error" : "warning", x->code, x->msg);
    }
    free(order);
}
