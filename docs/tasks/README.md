# Team task briefs

> **Update (2026-12-14): the compiler is now fully implemented.** These briefs were
> written before that. Read them as **study guides**: each one explains one part of the
> compiler and links to tutorials for it. Where a brief proposes a convention, the code
> now decides. In particular, a word that starts with a digit runs until the first
> character that is not a letter, digit, `_` or `.` (so `0x1F` is one invalid number,
> reported at its first character). The guide (`../JSONC_Guide.docx`) describes what was
> built and the quiz (`../JSONC_Quiz.docx`) has questions to check your understanding.
> The course mapping of T5 is in the guide, section 22. The lecturer cannot be
> consulted.

Start here. Each task has its own brief in this folder. Read the brief for your task
and the four sections below, which apply to everyone.

## Who does what

| Task | Brief | Owner | Status |
|---|---|---|---|
| Lead: parser, driver, integration, middle and back end | [LEAD.md](LEAD.md) | | in progress |
| T1: Test files | [T1_test_files.md](T1_test_files.md) | | not started |
| T2: Test runner upgrade | [T2_test_runner.md](T2_test_runner.md) | | not started |
| T3: AST module | [T3_ast_module.md](T3_ast_module.md) | | not started |
| T4: Flex scanner | [T4_flex_scanner.md](T4_flex_scanner.md) | | not started |
| T5: Course mapping and lecturer questions | [T5_course_mapping.md](T5_course_mapping.md) | | not started |

Any task that no teammate takes stays with the lead.

## 1. Getting started (everyone)

1. Install the tools (Ubuntu):
   ```sh
   sudo apt update
   sudo apt install -y build-essential flex bison gdb valgrind git
   ```
2. Get the code:
   ```sh
   git clone https://github.com/Branly0/JSONC.git
   cd JSONC
   ```
3. Build and test:
   ```sh
   make
   make test
   ```
4. What you will see today: the code in `src/` is a **throwaway placeholder** that only
   accepts `{}`. `make test` prints `Result: 5 passed, 3 failed`. That is expected until
   the real parser exists. It is not a problem with your setup.
5. Read [CONTEXT.md](../../CONTEXT.md) (10 minutes): what we are building, and which
   decisions are still open. Don't make those decisions in your code; ask the lead.

## 2. How to hand in work

One branch per task, then a pull request (PR) that the lead reviews and merges.

```sh
git switch main
git pull
git switch -c t1-test-files            # use your task number and a short name
# ... do the work ...
git add tests/valid/number_negative_zero.json
git commit -m "Add number edge-case tests"
git push -u origin t1-test-files
```

Then open a pull request into `main` on GitHub.

Rules:

- Only change the files listed in your brief. If you need to touch anything else, ask
  the lead first.
- Make small commits with messages that say what changed.
- Before you open the PR, check that `make` builds with **no warnings** and that
  `make test` has no new failures caused by your change.
- Never commit `build/` or generated files. `.gitignore` already excludes them.
- Put open questions in the PR description. Don't guess.

## 3. Shared conventions (proposal: the lead confirms before T1, T2 and T4 start)

These rules let T1 (tests), T2 (runner) and T4 (scanner) work at the same time and still
agree with each other.

1. **Exit codes.** `0` means the input was accepted. `1` means it was rejected. `2` means
   a usage or file error. A crash is always a bug, even on bad input.
2. **Error messages** go to stderr in the same format gcc uses, so editors can jump to the
   position:
   ```
   <file>:<line>:<column>: error: <message>
   tests/invalid/missing_comma.json:3:3: error: expected ',' or '}'
   ```
3. **Counting.** Lines and columns start at 1. A tab counts as one column. Columns count
   bytes, so `é` (2 bytes in UTF-8) counts as 2.
4. **Which position.** Report the start of the **first wrong token**. A token is:
   - one of `{ } [ ] : ,`
   - a string, from its opening `"`. A bad escape, a line break inside the string, or a
     missing closing quote is reported at that opening `"`.
   - a number-like word: the longest run of `0-9 - + . e E`. So `01`, `1.`, `.5` and `+1`
     are each one wrong token.
   - a letter word: the longest run of letters. So `tru`, `True` and `NaN` are each one
     wrong token.
   - any other single character, such as `'`, `#` or `/`.

   If the file ends while more was expected (an empty file, an unclosed bracket), the
   position is just after the last character.
5. **Only the first error counts.** Tests check only the first error. Reporting more is
   optional.

Why this rule: a test writer can apply it by hand, and a Flex scanner produces it
naturally, because Flex always takes the longest match.

## 4. Learning resources for everyone

- **Git:** [Pro Git](https://git-scm.com/book/en/v2), chapters 1 to 3, and
  [GitHub flow](https://docs.github.com/en/get-started/using-github/github-flow)
  (branches and pull requests).
- **C:** [Beej's Guide to C Programming](https://beej.us/guide/bgc/).
- **Make:** [Makefile Tutorial by Example](https://makefiletutorial.com/).
- **JSON:** the whole syntax on one page at [json.org](https://www.json.org/json-en.html).
- **Debugging:** [Beej's Quick Guide to GDB](https://beej.us/guide/bggdb/) and the
  [Valgrind Quick Start](https://valgrind.org/docs/manual/quick-start.html).
- **Compilers, gently:** [Crafting Interpreters](https://craftinginterpreters.com/), free
  online. Its examples are in Java, but the ideas are the same.
