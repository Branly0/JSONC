/*
 * vm.c - the JSONC Machine (see vm.h and docs/JSM.md).
 *
 * Loading: the assembly text is read line by line into an array of
 * instructions per procedure; labels and procedure names are then resolved
 * to indices.
 *
 * Running: registers hold values; each CALL pushes an activation record
 * (frame) holding the return address and the procedure's slots; RET pops
 * it. Output instructions drive a small JSON writer.
 */
#include "vm.h"
#include "eval.h"
#include "symtab.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MAX_REGISTERS 64
#define MAX_CALL_DEPTH 100000

typedef enum {
    V_LI, V_LS, V_LB, V_LN, V_PARAM, V_MOV, V_UNARY, V_BINARY,
    V_JMP, V_JF, V_JT, V_LD, V_ST, V_ENTER, V_LEAVE, V_CALL, V_RET, V_HALT,
    V_OBEGIN, V_OEND, V_ABEGIN, V_AEND, V_KEY, V_EMIT
} VOp;

typedef struct {
    VOp op;
    Op alu;
    int d, a, b;
    double num;
    bool bval;
    char *str;   /* string operand; label/procedure name until resolved */
    int target;  /* instruction index or procedure index              */
    int line;    /* line in the assembly text, for messages            */
} VInstr;

typedef struct {
    char *name;
    int index;
    int line; /* assembly line, for error messages */
} Label;

typedef struct {
    char *name;
    VInstr *code;
    int n, cap;
    Label *labels;
    int nlabels, labcap;
} VProc;

typedef struct {
    VProc *procs;
    int n, cap;
    int nregs;
    Symtab *names; /* procedure name -> index; keys borrowed from procs[i].name */
} Program;

/* ============================================================ loading */

typedef struct {
    const char *origin;
    int line;
} Loader;

static int load_error(const Loader *ld, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int load_error(const Loader *ld, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "%s:%d: error: ", ld->origin, ld->line);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    return 2;
}

static void skip(const char **p)
{
    while (**p == ' ' || **p == '\t' || **p == ',') (*p)++;
}

static bool at_end(const char **p)
{
    skip(p);
    return **p == '\0' || **p == ';' || **p == '\n' || **p == '\r';
}

static bool read_word(const char **p, char *buf, size_t size)
{
    skip(p);
    const char *s = *p;
    size_t n = 0;
    if (!(isalpha((unsigned char)*s) || *s == '_' || *s == '.')) return false;
    while (isalnum((unsigned char)s[n]) || s[n] == '_' || s[n] == '.') n++;
    if (n >= size) return false;
    memcpy(buf, s, n);
    buf[n] = '\0';
    *p = s + n;
    return true;
}

static bool read_reg(const char **p, int nregs, int *r)
{
    skip(p);
    if (**p != 'r' || !isdigit((unsigned char)(*p)[1])) return false;
    char *end;
    long v = strtol(*p + 1, &end, 10);
    if (v < 0 || v >= nregs || isalnum((unsigned char)*end)) return false;
    *r = (int)v;
    *p = end;
    return true;
}

static bool read_long(const char **p, long *v)
{
    skip(p);
    char *end;
    *v = strtol(*p, &end, 10);
    if (end == *p) return false;
    *p = end;
    return true;
}

