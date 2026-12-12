/* bbnc dump ast: 들여쓰기 트리 */
#include "lex/lex.h"
#include "parse/ast.h"

static const char *const KIND_NAMES[N_KIND_COUNT] = {
    [N_NONE] = "NONE",
    [N_FILE] = "FILE",
    [N_STRUCT] = "STRUCT",
    [N_FIELD] = "FIELD",
    [N_ENUM] = "ENUM",
    [N_ENUM_VALUE] = "ENUM_VALUE",
    [N_CONST] = "CONST",
    [N_MATCH] = "MATCH",
    [N_MATCH_ARM] = "ARM",
    [N_FUNC] = "FUNC",
    [N_METHOD] = "METHOD",
    [N_PARAM] = "PARAM",
    [N_TYPE_NAME] = "TYPE",
    [N_TYPE_VOID] = "TYPE",
    [N_TYPE_ARRAY] = "TYPE",
    [N_TYPE_FAIL] = "TYPE",
    [N_BLOCK] = "BLOCK",
    [N_VAR] = "VAR",
    [N_ASSIGN] = "ASSIGN",
    [N_MOVE_ASSIGN] = "MOVE_ASSIGN",
    [N_IF] = "IF",
    [N_LOOP_WHILE] = "LOOP_WHILE",
    [N_LOOP_RANGE] = "LOOP_RANGE",
    [N_RANGE_VAR] = "RANGE_VAR",
    [N_BREAK] = "BREAK",
    [N_CONTINUE] = "CONTINUE",
    [N_RETURN] = "RETURN",
    [N_FREE] = "FREE",
    [N_EXPR_STMT] = "EXPR_STMT",
    [N_NAME] = "NAME",
    [N_INT] = "INT",
    [N_FLOAT] = "FLOAT",
    [N_CHAR] = "CHAR",
    [N_STR] = "STR",
    [N_BOOL] = "BOOL",
    [N_CALL] = "CALL",
    [N_METHOD_CALL] = "METHOD_CALL",
    [N_ARG] = "ARG",
    [N_FIELD_ACCESS] = "FIELD_ACCESS",
    [N_INDEX] = "INDEX",
    [N_BINARY] = "BINARY",
    [N_UNARY] = "UNARY",
    [N_ARRAY_LIT] = "ARRAY_LIT",
    [N_STRUCT_LIT] = "STRUCT_LIT",
    [N_FIELD_INIT] = "FIELD_INIT",
    [N_TRY] = "TRY",
    [N_FAIL_VAR] = "FAIL_VAR",
    [N_USE] = "USE",
    [N_USE_SEG] = "USE_SEG",
    [N_USE_LIST] = "USE_LIST",
    [N_USE_ITEM] = "USE_ITEM",
    [N_FAIL_LIT] = "FAIL",
};

const char *node_kind_name(NodeKind k) {
    return k < N_KIND_COUNT && KIND_NAMES[k] ? KIND_NAMES[k] : "?";
}

void ast_type_string(const Ast *ast, const Interner *in, NodeId type, Buf *out) {
    const Node *t = ast_node(ast, type);
    switch (t->kind) {
    case N_TYPE_NAME:
        if (t->a) buf_printf(out, "%s::", sym_str(in, ast_node(ast, t->a)->name));
        buf_puts(out, sym_str(in, t->name));
        break;
    case N_TYPE_VOID: buf_puts(out, "void"); break;
    case N_TYPE_ARRAY:
        ast_type_string(ast, in, t->a, out);
        buf_puts(out, "[]");
        break;
    case N_TYPE_FAIL:
        ast_type_string(ast, in, t->a, out);
        buf_puts(out, "|Fail");
        break;
    default: buf_puts(out, "?"); break;
    }
}

static void escaped(Buf *out, const char *s, size_t n, char q) {
    buf_putc(out, q);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '\n': buf_puts(out, "\\n"); break;
        case '\t': buf_puts(out, "\\t"); break;
        case '\r': buf_puts(out, "\\r"); break;
        case '\\': buf_puts(out, "\\\\"); break;
        case '\0': buf_puts(out, "\\0"); break;
        default:
            if (c == (unsigned char)q) buf_putc(out, '\\');
            buf_putc(out, (char)c);
        }
    }
    buf_putc(out, q);
}

typedef struct {
    const Ast *ast;
    const SourceMap *sm;
    const Interner *in;
    Buf *out;
} Dumper;

static void node(Dumper *d, NodeId id, int depth, const char *label);

static void child(Dumper *d, NodeId id, int depth, const char *label) {
    if (id) node(d, id, depth, label);
}

