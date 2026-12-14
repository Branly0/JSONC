/*
 * ast.c - building, printing and freeing the abstract syntax tree.
 */
#include "ast.h"
#include "symtab.h"

#include <stdlib.h>
#include <string.h>

static AstNode *node_new(AstKind kind, SrcPos pos)
{
    AstNode *n = xcalloc(1, sizeof *n);
    n->kind = kind;
    n->pos = pos;
    n->depth = 1;
    return n;
}

static void grow_depth(AstNode *parent, const AstNode *child)
{
    if (child->depth + 1 > parent->depth) parent->depth = child->depth + 1;
}

AstNode *ast_new_object(SrcPos pos) { return node_new(AST_OBJECT, pos); }
AstNode *ast_new_array(SrcPos pos) { return node_new(AST_ARRAY, pos); }
AstNode *ast_new_null(SrcPos pos) { return node_new(AST_NULL, pos); }
AstNode *ast_new_ref(SrcPos pos) { return node_new(AST_REF, pos); }

void ast_object_add(AstNode *obj, char *key, SrcPos key_pos, AstNode *value)
{
    VEC_RESERVE(obj->as.object.items, obj->as.object.count, obj->as.object.cap);
    obj->as.object.items[obj->as.object.count++] =
        (AstMember){.key = key, .key_pos = key_pos, .value = value};
    grow_depth(obj, value);
}

void ast_array_add(AstNode *arr, AstNode *value)
{
    VEC_RESERVE(arr->as.array.items, arr->as.array.count, arr->as.array.cap);
    arr->as.array.items[arr->as.array.count++] = value;
    grow_depth(arr, value);
}

AstNode *ast_new_string(SrcPos pos, char *text)
{
    AstNode *n = node_new(AST_STRING, pos);
    n->as.string = text;
    return n;
}

AstNode *ast_new_number(SrcPos pos, char *text)
{
    AstNode *n = node_new(AST_NUMBER, pos);
    n->as.number.text = text;
    return n;
}

AstNode *ast_new_bool(SrcPos pos, bool value)
{
    AstNode *n = node_new(AST_BOOL, pos);
    n->as.boolean = value;
    return n;
}

AstNode *ast_new_param(SrcPos pos, char *name)
{
    AstNode *n = node_new(AST_PARAM, pos);
    n->as.param = name;
    return n;
}

void ast_ref_add_key(AstNode *ref, char *name, SrcPos pos)
{
    VEC_RESERVE(ref->as.ref.segs, ref->as.ref.count, ref->as.ref.cap);
    ref->as.ref.segs[ref->as.ref.count++] =
        (AstPathSeg){.name = name, .index = -1, .pos = pos};
}

void ast_ref_add_index(AstNode *ref, long index, SrcPos pos)
{
    VEC_RESERVE(ref->as.ref.segs, ref->as.ref.count, ref->as.ref.cap);
    ref->as.ref.segs[ref->as.ref.count++] =
        (AstPathSeg){.name = NULL, .index = index, .pos = pos};
}

AstNode *ast_new_unary(SrcPos pos, Op op, AstNode *operand)
{
    AstNode *n = node_new(AST_UNARY, pos);
    n->as.unary.op = op;
    n->as.unary.operand = operand;
    grow_depth(n, operand);
    return n;
}

AstNode *ast_new_binary(SrcPos pos, Op op, AstNode *left, AstNode *right)
{
    AstNode *n = node_new(AST_BINARY, pos);
    n->as.binary.op = op;
    n->as.binary.left = left;
    n->as.binary.right = right;
    grow_depth(n, left);
    grow_depth(n, right);
    return n;
}

AstNode *ast_new_cond(SrcPos pos, AstNode *c, AstNode *then_val, AstNode *else_val)
{
    AstNode *n = node_new(AST_COND, pos);
    n->as.cond.cond = c;
    n->as.cond.then_val = then_val;
    n->as.cond.else_val = else_val;
    grow_depth(n, c);
    grow_depth(n, then_val);
    grow_depth(n, else_val);
    return n;
}

AstNode *ast_new_call(SrcPos pos, char *name)
{
    AstNode *n = node_new(AST_CALL, pos);
    n->as.call.name = name;
    return n;
}

void ast_call_add_arg(AstNode *call, AstNode *arg)
{
    VEC_RESERVE(call->as.call.args, call->as.call.argc, call->as.call.cap);
    call->as.call.args[call->as.call.argc++] = arg;
    grow_depth(call, arg);
}

