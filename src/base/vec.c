/* 늘어나는 배열과 메모리 할당 감싸기 */
#include "base/base.h"

#include <string.h>

#ifdef BBN_FAULT_INJECTION
/* BBN_FAIL_ALLOC_AT=N: N번째 할당을 실패시킨다 (메모리 부족 처리 검사용) */
static long fail_at = -1;
static long alloc_count = 0;

static bool should_fail(void) {
    if (fail_at < 0) {
        const char *e = getenv("BBN_FAIL_ALLOC_AT");
        fail_at = e ? atol(e) : 0;
    }
    return fail_at > 0 && ++alloc_count == fail_at;
}
#else
static bool should_fail(void) { return false; }
#endif

void bbn_out_of_memory(void) {
    fputs("fatal: out of memory\n", stderr);
    exit(3);
}

void *bbn_malloc(size_t size) {
    void *p = should_fail() ? NULL : malloc(size ? size : 1);
    if (!p) bbn_out_of_memory();
    return p;
}

void *bbn_calloc(size_t count, size_t size) {
    void *p = should_fail() ? NULL : calloc(count ? count : 1, size ? size : 1);
    if (!p) bbn_out_of_memory();
    return p;
}

void *bbn_realloc(void *ptr, size_t size) {
    void *p = should_fail() ? NULL : realloc(ptr, size ? size : 1);
    if (!p) bbn_out_of_memory();
    return p;
}

void vec_grow_(void **items, size_t *cap, size_t need, size_t elem_size) {
    if (need <= *cap) return;
    size_t n = *cap ? *cap * 2 : 8;
    while (n < need) n *= 2;
    if (n > SIZE_MAX / elem_size) bbn_out_of_memory();
    *items = bbn_realloc(*items, n * elem_size);
    *cap = n;
}
