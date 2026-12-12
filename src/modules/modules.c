/* 사용자 라이브러리 파일 불러오기. 규칙은 modules.h 머리말에 있다. */
#include "modules/modules.h"

#include <string.h>

#include "parse/parse.h"

typedef struct {
    uint32_t file;     /* SourceMap 번호 */
    char *key;         /* 겹침 확인용으로 정리한 경로 */
    size_t item_start; /* 루트 목록에서 이 파일 항목의 구간 */
    size_t item_end;
} Loaded;

typedef struct {
    uint32_t from, to; /* Loaded 번호 */
    NodeId use;
} Edge;

/* 정리한 경로 → Loaded 번호 (같은 파일을 한 번만 읽기). 열린 주소 해시, 칸 값은 번호 + 1 */
typedef struct {
    uint32_t *slots;
    size_t cap, len;
} KeyIndex;

static uint64_t str_hash(const char *s) {
    uint64_t h = 1469598103934665603u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    return h;
}

static size_t key_slot(const KeyIndex *x, const Loaded *files, const char *key) {
    size_t i = (size_t)str_hash(key) & (x->cap - 1);
    while (x->slots[i] && strcmp(files[x->slots[i] - 1].key, key) != 0) i = (i + 1) & (x->cap - 1);
    return i;
}

static void key_add(KeyIndex *x, const Loaded *files, size_t index) {
    if ((x->len + 1) * 2 > x->cap) {
        uint32_t *old = x->slots;
        size_t old_cap = x->cap;
        x->cap = old_cap ? old_cap * 2 : 64;
        x->slots = bbn_calloc(x->cap, sizeof *x->slots);
        for (size_t i = 0; i < old_cap; i++)
            if (old[i]) x->slots[key_slot(x, files, files[old[i] - 1].key)] = old[i];
        free(old);
    }
    x->slots[key_slot(x, files, files[index].key)] = (uint32_t)index + 1;
    x->len++;
}

/* 경로 정리: '\\'를 '/'로, '.'과 'x/..'를 없앤다. 앞쪽의 '..'는 남긴다. */
static char *normalize(const char *path) {
    size_t n = strlen(path);
    char *src = bbn_malloc(n + 1);
    for (size_t i = 0; i <= n; i++) src[i] = path[i] == '\\' ? '/' : path[i];
    char *out = bbn_malloc(n + 2);
    size_t len = 0, keep = 0; /* keep: 지울 수 없는 앞부분 ("/", "../..") 길이 */
    const char *p = src;
    if (*p == '/') {
        out[len++] = '/';
        keep = len;
        while (*p == '/') p++;
    }
    while (*p) {
        const char *e = strchr(p, '/');
        size_t sl = e ? (size_t)(e - p) : strlen(p);
        if (sl == 0 || (sl == 1 && p[0] == '.')) {
            /* 건너뛴다 */
        } else if (sl == 2 && p[0] == '.' && p[1] == '.' && len > keep) {
            while (len > keep && out[len - 1] != '/') len--;
            if (len > keep) len--; /* 앞 '/' */
            if (len == 0 && keep == 0) len = 0;
        } else {
            if (len > 0 && out[len - 1] != '/') out[len++] = '/';
            memcpy(out + len, p, sl);
            len += sl;
            if (sl == 2 && p[0] == '.' && p[1] == '.') keep = len;
        }
        if (!e) break;
        p = e + 1;
    }
    out[len] = '\0';
    free(src);
    return out;
}

/* path가 있는 폴더 (끝에 '/' 포함, 없으면 "") */
static size_t dir_len(const char *path) {
    size_t n = strlen(path);
    while (n > 0 && path[n - 1] != '/' && path[n - 1] != '\\') n--;
    return n;
}

static bool is_name(const char *s, size_t n) {
    if (n == 0) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        if (!letter && !(i > 0 && c >= '0' && c <= '9')) return false;
    }
    return true;
}

uint32_t modules_use_file(const Ast *ast, NodeId use) {
    const Node *n = ast_node(ast, use);
    return n->c ? (uint32_t)n->c - 1 : UINT32_MAX;
}

static const char *file_path(const SourceMap *sm, uint32_t f) {
    return source_get(sm, f)->path;
}

/* 순환 찾기: 깊이 우선, 진행 중인 파일로 돌아오면 순환이다 */
typedef struct {
    const Edge *edges;
    size_t edge_count;
    uint8_t *state; /* 0 처음, 1 진행 중, 2 끝 */
    uint32_t *stack;
    size_t depth;
    const Loaded *files;
    const SourceMap *sm;
    const Ast *ast;
    Diags *diags;
    size_t *first; /* 파일 f의 간선은 edges[first[f], first[f + 1]) */
} Cycle;