void ast_free(AstNode *n)
{
    if (!n) return;
    switch (n->kind) {
    case AST_OBJECT:
        for (size_t i = 0; i < n->as.object.count; i++) {
            free(n->as.object.items[i].key);
            ast_free(n->as.object.items[i].value);
        }
        free(n->as.object.items);
        symtab_free(n->as.object.scope);
        break;
    case AST_ARRAY:
        for (size_t i = 0; i < n->as.array.count; i++) ast_free(n->as.array.items[i]);
        free(n->as.array.items);
        break;
    case AST_STRING: free(n->as.string); break;
    case AST_NUMBER: free(n->as.number.text); break;
    case AST_PARAM:  free(n->as.param); break;
    case AST_REF:
        for (size_t i = 0; i < n->as.ref.count; i++) free(n->as.ref.segs[i].name);
        free(n->as.ref.segs);
        break;
    case AST_UNARY:  ast_free(n->as.unary.operand); break;
    case AST_BINARY:
        ast_free(n->as.binary.left);
        ast_free(n->as.binary.right);
        break;
    case AST_COND:
        ast_free(n->as.cond.cond);
        ast_free(n->as.cond.then_val);
        ast_free(n->as.cond.else_val);
        break;
    case AST_CALL:
        free(n->as.call.name);
        for (size_t i = 0; i < n->as.call.argc; i++) ast_free(n->as.call.args[i]);
        free(n->as.call.args);
        break;
    case AST_BOOL:
    case AST_NULL:
        break;
    }
    free(n);
}

/* True if s can be written as a bare path segment (@name instead of @"name"). */
static bool is_identifier(const char *s)
{
    if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || *s == '_')) return false;
    for (s++; *s; s++)
        if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') ||
              (*s >= '0' && *s <= '9') || *s == '_'))
            return false;
    return true;
}

char *ast_ref_text(const AstNode *ref)
{
    StrBuf sb = {0};
    sb_putc(&sb, '@');
    for (size_t i = 0; i < ref->as.ref.count; i++) {
        const AstPathSeg *s = &ref->as.ref.segs[i];
        if (s->name) {
            if (i > 0) sb_putc(&sb, '.');
            if (is_identifier(s->name)) sb_puts(&sb, s->name);
            else sb_put_json_string(&sb, s->name);
        } else {
            sb_printf(&sb, "[%ld]", s->index);
        }
    }
    return sb.data;
}

const char *ast_describe(const AstNode *n)
{
    switch (n->kind) {
    case AST_OBJECT: return "an object";
    case AST_ARRAY:  return "an array";
    case AST_STRING: return "a string";
    case AST_NUMBER: return "a number";
    case AST_BOOL:   return "a boolean";
    case AST_NULL:   return "null";
    default:         return "an expression";
    }
}

static void indent_to(FILE *out, int indent)
{
    for (int i = 0; i < indent; i++) fputs("  ", out);
}

void ast_print(FILE *out, const AstNode *n, int indent)
{
    indent_to(out, indent);
    switch (n->kind) {
    case AST_OBJECT:
        fprintf(out, "OBJECT %d:%d\n", n->pos.line, n->pos.col);
        for (size_t i = 0; i < n->as.object.count; i++) {
            const AstMember *m = &n->as.object.items[i];
            indent_to(out, indent + 1);
            fputs("MEMBER ", out);
            fput_json_string(out, m->key);
            fprintf(out, " %d:%d\n", m->key_pos.line, m->key_pos.col);
            ast_print(out, m->value, indent + 2);
        }
        return;
    case AST_ARRAY:
        fprintf(out, "ARRAY %d:%d\n", n->pos.line, n->pos.col);
        for (size_t i = 0; i < n->as.array.count; i++)
            ast_print(out, n->as.array.items[i], indent + 1);
        return;
    case AST_STRING:
        fputs("STRING ", out);
        fput_json_string(out, n->as.string);
        break;
    case AST_NUMBER: fprintf(out, "NUMBER %s", n->as.number.text); break;
    case AST_BOOL:   fprintf(out, "BOOL %s", n->as.boolean ? "true" : "false"); break;
    case AST_NULL:   fputs("NULL", out); break;
    case AST_PARAM:  fprintf(out, "PARAM $%s", n->as.param); break;
    case AST_REF: {
        char *text = ast_ref_text(n);
        fprintf(out, "REF %s", text);
        free(text);
        break;
    }
    case AST_UNARY:
        fprintf(out, "UNARY %s %d:%d\n", op_symbol(n->as.unary.op), n->pos.line, n->pos.col);
        ast_print(out, n->as.unary.operand, indent + 1);
        return;
    case AST_BINARY:
        fprintf(out, "BINARY %s %d:%d\n", op_symbol(n->as.binary.op), n->pos.line, n->pos.col);
        ast_print(out, n->as.binary.left, indent + 1);
        ast_print(out, n->as.binary.right, indent + 1);
        return;
    case AST_COND:
        fprintf(out, "COND ?: %d:%d\n", n->pos.line, n->pos.col);
        ast_print(out, n->as.cond.cond, indent + 1);
        ast_print(out, n->as.cond.then_val, indent + 1);
        ast_print(out, n->as.cond.else_val, indent + 1);
        return;
    case AST_CALL:
        fprintf(out, "CALL %s %d:%d\n", n->as.call.name, n->pos.line, n->pos.col);
        for (size_t i = 0; i < n->as.call.argc; i++)
            ast_print(out, n->as.call.args[i], indent + 1);
        return;
    }
    fprintf(out, " %d:%d\n", n->pos.line, n->pos.col);
}
