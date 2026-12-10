# T2: Test runner upgrade

| | |
|---|---|
| **Owner** | |
| **Size** | about one evening |
| **You need** | basic Bash. You'll learn valgrind as you go. |
| **Files you change** | `tests/run_tests.sh`, one new target in `Makefile`, the "Tests" section of `README.md` |
| **Wait for** | the lead to confirm the [shared conventions](README.md#3-shared-conventions-proposal-the-lead-confirms-before-t1-t2-and-t4-start), especially the error format |

## Why this task matters

Today `tests/run_tests.sh` only checks whether a file is accepted or rejected. Our
milestone also needs the error reported **at the right position**. Deep nesting is a
known hard part, and that is where memory bugs hide. Your work makes both checks
automatic, so nobody has to check them by hand.

## What to do

1. **Position check.** For each `tests/invalid/NAME.json` that has a `NAME.expected` file
   (one line, `line:column`):
   - take the first line of the compiler's stderr that contains `error:`
   - the test passes only if that line contains `:line:column:`. For example, if the
     expected position is `3:3`, look for `:3:3:`.
   - when the test fails, print the expected and the actual position
   - if there is no `.expected` file, keep today's behaviour: any rejection passes

2. **`make memcheck`.** Run every test file under valgrind:
   ```sh
   valgrind -q --leak-check=full --error-exitcode=99 build/jsonc FILE
   ```
   `--error-exitcode=99` lets you tell a memory error (exit code 99) apart from a normal
   rejection (exit code 1). A file passes memcheck when the exit code is neither 99 nor
   128 or higher (a crash). A suggested design: add a `--memcheck` option to
   `run_tests.sh`, plus a Makefile target that calls it:
   ```make
   memcheck: $(TARGET)
   	bash tests/run_tests.sh --memcheck $(TARGET)
   ```
   Add `memcheck` to the `.PHONY` line. In a Makefile, the command line must start with a
   **tab**, not spaces.

3. **Test your runner before the real compiler exists.** Make a fake compiler that always
   reports position 3:3:
   ```sh
   cat > /tmp/fakejsonc <<'EOF'
   #!/usr/bin/env bash
   echo "$1:3:3: error: fake error" >&2
   exit 1
   EOF
   chmod +x /tmp/fakejsonc
   bash tests/run_tests.sh /tmp/fakejsonc
   ```
   Invalid files whose `.expected` says `3:3` must pass, and every other `.expected` must
   fail. If T1 hasn't added `.expected` files yet, create one or two locally for testing,
   but don't commit them, because they belong to T1.

4. **Keep it portable.** Use plain Bash and standard tools (`grep`, `sed`) only. Run
   ShellCheck and fix what it reports:
   ```sh
   sudo apt install -y shellcheck
   shellcheck tests/run_tests.sh
   ```

5. **Update the docs.** Update the comment at the top of `run_tests.sh` and the "Tests"
   section of `README.md`.

Good to know: valgrind reports about 16 KB as "still reachable" even on the placeholder.
That is Flex's input buffer, which is only freed when the driver calls `yylex_destroy()`.
It does not count as an error with the flags above. Tell the lead it's there.

## Done when

- [ ] invalid tests that have a `.expected` file check the position; tests without one behave as today
- [ ] failures print the expected and the actual position
- [ ] `make memcheck` runs every test under valgrind and fails on memory errors
- [ ] tested with the fake compiler
- [ ] `shellcheck` reports nothing
- [ ] the PR changes only the files listed at the top

## Learn

Start here:
- [BashGuide](https://mywiki.wooledge.org/BashGuide): read the parts on quoting,
  conditionals and loops.
- [Valgrind Quick Start](https://valgrind.org/docs/manual/quick-start.html): a 5-minute
  read.

Go deeper:
- [ShellCheck](https://www.shellcheck.net/): paste your script in, or install it as
  shown above.
- [Memcheck manual](https://valgrind.org/docs/manual/mc-manual.html): the leak kinds
  ("definitely lost" versus "still reachable").
- [Makefile Tutorial](https://makefiletutorial.com/): targets and phony targets.
- [Flex FAQ: the 16 KB "leak"](https://www.cs.virginia.edu/~cr4bd/flex-manual/Memory-leak-_002d-16386-bytes-allocated-by-malloc_002e.html):
  why it appears, and that `yylex_destroy()` fixes it.
