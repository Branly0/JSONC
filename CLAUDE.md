# CLAUDE.md

Read [CONTEXT.md](CONTEXT.md) first. It describes the project (JSONC Compiler, Group 10,
T10), the pipeline, the deliverables, the decisions made and the current state of the repo.
[docs/source/GUIDE.md](docs/source/GUIDE.md) explains how every stage of the compiler works
(the Word version, `docs/JSONC_Guide.docx`, is built from it: see
[docs/source/README.md](docs/source/README.md)). Documents for the user are delivered as
Word files.

## Working rules

- Explain the architectural reasoning BEFORE writing code. The goal is for the group to
  understand why, not only to receive code.
- Do not make new design decisions for the group (for example a change to the language,
  the semantic rules, the IR or the target). Lay out the options with trade-offs and wait
  for a decision.
- Keep changes small and say what each file is for.
- The repo is shared with teammates: avoid machine-specific paths and tools. Everything
  must build on a standard Ubuntu setup with gcc, make, flex and bison.
- When a decision is made, record it in CONTEXT.md.
- Every change must keep `make test` passing; add a test for every bug fixed or feature
  added. Run `make memcheck` before handing in.

## Practical notes

- Build: `make`; test: `make test`; under valgrind: `make memcheck`; debug build:
  `make debug`; clean: `make clean`.
- All generated files (flex/bison output, objects, binary `build/jsonc`) go into `build/`,
  which is git-ignored. Never commit generated C.
- Each stage can be inspected: `build/jsonc --tokens|--ast|--check|--ir|--tac|--cfg FILE`.
