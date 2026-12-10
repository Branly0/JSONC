# T3: AST module

| | |
|---|---|
| **Owner** | |
| **Size** | about two evenings |
| **You need** | C: structs, unions, `malloc`/`free`, recursion. No Flex or Bison. |
| **Files you change** | `include/ast.h`, `src/ast.c`, `tests/unit/` (new), one new target in `Makefile` |
| **Wait for** | a 30-minute meeting with the lead to agree on `ast.h` |

## Why this task matters

The AST (abstract syntax tree) is the front end's output and the middle end's input. We
show the milestone "nested JSON produces a correct AST" by printing your tree. Because it
is plain C, you can build and test it without the parser. Later, the lead's Bison grammar
calls your functions to build the tree while it parses.

## What the AST must do

- Represent each kind of JSON value: object, array, string, number, true, false, null.
- Store in every node the line and column where it starts. Later error messages need it,
  for example "duplicate key at 7:5".
- Keep object members in source order, each with its key and the key's own position.
- Store values **as written**: the number `1.50` stays the text `"1.50"`. Converting to
  `int` or `double` belongs to the middle end and depends on open decision 1.
- For strings, store the text the scanner hands over, with escapes already decoded. Agree
  this with the lead.
- Own its memory: one call frees the whole tree, including every string.
- Print the tree indented, one node per line, with positions. This is used for debugging
  and for the defence demo. For example, `{ "port": 8080, "tags": ["a", "b"] }` could
  print as:
  ```
  OBJECT 1:1
    MEMBER "port" 1:3
      NUMBER 8080 1:11
    MEMBER "tags" 1:17
      ARRAY 1:25
        STRING "a" 1:26
        STRING "b" 1:31
  ```
  The exact format is up to you and the lead.

## Questions to settle with the lead (bring this list to the meeting)

1. **Node layout.** One struct with a `kind` field and a `union` (a "tagged union", the
   usual C approach), or a separate struct per kind?
2. **Children.** A linked list is easy to append to and needs no `realloc`. A growable
   array gives fast indexing but needs resizing code. Which one?
3. **Strings.** Does `ast_new_string()` copy the text, or take ownership of the string the
   scanner allocated?
4. **Names and print format.** Function names, and the exact print format.

Write the agreed `ast.h` first and get it merged in its own small PR. Then the lead can
write the parser against it while you write `ast.c`.

## What to do

1. Meet the lead, agree on `ast.h`, and open a first PR with it.
2. Write `src/ast.c`: functions to create nodes, add members and elements, free a tree,
   and print a tree.
3. Write `tests/unit/test_ast.c`. It builds the example tree above by hand and prints it.
   Save the correct output as `tests/unit/test_ast.expected`. Add a Makefile target that
   builds the test into `build/` and compares its output:
   ```make
   unit: $(BUILD)/test_ast
   	./$(BUILD)/test_ast | diff - tests/unit/test_ast.expected

   $(BUILD)/test_ast: tests/unit/test_ast.c $(BUILD)/ast.o
   	$(CC) $(CFLAGS) -o $@ $^
   ```
   Add `unit` to the `.PHONY` line. Command lines start with a **tab**, not spaces.
4. Run it under valgrind. You should see "All heap blocks were freed":
   ```sh
   valgrind --leak-check=full ./build/test_ast
   ```
5. Edge cases: an empty object, an empty array, and deep nesting. Build 10,000 nested
   arrays in a loop, print them, and free them. It must not crash.

## Done when

- [ ] `ast.h` agreed with the lead and merged first
- [ ] `ast.c` can create, add, free and print
- [ ] `make unit` builds the test, runs it and compares the output with the expected file
- [ ] valgrind reports no leaks and no errors
- [ ] no warnings with `-Wall -Wextra`

## Learn

Start here:
- [Crafting Interpreters: Representing Code](https://craftinginterpreters.com/representing-code.html):
  what an AST is and why we build one. The examples are in Java; the ideas are the same.
- [Beej's Guide to C](https://beej.us/guide/bgc/): the chapters on structs, pointers and
  manual memory allocation.

Go deeper:
- [Tagged union](https://en.wikipedia.org/wiki/Tagged_union): the standard way to store
  "one of several kinds" in C.
- [Abstract syntax tree](https://en.wikipedia.org/wiki/Abstract_syntax_tree).
- [cJSON](https://github.com/DaveGamble/cJSON): read `cJSON.h` to see how a real C JSON
  library stores its tree. Read it for ideas; don't copy it.
- [Valgrind Quick Start](https://valgrind.org/docs/manual/quick-start.html).
