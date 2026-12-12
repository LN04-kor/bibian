/* IR 덤프: 사람이 읽고 골든 테스트로 비교한다. 한 줄에 명령 하나, 하위 블록은 들여쓴다. */
#include "lower/lower.h"

#include <string.h>

static const char *slot_name(const Ir *ir, const IrFunc *f, SlotId s, char *tmp) {
    const IrSlot *sl = &f->slots.items[s];
    if (sl->name) return sym_str(ir->in, sl->name);
    snprintf(tmp, 16, "t%u", (unsigned)s);
    return tmp;
}

static void val_string(const Ir *ir, const IrFunc *f, const IrVal *v, Buf *out);

void ir_place_string(const Ir *ir, const IrFunc *f, const IrPlace *p, Buf *out) {
    char tmp[16];
    if (p->slot) buf_puts(out, slot_name(ir, f, p->slot, tmp));
    else buf_printf(out, "self.%s", sym_str(ir->in, resolved_get(ir->res, p->self_field)->name));
    for (uint32_t i = 0; i < p->nproj; i++) {
        const IrProj *pj = &p->proj[i];
        if (pj->kind == PJ_FIELD) {
            buf_printf(out, ".%s", sym_str(ir->in, resolved_get(ir->res, pj->field)->name));
        } else {
            buf_putc(out, '[');
            val_string(ir, f, pj->index, out);
            buf_putc(out, ']');
        }
    }
}

static bool is_signed(TypeId t) {
    return t == T_INT || t == T_I8 || t == T_I16 || t == T_I32;
}

static void val_string(const Ir *ir, const IrFunc *f, const IrVal *v, Buf *out) {
    switch (v->kind) {
    case V_NONE: buf_puts(out, "-"); break;
    case V_PLACE: ir_place_string(ir, f, &v->place, out); break;
    case V_INT:
        if (is_signed(v->type)) buf_printf(out, "%lld", (long long)(int64_t)v->bits);
        else buf_printf(out, "%llu", (unsigned long long)v->bits);
        break;
    case V_FLOAT: buf_printf(out, "%g", v->f); break;
    case V_BOOL: buf_puts(out, v->bits ? "true" : "false"); break;
    case V_STR: {
        const char *s = sym_str(ir->in, v->str);
        size_t n = sym_len(ir->in, v->str);
        buf_putc(out, '"');
        for (size_t i = 0; i < n; i++) {
            unsigned char c = (unsigned char)s[i];
            if (c == '"' || c == '\\') buf_printf(out, "\\%c", c);
            else if (c == '\n') buf_puts(out, "\\n");
            else if (c < 0x20) buf_printf(out, "\\x%02x", c);
            else buf_putc(out, (char)c);
        }
        buf_putc(out, '"');
        break;
    }
    }
}

static void indent(Buf *out, int depth) {
    for (int i = 0; i < depth; i++) buf_puts(out, "  ");
}

static void frees(const Ir *ir, const IrFunc *f, const IrInst *in, Buf *out) {
    if (!in->nfrees) return;
    char tmp[16];
    buf_puts(out, " frees(");
    for (uint32_t i = 0; i < in->nfrees; i++)
        buf_printf(out, "%s%s", i ? ", " : "", slot_name(ir, f, in->frees[i], tmp));
    buf_putc(out, ')');
}

static void block(const Ir *ir, const IrFunc *f, const IrBlock *b, int depth, Buf *out);

static void args(const Ir *ir, const IrFunc *f, const IrInst *in, Buf *out) {
    buf_putc(out, '(');
    for (uint32_t i = 0; i < in->nargs; i++) {
        if (i) buf_puts(out, ", ");
        if (in->args[i].move) buf_puts(out, "<-");
        val_string(ir, f, &in->args[i].val, out);
    }
    buf_putc(out, ')');
}

