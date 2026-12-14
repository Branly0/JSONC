# JSONC: a JSON Compiler

University group compiler project (Group 10, topic T10). `jsonc` is a compiler, written in C
with Flex and Bison, for **JSONC**: JSON extended with comments, expressions, references to
other keys and run-time parameters. It checks the input, builds a typed intermediate
representation, optimises it, allocates registers and generates assembly for a small
register machine (JSM). A virtual machine inside the same binary runs that assembly and
prints the resulting plain JSON.

```
source.jsonc -> scanner -> parser -> semantic    -> typed IR     -> three-address -> optimiser -> register    -> JSM      -> VM -> JSON
                (Flex)     (Bison)   analysis       (+ folding,     code (TAC),      (CSE, DCE,   allocation     assembly
                tokens     AST       symbol tables  Sethi-Ullman)   basic blocks     jumps)       (linear scan)  (+ peephole)
```

Example input:

```jsonc
// server settings
{
  "host": $env == "prod" ? "api.example.org" : "localhost",
  "port": num($port),
  "url": "http://" + @host + ":" + str(@port),
  "workers": @port > 8000 && $env == "prod" ? 8 : 2
}
```

```sh
$ build/jsonc --run example.jsonc -D env=prod -D port=8443
{
  "host": "api.example.org",
  "port": 8443,
  "url": "http://api.example.org:8443",
  "workers": 8
}
```

Plain JSON is valid JSONC, so `jsonc --run file.json` also checks and normalises an
ordinary JSON file.

**To understand how it works, read [docs/GUIDE.md](docs/GUIDE.md)**: every stage, every
decision and where to learn each topic. [docs/QUIZ.md](docs/QUIZ.md) has questions to
prepare for the defence. [docs/JSM.md](docs/JSM.md) is the target machine reference.

## Requirements

Standard Ubuntu packages:

```sh
sudo apt update
sudo apt install -y build-essential flex bison gdb valgrind git
sudo apt install -y graphviz     # optional: draws the control-flow graph (--dot)
```

## Build

```sh
make            # builds build/jsonc (-O2 -g)
make debug      # clean rebuild with -O0 -g3 and Bison tracing compiled in
make clean      # removes build/
```

## Use

```sh
build/jsonc file.jsonc                   # print JSM assembly
build/jsonc file.jsonc -o file.jsm       # write it to a file
build/jsonc --exec file.jsm -D port=80   # run assembly
build/jsonc --run file.jsonc -D port=80  # compile and run in one step
build/jsonc --help                       # every option
```

See every stage of the compiler with `--tokens`, `--ast`, `--check`, `--ir`, `--tac`,
`--cfg` or `--dot` (Graphviz: `build/jsonc --dot f.jsonc | dot -Tpng -o cfg.png`).
`--stats` shows what the optimiser and register allocator did, `-O0` turns
optimisation off, `-r N` sets the number of machine registers and `--no-sethi-ullman`
turns off Sethi-Ullman ordering.

Exit codes: `0` success, `1` the input was rejected (error printed as
`file:line:col: error: ...`), `2` usage or file error, `3` runtime error in the program.

## Tests

```sh
make test       # about 10 seconds
make memcheck   # the same tests under valgrind (about 7 minutes)
```

`tests/run_tests.sh` checks three folders:

| Folder | Rule | Extra files |
|---|---|---|
| `tests/valid/` | must compile and run with exit 0; the output must also stay the same with `-O0`, `-r 3`, `-r 16` and `--no-sethi-ullman` | `NAME.out`: the exact expected output. `NAME.params`: one `NAME=VALUE` per line |
| `tests/invalid/` | must be rejected with exit 1 | `NAME.expected`: line 1 `LINE:COL` of the first error, line 2 text the message must contain |
| `tests/runtime/` | must compile, then fail with exit 3 when run | `NAME.params` |

To add a test, drop a `.json` or `.jsonc` file (and its extra files) into the right
folder. No registration is needed.

## Folder layout

```
.
├── Makefile            build rules: flex + bison + gcc; all, test, memcheck, debug, clean
├── src/
│   ├── lexer.l         scanner (Flex)
│   ├── parser.y        grammar and AST building (Bison)
│   ├── ast.c           abstract syntax tree
│   ├── symtab.c        symbol tables (hash map per object)
│   ├── sema.c          semantic analysis: duplicate keys, references, types, limits
│   ├── ir.c            typed IR, constant folding, Sethi-Ullman labels
│   ├── tac.c           three-address code generation
│   ├── cfg.c           basic blocks, control-flow graph, liveness
│   ├── opt.c           TAC optimiser: value numbering, dead code, jumps
│   ├── regalloc.c      linear-scan register allocation
│   ├── codegen.c       JSM assembly generation (+ peephole)
│   ├── vm.c            loads and runs JSM assembly
│   ├── eval.c          operator semantics shared by the optimiser and the VM
│   ├── diag.c          error and warning messages
│   ├── util.c          memory, strings, number formatting
│   └── main.c          the driver: command line and the pipeline
├── include/            one header per module
├── tests/              valid/, invalid/, runtime/ and run_tests.sh
├── docs/
│   ├── GUIDE.md        how the compiler is built, and why (start here)
│   ├── QUIZ.md         defence preparation questions with answers
│   ├── JSM.md          the target machine
│   ├── JSONC_team_kickoff.pptx   kickoff slides (from before the decisions)
│   └── tasks/          the original task briefs, now study guides
├── build/              generated files and the binary (git-ignored)
├── CONTEXT.md          project context and the decisions made
└── CLAUDE.md           working rules for AI-assisted sessions
```

## License

GPL-3.0, see [LICENSE](LICENSE).
