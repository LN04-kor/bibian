/* emit_c: IR → C. 규칙은 emit_c.h 머리말에 있다. */
#include "emit_c/emit_c.h"

#include <stdarg.h>
#include <string.h>

#include "bbn_rt_embed.h"
#include "std/std.h"

/* 지금 반복: continue 표, 그 안에서 연 switch 수 (switch 안의 break는 goto로 반복을 나간다) */
typedef struct {
    int label;
    int switches;
    bool end_used;
} EmitLoop;

typedef struct {
    const Ir *ir;
    const TypeTable *tt;
    const Interner *in;
    Buf *out;
    const IrFunc *f;
    int depth;
    int next_label;
    Vec(EmitLoop) loops;
} Emit;

/* ---------- 타입 ---------- */

/* 가져온 파일의 선언은 C 이름에 파일 번호를 붙인다 (두 파일에 같은 이름이 있어도 되도록). 실행한 파일은 그대로. */
static void file_tag(const Emit *e, DeclId d, Buf *out) {
    const Decl *dl = resolved_get(e->ir->res, d);
    if (!dl->node) return;
    uint32_t f = ast_node(e->ir->ast, dl->node)->span.file;
    if (f != ast_node(e->ir->ast, e->ir->ast->root)->span.file) buf_printf(out, "f%u_", f);
}

static void struct_cname(const Emit *e, DeclId st, Buf *out) {
    buf_puts(out, "bbn_S_");
    file_tag(e, st, out);
    buf_puts(out, sym_str(e->in, resolved_get(e->ir->res, st)->name));
}

/* enum 값 이름 표: bbn_E_<파일>Color[k] */
static void enum_names_cname(const Emit *e, DeclId en, Buf *out) {
    buf_puts(out, "bbn_E_");
    file_tag(e, en, out);
    buf_puts(out, sym_str(e->in, resolved_get(e->ir->res, en)->name));
}

static const TypeInfo *ti(Emit *e, TypeId t) {
    return type_info(e->tt, t);
}

static bool owned(Emit *e, TypeId t) {
    return t && type_is_owned(e->tt, t);
}

static const char *sym(Emit *e, Sym s) {
    return sym_str(e->in, s);
}

static const Decl *decl(Emit *e, DeclId d) {
    return resolved_get(e->ir->res, d);
}

static bool is_int(TypeId t) {
    return t == T_INT || t == T_I8 || t == T_I16 || t == T_I32 || t == T_U8 || t == T_U16 || t == T_U32 || t == T_U64;
}

static bool is_signed(TypeId t) {
    return t == T_INT || t == T_I8 || t == T_I16 || t == T_I32;
}

static const char *int_min(TypeId t) {
    switch (t) {
    case T_I8: return "INT8_MIN";
    case T_I16: return "INT16_MIN";
    case T_I32: return "INT32_MIN";
    default: return "INT64_MIN";
    }
}

static unsigned int_bits(TypeId t) {
    switch (t) {
    case T_I8:
    case T_U8: return 8;
    case T_I16:
    case T_U16: return 16;
    case T_I32:
    case T_U32: return 32;
    default: return 64;
    }
}

static const char *int_max(TypeId t) {
    switch (t) {
    case T_I8: return "INT8_MAX";
    case T_I16: return "INT16_MAX";
    case T_I32: return "INT32_MAX";
    case T_U8: return "UINT8_MAX";
    case T_U16: return "UINT16_MAX";
    case T_U32: return "UINT32_MAX";
    case T_U64: return "UINT64_MAX";
    default: return "INT64_MAX";
    }
}

static void put(Emit *e, const char *s) {
    buf_puts(e->out, s);
}

static void ctype(Emit *e, TypeId t, Buf *out) {
    switch (t) {
    case T_INT: buf_puts(out, "int64_t"); return;
    case T_I8: buf_puts(out, "int8_t"); return;
    case T_I16: buf_puts(out, "int16_t"); return;
    case T_I32: buf_puts(out, "int32_t"); return;
    case T_U8: buf_puts(out, "uint8_t"); return;
    case T_U16: buf_puts(out, "uint16_t"); return;
    case T_U32: buf_puts(out, "uint32_t"); return;
    case T_U64: buf_puts(out, "uint64_t"); return;
    case T_BOOL: buf_puts(out, "bool"); return;
    case T_FLOAT: buf_puts(out, "double"); return;
    case T_STR: buf_puts(out, "bbn_str"); return;
    case T_VOID: buf_puts(out, "void"); return;
    default: break;
    }
    const TypeInfo *i = ti(e, t);
    if (i->kind == TY_ARRAY) buf_puts(out, "bbn_arr");
    else if (i->kind == TY_STRUCT) struct_cname(e, i->decl, out);
    else if (i->kind == TY_ENUM) buf_puts(out, "uint32_t");
    else buf_puts(out, "void");
}

static void put_type(Emit *e, TypeId t) {
    ctype(e, t, e->out);
}

static void indent(Emit *e) {
    for (int i = 0; i < e->depth; i++) put(e, "    ");
}

static void line(Emit *e, const char *fmt, ...) BBN_PRINTF(2, 3);
static void line(Emit *e, const char *fmt, ...) {
    indent(e);
    va_list ap;
    va_start(ap, fmt);
    buf_vprintf(e->out, fmt, ap);
    va_end(ap);
    buf_putc(e->out, '\n');
}

/* 구조체: Drop 메서드 (없으면 0) */
static DeclId drop_method(Emit *e, DeclId st) {
    uint32_t n;
    const DeclId *m = resolved_members(e->ir->res, st, &n);
    for (uint32_t i = 0; i < n; i++)
        if (decl(e, m[i])->kind == D_METHOD && strcmp(sym(e, decl(e, m[i])->name), "Drop") == 0) return m[i];
    return 0;
}

/* ---------- 위치 문자열 ---------- */

static void c_string(Buf *out, const char *s, size_t n) {
    buf_putc(out, '"');
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\' && c != '?') buf_putc(out, (char)c);
        else buf_printf(out, "\\%03o", c);
    }
    buf_putc(out, '"');
}

static void where(Emit *e, Span sp, Buf *out) {
    uint32_t line_no, col;
    source_line_col(e->ir->sm, sp, &line_no, &col);
    Buf w = {0};
    buf_printf(&w, "%s:%u:%u", source_get(e->ir->sm, sp.file)->path, (unsigned)line_no, (unsigned)col);
    c_string(out, w.data, w.len);
    buf_free(&w);
}

/* ---------- 값과 자리 ---------- */

static void val(Emit *e, const IrVal *v, Buf *out);

