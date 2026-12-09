# CLAUDE.md

Read [CONTEXT.md](CONTEXT.md) first. It describes the project (JSONC Compiler, Group 10,
T10), the pipeline, the deliverables, the open decisions and the current state of the repo.

## Working rules

- Explain the architectural reasoning BEFORE writing code. The goal is for the group to
  understand why, not only to receive code.
- Do not make the open decisions listed in CONTEXT.md section 2 for the group. Lay out the
  options with trade-offs and wait for a decision.
- Do not implement the real scanner, parser, semantic analysis, IR or code generation
  until asked.
- Keep changes small and say what each file is for.
- The repo is shared with teammates: avoid machine-specific paths and tools. Everything
  must build on a standard Ubuntu setup with gcc, make, flex and bison.
- When a decision is made, record it in CONTEXT.md.

## Practical notes

- Build: `make`; test: `make test`; debug build: `make debug`; clean: `make clean`.
- All generated files (flex/bison output, objects, binary `build/jsonc`) go into `build/`,
  which is git-ignored. Never commit generated C.
- `src/lexer.l`, `src/parser.y` and `src/main.c` are currently throwaway smoke-test
  placeholders (see their banners).
