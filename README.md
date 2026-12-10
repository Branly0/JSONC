# JSONC: a JSON Compiler

University group compiler project (Group 10, topic T10). JSONC is a compiler, written in C
with Flex and Bison, for a JSON-like configuration language. It reads JSON text, checks it,
converts it into a typed internal representation (IR), and produces a target output.

```
Source file -> Front End -> Middle End -> Back End -> Output
               (Flex, Bison,  (semantic      (optimisations,
                AST, errors)   checks, IR)    code generation)
```

> **Status:** environment setup only. The sources in `src/` are throwaway smoke-test
> placeholders that accept nothing but `{}`. See [CONTEXT.md](CONTEXT.md) for the design
> and the open decisions.

## Requirements

Standard Ubuntu packages:

```sh
sudo apt update
sudo apt install -y build-essential flex bison gdb valgrind git
```

## Build and run

```sh
make                         # builds build/jsonc
./build/jsonc file.json      # exit 0 = accepted, 1 = rejected, 2 = usage/IO error
make debug                   # clean rebuild with -g3 and Bison tracing compiled in
make clean                   # removes build/
```

## Tests

```sh
make test
```

This runs `tests/run_tests.sh`:

- every file in `tests/valid/` must be **accepted** (exit code 0)
- every file in `tests/invalid/` must be **rejected** (non-zero exit code, without crashing)

To add a test, drop a `.json` file into the right folder. No registration is needed.

## Folder layout

```
.
├── Makefile           build rules (flex + bison + gcc), targets: all, clean, test, debug
├── src/               hand-written C sources, src/lexer.l (Flex), src/parser.y (Bison)
├── include/           shared C headers
├── tests/
│   ├── valid/         inputs that must be accepted
│   ├── invalid/       inputs that must be rejected
│   └── run_tests.sh   test runner
├── docs/              report, slides, design notes
│   └── tasks/         one brief per team task (start with tasks/README.md)
├── build/             generated files and the binary (git-ignored)
├── CONTEXT.md         project context and open decisions
└── CLAUDE.md          working rules for AI-assisted sessions
```

## License

GPL-3.0, see [LICENSE](LICENSE).