static void place_n(Emit *e, const IrPlace *p, uint32_t n, Buf *out) {
    if (n == 0) {
        if (p->slot && e->f->slots.items[p->slot].kind == SK_MUT_PARAM) buf_printf(out, "(*v%u)", (unsigned)p->slot);
        else if (p->slot) buf_printf(out, "v%u", (unsigned)p->slot);
        else buf_printf(out, "self->f_%s", sym(e, decl(e, p->self_field)->name));
        return;
    }
    const IrProj *pj = &p->proj[n - 1];
    if (pj->kind == PJ_FIELD) {
        place_n(e, p, n - 1, out);
        buf_printf(out, ".f_%s", sym(e, decl(e, pj->field)->name));
        return;
    }
    if (pj->unchecked && !e->ir->bce_verify) { /* 범위 안이 증명됨: 검사 없이 */
        buf_puts(out, "(((");
        ctype(e, pj->type, out);
        buf_puts(out, " *)(");
        place_n(e, p, n - 1, out);
        buf_puts(out, ").ptr)[(int64_t)(");
        val(e, pj->index, out);
        buf_puts(out, ")])");
        return;
    }
    buf_puts(out, "(*(");
    ctype(e, pj->type, out);
    buf_puts(out, pj->unchecked ? " *)bbn_index_proved(&(" : " *)bbn_index(&(");
    place_n(e, p, n - 1, out);
    buf_puts(out, "), (int64_t)(");
    val(e, pj->index, out);
    buf_puts(out, "), sizeof(");
    ctype(e, pj->type, out);
    buf_puts(out, "), ");
    where(e, pj->span, out);
    buf_puts(out, "))");
}

static void place(Emit *e, const IrPlace *p, Buf *out) {
    place_n(e, p, p->nproj, out);
}

static void val(Emit *e, const IrVal *v, Buf *out) {
    switch (v->kind) {
    case V_NONE: buf_puts(out, "0"); break;
    case V_PLACE: place(e, &v->place, out); break;
    case V_INT:
        buf_puts(out, "((");
        ctype(e, v->type, out);
        buf_puts(out, ")");
        if (is_signed(v->type)) {
            int64_t x = (int64_t)v->bits;
            if (x == INT64_MIN) buf_puts(out, "(-INT64_C(9223372036854775807) - 1)");
            else buf_printf(out, "INT64_C(%lld)", (long long)x);
        } else {
            buf_printf(out, "UINT64_C(%llu)", (unsigned long long)v->bits);
        }
        buf_puts(out, ")");
        break;
    case V_FLOAT: {
        char tmp[64];
        snprintf(tmp, sizeof tmp, "%.17g", v->f);
        buf_puts(out, tmp);
        if (!strpbrk(tmp, ".eEn")) buf_puts(out, ".0");
        break;
    }
    case V_BOOL: buf_puts(out, v->bits ? "true" : "false"); break;
    case V_STR: {
        size_t n = sym_len(e->in, v->str);
        if (n == 0) {
            buf_puts(out, "((bbn_str){0})");
            break;
        }
        buf_puts(out, "((bbn_str){(char *)");
        c_string(out, sym_str(e->in, v->str), n);
        buf_printf(out, ", %llu, -1})", (unsigned long long)n);
        break;
    }
    }
}

/* 자주 쓰는 꼴: 한 줄 버퍼에 값·자리를 적는다 */
static const char *vs(Emit *e, const IrVal *v, Buf *b) {
    b->len = 0;
    val(e, v, b);
    buf_putc(b, '\0');
    return b->data;
}

static const char *ps(Emit *e, const IrPlace *p, Buf *b) {
    b->len = 0;
    place(e, p, b);
    buf_putc(b, '\0');
    return b->data;
}

static const char *ts(Emit *e, TypeId t, Buf *b) {
    b->len = 0;
    ctype(e, t, b);
    buf_putc(b, '\0');
    return b->data;
}

/* ---------- 명령 ---------- */

static void block(Emit *e, const IrBlock *b);

static void emit_frees(Emit *e, const IrInst *in) {
    for (uint32_t i = 0; i < in->nfrees; i++) {
        SlotId s = in->frees[i];
        line(e, "bbn_free_%u(&v%u);", (unsigned)e->f->slots.items[s].type, (unsigned)s);
    }
}

static void null_moved(Emit *e, const IrInst *in) {
    Buf p = {0}, t = {0};
    for (uint32_t i = 0; i < in->nargs; i++) {
        const IrArg *a = &in->args[i];
        if (!a->move || a->val.kind != V_PLACE) continue;
        line(e, "%s = (%s){0};", ps(e, &a->val.place, &p), ts(e, a->val.type, &t));
    }
    buf_free(&p);
    buf_free(&t);
}

static void set_owned(Emit *e, const IrPlace *dst, const char *value) {
    Buf d = {0};
    ps(e, dst, &d);
    if (owned(e, dst->type)) line(e, "bbn_free_%u(&(%s));", (unsigned)dst->type, d.data);
    line(e, "%s = %s;", d.data, value);
    buf_free(&d);
}

static const char *op_text(int op) {
    return token_kind_text((TokenKind)op);
}

/* bbn_panic의 printf 형식 문자열 안에 넣을 연산자 ('%'는 두 번) */
static const char *panic_op(int op) {
    return op == TK_PERCENT ? "%%" : op_text(op);
}

static void emit_bin(Emit *e, const IrInst *in) {
    Buf a = {0}, b = {0}, d = {0}, w = {0};
    vs(e, &in->a, &a);
    vs(e, &in->b, &b);
    ps(e, &in->dst, &d);
    where(e, in->span, &w);
    buf_putc(&w, '\0');
    TypeId t = in->a.type;
    int op = in->binop;
    if (op == 0) {
        line(e, "%s = %s + %s;", d.data, a.data, b.data);
    } else if (is_int(t) && (op == TK_PLUS || op == TK_MINUS || op == TK_STAR)) {
        const char *fn = op == TK_PLUS ? "add" : op == TK_MINUS ? "sub" : "mul";
        line(e, "if (__builtin_%s_overflow(%s, %s, &(%s))) bbn_panic(%s, \"integer overflow in '%s'\");", fn, a.data,
             b.data, d.data, w.data, panic_op(op));
    } else if (is_int(t) && (op == TK_SLASH || op == TK_PERCENT)) {
        Buf ty = {0};
        ts(e, t, &ty);
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_a = %s, bbn_b = %s;", ty.data, a.data, b.data);
        line(e, "if (bbn_b == 0) bbn_panic(%s, \"division by zero\");", w.data);
        if (is_signed(t))
            line(e, "if (bbn_a == %s && bbn_b == -1) bbn_panic(%s, \"integer overflow in '%s'\");", int_min(t), w.data,
                 panic_op(op));
        line(e, "%s = (%s)(bbn_a %s bbn_b);", d.data, ty.data, op_text(op));
        e->depth--;
        line(e, "}");
        buf_free(&ty);
    } else if (op == TK_SHL || op == TK_SHR) {
        /* 밀기 횟수는 0 이상 폭 미만이어야 한다. 밀려난 비트는 버린다 */
        Buf ty = {0};
        ts(e, t, &ty);
        TypeId ct = in->b.type;
        unsigned bits = int_bits(t);
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_a = %s;", ty.data, a.data);
        if (is_signed(ct))
            line(e, "int64_t bbn_n = (int64_t)(%s);", b.data);
        else
            line(e, "uint64_t bbn_n = (uint64_t)(%s);", b.data);
        line(e, "if (%sbbn_n >= %u) bbn_panic(%s, \"shift count out of range for '%s' (must be 0 to %u)\");",
             is_signed(ct) ? "bbn_n < 0 || " : "", bits, w.data, op_text(op), bits - 1);
        if (op == TK_SHL)
            line(e, "%s = (%s)((uint64_t)bbn_a << bbn_n);", d.data, ty.data);
        else
            line(e, "%s = (%s)(bbn_a >> bbn_n);", d.data, ty.data);
        e->depth--;
        line(e, "}");
        buf_free(&ty);
    } else if (t == T_STR && (op == TK_EQEQ || op == TK_NOTEQ)) {
        line(e, "%s = %sbbn_str_eq(%s, %s);", d.data, op == TK_NOTEQ ? "!" : "", a.data, b.data);
    } else {
        line(e, "%s = (%s) %s (%s);", d.data, a.data, op_text(op), b.data);
    }
    buf_free(&a);
    buf_free(&b);
    buf_free(&d);
    buf_free(&w);
}

