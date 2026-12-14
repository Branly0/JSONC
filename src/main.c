/*
 * main.c - the driver: runs every stage of the compiler in order.
 *
 *   source --scanner--> tokens --parser--> AST --sema--> checked AST
 *          --lower--> typed IR --fold--> IR --tac--> three-address code
 *          --optimise--> TAC --regalloc + codegen--> JSM assembly --VM--> JSON
 *
 * Exit codes: 0 success, 1 the input was rejected (it has errors),
 *             2 usage or file problem, 3 run-time error in the VM.
 */
#include "ast.h"
#include "cfg.h"
#include "codegen.h"
#include "common.h"
#include "diag.h"
#include "ir.h"
#include "lexer.h"
#include "opt.h"
#include "parser.h"
#include "sema.h"
#include "tac.h"
#include "vm.h"

#include <stdlib.h>
#include <string.h>

#define JSONC_VERSION "1.0"

typedef enum { STOP_NONE, STOP_TOKENS, STOP_AST, STOP_CHECK, STOP_IR, STOP_TAC, STOP_CFG, STOP_DOT } StopAt;

typedef struct {
    const char *input;
    const char *output;
    StopAt stop;
    bool run;
    bool exec;
    bool optimise;
    bool sethi_ullman;
    bool stats;
    int registers;
    VmParam *params;
    int nparams;
} Options;

static void usage(FILE *out)
{
    fputs(
        "usage: jsonc [options] FILE\n"
        "\n"
        "Compile FILE (JSON with comments and expressions) to JSM assembly.\n"
        "\n"
        "  -o OUT           write the assembly to OUT (default: standard output)\n"
        "  --run            compile, then run the program and print the JSON result\n"
        "  --exec           FILE is JSM assembly: run it and print the JSON result\n"
        "  -D NAME=VALUE    give run-time parameter $NAME (with --run and --exec)\n"
        "\n"
        "Show one stage and stop:\n"
        "  --tokens         tokens from the scanner\n"
        "  --ast            abstract syntax tree from the parser\n"
        "  --check          only check the input (parse and semantic analysis)\n"
        "  --ir             typed intermediate representation\n"
        "  --tac            three-address code\n"
        "  --cfg            basic blocks and control-flow graph\n"
        "  --dot            control-flow graph in Graphviz format\n"
        "\n"
        "Back end:\n"
        "  -O0 / -O1        turn optimisations off / on (default -O1)\n"
        "  -r N             machine registers, 3 to 64 (default 4)\n"
        "  --no-sethi-ullman  evaluate operands left to right\n"
        "  --stats          print what the optimiser and allocator did\n"
        "\n"
        "  -h, --help       this help        --version   the version\n",
        out);
}

static int bad_usage(const char *fmt, const char *arg)
{
    fprintf(stderr, "jsonc: ");
    fprintf(stderr, fmt, arg);
    fputs("\n(try jsonc --help)\n", stderr);
    return 2;
}

static int parse_args(int argc, char **argv, Options *o)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            usage(stdout);
            exit(0);
        } else if (strcmp(a, "--version") == 0) {
            printf("jsonc %s\n", JSONC_VERSION);
            exit(0);
        } else if (strcmp(a, "-o") == 0) {
            if (++i >= argc) return bad_usage("%s needs a file name", a);
            o->output = argv[i];
        } else if (strcmp(a, "-D") == 0 || strncmp(a, "-D", 2) == 0) {
            const char *def = a[2] ? a + 2 : (++i < argc ? argv[i] : NULL);
            if (!def) return bad_usage("%s needs NAME=VALUE", a);
            const char *eq = strchr(def, '=');
            if (!eq || eq == def) return bad_usage("-D needs NAME=VALUE, got '%s'", def);
            o->params = xrealloc(o->params, (size_t)(o->nparams + 1) * sizeof(VmParam));
            char *name = xmalloc((size_t)(eq - def) + 1);
            memcpy(name, def, (size_t)(eq - def));
            name[eq - def] = '\0';
            o->params[o->nparams++] = (VmParam){.name = name, .value = eq + 1};
        } else if (strcmp(a, "-r") == 0) {
            if (++i >= argc) return bad_usage("%s needs a number", a);
            char *end;
            long k = strtol(argv[i], &end, 10);
            if (*end || k < 3 || k > 64) return bad_usage("-r needs a number from 3 to 64, got '%s'", argv[i]);
            o->registers = (int)k;
        } else if (strcmp(a, "-O0") == 0) {
            o->optimise = false;
        } else if (strcmp(a, "-O1") == 0 || strcmp(a, "-O") == 0) {
            o->optimise = true;
        } else if (strcmp(a, "--no-sethi-ullman") == 0) {
            o->sethi_ullman = false;
        } else if (strcmp(a, "--run") == 0) {
            o->run = true;
        } else if (strcmp(a, "--exec") == 0) {
            o->exec = true;
        } else if (strcmp(a, "--stats") == 0) {
            o->stats = true;
        } else if (strcmp(a, "--tokens") == 0) {
            o->stop = STOP_TOKENS;
        } else if (strcmp(a, "--ast") == 0) {
            o->stop = STOP_AST;
        } else if (strcmp(a, "--check") == 0) {
            o->stop = STOP_CHECK;
        } else if (strcmp(a, "--ir") == 0) {
            o->stop = STOP_IR;
        } else if (strcmp(a, "--tac") == 0) {
            o->stop = STOP_TAC;
        } else if (strcmp(a, "--cfg") == 0) {
            o->stop = STOP_CFG;
        } else if (strcmp(a, "--dot") == 0) {
            o->stop = STOP_DOT;
        } else if (a[0] == '-' && a[1] != '\0') {
            return bad_usage("unknown option '%s'", a);
        } else if (o->input) {
            return bad_usage("only one input file, but also got '%s'", a);
        } else {
            o->input = a;
        }
    }
    if (!o->input) return bad_usage("%s", "no input file");
    return 0;
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    StrBuf sb = {0};
    char buf[8192];
    size_t n;
    sb_puts(&sb, "");
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        for (size_t i = 0; i < n; i++) sb_putc(&sb, buf[i]);
    }
    fclose(f);
    return sb.data;
}

