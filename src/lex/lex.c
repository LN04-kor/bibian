/* lex: 원본 → 토큰
 *
 * 줄바꿈 규칙 (설계 6.1, Go 방식): 줄의 마지막 토큰이 이름, 리터럴, ')', ']', '}',
 * return, break, continue, true, false 이면 그 줄 끝에 NEWLINE을 넣는다. 그 밖(연산자,
 * '(', '[', ',', '<-' 등)으로 끝나면 다음 줄로 이어진다. 빈 줄과 주석만 있는 줄은 아무것도
 * 만들지 않으므로 NEWLINE은 연달아 나오지 않는다. "\r\n"은 '\r' 위치의 줄바꿈 하나다.
 */
#include "lex/lex.h"

#include <string.h>

typedef struct {
    const char *text;
    TokenKind kind;
    size_t len;
} Spelling;

static const Spelling KEYWORDS[] = {
#define TOK(name, text)
#define KW(name, text) {text, TK_##name, sizeof(text) - 1},
#define PUNCT(name, text)
#include "lex/tokens.def"
#undef TOK
#undef KW
#undef PUNCT
};

/* tokens.def에서 긴 기호가 먼저 오므로 순서대로 찾으면 가장 긴 것이 잡힌다 */
static const Spelling PUNCTS[] = {
#define TOK(name, text)
#define KW(name, text)
#define PUNCT(name, text) {text, TK_##name, sizeof(text) - 1},
#include "lex/tokens.def"
#undef TOK
#undef KW
#undef PUNCT
};

static const char *const KIND_NAMES[] = {
#define TOK(name, text) #name,
#define KW(name, text) #name,
#define PUNCT(name, text) #name,
#include "lex/tokens.def"
#undef TOK
#undef KW
#undef PUNCT
};

static const char *const KIND_TEXTS[] = {
#define TOK(name, text) NULL,
#define KW(name, text) text,
#define PUNCT(name, text) text,
#include "lex/tokens.def"
#undef TOK
#undef KW
#undef PUNCT
};

const char *token_kind_name(TokenKind k) {
    return k < TK_COUNT ? KIND_NAMES[k] : "?";
}

const char *token_kind_text(TokenKind k) {
    return k < TK_COUNT ? KIND_TEXTS[k] : NULL;
}

typedef struct {
    const char *src;
    size_t len, pos;
    uint32_t file;
    Interner *in;
    Diags *diags;
    Vec(Token) toks;
    Buf tmp;
} Lexer;

static Span span_at(const Lexer *lx, size_t lo, size_t hi) {
    Span s = {lx->file, (uint32_t)lo, (uint32_t)hi};
    return s;
}

static void push(Lexer *lx, TokenKind kind, size_t lo, size_t hi, Sym sym) {
    Token t = {kind, span_at(lx, lo, hi), sym};
    vec_push(&lx->toks, t);
}

static bool ends_statement(TokenKind k) {
    switch (k) {
    case TK_NAME:
    case TK_INT:
    case TK_FLOAT:
    case TK_CHAR:
    case TK_STR:
    case TK_RPAREN:
    case TK_RBRACKET:
    case TK_RBRACE:
    case TK_RETURN:
    case TK_BREAK:
    case TK_CONTINUE:
    case TK_TRUE:
    case TK_FALSE:
        return true;
    default:
        return false;
    }
}

static void line_end(Lexer *lx, size_t at) {
    if (lx->toks.len > 0 && ends_statement(lx->toks.items[lx->toks.len - 1].kind))
        push(lx, TK_NEWLINE, at, at, 0);
}

static bool is_name_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static char peek(const Lexer *lx, size_t ahead) {
    size_t p = lx->pos + ahead;
    return p < lx->len ? lx->src[p] : '\0';
}

/* UTF-8 한 글자를 읽어 코드 포인트를 돌려주고 *n에 바이트 수를 넣는다. 잘못된 바이트는 그 값 하나. */
static uint32_t decode_utf8(const char *s, size_t avail, size_t *n) {
    unsigned char c = (unsigned char)s[0];
    size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (need > avail) need = 1;
    uint32_t cp = need == 1 ? c : need == 2 ? (c & 0x1Fu) : need == 3 ? (c & 0x0Fu) : (c & 0x07u);
    for (size_t i = 1; i < need; i++) {
        unsigned char d = (unsigned char)s[i];
        if ((d & 0xC0) != 0x80) {
            *n = 1;
            return c;
        }
        cp = (cp << 6) | (d & 0x3Fu);
    }
    *n = need;
    return cp;
}