/* Print, PrintLn: 표준 출력 (버퍼). EPrint, EPrintLn: 표준 출력을 먼저 비우고 표준 오류로 (순서가 섞이지 않게) */
static void emit_print(Emit *e, const IrInst *in) {
    Buf a = {0};
    bool err = in->builtin == BI_EPRINT || in->builtin == BI_EPRINTLN;
    const char *f = err ? "fprint" : "print", *to = err ? "stderr, " : "";
    if (err) line(e, "fflush(stdout);");
    for (uint32_t i = 0; i < in->nargs; i++) {
        const IrVal *v = &in->args[i].val;
        vs(e, v, &a);
        TypeId t = v->type;
        if (is_int(t))
            line(e, is_signed(t) ? "bbn_%s_i(%s(int64_t)(%s));" : "bbn_%s_u(%s(uint64_t)(%s));", f, to, a.data);
        else if (t == T_FLOAT) line(e, "bbn_%s_f(%s%s);", f, to, a.data);
        else if (t == T_BOOL) line(e, "bbn_%s_b(%s%s);", f, to, a.data);
        else if (ti(e, t)->kind == TY_ENUM) {
            Buf nm = {0};
            enum_names_cname(e, ti(e, t)->decl, &nm);
            buf_putc(&nm, '\0');
            line(e, "bbn_%s_s(%s%s[%s]);", f, to, nm.data, a.data);
            buf_free(&nm);
        } else line(e, "bbn_%s_s(%s%s);", f, to, a.data);
    }
    if (in->builtin == BI_PRINTLN) line(e, "putchar('\\n');");
    if (in->builtin == BI_EPRINTLN) line(e, "fputc('\\n', stderr);");
    buf_free(&a);
}

static void call_branches(Emit *e, const IrInst *in, const char *call);

static void emit_convert(Emit *e, const IrInst *in) {
    Buf a = {0}, d = {0}, w = {0}, name = {0};
    vs(e, &in->args[0].val, &a);
    ps(e, &in->dst, &d);
    where(e, in->span, &w);
    buf_putc(&w, '\0');
    TypeId from = in->args[0].val.type, to = in->dst.type;
    type_string(e->tt, e->in, to, &name);
    buf_putc(&name, '\0');
    Buf ty = {0};
    ts(e, to, &ty);
    if (to == T_STR) { /* ToType(x, str) */
        if (from == T_FLOAT) line(e, "%s = bbn_to_str_f(%s);", d.data, a.data);
        else if (from == T_BOOL) line(e, "%s = bbn_to_str_b(%s);", d.data, a.data);
        else if (is_signed(from)) line(e, "%s = bbn_to_str_i((int64_t)(%s));", d.data, a.data);
        else line(e, "%s = bbn_to_str_u((uint64_t)(%s));", d.data, a.data);
    } else if (from == T_STR) { /* try ToType(s, 숫자 타입): 실패할 수 있는 호출 */
        Buf c = {0};
        if (to == T_FLOAT)
            buf_printf(&c, "bbn_str_parse_float(&(%s), &v%u, %s)", d.data, (unsigned)in->err, a.data);
        else
            buf_printf(&c, "bbn_str_parse_int(&(%s), (int)sizeof(%s), %s, %s, %s, &v%u, %s, \"%s\")", d.data, d.data,
                       is_signed(to) ? "true" : "false", is_signed(to) ? int_min(to) : "0", int_max(to),
                       (unsigned)in->err, a.data, name.data);
        buf_putc(&c, '\0');
        call_branches(e, in, c.data);
        buf_free(&c);
    } else if (to == T_FLOAT) {
        line(e, "%s = (double)(%s);", d.data, a.data);
    } else if (from == T_FLOAT) {
        const char *lo = is_signed(to) ? int_min(to) : "0";
        line(e, "%s = (%s)bbn_conv_f(%s, (double)%s, (double)%s + 1.0, \"%s\", %s);", d.data, ty.data, a.data, lo,
             int_max(to), name.data, w.data);
    } else if (is_signed(from) && is_signed(to)) {
        line(e, "%s = (%s)bbn_conv_s((int64_t)(%s), %s, %s, \"%s\", %s);", d.data, ty.data, a.data, int_min(to),
             int_max(to), name.data, w.data);
    } else if (is_signed(from)) {
        line(e, "%s = (%s)bbn_conv_su((int64_t)(%s), %s, \"%s\", %s);", d.data, ty.data, a.data, int_max(to),
             name.data, w.data);
    } else if (is_signed(to)) {
        line(e, "%s = (%s)bbn_conv_us((uint64_t)(%s), %s, \"%s\", %s);", d.data, ty.data, a.data, int_max(to),
             name.data, w.data);
    } else {
        line(e, "%s = (%s)bbn_conv_u((uint64_t)(%s), %s, \"%s\", %s);", d.data, ty.data, a.data, int_max(to),
             name.data, w.data);
    }
    buf_free(&a);
    buf_free(&d);
    buf_free(&w);
    buf_free(&name);
    buf_free(&ty);
}

static bool is_extern(Emit *e, DeclId d) {
    const Decl *dl = decl(e, d);
    return dl->kind == D_FUNC && (ast_node(e->ir->ast, dl->node)->flags & FF_EXTERN);
}

static void fn_name(Emit *e, DeclId d, Buf *out) {
    const Decl *dl = decl(e, d);
    if (is_extern(e, d)) {
        NodeId use = ast_node(e->ir->ast, dl->node)->c;
        const Node *un = ast_node(e->ir->ast, use);
        /* 모듈 이름은 마지막 경로 낱말 (name은 'as'로 바꾼 이름일 수 있다) */
        Sym mod = un->count ? ast_node(e->ir->ast, ast_child(e->ir->ast, un, un->count - 1))->name : un->name;
        buf_printf(out, "bbn_std_%s_%s", sym(e, mod), sym(e, dl->name));
    } else if (dl->kind == D_METHOD) {
        buf_puts(out, "bbn_m_");
        file_tag(e, dl->owner, out);
        buf_printf(out, "%s_%s", sym(e, decl(e, dl->owner)->name), sym(e, dl->name));
    } else {
        buf_puts(out, "bbn_f_");
        file_tag(e, d, out);
        buf_puts(out, sym(e, dl->name));
    }
}

