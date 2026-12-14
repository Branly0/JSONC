
#include <stdio.h>
#include <ctype.h>

static int next_char(FILE *file)
{
    int ch;

    while ((ch = fgetc(file)) != EOF && isspace((unsigned char)ch))
        continue;

    return ch;
}

int main(void)
{
    FILE *actual = fopen("build/test_ast.actual", "rb");
    FILE *expected = fopen("tests/unit/test_ast.expected", "rb");

    if (!actual || !expected) {
        perror("File opening failed");
        return 1;
    }

    int a, b;
    long position = 0;

    while (1) {
        a = next_char(actual);
        b = next_char(expected);

        if (a != b) {
            printf("FAIL at character %ld\n", position);
            printf("Actual: %d, Expected: %d\n", a, b);
            fclose(actual);
            fclose(expected);
            return 1;
        }

        if (a == EOF)
            break;

        position++;
    }

    fclose(actual);
    fclose(expected);

    puts("PASS: AST output matches expected output");
    return 0;
}