static void lex_name(Lexer *lx) {
    size_t start = lx->pos;
    while (lx->pos < lx->len && (is_name_start(lx->src[lx->pos]) || is_digit(lx->src[lx->pos])))
        lx->pos++;
    size_t n = lx->pos - start;
    for (size_t i = 0; i < sizeof KEYWORDS / sizeof KEYWORDS[0]; i++) {
        if (KEYWORDS[i].len == n && memcmp(KEYWORDS[i].text, lx->src + start, n) == 0) {
            push(lx, KEYWORDS[i].kind, start, lx->pos, 0);
            return;
        }
    }
    push(lx, TK_NAME, start, lx->pos, intern(lx->in, lx->src + start, n));
}

static bool digits_ok(const char *s, size_t n) {
    /* '_'는 숫자 사이에만 */
    if (n == 0 || s[0] == '_' || s[n - 1] == '_') return false;
    for (size_t i = 1; i < n; i++)
        if (s[i] == '_' && s[i - 1] == '_') return false;
    return true;
}

bool lex_int_value(const char *s, uint64_t *out) {
    unsigned base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16, s += 2;
    else if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) base = 2, s += 2;
    uint64_t v = 0;
    bool ok = true;
    for (; *s; s++) {
        if (*s == '_') continue;
        unsigned d = *s >= 'a' ? (unsigned)(*s - 'a' + 10) : *s >= 'A' ? (unsigned)(*s - 'A' + 10) : (unsigned)(*s - '0');
        if (v > (UINT64_MAX - d) / base) ok = false;
        else v = v * base + d;
    }
    *out = v;
    return ok;
}