/* 실패할 수 있는 호출의 뒤: 성공 갈래와 실패 갈래 */
static void call_branches(Emit *e, const IrInst *in, const char *call) {
    line(e, "if (%s) {", call);
    e->depth++;
    null_moved(e, in);
    if (in->body) block(e, in->body);
    e->depth--;
    line(e, "} else {");
    e->depth++;
    if (in->fail == FAIL_PROPAGATE) {
        line(e, "*bbn_err = v%u;", (unsigned)in->err);
        emit_frees(e, in);
        line(e, "return false;");
    } else {
        block(e, in->alt);
    }
    e->depth--;
    line(e, "}");
}

static void emit_call(Emit *e, const IrInst *in) {
    Buf c = {0}, a = {0}, r = {0}, w = {0};
    if (in->builtin == BI_PRINT || in->builtin == BI_PRINTLN || in->builtin == BI_EPRINT || in->builtin == BI_EPRINTLN) {
        emit_print(e, in);
        return;
    }
    if ((in->builtin >= BI_TOINT && in->builtin <= BI_TOFLOAT) || in->builtin == BI_TOSTR) {
        emit_convert(e, in);
        return;
    }
    if (in->builtin == BI_MIN || in->builtin == BI_MAX) {
        Buf b = {0};
        vs(e, &in->args[0].val, &a);
        vs(e, &in->args[1].val, &b);
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_x = %s, bbn_y = %s;", ts(e, in->dst.type, &w), a.data, b.data);
        line(e, "%s = bbn_x %s bbn_y ? bbn_x : bbn_y;", ps(e, &in->dst, &r), in->builtin == BI_MIN ? "<=" : ">=");
        e->depth--;
        line(e, "}");
        buf_free(&b);
        goto done;
    }
    if (in->builtin == BI_CLAMP) {
        Buf b = {0}, c2 = {0}, ty = {0};
        vs(e, &in->args[0].val, &a);
        vs(e, &in->args[1].val, &b);
        vs(e, &in->args[2].val, &c2);
        where(e, in->span, &w);
        buf_putc(&w, '\0');
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_x = %s, bbn_lo = %s, bbn_hi = %s;", ts(e, in->dst.type, &ty), a.data, b.data, c2.data);
        line(e, "if (bbn_lo > bbn_hi) bbn_panic(%s, \"'Clamp' minimum is greater than its maximum\");", w.data);
        line(e, "%s = bbn_x < bbn_lo ? bbn_lo : bbn_x > bbn_hi ? bbn_hi : bbn_x;", ps(e, &in->dst, &r));
        e->depth--;
        line(e, "}");
        buf_free(&b);
        buf_free(&c2);
        buf_free(&ty);
        goto done;
    }
    if (in->builtin == BI_ABS) {
        TypeId t = in->dst.type;
        vs(e, &in->args[0].val, &a);
        ps(e, &in->dst, &r);
        if (t == T_FLOAT) {
            line(e, "%s = __builtin_fabs(%s);", r.data, a.data);
        } else {
            Buf ty = {0}, wh = {0};
            where(e, in->span, &wh);
            buf_putc(&wh, '\0');
            line(e, "{");
            e->depth++;
            line(e, "%s bbn_x = %s;", ts(e, t, &ty), a.data);
            line(e, "if (bbn_x == %s) bbn_panic(%s, \"integer overflow in 'Abs'\");", int_min(t), wh.data);
            line(e, "%s = (%s)(bbn_x < 0 ? -bbn_x : bbn_x);", r.data, ty.data);
            e->depth--;
            line(e, "}");
            buf_free(&ty);
            buf_free(&wh);
        }
        goto done;
    }
    if (in->method) { /* 내장 메서드 */
        const char *m = sym(e, in->method);
        ps(e, &in->recv, &r);
        if (strcmp(m, "Len") == 0 || strcmp(m, "ByteLen") == 0) {
            line(e, "%s = (%s).len;", ps(e, &in->dst, &a), r.data);
        } else if (strcmp(m, "ByteAt") == 0) {
            where(e, in->span, &w);
            buf_putc(&w, '\0');
            Buf d = {0};
            line(e, "%s = bbn_byte_at(&(%s), (int64_t)(%s), %s);", ps(e, &in->dst, &d), r.data,
                 vs(e, &in->args[0].val, &a), w.data);
            buf_free(&d);
        } else if (strcmp(m, "Sort") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            const char *cmp = et == T_STR ? "str" : et == T_FLOAT ? "f" : is_signed(et) ? "s" : "u";
            line(e, "if ((%s).len > 1) bbn_sort_%s%u((%s).ptr, (%s).len);", r.data, cmp,
                 et == T_STR || et == T_FLOAT ? 0u : int_bits(et), r.data, r.data);
        } else if (strcmp(m, "Pop") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            Buf ty = {0}, d = {0};
            where(e, in->span, &w);
            buf_putc(&w, '\0');
            line(e, "if ((%s).len == 0) bbn_panic(%s, \"'Pop' on an empty array\");", r.data, w.data);
            line(e, "(%s).len--;", r.data);
            if (in->has_dst)
                line(e, "%s = ((%s *)(%s).ptr)[(%s).len];", ps(e, &in->dst, &d), ts(e, et, &ty), r.data, r.data);
            else if (owned(e, et))
                line(e, "bbn_free_%u(&((%s *)(%s).ptr)[(%s).len]);", (unsigned)et, ts(e, et, &ty), r.data, r.data);
            buf_free(&ty);
            buf_free(&d);
        } else if (strcmp(m, "RemoveAt") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            Buf ty = {0};
            ts(e, et, &ty);
            where(e, in->span, &w);
            buf_putc(&w, '\0');
            line(e, "{");
            e->depth++;
            line(e, "int64_t bbn_i = %s;", vs(e, &in->args[0].val, &a));
            line(e, "if (bbn_i < 0 || bbn_i >= (%s).len) bbn_panic(%s, \"index %%lld out of range for length %%lld\", "
                    "(long long)bbn_i, (long long)(%s).len);",
                 r.data, w.data, r.data);
            line(e, "%s *bbn_p = (%s *)(%s).ptr;", ty.data, ty.data, r.data);
            if (owned(e, et)) line(e, "bbn_free_%u(&bbn_p[bbn_i]);", (unsigned)et);
            line(e, "memmove(&bbn_p[bbn_i], &bbn_p[bbn_i + 1], (size_t)((%s).len - bbn_i - 1) * sizeof *bbn_p);", r.data);
            line(e, "(%s).len--;", r.data);
            e->depth--;
            line(e, "}");
            buf_free(&ty);
        } else if (strcmp(m, "Insert") == 0) {
            TypeId et = in->args[1].val.type;
            Buf ty = {0}, b = {0};
            where(e, in->span, &w);
            buf_putc(&w, '\0');
            line(e, "{");
            e->depth++;
            line(e, "%s bbn_v = %s;", ts(e, et, &ty), vs(e, &in->args[1].val, &b));
            line(e, "bbn_arr_insert(&(%s), (int64_t)(%s), &bbn_v, sizeof bbn_v, %s);", r.data, vs(e, &in->args[0].val, &a),
                 w.data);
            e->depth--;
            line(e, "}");
            null_moved(e, in);
            buf_free(&ty);
            buf_free(&b);
        } else if (strcmp(m, "Clear") == 0 || strcmp(m, "Resize") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            bool own = owned(e, et), resize = strcmp(m, "Resize") == 0;
            Buf ty = {0};
            ts(e, et, &ty);
            line(e, "{");
            e->depth++;
            if (resize) { /* v는 먼저 복사해 둔다: v가 이 배열의 원소여도 해제·재할당에 안전하다 */
                Buf b = {0};
                where(e, in->span, &w);
                buf_putc(&w, '\0');
                line(e, "int64_t bbn_n = %s;", vs(e, &in->args[0].val, &a));
                line(e, "if (bbn_n < 0) bbn_panic(%s, \"'Resize' to a negative length %%lld\", (long long)bbn_n);", w.data);
                vs(e, &in->args[1].val, &b);
                if (own) line(e, "%s bbn_v = bbn_copy_%u(&(%s));", ty.data, (unsigned)et, b.data);
                else line(e, "%s bbn_v = %s;", ty.data, b.data);
                buf_free(&b);
            } else {
                line(e, "int64_t bbn_n = 0;");
            }
            if (own || resize) line(e, "%s *bbn_p = (%s *)(%s).ptr;", ty.data, ty.data, r.data);
            if (own)
                line(e, "for (int64_t bbn_i = bbn_n; bbn_i < (%s).len; bbn_i++) bbn_free_%u(&bbn_p[bbn_i]);", r.data,
                     (unsigned)et);
            line(e, "if (bbn_n < (%s).len) (%s).len = bbn_n;", r.data, r.data);
            if (resize) {
                line(e, "bbn_arr_reserve(&(%s), bbn_n, sizeof *bbn_p);", r.data);
                line(e, "bbn_p = (%s *)(%s).ptr;", ty.data, r.data);
                if (own) {
                    line(e, "if ((%s).len == bbn_n) bbn_free_%u(&bbn_v);", r.data, (unsigned)et);
                    line(e, "for (int64_t bbn_i = (%s).len; bbn_i < bbn_n; bbn_i++)", r.data);
                    line(e, "    bbn_p[bbn_i] = bbn_i == bbn_n - 1 ? bbn_v : bbn_copy_%u(&bbn_v);", (unsigned)et);
                } else {
                    line(e, "for (int64_t bbn_i = (%s).len; bbn_i < bbn_n; bbn_i++) bbn_p[bbn_i] = bbn_v;", r.data);
                }
                line(e, "(%s).len = bbn_n;", r.data);
            }
            e->depth--;
            line(e, "}");
            buf_free(&ty);
        } else if (strcmp(m, "Reverse") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            Buf ty = {0};
            ts(e, et, &ty);
            line(e, "{");
            e->depth++;
            line(e, "%s *bbn_p = (%s *)(%s).ptr;", ty.data, ty.data, r.data);
            line(e, "for (int64_t bbn_i = 0, bbn_j = (%s).len - 1; bbn_i < bbn_j; bbn_i++, bbn_j--) {", r.data);
            line(e, "    %s bbn_t = bbn_p[bbn_i];", ty.data);
            line(e, "    bbn_p[bbn_i] = bbn_p[bbn_j];");
            line(e, "    bbn_p[bbn_j] = bbn_t;");
            line(e, "}");
            e->depth--;
            line(e, "}");
            buf_free(&ty);
        } else if (strcmp(m, "Contains") == 0 || strcmp(m, "IndexOf") == 0) {
            TypeId et = ti(e, in->recv.type)->elem;
            Buf ty = {0}, d = {0};
            ts(e, et, &ty);
            bool idx = strcmp(m, "IndexOf") == 0;
            line(e, "{");
            e->depth++;
            line(e, "const %s *bbn_p = (const %s *)(%s).ptr;", ty.data, ty.data, r.data);
            line(e, "%s bbn_v = %s;", ty.data, vs(e, &in->args[0].val, &a));
            line(e, "int64_t bbn_i = 0;");
            line(e, "while (bbn_i < (%s).len && !(%s)) bbn_i++;", r.data,
                 et == T_STR ? "bbn_str_eq(bbn_p[bbn_i], bbn_v)" : "bbn_p[bbn_i] == bbn_v");
            if (idx) {
                where(e, in->span, &w);
                buf_putc(&w, '\0');
                line(e, "if (bbn_i == (%s).len) bbn_panic(%s, \"'IndexOf' did not find the value; check with 'Contains' first\");",
                     r.data, w.data);
                if (in->has_dst) line(e, "%s = bbn_i;", ps(e, &in->dst, &d));
            } else if (in->has_dst) {
                line(e, "%s = bbn_i < (%s).len;", ps(e, &in->dst, &d), r.data);
            }
            e->depth--;
            line(e, "}");
            buf_free(&ty);
            buf_free(&d);
        } else if (strcmp(m, "AppendByte") == 0) {
            line(e, "bbn_str_append_byte(&(%s), (uint8_t)(%s));", r.data, vs(e, &in->args[0].val, &a));
        } else if (strcmp(m, "Append") == 0) {
            TypeId at = in->args[0].val.type;
            if (type_is_integer(at))
                line(e, "bbn_str_append_%c(&(%s), (%s)(%s));", type_is_unsigned(at) ? 'u' : 'i', r.data,
                     type_is_unsigned(at) ? "uint64_t" : "int64_t", vs(e, &in->args[0].val, &a));
            else
                line(e, "bbn_str_append(&(%s), %s);", r.data, vs(e, &in->args[0].val, &a));
        } else if (strcmp(m, "Push") == 0) {
            TypeId et = in->args[0].val.type;
            Buf ty = {0};
            line(e, "{");
            e->depth++;
            line(e, "%s bbn_v = %s;", ts(e, et, &ty), vs(e, &in->args[0].val, &a));
            line(e, "bbn_arr_push(&(%s), &bbn_v, sizeof bbn_v);", r.data);
            e->depth--;
            line(e, "}");
            null_moved(e, in);
            buf_free(&ty);
        }
        goto done;
    }
    /* 사용자 함수·메서드 */
    const Decl *cd = decl(e, in->callee);
    bool fails = ti(e, typed_decl(e->ir->typed, in->callee))->kind == TY_FAIL_UNION;
    fn_name(e, in->callee, &c);
    buf_putc(&c, '(');
    bool first = true;
    if (is_extern(e, in->callee)) { /* std 함수: 첫 인자는 호출 위치 */
        where(e, in->span, &w);
        buf_putc(&w, '\0');
        buf_puts(&c, w.data);
        first = false;
    }
    if (cd->kind == D_METHOD) {
        if (in->recv_self) buf_puts(&c, "self");
        else buf_printf(&c, "&(%s)", ps(e, &in->recv, &r));
        first = false;
    }
    if (fails) {
        if (in->has_dst) {
            buf_printf(&c, "%s&(%s)", first ? "" : ", ", ps(e, &in->dst, &r));
            first = false;
        }
        buf_printf(&c, "%s&v%u", first ? "" : ", ", (unsigned)in->err);
        first = false;
    }
    for (uint32_t i = 0; i < in->nargs; i++) {
        if (in->args[i].ref) buf_printf(&c, "%s&(%s)", first ? "" : ", ", vs(e, &in->args[i].val, &a)); /* mut */
        else buf_printf(&c, "%s%s", first ? "" : ", ", vs(e, &in->args[i].val, &a));
        first = false;
    }
    buf_putc(&c, ')');
    buf_putc(&c, '\0');
    if (fails) {
        call_branches(e, in, c.data);
    } else {
        if (in->has_dst) line(e, "%s = %s;", ps(e, &in->dst, &r), c.data);
        else line(e, "%s;", c.data);
        null_moved(e, in);
    }
done:
    buf_free(&c);
    buf_free(&a);
    buf_free(&r);
    buf_free(&w);
}