static void node(Dumper *d, NodeId id, int depth, const char *label) {
    const Node *n = ast_node(d->ast, id);
    const Interner *in = d->in;
    Buf *out = d->out;
    for (int i = 0; i < depth; i++) buf_puts(out, "  ");
    if (label) buf_printf(out, "%s: ", label);
    uint32_t line, col;
    source_line_col(d->sm, n->span, &line, &col);
    buf_printf(out, "%s %u:%u", node_kind_name(n->kind), (unsigned)line, (unsigned)col);

    switch (n->kind) {
    case N_USE:
        if (n->flags & UF_FILE) {
            Sym path = n->count ? ast_node(d->ast, ast_child(d->ast, n, 0))->name : 0;
            buf_putc(out, ' ');
            escaped(out, sym_str(in, path), sym_len(in, path), '"');
        } else {
            buf_printf(out, " %s", sym_str(in, n->name));
        }
        break;
    case N_STRUCT:
    case N_ENUM:
        buf_printf(out, "%s %s", (n->flags & F_PUB) ? " pub" : "", sym_str(in, n->name));
        break;
    case N_STRUCT_LIT:
        buf_putc(out, ' ');
        if (n->a) buf_printf(out, "%s::", sym_str(in, ast_node(d->ast, n->a)->name));
        buf_puts(out, sym_str(in, n->name));
        break;
    case N_MATCH_ARM:
        if (n->flags & ARM_ELSE) buf_puts(out, " else");
        break;
    case N_ENUM_VALUE:
    case N_NAME:
        buf_putc(out, ' ');
        if (n->a) buf_printf(out, "%s::", sym_str(in, ast_node(d->ast, n->a)->name));
        buf_puts(out, sym_str(in, n->name));
        break;
    case N_USE_SEG:
    case N_USE_ITEM:
    case N_INT:
    case N_FLOAT:
    case N_CALL:
    case N_FIELD_ACCESS:
        buf_printf(out, " %s", sym_str(in, n->name));
        break;
    case N_METHOD_CALL:
        buf_printf(out, " %s%s", (n->flags & MCF_PATH) ? "::" : "", sym_str(in, n->name));
        break;
    case N_FAIL_VAR:
        buf_printf(out, " %s str", sym_str(in, n->name));
        break;
    case N_FIELD_INIT:
        buf_printf(out, " %s%s", sym_str(in, n->name), (n->flags & FIF_MOVE) ? " move" : "");
        break;
    case N_CONST:
        if (n->flags & F_PUB) buf_puts(out, " pub");
        /* fall through */
    case N_FIELD:
    case N_PARAM:
    case N_VAR:
    case N_RANGE_VAR:
        buf_printf(out, " %s ", sym_str(in, n->name));
        ast_type_string(d->ast, in, n->a, out);
        if ((n->kind == N_PARAM && (n->flags & PF_MOVE)) || (n->kind == N_VAR && (n->flags & VF_MOVE)))
            buf_puts(out, " move");
        if (n->kind == N_PARAM && (n->flags & PF_MUT)) buf_puts(out, " mut");
        break;
    case N_FUNC:
    case N_METHOD:
        if (n->flags & MF_MUT) buf_puts(out, " mut");
        if (n->kind == N_FUNC && (n->flags & F_PUB)) buf_puts(out, " pub");
        buf_printf(out, " %s -> ", sym_str(in, n->name));
        ast_type_string(d->ast, in, n->a, out);
        break;
    case N_CHAR:
        buf_putc(out, ' ');
        escaped(out, sym_str(in, n->name), sym_len(in, n->name), '\'');
        break;
    case N_STR:
        buf_putc(out, ' ');
        escaped(out, sym_str(in, n->name), sym_len(in, n->name), '"');
        break;
    case N_BOOL:
        buf_puts(out, n->flags ? " true" : " false");
        break;
    case N_BINARY:
    case N_UNARY:
        buf_printf(out, " %s", token_kind_text((TokenKind)n->flags));
        break;
    case N_ARG:
        if (n->flags & AF_MOVE) buf_puts(out, " move");
        if (n->flags & AF_MUT) buf_puts(out, " mut");
        break;
    case N_TYPE_NAME:
    case N_TYPE_VOID:
    case N_TYPE_ARRAY:
    case N_TYPE_FAIL:
        buf_putc(out, ' ');
        ast_type_string(d->ast, in, id, out);
        break;
    default:
        break;
    }
    buf_putc(out, '\n');

    int c = depth + 1;
    switch (n->kind) {
    case N_FIELD:
    case N_PARAM:
        break; /* 타입은 위 줄에 */
    case N_VAR:
    case N_CONST:
        child(d, n->b, c, "init");
        break;
    case N_NAME:
        break; /* 라이브러리 이름은 위 줄에 */
    case N_FUNC:
    case N_METHOD:
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        child(d, n->b, c, "body");
        break;
    case N_IF:
        child(d, n->a, c, "cond");
        child(d, n->b, c, "then");
        child(d, n->c, c, "else");
        break;
    case N_LOOP_WHILE:
        child(d, n->a, c, "cond");
        child(d, n->b, c, "body");
        break;
    case N_LOOP_RANGE:
        child(d, n->a, c, "var");
        child(d, n->b, c, "until");
        child(d, n->c, c, "body");
        break;
    case N_RANGE_VAR:
        child(d, n->b, c, "from");
        break;
    case N_ASSIGN:
    case N_MOVE_ASSIGN:
        child(d, n->a, c, "target");
        child(d, n->b, c, "value");
        break;
    case N_INDEX:
        child(d, n->a, c, NULL);
        child(d, n->b, c, "index");
        break;
    case N_METHOD_CALL:
        child(d, n->a, c, "recv");
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        break;
    case N_USE:
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        child(d, n->b, c, "only");
        break;
    case N_STRUCT_LIT:
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        break;
    case N_MATCH_ARM:
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        child(d, n->b, c, "body");
        break;
    case N_TRY:
        child(d, n->a, c, NULL);
        child(d, n->b, c, "or");
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        child(d, n->c, c, "or-block");
        break;
    case N_TYPE_NAME:
    case N_TYPE_VOID:
    case N_TYPE_ARRAY:
    case N_TYPE_FAIL:
        break;
    default:
        child(d, n->a, c, NULL);
        child(d, n->b, c, NULL);
        child(d, n->c, c, NULL);
        for (uint32_t i = 0; i < n->count; i++) node(d, ast_child(d->ast, n, i), c, NULL);
        break;
    }
}

void ast_dump(const Ast *ast, const SourceMap *sm, const Interner *in, Buf *out) {
    Dumper d = {ast, sm, in, out};
    node(&d, ast->root, 0, NULL);
}