static int run_program(const char *text, const char *origin, const Options *o)
{
    StrBuf out = {0};
    int rc = vm_run(text, origin, o->params, o->nparams, &out);
    if (rc == 0) fputs(out.data, stdout);
    sb_free(&out);
    return rc;
}

static int write_output(const Options *o, const char *text)
{
    if (!o->output) {
        fputs(text, stdout);
        return 0;
    }
    FILE *f = fopen(o->output, "w");
    if (!f) {
        perror(o->output);
        return 2;
    }
    fputs(text, f);
    if (fclose(f) != 0) {
        perror(o->output);
        return 2;
    }
    return 0;
}

static int compile(const Options *o)
{
    FILE *in = fopen(o->input, "r");
    if (!in) {
        perror(o->input);
        return 2;
    }
    diag_filename = o->input;

    /* Front end: scanner + parser. */
    lexer_begin(in);
    if (o->stop == STOP_TOKENS) {
        int rc = lexer_dump_tokens(stdout);
        lexer_end();
        fclose(in);
        return rc;
    }
    AstNode *doc = parse_document();
    lexer_end();
    fclose(in);
    if (!doc) return 1;
    if (o->stop == STOP_AST) {
        ast_print(stdout, doc, 0);
        ast_free(doc);
        return 0;
    }

    /* Middle end: semantic analysis, typed IR, constant folding. */
    if (!sema_check(doc)) {
        ast_free(doc);
        return 1;
    }
    if (o->stop == STOP_CHECK) {
        ast_free(doc);
        return 0;
    }
    IrModule *ir = ir_lower(doc);
    ast_free(doc); /* the IR no longer needs the source */
    if (o->optimise) ir_fold(ir);
    if (o->stop == STOP_IR) {
        ir_print(stdout, ir->root, 0);
        ir_free(ir);
        return 0;
    }

    /* Back end: TAC, optimisation, register allocation, code generation. */
    TacProgram *tac = tac_generate(ir, o->sethi_ullman);
    OptStats ost = {0};
    if (o->optimise) opt_program(tac, &ost);
    int rc = 0;
    if (o->stop == STOP_TAC) {
        tac_print(stdout, tac);
    } else if (o->stop == STOP_CFG) {
        cfg_print(stdout, tac);
    } else if (o->stop == STOP_DOT) {
        cfg_dot(stdout, tac);
    } else {
        StrBuf asmtext = {0};
        CodegenStats cst = {0};
        codegen_program(&asmtext, tac, o->registers, o->optimise, o->input, &cst);
        if (o->stats) {
            fprintf(stderr,
                    "jsonc: optimiser: %d IR folds; TAC: %d folds, %d common subexpressions, "
                    "%d copies propagated, %d branches decided, %d unreachable, %d jumps/labels, "
                    "%d dead instructions removed\n",
                    ir->folds, ost.folds, ost.cse, ost.copies, ost.branches, ost.unreachable,
                    ost.jumps, ost.dead);
            fprintf(stderr,
                    "jsonc: back end: %d procedures, %d instructions, %d registers (%d for "
                    "temporaries), at most %d used, %d spilled temporaries, %d frame slots, "
                    "%d reloads removed by the peephole\n",
                    cst.procs, cst.instructions, o->registers, o->registers - 2, cst.max_regs,
                    cst.spills, cst.slots, cst.reloads_removed);
        }
        if (o->run) {
            if (o->output) rc = write_output(o, asmtext.data);
            if (rc == 0) rc = run_program(asmtext.data, o->input, o);
        } else {
            rc = write_output(o, asmtext.data);
        }
        sb_free(&asmtext);
    }
    tac_free(tac);
    ir_free(ir);
    return rc;
}

int main(int argc, char **argv)
{
    Options o = {.optimise = true, .sethi_ullman = true, .registers = 4};
#if YYDEBUG
    /* "make debug" builds the parser with Bison's trace compiled in;
       JSONC_TRACE=1 turns it on (it prints every shift and reduce). */
    if (getenv("JSONC_TRACE")) yydebug = 1;
#endif
    int rc = parse_args(argc, argv, &o);
    if (rc == 0) {
        if (o.exec) {
            char *text = read_file(o.input);
            if (!text) {
                perror(o.input);
                rc = 2;
            } else {
                rc = run_program(text, o.input, &o);
                free(text);
            }
        } else {
            rc = compile(&o);
        }
    }
    for (int i = 0; i < o.nparams; i++) free((char *)o.params[i].name);
    free(o.params);
    return rc;
}