static void emit_aggregate(Emit *e, const IrInst *in) {
    Buf d = {0}, a = {0}, ty = {0};
    ps(e, &in->dst, &d);
    if (in->op == IR_STRUCT) {
        DeclId st = ti(e, in->dst.type)->decl;
        Buf v = {0};
        buf_printf(&v, "(%s){", ts(e, in->dst.type, &ty));
        uint32_t n;
        const DeclId *m = resolved_members(e->ir->res, st, &n);
        uint32_t k = 0;
        bool any = false;
        for (uint32_t i = 0; i < n; i++) {
            if (decl(e, m[i])->kind != D_FIELD) continue;
            buf_printf(&v, "%s.f_%s = %s", any ? ", " : "", sym(e, decl(e, m[i])->name), vs(e, &in->args[k].val, &a));
            any = true;
            k++;
        }
        if (drop_method(e, st)) {
            buf_printf(&v, "%s.bbn_live = true", any ? ", " : "");
            any = true;
        }
        if (!any) buf_puts(&v, "0");
        buf_putc(&v, '}');
        buf_putc(&v, '\0');
        line(e, "%s = %s;", d.data, v.data);
        buf_free(&v);
    } else {
        TypeId et = ti(e, in->dst.type)->elem;
        line(e, "{");
        e->depth++;
        line(e, "bbn_arr bbn_a = {0};");
        if (in->nargs) line(e, "%s bbn_e;", ts(e, et, &ty));
        for (uint32_t i = 0; i < in->nargs; i++) {
            line(e, "bbn_e = %s;", vs(e, &in->args[i].val, &a));
            line(e, "bbn_arr_push(&bbn_a, &bbn_e, sizeof bbn_e);");
        }
        line(e, "%s = bbn_a;", d.data);
        e->depth--;
        line(e, "}");
    }
    null_moved(e, in);
    buf_free(&d);
    buf_free(&a);
    buf_free(&ty);
}