static void inst(const Ir *ir, const IrFunc *f, const IrInst *in, int depth, Buf *out) {
    indent(out, depth);
    switch (in->op) {
    case IR_SET:
    case IR_COPY:
    case IR_MOVE:
        buf_puts(out, in->op == IR_SET ? "SET " : in->op == IR_COPY ? "COPY " : "MOVE ");
        ir_place_string(ir, f, &in->dst, out);
        buf_puts(out, in->op == IR_MOVE ? " <- " : " = ");
        val_string(ir, f, &in->a, out);
        break;
    case IR_BIN:
        buf_puts(out, "BIN ");
        ir_place_string(ir, f, &in->dst, out);
        buf_puts(out, " = ");
        val_string(ir, f, &in->a, out);
        buf_printf(out, " %s ", in->binop ? token_kind_text((TokenKind)in->binop) : "+unchecked");
        val_string(ir, f, &in->b, out);
        break;
    case IR_NEG:
    case IR_NOT:
        buf_puts(out, in->op == IR_NEG ? "NEG " : "NOT ");
        ir_place_string(ir, f, &in->dst, out);
        buf_puts(out, " = ");
        val_string(ir, f, &in->a, out);
        break;
    case IR_CALL:
        buf_puts(out, "CALL ");
        if (in->has_dst) {
            ir_place_string(ir, f, &in->dst, out);
            buf_puts(out, " = ");
        }
        if (in->has_recv) {
            ir_place_string(ir, f, &in->recv, out);
            buf_putc(out, '.');
        } else if (in->recv_self) {
            buf_puts(out, "self.");
        }
        if (in->method) buf_puts(out, sym_str(ir->in, in->method));
        else buf_puts(out, sym_str(ir->in, resolved_get(ir->res, in->callee)->name));
        args(ir, f, in, out);
        if (in->fail == FAIL_PROPAGATE) {
            buf_puts(out, " fail: propagate");
            frees(ir, f, in, out);
        }
        break;
    case IR_STRUCT:
    case IR_ARRAY:
        buf_puts(out, in->op == IR_STRUCT ? "STRUCT " : "ARRAY ");
        ir_place_string(ir, f, &in->dst, out);
        buf_puts(out, " = ");
        args(ir, f, in, out);
        break;
    case IR_FREE:
        buf_puts(out, "FREE ");
        ir_place_string(ir, f, &in->dst, out);
        break;
    case IR_IF:
        buf_puts(out, "IF ");
        val_string(ir, f, &in->a, out);
        break;
    case IR_LOOP: buf_puts(out, "LOOP"); break;
    case IR_BREAK: buf_puts(out, "BREAK"); frees(ir, f, in, out); break;
    case IR_CONTINUE: buf_puts(out, "CONTINUE"); frees(ir, f, in, out); break;
    case IR_RETURN:
        buf_puts(out, "RETURN");
        if (in->a.kind != V_NONE) {
            buf_putc(out, ' ');
            val_string(ir, f, &in->a, out);
        }
        frees(ir, f, in, out);
        break;
    case IR_SWITCH:
        buf_puts(out, "SWITCH ");
        val_string(ir, f, &in->a, out);
        break;
    case IR_FAIL:
        buf_puts(out, "FAIL ");
        val_string(ir, f, &in->a, out);
        frees(ir, f, in, out);
        break;
    }
    buf_putc(out, '\n');
    if (in->op == IR_IF) {
        block(ir, f, in->body, depth + 1, out);
        if (in->alt && in->alt->len) {
            indent(out, depth);
            buf_puts(out, "ELSE\n");
            block(ir, f, in->alt, depth + 1, out);
        }
    } else if (in->op == IR_SWITCH) {
        for (uint32_t i = 0; i < in->ncases; i++) {
            const IrCase *c = &in->cases[i];
            indent(out, depth);
            buf_puts(out, "CASE");
            for (uint32_t j = 0; j < c->nvals; j++) buf_printf(out, "%s %llu", j ? "," : "", (unsigned long long)c->vals[j]);
            if (c->is_default) buf_puts(out, " default");
            buf_putc(out, '\n');
            block(ir, f, c->body, depth + 1, out);
        }
    } else if (in->op == IR_LOOP) {
        block(ir, f, in->body, depth + 1, out);
        if (in->alt && in->alt->len) {
            indent(out, depth);
            buf_puts(out, "NEXT\n");
            block(ir, f, in->alt, depth + 1, out);
        }
    } else if (in->op == IR_CALL && in->fail == FAIL_HANDLE) {
        if (in->body && in->body->len) {
            indent(out, depth);
            buf_puts(out, "OK\n");
            block(ir, f, in->body, depth + 1, out);
        }
        indent(out, depth);
        buf_puts(out, "FAILED\n");
        block(ir, f, in->alt, depth + 1, out);
    }
}

static void block(const Ir *ir, const IrFunc *f, const IrBlock *b, int depth, Buf *out) {
    if (!b) return;
    for (size_t i = 0; i < b->len; i++) inst(ir, f, &b->items[i], depth, out);
}

void ir_dump(const Ir *ir, Buf *out) {
    char tmp[16];
    for (size_t i = 0; i < ir->funcs.len; i++) {
        const IrFunc *f = &ir->funcs.items[i];
        if (i) buf_putc(out, '\n');
        buf_puts(out, "func ");
        if (f->is_method) buf_printf(out, "%s.", sym_str(ir->in, resolved_get(ir->res, f->owner)->name));
        buf_puts(out, sym_str(ir->in, resolved_get(ir->res, f->decl)->name));
        buf_puts(out, f->fails ? " (fails)\n" : "\n");
        for (uint32_t s = 1; s < f->slots.len; s++) {
            const IrSlot *sl = &f->slots.items[s];
            static const char *const kinds[] = {"local", "param", "move param", "temp", "mut param"};
            buf_printf(out, "  slot %s: ", slot_name(ir, f, s, tmp));
            type_string(ir->typed->table, ir->in, sl->type, out);
            buf_printf(out, " (%s)\n", kinds[sl->kind]);
        }
        block(ir, f, &f->body, 1, out);
    }
}
