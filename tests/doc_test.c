/* 사용자 문서(packaging/docs 아래 .md)의 예제를 실제로 컴파일·실행해 문서와 컴파일러가 어긋나지 않게 한다.
 *
 *   doc_test <bbnc> <문서.md> <작업 폴더>
 *
 * 문서 규칙 (줄 맨 앞의 펜스만 본다):
 *   ```bbn            예제 프로그램. 'example.bbn'으로 저장한다.
 *                     첫 줄이 '// file: geo.bbn'이면 그 이름으로 저장만 하고, 다음 예제 프로그램이 함께 쓴다.
 *   바로 뒤에 올 수 있는 블록:
 *   ```input          표준 입력
 *   ```output         bbnc run의 표준 출력 (종료 코드 0)
 *   ```runtime        bbnc run의 표준 오류 (종료 코드 101)
 *   ```text           bbnc check의 출력 (오류·경고)
 *   (사이의 ```sh 블록은 건너뛴다.) 아무것도 없으면 bbnc check가 아무 출력 없이 성공해야 한다.
 * 다른 언어(```sh 등)와 들여쓴 펜스는 무시한다. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

typedef struct {
    char lang[32];
    char *text;
    size_t len;
    int line;
} Block;

static char *read_all(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    size_t got;
    while ((got = fread(buf + len, 1, cap - len - 1, f)) > 0) {
        len += got;
        if (cap - len < 2) buf = realloc(buf, cap *= 2);
    }
    fclose(f);
    /* CRLF → LF */
    size_t w = 0;
    for (size_t i = 0; i < len; i++)
        if (!(buf[i] == '\r' && i + 1 < len && buf[i + 1] == '\n')) buf[w++] = buf[i];
    buf[w] = 0;
    if (n) *n = w;
    return buf;
}

static void write_all(const char *path, const char *s, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(2);
    }
    fwrite(s, 1, n, f);
    fclose(f);
}

static int run(const char *cmd) {
    char full[4096];
#ifdef _WIN32
    snprintf(full, sizeof full, "\"%s\"", cmd); /* cmd.exe가 바깥 따옴표 한 쌍을 벗긴다 */
    return system(full);
#else
    snprintf(full, sizeof full, "%s", cmd);
    int st = system(full);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
#endif
}

static int failures = 0;