static bool read_number(const char **p, double *v)
{
    skip(p);
    char *end;
    *v = strtod(*p, &end); /* also reads inf, -inf and nan */
    if (end == *p) return false;
    *p = end;
    return true;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void put_utf8(StrBuf *sb, uint32_t cp)
{
    if (cp < 0x80) {
        sb_putc(sb, (char)cp);
    } else if (cp < 0x800) {
        sb_putc(sb, (char)(0xC0 | (cp >> 6)));
        sb_putc(sb, (char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        sb_putc(sb, (char)(0xE0 | (cp >> 12)));
        sb_putc(sb, (char)(0x80 | ((cp >> 6) & 0x3F)));
        sb_putc(sb, (char)(0x80 | (cp & 0x3F)));
    } else {
        sb_putc(sb, (char)(0xF0 | (cp >> 18)));
        sb_putc(sb, (char)(0x80 | ((cp >> 12) & 0x3F)));
        sb_putc(sb, (char)(0x80 | ((cp >> 6) & 0x3F)));
        sb_putc(sb, (char)(0x80 | (cp & 0x3F)));
    }
}

static bool read_hex4(const char *s, uint32_t *v)
{
    *v = 0;
    for (int i = 0; i < 4; i++) {
        int h = hexval(s[i]);
        if (h < 0) return false;
        *v = (*v << 4) | (uint32_t)h;
    }
    return true;
}

/* A string literal written with JSON escapes. */
static bool read_string(const char **p, char **out)
{
    skip(p);
    const char *s = *p;
    if (*s != '"') return false;
    s++;
    StrBuf sb = {0};
    sb_puts(&sb, "");
    while (*s && *s != '"') {
        if (*s != '\\') {
            sb_putc(&sb, *s++);
            continue;
        }
        s++;
        switch (*s) {
        case '"': case '\\': case '/': sb_putc(&sb, *s); break;
        case 'b': sb_putc(&sb, '\b'); break;
        case 'f': sb_putc(&sb, '\f'); break;
        case 'n': sb_putc(&sb, '\n'); break;
        case 'r': sb_putc(&sb, '\r'); break;
        case 't': sb_putc(&sb, '\t'); break;
        case 'u': {
            uint32_t cp, low;
            if (!read_hex4(s + 1, &cp)) goto fail;
            s += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF && s[1] == '\\' && s[2] == 'u' &&
                read_hex4(s + 3, &low) && low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                s += 6;
            }
            put_utf8(&sb, cp);
            break;
        }
        default:
            goto fail;
        }
        s++;
    }
    if (*s != '"') goto fail;
    *p = s + 1;
    *out = sb.data;
    return true;
fail:
    sb_free(&sb);
    return false;
}

static bool read_slot(const char **p, int *slot)
{
    skip(p);
    if (strncmp(*p, "[fp+", 4) != 0) return false;
    char *end;
    long v = strtol(*p + 4, &end, 10);
    if (end == *p + 4 || *end != ']' || v < 0 || v > 1000000) return false;
    *slot = (int)v;
    *p = end + 1;
    return true;
}

static bool alu_by_name(const char *name, Op *op, bool *binary)
{
    static const Op unary[] = {OP_NEG, OP_NOT, OP_NUM, OP_STR};
    static const Op binary_ops[] = {OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_CAT,
                                    OP_LT, OP_LE, OP_GT, OP_GE, OP_EQ, OP_NE};
    for (size_t i = 0; i < sizeof unary / sizeof *unary; i++)
        if (strcmp(name, op_mnemonic(unary[i])) == 0) {
            *op = unary[i];
            *binary = false;
            return true;
        }
    for (size_t i = 0; i < sizeof binary_ops / sizeof *binary_ops; i++)
        if (strcmp(name, op_mnemonic(binary_ops[i])) == 0) {
            *op = binary_ops[i];
            *binary = true;
            return true;
        }
    return false;
}

static const struct {
    const char *name;
    VOp op;
} SIMPLE[] = {
    {"leave", V_LEAVE}, {"ret", V_RET}, {"halt", V_HALT},
    {"obegin", V_OBEGIN}, {"oend", V_OEND}, {"abegin", V_ABEGIN}, {"aend", V_AEND},
};

/* Parse the operands of one instruction. Returns false on a syntax error. */
static bool parse_instr(const char *w, const char **p, int nregs, VInstr *in)
{
    Op alu;
    bool binary;
    long v;
    char name[256];
    for (size_t i = 0; i < sizeof SIMPLE / sizeof *SIMPLE; i++)
        if (strcmp(w, SIMPLE[i].name) == 0) {
            in->op = SIMPLE[i].op;
            return true;
        }
    if (alu_by_name(w, &alu, &binary)) {
        in->op = binary ? V_BINARY : V_UNARY;
        in->alu = alu;
        return read_reg(p, nregs, &in->d) && read_reg(p, nregs, &in->a) &&
               (!binary || read_reg(p, nregs, &in->b));
    }
    if (strcmp(w, "li") == 0) { in->op = V_LI; return read_reg(p, nregs, &in->d) && read_number(p, &in->num); }
    if (strcmp(w, "ls") == 0) { in->op = V_LS; return read_reg(p, nregs, &in->d) && read_string(p, &in->str); }
    if (strcmp(w, "lb") == 0) {
        char word[8];
        in->op = V_LB;
        if (!read_reg(p, nregs, &in->d) || !read_word(p, word, sizeof word)) return false;
        if (strcmp(word, "true") != 0 && strcmp(word, "false") != 0) return false;
        in->bval = word[0] == 't';
        return true;
    }
    if (strcmp(w, "ln") == 0) { in->op = V_LN; return read_reg(p, nregs, &in->d); }
    if (strcmp(w, "param") == 0) { in->op = V_PARAM; return read_reg(p, nregs, &in->d) && read_string(p, &in->str); }
    if (strcmp(w, "mov") == 0) { in->op = V_MOV; return read_reg(p, nregs, &in->d) && read_reg(p, nregs, &in->a); }
    if (strcmp(w, "ld") == 0) { in->op = V_LD; return read_reg(p, nregs, &in->d) && read_slot(p, &in->target); }
    if (strcmp(w, "st") == 0) { in->op = V_ST; return read_slot(p, &in->target) && read_reg(p, nregs, &in->a); }
    if (strcmp(w, "enter") == 0) {
        in->op = V_ENTER;
        if (!read_long(p, &v) || v < 0 || v > 1000000) return false;
        in->target = (int)v;
        return true;
    }
    if (strcmp(w, "key") == 0) { in->op = V_KEY; return read_string(p, &in->str); }
    if (strcmp(w, "emit") == 0) { in->op = V_EMIT; return read_reg(p, nregs, &in->a); }
    if (strcmp(w, "jmp") == 0 || strcmp(w, "call") == 0) {
        in->op = w[0] == 'j' ? V_JMP : V_CALL;
        if (!read_word(p, name, sizeof name)) return false;
        in->str = xstrdup(name);
        return true;
    }
    if (strcmp(w, "jf") == 0 || strcmp(w, "jt") == 0) {
        in->op = w[1] == 'f' ? V_JF : V_JT;
        if (!read_reg(p, nregs, &in->a) || !read_word(p, name, sizeof name)) return false;
        in->str = xstrdup(name);
        return true;
    }
    return false;
}

static void program_free(Program *prog)
{
    for (int i = 0; i < prog->n; i++) {
        VProc *pr = &prog->procs[i];
        for (int j = 0; j < pr->n; j++) free(pr->code[j].str);
        for (int j = 0; j < pr->nlabels; j++) free(pr->labels[j].name);
        free(pr->code);
        free(pr->labels);
        free(pr->name);
    }
    free(prog->procs);
    symtab_free(prog->names);
}

/* Names are looked up in hash tables, not by scanning a list: a document
   with tens of thousands of containers has that many procedures and calls,
   and a linear search per call would make loading quadratic. */
static int find_proc(const Program *prog, const char *name)
{
    return (int)symtab_lookup(prog->names, name);
}

static int resolve_labels(Loader *ld, VProc *pr)
{
    Symtab *labels = symtab_new();
    int rc = 0;
    for (int k = 0; k < pr->nlabels && rc == 0; k++)
        if (!symtab_insert(labels, pr->labels[k].name, pr->labels[k].index)) {
            ld->line = pr->labels[k].line;
            rc = load_error(ld, "label '%s' defined twice in procedure %s", pr->labels[k].name, pr->name);
        }
    for (int j = 0; j < pr->n && rc == 0; j++) {
        VInstr *in = &pr->code[j];
        if (in->op != V_JMP && in->op != V_JF && in->op != V_JT) continue;
        in->target = (int)symtab_lookup(labels, in->str);
        if (in->target < 0) {
            ld->line = in->line;
            rc = load_error(ld, "unknown label '%s' in procedure %s", in->str, pr->name);
            break;
        }
        free(in->str);
        in->str = NULL;
    }
    symtab_free(labels);
    return rc;
}

static int load(const char *text, const char *origin, Program *prog)
{
    Loader ld = {.origin = origin, .line = 0};
    VProc *cur = NULL;
    prog->names = symtab_new();
    const char *p = text;
    while (*p) {
        ld.line++;
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char *line = xmalloc(len + 1);
        memcpy(line, p, len);
        line[len] = '\0';
        p += len + (eol ? 1 : 0);

        const char *s = line;
        char w[256];
        int rc = 0;
        if (at_end(&s)) goto next;
        if (!read_word(&s, w, sizeof w)) {
            rc = load_error(&ld, "expected an instruction");
            goto next;
        }
        if (*s == ':') { /* label definition */
            s++;
            if (!cur) {
                rc = load_error(&ld, "label '%s' outside a procedure", w);
            } else {
                VEC_RESERVE(cur->labels, cur->nlabels, cur->labcap);
                cur->labels[cur->nlabels++] = (Label){xstrdup(w), cur->n, ld.line};
            }
        } else if (strcmp(w, ".registers") == 0) {
            long n;
            if (!read_long(&s, &n) || n < 3 || n > MAX_REGISTERS)
                rc = load_error(&ld, ".registers needs a number from 3 to %d", MAX_REGISTERS);
            else
                prog->nregs = (int)n;
        } else if (strcmp(w, "proc") == 0) {
            char name[256];
            if (cur) rc = load_error(&ld, "proc inside procedure %s (missing endproc)", cur->name);
            else if (!read_word(&s, name, sizeof name)) rc = load_error(&ld, "proc needs a name");
            else if (find_proc(prog, name) >= 0) rc = load_error(&ld, "procedure %s defined twice", name);
            else {
                VEC_RESERVE(prog->procs, prog->n, prog->cap);
                cur = &prog->procs[prog->n++];
                memset(cur, 0, sizeof *cur);
                cur->name = xstrdup(name);
                symtab_insert(prog->names, cur->name, prog->n - 1);
            }
        } else if (strcmp(w, "endproc") == 0) {
            if (!cur) rc = load_error(&ld, "endproc without proc");
            else {
                rc = resolve_labels(&ld, cur);
                cur = NULL;
            }
        } else {
            if (!cur) rc = load_error(&ld, "instruction '%s' outside a procedure", w);
            else if (prog->nregs == 0) rc = load_error(&ld, ".registers must come before the code");
            else {
                VEC_RESERVE(cur->code, cur->n, cur->cap);
                VInstr *in = &cur->code[cur->n];
                memset(in, 0, sizeof *in);
                in->line = ld.line;
                if (!parse_instr(w, &s, prog->nregs, in)) {
                    free(in->str);
                    rc = load_error(&ld, "bad instruction or operands: %s", line);
                } else {
                    cur->n++;
                }
            }
        }
        if (rc == 0 && !at_end(&s)) rc = load_error(&ld, "unexpected text after the instruction");
    next:
        free(line);
        if (rc) return rc;
    }
    if (cur) return load_error(&ld, "procedure %s has no endproc", cur->name);
    for (int i = 0; i < prog->n; i++) {
        for (int j = 0; j < prog->procs[i].n; j++) {
            VInstr *in = &prog->procs[i].code[j];
            if (in->op != V_CALL) continue;
            in->target = find_proc(prog, in->str);
            if (in->target < 0) {
                ld.line = in->line;
                return load_error(&ld, "call to unknown procedure %s", in->str);
            }
            free(in->str);
            in->str = NULL;
        }
    }
    if (find_proc(prog, "main") < 0) return load_error(&ld, "there is no procedure main");
    return 0;
}

/* ============================================================ JSON writer */

typedef struct {
    bool is_object;
    int count;
    bool have_key;
} WLevel;

typedef struct {
    StrBuf *out;
    WLevel *stack;
    int depth, cap;
    bool done; /* the top-level value is complete */
} Writer;

static void newline(Writer *w)
{
    sb_putc(w->out, '\n');
    for (int i = 0; i < w->depth; i++) sb_puts(w->out, "  ");
}

/* Prepare for a value; false if a value is not allowed here. */
static bool before_value(Writer *w)
{
    if (w->depth == 0) return !w->done;
    WLevel *l = &w->stack[w->depth - 1];
    if (l->is_object) {
        if (!l->have_key) return false;
        l->have_key = false;
        return true;
    }
    if (l->count++ > 0) sb_putc(w->out, ',');
    newline(w);
    return true;
}

static void after_value(Writer *w)
{
    if (w->depth == 0) w->done = true;
}

static bool w_key(Writer *w, const char *key)
{
    if (w->depth == 0) return false;
    WLevel *l = &w->stack[w->depth - 1];
    if (!l->is_object || l->have_key) return false;
    if (l->count++ > 0) sb_putc(w->out, ',');
    newline(w);
    sb_put_json_string(w->out, key);
    sb_puts(w->out, ": ");
    l->have_key = true;
    return true;
}

static bool w_begin(Writer *w, bool is_object)
{
    if (!before_value(w)) return false;
    sb_putc(w->out, is_object ? '{' : '[');
    VEC_RESERVE(w->stack, w->depth, w->cap);
    w->stack[w->depth++] = (WLevel){.is_object = is_object};
    return true;
}

static bool w_end(Writer *w, bool is_object)
{
    if (w->depth == 0) return false;
    WLevel l = w->stack[w->depth - 1];
    if (l.is_object != is_object || l.have_key) return false;
    w->depth--;
    if (l.count > 0) newline(w);
    sb_putc(w->out, is_object ? '}' : ']');
    after_value(w);
    return true;
}

/* ================================================================ running */

typedef struct {
    int proc, ret_pc;
    size_t base;
    int nslots;
} Frame;

typedef struct {
    const Program *prog;
    const VmParam *params;
    int nparams;
    Value regs[MAX_REGISTERS];
    Frame *frames;
    int nframes, framecap;
    Value *slots;
    size_t nslots, slotcap;
    char **strings; /* strings built at run time */
    size_t nstrings, strcap;
    int proc, pc;
} Machine;

static int runtime_error(const Machine *m, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int runtime_error(const Machine *m, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs("jsonc: runtime error: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    const VProc *pr = &m->prog->procs[m->proc];
    if (m->pc < pr->n)
        fprintf(stderr, " (procedure %s, assembly line %d)", pr->name, pr->code[m->pc].line);
    fputc('\n', stderr);
    return 3;
}

static const char *keep_string(Machine *m, char *s)
{
    VEC_RESERVE(m->strings, m->nstrings, m->strcap);
    m->strings[m->nstrings++] = s;
    return s;
}

static const char *param_value(const Machine *m, const char *name)
{
    /* The last -D for a name wins. */
    for (int i = m->nparams - 1; i >= 0; i--)
        if (strcmp(m->params[i].name, name) == 0) return m->params[i].value;
    return NULL;
}

static int run(Machine *m, Writer *w)
{
    const Program *prog = m->prog;
    m->proc = find_proc(prog, "main");
    m->pc = 0;
    VEC_RESERVE(m->frames, m->nframes, m->framecap);
    m->frames[m->nframes++] = (Frame){.proc = -1, .ret_pc = -1, .base = 0};

    for (;;) {
        const VProc *pr = &prog->procs[m->proc];
        if (m->pc >= pr->n) return runtime_error(m, "reached the end of procedure %s without ret", pr->name);
        const VInstr *in = &pr->code[m->pc];
        Frame *f = &m->frames[m->nframes - 1];
        Value *regs = m->regs;
        int next = m->pc + 1;

        switch (in->op) {
        case V_LI: regs[in->d] = (Value){.type = TY_NUMBER, .num = in->num}; break;
        case V_LS: regs[in->d] = (Value){.type = TY_STRING, .str = in->str}; break;
        case V_LB: regs[in->d] = (Value){.type = TY_BOOL, .b = in->bval}; break;
        case V_LN: regs[in->d] = (Value){.type = TY_NULL}; break;
        case V_PARAM: {
            const char *v = param_value(m, in->str);
            if (!v)
                return runtime_error(m, "parameter $%s was not given (run with -D %s=VALUE)",
                                     in->str, in->str);
            regs[in->d] = (Value){.type = TY_STRING, .str = v};
            break;
        }
        case V_MOV: regs[in->d] = regs[in->a]; break;
        case V_UNARY:
        case V_BINARY: {
            Value out;
            EvalStatus st = eval_op(in->alu, &regs[in->a], in->op == V_BINARY ? &regs[in->b] : NULL, &out);
            if (st == EVAL_BAD_NUMBER) {
                StrBuf q = {0};
                sb_put_json_string(&q, regs[in->a].str);
                int rc = runtime_error(m, "num(%s): not a valid number", q.data);
                sb_free(&q);
                return rc;
            }
            if (st != EVAL_OK) return runtime_error(m, "'%s' got operands of the wrong type", op_mnemonic(in->alu));
            if (out.type == TY_STRING && (in->alu == OP_CAT || in->alu == OP_STR))
                out.str = keep_string(m, (char *)out.str);
            regs[in->d] = out;
            break;
        }
        case V_JMP: next = in->target; break;
        case V_JF:
        case V_JT:
            if (regs[in->a].type != TY_BOOL) return runtime_error(m, "jump condition is not a boolean");
            if (regs[in->a].b == (in->op == V_JT)) next = in->target;
            break;
        case V_LD:
            if (in->target >= f->nslots) return runtime_error(m, "slot %d is outside the frame", in->target);
            regs[in->d] = m->slots[f->base + (size_t)in->target];
            break;
        case V_ST:
            if (in->target >= f->nslots) return runtime_error(m, "slot %d is outside the frame", in->target);
            m->slots[f->base + (size_t)in->target] = regs[in->a];
            break;
        case V_ENTER:
            /* Prologue: reserve this activation record's slots. */
            f->base = m->nslots;
            f->nslots = in->target;
            while (m->nslots + (size_t)in->target > m->slotcap) {
                m->slotcap = m->slotcap ? m->slotcap * 2 : 64;
                m->slots = xrealloc(m->slots, m->slotcap * sizeof(Value));
            }
            for (int i = 0; i < in->target; i++) m->slots[m->nslots++] = (Value){.type = TY_NULL};
            break;
        case V_LEAVE:
            /* Epilogue: release the slots again. */
            m->nslots = f->base;
            f->nslots = 0;
            break;
        case V_CALL:
            if (m->nframes >= MAX_CALL_DEPTH) return runtime_error(m, "call stack overflow");
            VEC_RESERVE(m->frames, m->nframes, m->framecap);
            m->frames[m->nframes++] = (Frame){.proc = m->proc, .ret_pc = next, .base = m->nslots};
            m->proc = in->target;
            next = 0;
            break;
        case V_RET:
            if (m->nframes <= 1) return runtime_error(m, "ret without a caller");
            m->nframes--;
            m->proc = f->proc;
            next = f->ret_pc;
            break;
        case V_HALT:
            if (!w->done) return runtime_error(m, "halt before a complete JSON value was written");
            sb_putc(w->out, '\n');
            return 0;
        case V_OBEGIN:
        case V_ABEGIN:
            if (!w_begin(w, in->op == V_OBEGIN)) return runtime_error(m, "a value is not allowed here");
            break;
        case V_OEND:
        case V_AEND:
            if (!w_end(w, in->op == V_OEND)) return runtime_error(m, "nothing to close here");
            break;
        case V_KEY:
            if (!w_key(w, in->str)) return runtime_error(m, "a key is not allowed here");
            break;
        case V_EMIT: {
            const Value *v = &regs[in->a];
            char num[40];
            if (v->type == TY_NUMBER && !isfinite(v->num))
                return runtime_error(m, "the value %s cannot be written as JSON (division by zero or overflow?)",
                                     isnan(v->num) ? "NaN" : v->num > 0 ? "infinity" : "-infinity");
            if (v->type < TY_NUMBER || v->type > TY_NULL)
                return runtime_error(m, "emit of a register that holds no value");
            if (!before_value(w)) return runtime_error(m, "a value is not allowed here");
            switch (v->type) {
            case TY_NUMBER:
                format_number(num, sizeof num, v->num);
                sb_puts(w->out, num);
                break;
            case TY_STRING: sb_put_json_string(w->out, v->str); break;
            case TY_BOOL:   sb_puts(w->out, v->b ? "true" : "false"); break;
            default:        sb_puts(w->out, "null"); break;
            }
            after_value(w);
            break;
        }
        }
        m->pc = next;
    }
}

int vm_run(const char *text, const char *origin, const VmParam *params, int nparams, StrBuf *out)
{
    Program prog = {0};
    int rc = load(text, origin, &prog);
    if (rc == 0) {
        Machine m = {.prog = &prog, .params = params, .nparams = nparams};
        StrBuf result = {0};
        Writer w = {.out = &result};
        rc = run(&m, &w);
        if (rc == 0) sb_puts(out, result.data);
        sb_free(&result);
        free(w.stack);
        for (size_t i = 0; i < m.nstrings; i++) free(m.strings[i]);
        free(m.strings);
        free(m.frames);
        free(m.slots);
    }
    program_free(&prog);
    return rc;
}
