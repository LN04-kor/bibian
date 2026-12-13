/* base: 모든 모듈이 쓰는 기반. 다른 모듈에 의존하지 않는다. */
#ifndef BBN_BASE_H
#define BBN_BASE_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__GNUC__) || defined(__clang__)
#define BBN_NORETURN __attribute__((noreturn))
#define BBN_PRINTF(f, a) __attribute__((format(printf, f, a)))
#else
#define BBN_NORETURN
#define BBN_PRINTF(f, a)
#endif

/* ---------- 메모리 ---------- */
/* 실패하면 "fatal: out of memory"를 쓰고 종료 코드 3으로 끝낸다. */
void *bbn_malloc(size_t size);
void *bbn_calloc(size_t count, size_t size);
void *bbn_realloc(void *ptr, size_t size);
BBN_NORETURN void bbn_out_of_memory(void);

/* ---------- 위치 ---------- */
/* file: SourceMap 안 번호, lo/hi: 원본 바이트 위치 [lo, hi) */
typedef struct {
    uint32_t file, lo, hi;
} Span;

/* ---------- 아레나 ---------- */
typedef struct ArenaBlock ArenaBlock;
typedef struct {
    ArenaBlock *head;
} Arena;

void arena_init(Arena *a);
void *arena_alloc(Arena *a, size_t size); /* 0으로 채운 메모리, 16바이트 정렬 */
char *arena_strndup(Arena *a, const char *s, size_t n);
void arena_free(Arena *a);

/* ---------- 늘어나는 배열 ---------- */
#define Vec(T) struct { T *items; size_t len, cap; }
void vec_grow_(void **items, size_t *cap, size_t need, size_t elem_size);
#define vec_push(v, x)                                                              \
    (vec_grow_((void **)&(v)->items, &(v)->cap, (v)->len + 1, sizeof *(v)->items), \
     (v)->items[(v)->len++] = (x))
#define vec_free(v) (free((v)->items), (v)->items = NULL, (v)->len = (v)->cap = 0)

/* ---------- 문자열 버퍼 ---------- */
typedef struct {
    char *data; /* 항상 NUL로 끝난다 (len > 0이면) */
    size_t len, cap;
} Buf;

void buf_push(Buf *b, const char *s, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_putc(Buf *b, char c);
void buf_printf(Buf *b, const char *fmt, ...) BBN_PRINTF(2, 3);
void buf_vprintf(Buf *b, const char *fmt, va_list ap);
void buf_free(Buf *b);

/* ---------- 문자열 인터닝 ---------- */
typedef uint32_t Sym; /* 0은 "없음" */

typedef struct {
    Arena arena;
    const char **strs; /* Sym → 문자열 (strs[0] = "") */
    uint32_t *lens;
    uint32_t count, cap;
    uint32_t *table; /* 해시 → Sym, 열린 주소법 */
    uint32_t table_cap;
} Interner;

void interner_init(Interner *in);
void interner_free(Interner *in);
Sym intern(Interner *in, const char *s, size_t n);
const char *sym_str(const Interner *in, Sym s);
size_t sym_len(const Interner *in, Sym s);

/* ---------- 원본 파일 ---------- */
typedef struct {
    char *path;  /* 명령줄에 쓴 그대로 (진단에 그대로 나온다) */
    char *text;  /* UTF-8 BOM을 뺀 내용, NUL로 끝남 */
    size_t len;
    uint32_t *line_starts; /* 각 줄 첫 바이트 위치 */
    size_t line_count;
} Source;

typedef struct {
    Vec(Source) files;
} SourceMap;

void sourcemap_init(SourceMap *sm);
void sourcemap_free(SourceMap *sm);
/* 성공 0, 읽기 실패 -1 */
int source_load(SourceMap *sm, const char *path, uint32_t *out_file);
/* 내용은 표준 입력에서, 경로(진단과 use 기준 폴더)는 path로 */
int source_load_stdin(SourceMap *sm, const char *path, uint32_t *out_file);
/* 메모리의 텍스트를 원본으로 등록 (테스트용). BOM 처리는 source_load와 같다. */
uint32_t source_add(SourceMap *sm, const char *path, const char *text, size_t len);
const Source *source_get(const SourceMap *sm, uint32_t file);
/* 줄·열은 1부터. 열은 UTF-8 글자 단위. "\r\n"은 줄바꿈 하나다. */
void source_line_col(const SourceMap *sm, Span span, uint32_t *line, uint32_t *col);

/* ---------- 진단 ---------- */
typedef enum { DIAG_ERROR, DIAG_WARNING } DiagLevel;

typedef struct {
    DiagLevel level;
    Span span;
    char code[8]; /* "L0001" */
    char *msg;
    uint32_t seq; /* 같은 위치일 때 보고한 순서 */
} Diag;

typedef struct {
    Vec(Diag) items;
    uint32_t errors, warnings;
} Diags;

void diag_init(Diags *d);
void diag_free(Diags *d);
void diag_error(Diags *d, Span span, const char *code, const char *fmt, ...) BBN_PRINTF(4, 5);
void diag_warning(Diags *d, Span span, const char *code, const char *fmt, ...) BBN_PRINTF(4, 5);
int diag_error_count(const Diags *d);
/* 위치 순으로 정렬해 한 줄씩:
 *   <path>:<line>:<col>: error[<CODE>]: <message>
 *   <path>:<line>:<col>: warning[<CODE>]: <message> */
void diag_print(const Diags *d, const SourceMap *sm, FILE *out);
/* 같은 규칙(우선순위, 한 줄에 오류 하나, 최대 50줄)으로 고른 진단을 JSON 한 덩어리로 (편집기용, bbnc check --json) */
void diag_print_json(const Diags *d, const SourceMap *sm, FILE *out);

/* ---------- 운영체제 ---------- */
/* 파일 전체를 읽는다 (바이너리). 성공 0, 실패 -1. *out은 bbn_malloc, NUL로 끝남. */
int os_read_file(const char *path, char **out, size_t *len);
/* 표준 입력 전체 (bbnc check --stdin) */
int os_read_stdin(char **out, size_t *len);

#endif
