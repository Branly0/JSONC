/*
 * ========================================================================
 *  THROWAWAY SMOKE-TEST DRIVER -- NOT THE REAL JSONC DRIVER.
 *  Opens the file given on the command line and runs the placeholder
 *  parser on it. Exit code: 0 = accepted, 1 = rejected, 2 = usage/IO error.
 *  Replace when the real pipeline (front/middle/back end) is designed.
 * ========================================================================
 */
#include <stdio.h>

extern FILE *yyin;
int yyparse(void);

int main(int argc, char **argv)
{
    fprintf(stderr, "[jsonc] WARNING: placeholder smoke-test build, not the real compiler\n");

    if (argc != 2) {
        fprintf(stderr, "usage: %s <file.json>\n", argv[0]);
        return 2;
    }

    yyin = fopen(argv[1], "r");
    if (!yyin) {
        perror(argv[1]);
        return 2;
    }

    int rc = yyparse();
    fclose(yyin);
    return rc == 0 ? 0 : 1;
}