static void expect_text(const char *doc, int line, const char *what, const char *want, size_t want_len,
                        const char *path) {
    size_t n = 0;
    char *got = read_all(path, &n);
    if (!got) got = calloc(1, 1);
    if (n != want_len || memcmp(got, want, n) != 0) {
        fprintf(stderr, "%s:%d: %s differs\n--- expected\n%.*s--- actual\n%s---\n", doc, line, what, (int)want_len,
                want, got);
        failures++;
    }
    free(got);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fputs("usage: doc_test <bbnc> <doc.md> <work-dir>\n", stderr);
        return 2;
    }
    const char *bbnc = argv[1], *doc = argv[2], *work = argv[3];
    size_t n;
    char *src = read_all(doc, &n);
    if (!src) {
        fprintf(stderr, "cannot read %s\n", doc);
        return 2;
    }

    /* 블록 모으기 */
    Block *blocks = NULL;
    size_t nb = 0;
    int line = 1;
    for (char *p = src; *p;) {
        char *eol = strchr(p, '\n');
        size_t ll = eol ? (size_t)(eol - p) : strlen(p);
        if (ll >= 3 && strncmp(p, "```", 3) == 0 && ll > 3) {
            Block b = {0};
            size_t lang_len = ll - 3 < sizeof b.lang - 1 ? ll - 3 : sizeof b.lang - 1;
            memcpy(b.lang, p + 3, lang_len);
            b.line = line;
            char *body = eol ? eol + 1 : p + ll;
            char *q = body;
            int body_line = line + 1;
            for (;;) {
                if (!*q) {
                    fprintf(stderr, "%s:%d: unclosed code block\n", doc, line);
                    return 2;
                }
                char *e2 = strchr(q, '\n');
                size_t l2 = e2 ? (size_t)(e2 - q) : strlen(q);
                if (l2 == 3 && strncmp(q, "```", 3) == 0) {
                    b.text = body;
                    b.len = (size_t)(q - body);
                    p = e2 ? e2 + 1 : q + l2;
                    line = body_line + 1;
                    break;
                }
                q = e2 ? e2 + 1 : q + l2;
                body_line++;
            }
            blocks = realloc(blocks, (nb + 1) * sizeof *blocks);
            blocks[nb++] = b;
            continue;
        }
        p = eol ? eol + 1 : p + ll;
        line++;
    }

    if (chdir(work) != 0) {
        fprintf(stderr, "cannot enter %s\n", work);
        return 2;
    }
    char extra[64][128];
    int nextra = 0, examples = 0;
    for (size_t i = 0; i < nb; i++) {
        Block *b = &blocks[i];
        if (strcmp(b->lang, "bbn") != 0) continue;
        if (strncmp(b->text, "// file: ", 9) == 0) {
            char *e = memchr(b->text, '\n', b->len);
            size_t nl = (size_t)(e - b->text) - 9;
            if (nl >= sizeof extra[0] || nextra == 64) return 2;
            memcpy(extra[nextra], b->text + 9, nl);
            extra[nextra][nl] = 0;
            write_all(extra[nextra], b->text, b->len);
            nextra++;
            continue;
        }
        examples++;
        write_all("example.bbn", b->text, b->len);
        Block *input = NULL, *out = NULL, *rt = NULL, *diag = NULL;
        size_t j = i + 1;
        for (; j < nb; j++) {
            Block *c = &blocks[j];
            if (strcmp(c->lang, "input") == 0) input = c;
            else if (strcmp(c->lang, "output") == 0) out = c;
            else if (strcmp(c->lang, "runtime") == 0) rt = c;
            else if (strcmp(c->lang, "text") == 0) diag = c;
            else if (strcmp(c->lang, "sh") == 0) continue; /* 실행 명령 보기는 건너뛴다 */
            else break;
        }
        i = j - 1;
        char cmd[2048];
        if (input) write_all("input.txt", input->text, input->len);
        const char *in = input ? " < input.txt" : "";
        if (out || rt) {
            snprintf(cmd, sizeof cmd, "\"%s\" run example.bbn%s > stdout.txt 2> stderr.txt", bbnc, in);
            int code = run(cmd);
            int want = rt ? 101 : 0;
            if (code != want) {
                char *err = read_all("stderr.txt", NULL);
                fprintf(stderr, "%s:%d: exit code %d, expected %d\n%s", doc, b->line, code, want, err ? err : "");
                free(err);
                failures++;
            }
            if (out) expect_text(doc, out->line, "output", out->text, out->len, "stdout.txt");
            if (rt) expect_text(doc, rt->line, "runtime error", rt->text, rt->len, "stderr.txt");
        } else {
            snprintf(cmd, sizeof cmd, "\"%s\" check example.bbn > stdout.txt 2>&1", bbnc);
            int code = run(cmd);
            if (diag) {
                expect_text(doc, diag->line, "diagnostics", diag->text, diag->len, "stdout.txt");
            } else {
                if (code != 0) {
                    char *got = read_all("stdout.txt", NULL);
                    fprintf(stderr, "%s:%d: example should compile\n%s", doc, b->line, got ? got : "");
                    free(got);
                    failures++;
                } else {
                    expect_text(doc, b->line, "check output", "", 0, "stdout.txt");
                }
            }
        }
        for (int k = 0; k < nextra; k++) remove(extra[k]);
        nextra = 0;
    }
    printf("%s: %d examples, %d failures\n", doc, examples, failures);
    free(blocks);
    free(src);
    return failures ? 1 : 0;
}