static void inst(Emit *e, const IrInst *in) {
    Buf a = {0}, d = {0}, t = {0}, w = {0};
    switch (in->op) {
    case IR_SET: set_owned(e, &in->dst, vs(e, &in->a, &a)); break;
    case IR_COPY:
        if (!owned(e, in->dst.type)) {
            line(e, "%s = %s;", ps(e, &in->dst, &d), vs(e, &in->a, &a));
            break;
        }
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_c = bbn_copy_%u(&(%s));", ts(e, in->dst.type, &t), (unsigned)in->dst.type, vs(e, &in->a, &a));
        line(e, "bbn_free_%u(&(%s));", (unsigned)in->dst.type, ps(e, &in->dst, &d));
        line(e, "%s = bbn_c;", d.data);
        e->depth--;
        line(e, "}");
        break;
    case IR_MOVE:
        line(e, "{");
        e->depth++;
        line(e, "%s bbn_m = %s;", ts(e, in->dst.type, &t), vs(e, &in->a, &a));
        line(e, "%s = (%s){0};", a.data, t.data);
        if (owned(e, in->dst.type)) line(e, "bbn_free_%u(&(%s));", (unsigned)in->dst.type, ps(e, &in->dst, &d));
        else ps(e, &in->dst, &d);
        line(e, "%s = bbn_m;", d.data);
        e->depth--;
        line(e, "}");
        break;
    case IR_BIN: emit_bin(e, in); break;
    case IR_NEG:
        ps(e, &in->dst, &d);
        vs(e, &in->a, &a);
        if (is_int(in->a.type)) {
            where(e, in->span, &w);
            buf_putc(&w, '\0');
            line(e, "if (__builtin_sub_overflow((%s)0, %s, &(%s))) bbn_panic(%s, \"integer overflow in '-'\");",
                 ts(e, in->a.type, &t), a.data, d.data, w.data);
        } else {
            line(e, "%s = -(%s);", d.data, a.data);
        }
        break;
    case IR_NOT:
        if (is_int(in->a.type))
            line(e, "%s = (%s)~(%s);", ps(e, &in->dst, &d), ts(e, in->a.type, &t), vs(e, &in->a, &a));
        else
            line(e, "%s = !(%s);", ps(e, &in->dst, &d), vs(e, &in->a, &a));
        break;
    case IR_CALL: emit_call(e, in); break;
    case IR_STRUCT:
    case IR_ARRAY: emit_aggregate(e, in); break;
    case IR_FREE:
        if (owned(e, in->dst.type)) line(e, "bbn_free_%u(&(%s));", (unsigned)in->dst.type, ps(e, &in->dst, &d));
        break;
    case IR_IF:
        line(e, "if (%s) {", vs(e, &in->a, &a));
        e->depth++;
        block(e, in->body);
        e->depth--;
        if (in->alt && in->alt->len) {
            line(e, "} else {");
            e->depth++;
            block(e, in->alt);
            e->depth--;
        }
        line(e, "}");
        break;
    case IR_LOOP: {
        int label = e->next_label++;
        EmitLoop lp = {label, 0, false};
        vec_push(&e->loops, lp);
        line(e, "for (;;) {");
        e->depth++;
        block(e, in->body);
        line(e, "bbn_next_%d: __attribute__((unused));", label);
        block(e, in->alt);
        e->depth--;
        line(e, "}");
        if (e->loops.items[e->loops.len - 1].end_used) line(e, "bbn_end_%d:;", label);
        e->loops.len--;
        break;
    }
    case IR_SWITCH: {
        EmitLoop *lp = e->loops.len ? &e->loops.items[e->loops.len - 1] : NULL;
        if (lp) lp->switches++;
        line(e, "switch (%s) {", vs(e, &in->a, &a));
        for (uint32_t i = 0; i < in->ncases; i++) {
            const IrCase *c = &in->cases[i];
            Buf labels = {0};
            for (uint32_t j = 0; j < c->nvals; j++) {
                int64_t sv = (int64_t)c->vals[j];
                if (!in->cases_signed)
                    buf_printf(&labels, "%scase %lluu:", j ? " " : "", (unsigned long long)c->vals[j]);
                else if (sv == INT64_MIN) /* -9223372036854775808은 C 리터럴로 쓸 수 없다 */
                    buf_printf(&labels, "%scase (-INT64_C(9223372036854775807) - 1):", j ? " " : "");
                else
                    buf_printf(&labels, "%scase INT64_C(%lld):", j ? " " : "", (long long)sv);
            }
            if (c->is_default) buf_printf(&labels, "%sdefault:", c->nvals ? " " : "");
            buf_putc(&labels, '\0');
            line(e, "%s {", labels.data);
            buf_free(&labels);
            e->depth++;
            block(e, c->body);
            line(e, "break;");
            e->depth--;
            line(e, "}");
        }
        line(e, "}");
        if (lp) e->loops.items[e->loops.len - 1].switches--;
        break;
    }
    case IR_BREAK: {
        emit_frees(e, in);
        EmitLoop *lp = &e->loops.items[e->loops.len - 1];
        if (lp->switches) {
            lp->end_used = true;
            line(e, "goto bbn_end_%d;", lp->label);
        } else {
            line(e, "break;");
        }
        break;
    }
    case IR_CONTINUE:
        emit_frees(e, in);
        line(e, "goto bbn_next_%d;", e->loops.items[e->loops.len - 1].label);
        break;
    case IR_RETURN:
        emit_frees(e, in);
        if (e->f->fails) {
            if (in->a.kind != V_NONE) line(e, "*bbn_out = %s;", vs(e, &in->a, &a));
            line(e, "return true;");
        } else if (in->a.kind != V_NONE) {
            line(e, "return %s;", vs(e, &in->a, &a));
        } else {
            line(e, "return;");
        }
        break;
    case IR_FAIL:
        line(e, "{");
        e->depth++;
        line(e, "bbn_str bbn_msg = %s;", vs(e, &in->a, &a));
        line(e, "*bbn_err = bbn_str_copy(&bbn_msg);");
        e->depth--;
        line(e, "}");
        emit_frees(e, in);
        line(e, "return false;");
        break;
    }
    buf_free(&a);
    buf_free(&d);
    buf_free(&t);
    buf_free(&w);
}

