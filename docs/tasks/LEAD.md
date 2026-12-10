# Lead: parser, driver, integration, and the rest

| | |
|---|---|
| **Owner** | |
| **Size** | the rest of the project |
| **Files you change** | `src/parser.y`, `src/main.c`, `CONTEXT.md`, plus the files of any task brief not given to a teammate |

## Your role

You own the critical path: scanner → parser → AST → driver. Nothing after the front end
can start until that works, so keep it in your hands. You also keep the team unblocked:
agree interfaces early, review pull requests quickly, and write decisions down.

Any task (T1 to T5) that no teammate takes is yours. Read its brief.

## Week 1: unblock the team, in this order

1. **Share the repo.** Push to GitHub and add your teammates as collaborators (Settings →
   Collaborators). Fill in the owners in [README.md](README.md#who-does-what).
2. **Confirm the conventions.** Confirm or change the
   [shared conventions](README.md#3-shared-conventions-proposal-the-lead-confirms-before-t1-t2-and-t4-start)
   (error format, positions, exit codes). T1, T2 and T4 depend on them.
3. **Agree the interfaces.**
   - Scanner (with T4, or yourself): the token names, the value type of STRING and
     NUMBER, `yylloc`, and how the scanner reports an error.
   - AST (with T3): `ast.h`. T3's brief lists the questions to settle.
4. **Commit `parser.y` early.** Include the real `%token` list and `%locations`; the
   grammar can stay a stub for now. This unblocks the scanner work.
5. **Lecturer.** Review T5's lecturer questions, then send them.

## Your own build work

1. **Grammar (`src/parser.y`).** The json.org railroad diagrams translate almost one to
   one into Bison rules: value, object, members, member, array, elements. Points to get
   right:
   - **Left recursion for lists.** Write a list as `members: members ',' member`, not the
     other way round. Bison parses left recursion in constant stack space; right recursion
     uses stack in proportion to the length of the list.
   - **Nesting limit.** Bison's parser stack is limited to 10,000 entries by default
     (`YYMAXDEPTH`). Every level of nesting uses stack, so very deep input stops with
     "memory exhausted". Deep nesting is a known hard part. Decide whether to raise the
     limit or turn it into a clear error message.
   - **Error messages.** `%define parse.error detailed` gives messages like
     "unexpected X, expecting Y". It needs Bison 3.6 or newer; Ubuntu 22.04 and later ship
     3.8.
   - **AST.** Rule actions call T3's AST functions. `$$` is the node being built, and
     `@1`, `@$` are the positions the scanner fills in.
2. **Driver (`src/main.c`).**
   - Parse the file. Add `--ast` to print the tree and `--tokens` to print the tokens.
   - Print errors in the agreed format and use the agreed exit codes.
   - Call `yylex_destroy()` at the end so valgrind is clean.
   - `make debug` compiles Bison's tracing code in and defines `JSONC_DEBUG`. Set
     `yydebug = 1` under `#ifdef JSONC_DEBUG` to switch tracing on.
3. **Retire the placeholder.** Remove the smoke-test banners and the runtime warning, and
   update "Current state" in `CONTEXT.md`.
4. **Review every PR:**
   - it builds with no warnings
   - `make test` shows no new failures
   - valgrind is clean (`make memcheck`, once T2 is merged)
   - it only touches the files in its brief

## Later (waits for the open decisions)

- Suggested order: the lecturer's answers (T5), then decision 4 (expressions or not),
  then decisions 2 (IR) and 3 (target), then decision 1 (semantic rules). Decision 4 comes
  first because it changes what the IR and the target must be able to express.
- Middle end: symbol table, semantic checks, typed IR.
- Back end: at least two optimisations, code generation, and the course topics.
- Report (6 to 10 pages), slides (at most 7), and a defence rehearsal.

## Learn

Start here:
- [Bison manual: Infix Calc](https://www.gnu.org/software/bison/manual/html_node/Infix-Calc.html):
  a complete small grammar.
- [Bison's lexcalc example](https://github.com/akimd/bison/tree/master/examples/c/lexcalc):
  Flex and Bison wired together, with locations and detailed errors.
- [A Compact Guide to Lex & Yacc](https://www.epaperpress.com/lexandyacc/) by Tom Niemann.

Bison manual topics you will need:
- [Locations](https://www.gnu.org/software/bison/manual/html_node/Locations.html) and
  [Location Tracking Calc](https://www.gnu.org/software/bison/manual/html_node/Location-Tracking-Calc.html)
- [Recursive rules](https://www.gnu.org/software/bison/manual/html_node/Recursion.html):
  why left recursion.
- [The error reporting function `yyerror`](https://www.gnu.org/software/bison/manual/html_node/Error-Reporting-Function.html)
- [Debugging your parser](https://www.gnu.org/software/bison/manual/html_node/Debugging.html)
  and [Tracing](https://www.gnu.org/software/bison/manual/html_node/Tracing.html)
- [The full Bison manual](https://www.gnu.org/software/bison/manual/)

The bigger picture:
- [Crafting Interpreters: Parsing Expressions](https://craftinginterpreters.com/parsing-expressions.html)
- [Beej's Quick Guide to GDB](https://beej.us/guide/bggdb/) and the
  [full GDB manual](https://sourceware.org/gdb/current/onlinedocs/gdb.html/)
- For the back-end topics, see the links in [T5](T5_course_mapping.md#learn).
