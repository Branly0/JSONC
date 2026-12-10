# T5: Course mapping and lecturer questions

| | |
|---|---|
| **Owner** | |
| **Size** | about one evening, plus contacting the lecturer |
| **You need** | the course slides or syllabus. No code. |
| **Files you change** | `docs/module_mapping.md` (new), `docs/lecturer_questions.md` (new) |
| **Wait for** | nothing, you can start now |

## Why this task matters

Every course module from 1 to 7.2 must appear somewhere in our project. We also can't
design the back end until we know how deep the lecturer wants the back-end topics to go,
because JSON has no arithmetic to optimise or allocate registers for. Your job is to turn
that uncertainty into answers.

## What to do

1. **Module mapping** (`docs/module_mapping.md`). From the course material, list every
   module from 1 to 7.2 in a table:

   | Module | Topic | Where our compiler shows it | Status |
   |---|---|---|---|
   | 3 | Lexical analysis | Flex scanner (`src/lexer.l`) | planned |
   | 4 | Syntax analysis | Bison parser (`src/parser.y`), AST | planned |
   | ... | | | |

   Status is one of: covered, planned, or **gap**. What we know so far: modules 3 and 4
   are the front end. The back-end topics we must place are basic blocks, the
   control-flow graph, three-address code, Sethi-Ullman labelling, register allocation and
   activation records. Mark every gap clearly, because the gaps are the main input for
   open decision 4 (whether we add an expression feature).

2. **Lecturer questions** (`docs/lecturer_questions.md`). Draft them, then show them to
   the lead before sending. A starting list:
   1. JSON has no arithmetic or control flow. How deeply must we demonstrate basic blocks,
      the control-flow graph, three-address code, Sethi-Ullman labelling, register
      allocation and activation records?
   2. May we extend the language with a small feature, such as arithmetic expressions in
      values, so these topics can be shown on real code?
   3. Does "JSONC" mean strict JSON (RFC 8259), or "JSON with Comments" (`//` and
      `/* */` comments, trailing commas)?
   4. Is there a required target output, or do we choose it?
   5. Are there required semantic rules (for example, for duplicate keys), or do we define
      them?
   6. Is there a template, a required structure or a submission format for the report and
      the slides?
   7. Does every member present at the defence? Is grading individual or per group?
   8. Must we use only the C standard library, or may we use other libraries?
   9. What are the deadlines for the repository, the report, the slides and the defence?

3. **Ask.** Send the questions by email or bring them to office hours, whichever the lead
   prefers. Write each answer under its question, with the date. The lead then records
   the resulting decisions in `CONTEXT.md`.

## Done when

- [ ] `module_mapping.md` covers every module from 1 to 7.2, with gaps clearly marked
- [ ] `lecturer_questions.md` has been reviewed by the lead and sent
- [ ] answers are recorded with their dates
- [ ] the PR changes only these two files

## Learn

Enough to understand what you are asking about:
- [Basic block](https://en.wikipedia.org/wiki/Basic_block)
- [Control-flow graph](https://en.wikipedia.org/wiki/Control-flow_graph)
- [Three-address code](https://en.wikipedia.org/wiki/Three-address_code)
- [Sethi–Ullman algorithm](https://en.wikipedia.org/wiki/Sethi%E2%80%93Ullman_algorithm)
- [Register allocation](https://en.wikipedia.org/wiki/Register_allocation)
- [Call stack](https://en.wikipedia.org/wiki/Call_stack): activation records are also
  called stack frames.
- [Symbol table](https://en.wikipedia.org/wiki/Symbol_table)

The standard textbook for all of these is Aho, Lam, Sethi and Ullman,
[*Compilers: Principles, Techniques, and Tools*](https://en.wikipedia.org/wiki/Compilers:_Principles,_Techniques,_and_Tools),
known as "the Dragon Book".