static void block(Emit *e, const IrBlock *b) {
    if (!b) return;
    for (size_t i = 0; i < b->len; i++) inst(e, &b->items[i]);
}

/* ---------- 선언 ---------- */

static void signature(Emit *e, const IrFunc *f) {
    put(e, "static __attribute__((unused)) ");
    if (f->fails) put(e, "bool");
    else put_type(e, f->ret);
    put(e, " ");
    fn_name(e, f->decl, e->out);
    put(e, "(");
    bool first = true;
    if (f->is_method) {
        struct_cname(e, f->owner, e->out);
        put(e, " *self");
        first = false;
    }
    if (f->fails) {
        if (f->ret != T_VOID) {
            if (!first) put(e, ", ");
            put_type(e, f->ret);
            put(e, " *bbn_out");
            first = false;
        }
        if (!first) put(e, ", ");
        put(e, "bbn_str *bbn_err");
        first = false;
    }
    for (uint32_t i = 1; i <= f->nparams; i++) {
        if (!first) put(e, ", ");
        put_type(e, f->slots.items[i].type);
        buf_printf(e->out, f->slots.items[i].kind == SK_MUT_PARAM ? " *v%u" : " v%u", (unsigned)i);
        first = false;
    }
    if (first) put(e, "void");
    put(e, ")");
}

static void function(Emit *e, const IrFunc *f) {
    e->f = f;
    signature(e, f);
    put(e, " {\n");
    e->depth = 1;
    Buf t = {0};
    for (uint32_t s = f->nparams + 1; s < f->slots.len; s++)
        line(e, "%s v%u = {0};", ts(e, f->slots.items[s].type, &t), (unsigned)s);
    for (uint32_t s = 1; s < f->slots.len; s++) line(e, "(void)v%u;", (unsigned)s);
    if (f->is_method) line(e, "(void)self;"); /* 필드를 쓰지 않는 메서드 (-Wunused-parameter) */
    if (f->fails && f->ret != T_VOID) line(e, "(void)bbn_out;");
    buf_free(&t);
    block(e, &f->body);
    if (f->fails) line(e, f->ret == T_VOID ? "return true;" : "__builtin_unreachable();");
    else if (f->ret != T_VOID) line(e, "__builtin_unreachable();");
    e->depth = 0;
    put(e, "}\n\n");
}

/* 구조체 정의: 값으로 품은 구조체를 먼저 */
static void struct_def(Emit *e, TypeId t, uint8_t *done) {
    if (done[t]) return;
    done[t] = 1;
    DeclId st = ti(e, t)->decl;
    uint32_t n;
    const DeclId *m = resolved_members(e->ir->res, st, &n);
    for (uint32_t i = 0; i < n; i++) {
        if (decl(e, m[i])->kind != D_FIELD) continue;
        TypeId ft = typed_decl(e->ir->typed, m[i]);
        if (ti(e, ft)->kind == TY_STRUCT) struct_def(e, ft, done);
    }
    put(e, "struct ");
    struct_cname(e, st, e->out);
    put(e, " {\n");
    bool any = false;
    for (uint32_t i = 0; i < n; i++) {
        if (decl(e, m[i])->kind != D_FIELD) continue;
        put(e, "    ");
        put_type(e, typed_decl(e->ir->typed, m[i]));
        buf_printf(e->out, " f_%s;\n", sym(e, decl(e, m[i])->name));
        any = true;
    }
    if (drop_method(e, st)) {
        put(e, "    bool bbn_live;\n");
        any = true;
    }
    if (!any) put(e, "    char bbn_empty;\n");
    put(e, "};\n\n");
}

/* 소유 타입의 해제·복사 함수 */
static void owned_funcs(Emit *e, TypeId t, bool proto) {
    Buf ty = {0};
    ts(e, t, &ty);
    const TypeInfo *i = ti(e, t);
    if (proto) {
        buf_printf(e->out, "static __attribute__((unused)) void bbn_free_%u(%s *p);\n", (unsigned)t, ty.data);
        buf_printf(e->out, "static __attribute__((unused)) %s bbn_copy_%u(const %s *p);\n", ty.data, (unsigned)t,
                   ty.data);
        buf_free(&ty);
        return;
    }
    buf_printf(e->out, "static void bbn_free_%u(%s *p) {\n", (unsigned)t, ty.data);
    if (t == T_STR) {
        put(e, "    bbn_str_free(p);\n");
    } else if (i->kind == TY_ARRAY) {
        if (owned(e, i->elem))
            buf_printf(e->out, "    for (int64_t i = 0; i < p->len; i++) bbn_free_%u(&((%s *)p->ptr)[i]);\n",
                       (unsigned)i->elem, ts(e, i->elem, &ty));
        put(e, "    bbn_arr_free_raw(p);\n");
    } else {
        DeclId st = i->decl;
        DeclId drop = drop_method(e, st);
        if (drop) {
            put(e, "    if (!p->bbn_live) return;\n    p->bbn_live = false;\n    ");
            fn_name(e, drop, e->out);
            put(e, "(p);\n");
        }
        uint32_t n;
        const DeclId *m = resolved_members(e->ir->res, st, &n);
        for (uint32_t k = n; k-- > 0;) {
            if (decl(e, m[k])->kind != D_FIELD) continue;
            TypeId ft = typed_decl(e->ir->typed, m[k]);
            if (owned(e, ft))
                buf_printf(e->out, "    bbn_free_%u(&p->f_%s);\n", (unsigned)ft, sym(e, decl(e, m[k])->name));
        }
    }
    put(e, "}\n\n");
    ts(e, t, &ty);
    buf_printf(e->out, "static %s bbn_copy_%u(const %s *p) {\n", ty.data, (unsigned)t, ty.data);
    if (t == T_STR) {
        put(e, "    return bbn_str_copy(p);\n");
    } else if (i->kind == TY_ARRAY) {
        Buf et = {0};
        ts(e, i->elem, &et);
        if (owned(e, i->elem)) {
            buf_printf(e->out,
                       "    if (p->len == 0) return (bbn_arr){0};\n"
                       "    bbn_arr r = {bbn_alloc((size_t)p->len * sizeof(%s)), p->len, p->len};\n"
                       "    for (int64_t i = 0; i < p->len; i++) ((%s *)r.ptr)[i] = bbn_copy_%u(&((const %s *)p->ptr)[i]);\n"
                       "    return r;\n",
                       et.data, et.data, (unsigned)i->elem, et.data);
        } else {
            buf_printf(e->out, "    return bbn_arr_clone_raw(p, sizeof(%s));\n", et.data);
        }
        buf_free(&et);
    } else {
        buf_printf(e->out, "    %s r = *p;\n", ty.data);
        uint32_t n;
        const DeclId *m = resolved_members(e->ir->res, i->decl, &n);
        for (uint32_t k = 0; k < n; k++) {
            if (decl(e, m[k])->kind != D_FIELD) continue;
            TypeId ft = typed_decl(e->ir->typed, m[k]);
            const char *fname = sym(e, decl(e, m[k])->name);
            if (owned(e, ft)) buf_printf(e->out, "    r.f_%s = bbn_copy_%u(&p->f_%s);\n", fname, (unsigned)ft, fname);
        }
        put(e, "    return r;\n");
    }
    put(e, "}\n\n");
    buf_free(&ty);
}