static void visit(Cycle *c, uint32_t f) {
    c->state[f] = 1;
    c->stack[c->depth++] = f;
    for (size_t i = c->first[f]; i < c->first[f + 1]; i++) {
        const Edge *e = &c->edges[i];
        if (c->state[e->to] == 1) {
            Buf chain = {0};
            size_t at = 0;
            while (c->stack[at] != e->to) at++;
            for (size_t k = at; k < c->depth; k++)
                buf_printf(&chain, "%s -> ", file_path(c->sm, c->files[c->stack[k]].file));
            buf_printf(&chain, "%s", file_path(c->sm, c->files[e->to].file));
            buf_putc(&chain, '\0');
            diag_error(c->diags, ast_node(c->ast, e->use)->span, "R0021",
                       "files cannot use each other (%s); move the shared part to another file", chain.data);
            buf_free(&chain);
        } else if (c->state[e->to] == 0) {
            visit(c, e->to);
        }
    }
    c->depth--;
    c->state[f] = 2;
}

void modules_load(Arena *arena, Ast *ast, SourceMap *sm, Interner *in, Diags *diags) {
    Vec(Loaded) files = {0};
    Vec(Edge) edges = {0};
    ParseMore *pm = parse_more_begin(ast, in, diags);
    uint32_t main_file = ast_node(ast, ast->root)->span.file;
    Loaded main = {main_file, normalize(file_path(sm, main_file)), 0, parse_more_item_count(pm)};
    vec_push(&files, main);
    KeyIndex index = {0};
    key_add(&index, files.items, 0);

    for (size_t k = 0; k < files.len; k++) {
        const Loaded cur = files.items[k];
        const char *importer = file_path(sm, cur.file);
        for (size_t i = cur.item_start; i < cur.item_end; i++) {
            NodeId use = parse_more_item(pm, i);
            const Node *u = parse_more_node(pm, use);
            if (u->kind != N_USE || !(u->flags & UF_FILE) || u->count != 1) continue;
            const Node *seg = parse_more_node(pm, parse_more_child(pm, u, 0));
            const char *rel = sym_str(in, seg->name);
            Span at = seg->span;
            size_t rl = strlen(rel);
            if (rl == 0 || rel[0] == '/' || strchr(rel, '\\') || (rl >= 2 && rel[1] == ':')) {
                diag_error(diags, at, "R0019", "write the path relative to this file with '/', like 'lib/geo.bbn'");
                continue;
            }
            if (rl < 5 || strcmp(rel + rl - 4, ".bbn") != 0) {
                diag_error(diags, at, "R0019", "a library file must end in '.bbn'");
                continue;
            }
            size_t base = dir_len(rel);
            const char *stem = rel + base;
            size_t sn = rl - base - 4;
            if (u->flags & UF_ALIAS) {
                /* 'as 이름'이 라이브러리 이름을 정했다: 파일 이름은 이름 규칙을 따르지 않아도 된다 */
            } else if (!is_name(stem, sn)) {
                diag_error(diags, at, "R0018",
                           "'%.*s' cannot be a library name; rename the file using letters, digits and '_' "
                           "(like 'my_lib.bbn'), or name it with 'as', like 'use \"%s\" as lib'",
                           (int)sn, stem, rel);
                continue;
            }
            if (!(u->flags & UF_ALIAS)) parse_more_node(pm, use)->name = intern(in, stem, sn);

            Buf full = {0};
            buf_printf(&full, "%.*s%s", (int)dir_len(importer), importer, rel);
            buf_putc(&full, '\0');
            char *key = normalize(full.data);
            uint32_t hit = index.slots[key_slot(&index, files.items, key)];
            size_t found = hit ? hit - 1 : files.len;
            if (found == files.len) {
                uint32_t f;
                if (source_load(sm, full.data, &f) != 0) {
                    if (strcmp(rel, full.data) == 0)
                        diag_error(diags, at, "R0017", "cannot read '%s'; check the file name", rel);
                    else
                        diag_error(diags, at, "R0017",
                                   "cannot read '%s' (looked for '%s'); the path is relative to this file", rel,
                                   full.data);
                    free(key);
                    buf_free(&full);
                    continue;
                }
                size_t before = parse_more_item_count(pm);
                TokenList toks = lex_file(arena, sm, f, in, diags);
                parse_more_file(pm, &toks);
                Loaded l = {f, key, before, parse_more_item_count(pm)};
                vec_push(&files, l);
                key_add(&index, files.items, found);
            } else {
                free(key);
            }
            parse_more_node(pm, use)->c = files.items[found].file + 1;
            Edge e = {(uint32_t)k, (uint32_t)found, use};
            vec_push(&edges, e);
            buf_free(&full);
        }
    }
    parse_more_end(pm, arena, ast);

    /* 순환 찾기용: 파일마다 나가는 간선 구간 (간선은 from 순서로 쌓였다) */
    Cycle c = {edges.items, edges.len, bbn_calloc(files.len, 1), bbn_calloc(files.len, sizeof(uint32_t)), 0,
               files.items, sm, ast, diags, bbn_calloc(files.len + 1, sizeof(size_t))};
    for (size_t i = 0; i < edges.len; i++) c.first[edges.items[i].from + 1]++;
    for (size_t f = 0; f < files.len; f++) c.first[f + 1] += c.first[f];
    for (uint32_t f = 0; f < files.len; f++)
        if (!c.state[f]) visit(&c, f);
    free(c.state);
    free(c.stack);
    free(c.first);
    for (size_t i = 0; i < files.len; i++) free(files.items[i].key);
    free(index.slots);
    vec_free(&files);
    vec_free(&edges);
}
