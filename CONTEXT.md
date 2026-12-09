# JSONC Compiler: Project Context

Group 10, topic T10. This file is the shared memory of the project: what we are
building, what is decided, and what is still open. Update it when a decision is made.

## 1. What we are building

A compiler, written in C with Flex (scanner) and Bison (parser), for a JSON-like
configuration language ("JSONC" = JSON Compiler). It reads JSON text, checks it,
turns it into a typed internal representation (IR), and produces a target output.

Pipeline (each stage's output feeds the next):

```
Source file -> Front End -> Middle End -> Back End -> Output
```

### Front End (our group's main focus: grammar and parsing, course Modules 3 and 4)
- Lexical analysis with Flex: tokens `{ } [ ] : ,`, strings, numbers, `true`, `false`, `null`
- Syntax analysis with Bison: recursive grammar so values can nest
- AST (Abstract Syntax Tree) of the input structure
- Error reporting: malformed input rejected with line and column

### Middle End
- Symbol table, semantic analysis, type checking
- Valid JSON syntax can still break our rules (duplicate keys, wrong types, null handling, invalid values)
- IR: clean typed internal representation of the data, independent of the source text

### Back End
- At least 2 meaning-preserving optimisations
- Code generation from IR to a chosen target output
- Course topics to demonstrate: basic blocks, CFG, three-address code, Sethi-Ullman
  labelling, register allocation, activation records (JSON has no arithmetic, so how
  deep these go is still to be confirmed with the lecturer)
- Integration: one driver program calling all stages, a Makefile, tests with valid and invalid inputs

### Acceptance target
Nested JSON produces a correct AST; malformed input is rejected with its position (line and column).

### Deliverables
- Git repository and README
- Report, 6 to 10 pages
- Slides, at most 7
- Defence: 10 minutes plus 5 minutes of questions
- All course modules 1 to 7.2 must be demonstrated

### Known hard parts
- Deeply nested input (recursion depth, parser stack)
- Duplicate keys
- Accurate error positions

## 2. Open decisions (NOT yet made, decided by the group)

1. **Semantic rules**: duplicate keys, type rules, null handling.
2. **IR design**: typed structure, instruction list, or both.
3. **Target output**: C structs, binary format, stack instructions, normalised JSON, or other.
4. **Expression feature**: whether to add one so that Sethi-Ullman labelling, register
   allocation and activation records can be demonstrated meaningfully.

### Questions to clarify (not decisions, but they affect the grammar)
- In the wider world "JSONC" usually means *JSON with Comments* (allows `//` and `/* */`
  comments and often trailing commas). Here it stands for *JSON Compiler*. Do we accept
  comments or trailing commas, or strict RFC 8259 JSON only? Until decided, the test
  samples avoid both.

## 3. Current state of the repository

- Toolchain and build system are set up (see README.md).
- `src/lexer.l`, `src/parser.y` and `src/main.c` are **throwaway smoke-test placeholders**
  that accept only `{}`. They are marked as such in banners and print a warning at
  runtime. None of the real compiler is implemented yet.
- `make test` therefore fails on the valid samples other than `empty_object.json`.
  That is expected until the real front end exists.
- `tests/invalid/` contains only *syntactically* malformed inputs. Semantically invalid
  inputs (e.g. duplicate keys) will be added once decision 1 is made.