static bool is_base_digit(char c, unsigned base) {
    if (base == 2) return c == '0' || c == '1';
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* 0x1F, 0b1010: 이름 글자까지 한 덩어리로 읽고 진법에 맞는지 본다 */
static void lex_based(Lexer *lx, size_t start, unsigned base) {
    lx->pos += 2;
    size_t digits_at = lx->pos;
    while (lx->pos < lx->len && (is_name_start(lx->src[lx->pos]) || is_digit(lx->src[lx->pos]))) lx->pos++;
    size_t n = lx->pos - start;
    bool ok = digits_ok(lx->src + digits_at, lx->pos - digits_at);
    for (size_t i = digits_at; ok && i < lx->pos; i++)
        if (lx->src[i] != '_' && !is_base_digit(lx->src[i], base)) ok = false;
    if (!ok)
        diag_error(lx->diags, span_at(lx, start, lx->pos), "L0003",
                   "invalid number '%.*s'; %s, with '_' only between digits", (int)n, lx->src + start,
                   base == 16 ? "a hex number uses 0-9 and a-f after '0x'" : "a binary number uses 0 and 1 after '0b'");
    push(lx, TK_INT, start, lx->pos, intern(lx->in, lx->src + start, n));
}

static void lex_number(Lexer *lx) {
    size_t start = lx->pos;
    char p1 = peek(lx, 1);
    if (lx->src[start] == '0' && (p1 == 'x' || p1 == 'X')) {
        lex_based(lx, start, 16);
        return;
    }
    if (lx->src[start] == '0' && (p1 == 'b' || p1 == 'B')) {
        lex_based(lx, start, 2);
        return;
    }
    while (lx->pos < lx->len && (is_digit(lx->src[lx->pos]) || lx->src[lx->pos] == '_')) lx->pos++;
    size_t int_end = lx->pos;
    TokenKind kind = TK_INT;
    bool ok = digits_ok(lx->src + start, int_end - start);
    if (peek(lx, 0) == '.' && is_digit(peek(lx, 1))) {
        kind = TK_FLOAT;
        lx->pos++;
        size_t frac = lx->pos;
        while (lx->pos < lx->len && (is_digit(lx->src[lx->pos]) || lx->src[lx->pos] == '_')) lx->pos++;
        ok = ok && digits_ok(lx->src + frac, lx->pos - frac);
    }
    size_t n = lx->pos - start;
    if (!ok)
        diag_error(lx->diags, span_at(lx, start, lx->pos), "L0003",
                   "invalid number '%.*s'; put '_' only between digits", (int)n, lx->src + start);
    push(lx, kind, start, lx->pos, intern(lx->in, lx->src + start, n));
}

/* '\\' 위치에서 이스케이프 하나를 읽어 tmp에 붙인다 */
static void lex_escape(Lexer *lx) {
    size_t at = lx->pos;
    char e = peek(lx, 1);
    char out;
    switch (e) {
    case 'n': out = '\n'; break;
    case 't': out = '\t'; break;
    case 'r': out = '\r'; break;
    case '\\': out = '\\'; break;
    case '\'': out = '\''; break;
    case '"': out = '"'; break;
    case '0': out = '\0'; break;
    default:
        if (e == '\0' || e == '\n' || e == '\r') {
            /* 줄 끝의 '\\': 닫히지 않은 리터럴로 처리되게 둔다 */
            lx->pos++;
            return;
        }
        {
            size_t n;
            decode_utf8(lx->src + at + 1, lx->len - at - 1, &n);
            diag_error(lx->diags, span_at(lx, at, at + 1 + n), "L0006",
                       "unknown escape '\\%.*s'; use \\n, \\t, \\r, \\\\, \\', \\\" or \\0", (int)n,
                       lx->src + at + 1);
            buf_push(&lx->tmp, lx->src + at + 1, n);
            lx->pos += 1 + n;
        }
        return;
    }
    buf_putc(&lx->tmp, out);
    lx->pos += 2;
}

static bool at_line_end(const Lexer *lx) {
    char c = peek(lx, 0);
    return lx->pos >= lx->len || c == '\n' || (c == '\r' && peek(lx, 1) == '\n');
}

static void lex_string(Lexer *lx) {
    size_t start = lx->pos++;
    lx->tmp.len = 0;
    for (;;) {
        if (at_line_end(lx)) {
            diag_error(lx->diags, span_at(lx, start, start + 1), "L0002",
                       "unterminated string; close it with '\"' on the same line");
            break;
        }
        char c = lx->src[lx->pos];
        if (c == '"') {
            lx->pos++;
            break;
        }
        if (c == '\\') {
            lex_escape(lx);
            continue;
        }
        buf_putc(&lx->tmp, c);
        lx->pos++;
    }
    push(lx, TK_STR, start, lx->pos, intern(lx->in, lx->tmp.data ? lx->tmp.data : "", lx->tmp.len));
}

static void lex_char(Lexer *lx) {
    size_t start = lx->pos++;
    lx->tmp.len = 0;
    if (peek(lx, 0) == '\'') {
        lx->pos++;
        diag_error(lx->diags, span_at(lx, start, lx->pos), "L0005",
                   "empty character literal; write one character between the quotes");
        push(lx, TK_CHAR, start, lx->pos, intern(lx->in, "", 1));
        return;
    }
    bool multibyte = false;
    if (!at_line_end(lx)) {
        char c = lx->src[lx->pos];
        if (c == '\\') {
            lex_escape(lx);
        } else {
            size_t n;
            decode_utf8(lx->src + lx->pos, lx->len - lx->pos, &n);
            multibyte = n > 1;
            buf_push(&lx->tmp, lx->src + lx->pos, n);
            lx->pos += n;
        }
    }
    if (peek(lx, 0) == '\'' && lx->pos < lx->len) {
        lx->pos++;
        if (multibyte)
            diag_error(lx->diags, span_at(lx, start, lx->pos), "L0004",
                       "character literal must be a single byte; use a string literal instead");
    } else {
        diag_error(lx->diags, span_at(lx, start, start + 1), "L0007",
                   "unterminated character literal; close it with '''");
    }
    /* 값은 항상 1바이트 (오류였다면 첫 바이트 또는 0) */
    Sym v = intern(lx->in, lx->tmp.len ? lx->tmp.data : "", 1);
    push(lx, TK_CHAR, start, lx->pos, v);
}

static void lex_unexpected(Lexer *lx) {
    size_t start = lx->pos;
    unsigned char c = (unsigned char)lx->src[start];
    if (c < 0x80) {
        if (c >= 0x21 && c < 0x7F)
            diag_error(lx->diags, span_at(lx, start, start + 1), "L0001",
                       "unexpected character '%c'; remove it", c);
        else
            diag_error(lx->diags, span_at(lx, start, start + 1), "L0001",
                       "unexpected character U+%04X; remove it", (unsigned)c);
        lx->pos++;
        return;
    }
    size_t n;
    uint32_t cp = decode_utf8(lx->src + start, lx->len - start, &n);
    diag_error(lx->diags, span_at(lx, start, start + n), "L0001",
               "unexpected character U+%04X; names use only ASCII letters, digits and '_'", (unsigned)cp);
    /* 이어지는 ASCII 아닌 글자들은 같은 오류로 본다 */
    lx->pos += n;
    while (lx->pos < lx->len && (unsigned char)lx->src[lx->pos] >= 0x80) lx->pos++;
}

TokenList lex_file(Arena *arena, const SourceMap *sm, uint32_t file, Interner *in, Diags *diags) {
    const Source *s = source_get(sm, file);
    Lexer lx;
    memset(&lx, 0, sizeof lx);
    lx.src = s->text;
    lx.len = s->len;
    lx.file = file;
    lx.in = in;
    lx.diags = diags;

    while (lx.pos < lx.len) {
        char c = lx.src[lx.pos];
        if (c == '\n') {
            line_end(&lx, lx.pos);
            lx.pos++;
        } else if (c == '\r' && peek(&lx, 1) == '\n') {
            line_end(&lx, lx.pos);
            lx.pos += 2;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            lx.pos++;
        } else if (c == '/' && peek(&lx, 1) == '/') {
            while (!at_line_end(&lx)) lx.pos++;
        } else if (is_name_start(c)) {
            lex_name(&lx);
        } else if (is_digit(c)) {
            lex_number(&lx);
        } else if (c == '"') {
            lex_string(&lx);
        } else if (c == '\'') {
            lex_char(&lx);
        } else {
            bool found = false;
            for (size_t i = 0; i < sizeof PUNCTS / sizeof PUNCTS[0]; i++) {
                const Spelling *p = &PUNCTS[i];
                if (lx.len - lx.pos >= p->len && memcmp(lx.src + lx.pos, p->text, p->len) == 0) {
                    push(&lx, p->kind, lx.pos, lx.pos + p->len, 0);
                    lx.pos += p->len;
                    found = true;
                    break;
                }
            }
            if (!found) lex_unexpected(&lx);
        }
    }
    line_end(&lx, lx.len);
    push(&lx, TK_EOF, lx.len, lx.len, 0);

    TokenList out;
    out.len = lx.toks.len;
    out.items = arena_alloc(arena, out.len * sizeof *out.items);
    memcpy(out.items, lx.toks.items, out.len * sizeof *out.items);
    vec_free(&lx.toks);
    buf_free(&lx.tmp);
    return out;
}

static void dump_escaped(Buf *out, const char *s, size_t n, char quote) {
    buf_putc(out, quote);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '\n': buf_puts(out, "\\n"); break;
        case '\t': buf_puts(out, "\\t"); break;
        case '\r': buf_puts(out, "\\r"); break;
        case '\\': buf_puts(out, "\\\\"); break;
        case '\0': buf_puts(out, "\\0"); break;
        default:
            if (c == (unsigned char)quote) {
                buf_putc(out, '\\');
                buf_putc(out, (char)c);
            } else if (c < 0x20 || c == 0x7F) {
                buf_printf(out, "\\x%02X", c);
            } else {
                buf_putc(out, (char)c);
            }
        }
    }
    buf_putc(out, quote);
}

void lex_dump(const TokenList *toks, const SourceMap *sm, const Interner *in, Buf *out) {
    for (size_t i = 0; i < toks->len; i++) {
        const Token *t = &toks->items[i];
        uint32_t line, col;
        source_line_col(sm, t->span, &line, &col);
        buf_printf(out, "%u:%u %s", (unsigned)line, (unsigned)col, token_kind_name(t->kind));
        switch (t->kind) {
        case TK_NAME:
        case TK_INT:
        case TK_FLOAT:
            buf_printf(out, " %s", sym_str(in, t->sym));
            break;
        case TK_STR:
            buf_putc(out, ' ');
            dump_escaped(out, sym_str(in, t->sym), sym_len(in, t->sym), '"');
            break;
        case TK_CHAR:
            buf_putc(out, ' ');
            dump_escaped(out, sym_str(in, t->sym), sym_len(in, t->sym), '\'');
            break;
        default:
            if (token_kind_text(t->kind)) buf_printf(out, " %s", token_kind_text(t->kind));
        }
        buf_putc(out, '\n');
    }
}
