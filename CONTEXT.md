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

## 2. Decisions (made 2026-12-14)

The four open decisions were made together, each time choosing the recommended option.
The reasoning is explained in [docs/GUIDE.md](docs/GUIDE.md), section 3.

1. **Semantic rules: strict.** Duplicate keys in one object are errors (the message shows
   both positions; keys are compared after decoding escapes, so `"a"` and `"a"`
   clash). Expressions are type-checked: no implicit conversions, `num()` and `str()`
   convert explicitly. References must exist, point to a string, number, boolean or null,
   and not form a cycle. Number literals must be finite doubles, strings valid UTF-8
   without `\u0000`. Nesting is limited to 1,000 levels. `null` is an ordinary value
   with its own type: it can be stored, compared with `==`/`!=` and referenced, but not
   used in arithmetic.
2. **IR: both.** A typed value tree (references resolved; shared nodes make it a DAG)
   for checking, constant folding and Sethi-Ullman labelling. Then three-address code,
   split into basic blocks with a control-flow graph, for the other optimisations and
   register allocation.
3. **Target: register-machine assembly + VM.** Text assembly for JSM, a small machine
   with N registers (default 4), procedures, stack frames and JSON output instructions
   ([docs/JSM.md](docs/JSM.md)). The same binary contains a VM that runs it and prints
   normalised JSON, so the tests can check the final result.
4. **Expressions: yes.** Arithmetic, comparison, logic and `?:` expressions, references
   to other keys (`@server.port`), run-time parameters (`$port`) and the functions
   `num()` and `str()`. This gives Sethi-Ullman labelling, register allocation and
   activation records real work to do.

**"JSONC" and comments:** `//` and `/* */` comments are allowed. Trailing commas are not
(as in strict JSON). Plain RFC 8259 JSON is always valid input.

## 3. Current state of the repository

- The whole compiler is implemented: scanner, parser, AST, symbol tables, semantic
  analysis, typed IR, constant folding, Sethi-Ullman labelling, three-address code, basic
  blocks and CFG, optimiser (local value numbering, dead code elimination, unreachable
  code and jump simplification), linear-scan register allocation, code generation with a
  peephole pass, and the VM.
- `make test` runs 89 tests (24 valid with checked output, 59 invalid with checked
  error position and message, 6 runtime errors): all pass. `make memcheck` runs the
  same tests under valgrind: no memory errors and no leaks.
- Documentation: [docs/GUIDE.md](docs/GUIDE.md) (how and why), [docs/QUIZ.md](docs/QUIZ.md)
  (defence questions), [docs/JSM.md](docs/JSM.md) (target machine).
- Still to do by the group: the report (6 to 10 pages), the defence slides (at most 7;
  `docs/JSONC_team_kickoff.pptx` is an older kickoff deck that still shows the decisions
  as open), mapping every course module 1 to 7.2 to the code (GUIDE section 22 has the
  topic map; module numbers need the syllabus), and asking the lecturer whether the
  depth of the back-end topics is enough.
