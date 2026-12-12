
#include "ast.h"

#include <stdlib.h>
#include <string.h>

/* Duplicate a string */
static char *ast_strdup(const char *text)
{
    if (text == NULL)
        return NULL;

    size_t length = strlen(text) + 1;
    char *copy = malloc(length);

    if (copy != NULL)
        memcpy(copy, text, length);

    return copy;
}

/* Allocate a new AST node */
static AstNode *ast_new_node(AstKind kind, int line, int column)
{
    AstNode *node = calloc(1, sizeof(AstNode));

    if (node == NULL)
        return NULL;

    node->kind = kind;
    node->line = line;
    node->column = column;

    return node;
}

/* Create object */
AstNode *ast_new_object(int line, int column)
{
    return ast_new_node(AST_OBJECT, line, column);
}

/* Create array */
AstNode *ast_new_array(int line, int column)
{
    return ast_new_node(AST_ARRAY, line, column);
}

/* Create string */
AstNode *ast_new_string(const char *value, int line, int column)
{
    AstNode *node = ast_new_node(AST_STRING, line, column);

    if (node == NULL)
        return NULL;

    node->data.string = ast_strdup(value);

    if (node->data.string == NULL) {
        free(node);
        return NULL;
    }

    return node;
}

/* Create number */
AstNode *ast_new_number(const char *value, int line, int column)
{
    AstNode *node = ast_new_node(AST_NUMBER, line, column);

    if (node == NULL)
        return NULL;

    node->data.number = ast_strdup(value);

    if (node->data.number == NULL) {
        free(node);
        return NULL;
    }

    return node;
}

/* Create true */
AstNode *ast_new_true(int line, int column)
{
    return ast_new_node(AST_TRUE, line, column);
}

/* Create false */
AstNode *ast_new_false(int line, int column)
{
    return ast_new_node(AST_FALSE, line, column);
}

/* Create null */
AstNode *ast_new_null(int line, int column)
{
    return ast_new_node(AST_NULL, line, column);
}

/* Add a member to an object */
int ast_object_add_member(
    AstNode *object,
    const char *key,
    int line,
    int column,
    AstNode *value
)
{
    if (object == NULL ||
        object->kind != AST_OBJECT ||
        key == NULL ||
        value == NULL)
        return 0;

    AstMember *member = calloc(1, sizeof(AstMember));

    if (member == NULL)
        return 0;

    member->key = ast_strdup(key);

    if (member->key == NULL) {
        free(member);
        return 0;
    }

    member->line = line;
    member->column = column;
    member->value = value;

    if (object->data.object.tail == NULL) {
        object->data.object.head = member;
    } else {
        object->data.object.tail->next = member;
    }

    object->data.object.tail = member;
    object->data.object.count++;

    return 1;
}

/* Append an element to an array */
int ast_array_append(AstNode *array, AstNode *value)
{
    if (array == NULL ||
        array->kind != AST_ARRAY ||
        value == NULL ||
        value->next != NULL)
        return 0;

    if (array->data.array.tail == NULL) {
        array->data.array.head = value;
    } else {
        array->data.array.tail->next = value;
    }

    array->data.array.tail = value;
    array->data.array.count++;

    return 1;
}

/* Free an AST node and its children */
void ast_free(AstNode *node)
{
    while (node != NULL) {
        AstNode *next = node->next;

        switch (node->kind) {

            case AST_STRING:
                free(node->data.string);
                break;

            case AST_NUMBER:
                free(node->data.number);
                break;

            case AST_OBJECT: {
                AstMember *member = node->data.object.head;

                while (member != NULL) {
                    AstMember *next_member = member->next;

                    free(member->key);
                    ast_free(member->value);
                    free(member);

                    member = next_member;
                }

                break;
            }

            case AST_ARRAY:
                ast_free(node->data.array.head);
                break;

            case AST_TRUE:
            case AST_FALSE:
            case AST_NULL:
                break;
        }

        free(node);
        node = next;
    }
}

/* Print indentation */
static void print_indent(FILE *output, int depth)
{
    for (int i = 0; i < depth; i++)
        fputs("  ", output);
}

/* Print quoted text safely */
static void print_quoted(FILE *output, const char *text)
{
    fputc('"', output);

    for (const unsigned char *p = (const unsigned char *)text;
         *p != '\0'; p++) {

        switch (*p) {
            case '"':
                fputs("\\\"", output);
                break;

            case '\\':
                fputs("\\\\", output);
                break;

            case '\n':
                fputs("\\n", output);
                break;

            case '\r':
                fputs("\\r", output);
                break;

            case '\t':
                fputs("\\t", output);
                break;

            default:
                if (*p < 0x20)
                    fprintf(output, "\\u%04x", *p);
                else
                    fputc(*p, output);
        }
    }

    fputc('"', output);
}

/* Print an AST node */
static void ast_print_node(
    FILE *output,
    const AstNode *node,
    int depth
)
{
    if (node == NULL)
        return;

    print_indent(output, depth);

    switch (node->kind) {

        case AST_OBJECT: {
            fprintf(output, "OBJECT %d:%d\n",
                    node->line, node->column);

            for (AstMember *m = node->data.object.head;
                 m != NULL; m = m->next) {

                print_indent(output, depth + 1);

                fputs("MEMBER ", output);
                print_quoted(output, m->key);

                fprintf(output, " %d:%d\n",
                        m->line, m->column);

                ast_print_node(output, m->value, depth + 2);
            }

            break;
        }

        case AST_ARRAY:
            fprintf(output, "ARRAY %d:%d\n",
                    node->line, node->column);

            for (AstNode *child = node->data.array.head;
                 child != NULL; child = child->next) {

                ast_print_node(output, child, depth + 1);
            }

            break;

        case AST_STRING:
            fputs("STRING ", output);
            print_quoted(output, node->data.string);

            fprintf(output, " %d:%d\n",
                    node->line, node->column);
            break;

        case AST_NUMBER:
            fprintf(output, "NUMBER %s %d:%d\n",
                    node->data.number,
                    node->line, node->column);
            break;

        case AST_TRUE:
            fprintf(output, "TRUE %d:%d\n",
                    node->line, node->column);
            break;

        case AST_FALSE:
            fprintf(output, "FALSE %d:%d\n",
                    node->line, node->column);
            break;

        case AST_NULL:
            fprintf(output, "NULL %d:%d\n",
                    node->line, node->column);
            break;
    }
}

/* Public printing function */
void ast_print(FILE *output, const AstNode *node)
{
    if (output != NULL && node != NULL)
        ast_print_node(output, node, 0);
}
