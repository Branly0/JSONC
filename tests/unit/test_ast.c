#include "ast.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    AstNode *root = ast_new_object(1, 1);

    if (root == NULL)
        return 1;

    AstNode *port = ast_new_number("8080", 1, 11);

    if (port == NULL ||
        !ast_object_add_member(root, "port", 1, 3, port)) {
        ast_free(port);
        ast_free(root);
        return 1;
    }

    AstNode *tags = ast_new_array(1, 25);

    if (tags == NULL ||
        !ast_object_add_member(root, "tags", 1, 17, tags)) {
        ast_free(tags);
        ast_free(root);
        return 1;
    }

    AstNode *first = ast_new_string("a", 1, 26);

    if (first == NULL || !ast_array_append(tags, first)) {
        ast_free(first);
        ast_free(root);
        return 1;
    }

    AstNode *second = ast_new_string("b", 1, 31);

    if (second == NULL || !ast_array_append(tags, second)) {
        ast_free(second);
        ast_free(root);
        return 1;
    }

    ast_print(stdout, root);
    ast_free(root);

        /* Test 10,000 levels of nested arrays */
    AstNode *deep = ast_new_array(1, 1);

    if (deep == NULL) {
        ast_free(root);
        return 1;
    }

    AstNode *current = deep;

    for (int i = 0; i < 10000; i++) {
        AstNode *child = ast_new_array(i + 2, 1);

        if (child == NULL || !ast_array_append(current, child)) {
            ast_free(child);
            ast_free(deep);
            ast_free(root);
            return 1;
        }

        current = child;
    }

    FILE *temporary = tmpfile();

    if (temporary == NULL) {
    perror("tmpfile");
    ast_free(deep);
    ast_free(root);
    return 1;
    }

    ast_print(temporary, deep);
    fclose(temporary);

    ast_free(deep);



    return 0;
}