void emit_c(const Ir *ir, Buf *out) {
    Emit e = {0};
    e.ir = ir;
    e.tt = ir->typed->table;
    e.in = ir->in;
    e.out = out;
    buf_puts(out, (const char *)BBN_RT);
    /* use한 std 모듈의 C만 (모듈마다 한 번, 표 순서) */
    const Ast *ast = ir->ast;
    const Node *file = ast_node(ast, ast->root);
    for (int m = 0; m < std_module_count(); m++) {
        for (uint32_t i = 0; i < file->count; i++) {
            if (std_use_module(ast, ir->in, ast_child(ast, file, i)) == m) {
                buf_printf(out, "\n/* ---------- std::%s ---------- */\n", std_module_name(m));
                buf_puts(out, std_module_source(m));
                break;
            }
        }
    }
    buf_puts(out, "\n/* ---------- 프로그램 ---------- */\n\n");

    uint32_t nt = type_count(e.tt);
    for (TypeId t = 0; t < nt; t++)
        if (ti(&e, t)->kind == TY_STRUCT)
        {
            buf_puts(out, "typedef struct ");
            struct_cname(&e, ti(&e, t)->decl, out);
            buf_putc(out, ' ');
            struct_cname(&e, ti(&e, t)->decl, out);
            buf_puts(out, ";\n");
        }
    buf_putc(out, '\n');
    for (TypeId t = 0; t < nt; t++) { /* enum 값 이름 (출력용) */
        if (ti(&e, t)->kind != TY_ENUM) continue;
        uint32_t nv;
        const DeclId *vals = resolved_members(ir->res, ti(&e, t)->decl, &nv);
        buf_puts(out, "static const bbn_str ");
        enum_names_cname(&e, ti(&e, t)->decl, out);
        buf_puts(out, "[] __attribute__((unused)) = {");
        for (uint32_t k = 0; k < nv; k++) {
            Sym v = resolved_get(ir->res, vals[k])->name;
            buf_puts(out, k ? ", {(char *)" : "{(char *)");
            c_string(out, sym_str(e.in, v), sym_len(e.in, v));
            buf_printf(out, ", %llu, -1}", (unsigned long long)sym_len(e.in, v));
        }
        buf_puts(out, "};\n");
    }
    uint8_t *done = bbn_calloc(nt ? nt : 1, 1);
    for (TypeId t = 0; t < nt; t++)
        if (ti(&e, t)->kind == TY_STRUCT) struct_def(&e, t, done);
    free(done);

    for (TypeId t = 0; t < nt; t++)
        if (owned(&e, t) && ti(&e, t)->kind != TY_FAIL_UNION && t != T_FAIL) owned_funcs(&e, t, true);
    for (size_t i = 0; i < ir->funcs.len; i++) {
        signature(&e, &ir->funcs.items[i]);
        buf_puts(out, ";\n");
    }
    buf_putc(out, '\n');
    for (TypeId t = 0; t < nt; t++)
        if (owned(&e, t) && ti(&e, t)->kind != TY_FAIL_UNION && t != T_FAIL) owned_funcs(&e, t, false);
    for (size_t i = 0; i < ir->funcs.len; i++) function(&e, &ir->funcs.items[i]);

    /* 진입점 */
    const IrFunc *main_f = NULL;
    for (size_t i = 0; i < ir->funcs.len; i++)
        if (ir->funcs.items[i].node == ir->res->main_func) main_f = &ir->funcs.items[i];
    buf_puts(out, "int main(int argc, char **argv) {\n    bbn_rt_console_init();\n    bbn_rt_argc = argc;\n    bbn_rt_argv = argv;\n");
    /* int Main(): 돌려준 값이 종료 코드. 모든 OS에서 같게 0~255만 받는다 */
    bool code = false;
    if (main_f) {
        code = main_f->ret == T_INT;
    }
    Buf mw = {0};
    if (code) {
        where(&e, ast_node(ir->ast, main_f->node)->span, &mw);
        buf_putc(&mw, '\0');
        buf_puts(out, "    int64_t bbn_code = 0;\n");
    }
    const char *code_arg = code ? "&bbn_code, " : "";
    if (main_f && main_f->fails) {
        buf_printf(out, "    bbn_str bbn_err = {0};\n"
                        "    if (!bbn_f_Main(%s&bbn_err)) {\n", code_arg);
        buf_puts(out, "        fflush(stdout);\n"
                      "        fputs(\"error: \", stderr);\n"
                      "        if (bbn_err.len) fwrite(bbn_err.ptr, 1, (size_t)bbn_err.len, stderr);\n"
                      "        fputc('\\n', stderr);\n"
                      "        bbn_str_free(&bbn_err);\n"
                      "        return 1;\n"
                      "    }\n");
    } else if (code) {
        buf_puts(out, "    bbn_code = bbn_f_Main();\n");
    } else {
        buf_puts(out, "    bbn_f_Main();\n");
    }
    if (code) {
        buf_printf(out,
                   "    fflush(stdout);\n"
                   "    if (bbn_code < 0 || bbn_code > 255)\n"
                   "        bbn_panic(%s, \"exit code %%lld out of range (0 to 255)\", (long long)bbn_code);\n"
                   "    return (int)bbn_code;\n}\n",
                   mw.data);
    } else {
        buf_puts(out, "    return 0;\n}\n");
    }
    buf_free(&mw);
    vec_free(&e.loops);
}
