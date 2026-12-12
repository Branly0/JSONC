
#ifndef AST_H
#define AST_H

#include <stdio.h>
#include <stddef.h>

typedef enum {
    AST_OBJECT,
    AST_ARRAY,
    AST_STRING,
    AST_NUMBER,
    AST_TRUE,
    AST_FALSE,
    AST_NULL
} AstKind;

typedef struct AstNode AstNode;
typedef struct AstMember AstMember;

struct AstNode {
    AstKind kind;
    int line;
    int column;

    AstNode *next;

    union {
        char *string;
        char *number;

        struct {
            AstMember *head;
            AstMember *tail;
            size_t count;
        } object;

        struct {
            AstNode *head;
            AstNode *tail;
            size_t count;
        } array;

    } data;
};

struct AstMember {
    char *key;
    int line;
    int column;

    AstNode *value;
    AstMember *next;
};

/* Node creation */
AstNode *ast_new_object(int line, int column);
AstNode *ast_new_array(int line, int column);
AstNode *ast_new_string(const char *value, int line, int column);
AstNode *ast_new_number(const char *value, int line, int column);
AstNode *ast_new_true(int line, int column);
AstNode *ast_new_false(int line, int column);
AstNode *ast_new_null(int line, int column);

/* Adding children */
int ast_object_add_member(
    AstNode *object,
    const char *key,
    int line,
    int column,
    AstNode *value
);

int ast_array_append(AstNode *array, AstNode *value);

/* Memory management */
void ast_free(AstNode *node);

/* Printing */
void ast_print(FILE *output, const AstNode *node);

#endif
