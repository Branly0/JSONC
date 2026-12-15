# How the JSONC compiler is built: the complete guide

This guide explains the whole project: what the compiler does, every stage of it, every
design decision and why it was made, how the scanner rules, grammar rules and type rules
are written, the problems we hit, how the project was produced step by step, and where
to learn each topic. It is written for whoever presents and defends the project
(Group 10, course CENP4111 Compiler Design, Department of Computer Engineering, College
of Technology, The University of Bamenda), assuming basic C but no compiler knowledge.

**How to read it.**
- *30 minutes:* sections 1, 3, 21 and 26, then the "In one sentence" line at the top of
  each stage section (5 to 18).
- *Before the defence:* everything, with a terminal open. Every section has
  **Try it** commands; run them, because seeing the output of each stage is the fastest
  way to understand it. Then test yourself with the quiz (JSONC_Quiz.docx).
- Build first: `make`. All commands below assume you are in the repository root.
- Appendix A is the reference of the target machine, JSM.

---

## Contents

1. [The big picture](#1-the-big-picture)
2. [Why C, Flex and Bison](#2-why-c-flex-and-bison)
3. [The design decisions](#3-the-design-decisions)
4. [The JSONC language](#4-the-jsonc-language)
5. [Stage 1: the scanner (Flex)](#5-stage-1-the-scanner-flex)
6. [Stage 2: the parser (Bison)](#6-stage-2-the-parser-bison)
7. [The abstract syntax tree](#7-the-abstract-syntax-tree)
8. [Stage 3: semantic analysis and symbol tables](#8-stage-3-semantic-analysis-and-symbol-tables)
9. [Stage 4: the typed IR](#9-stage-4-the-typed-ir)
10. [Optimisation 1: constant folding on the IR](#10-optimisation-1-constant-folding-on-the-ir)
11. [Sethi-Ullman labelling](#11-sethi-ullman-labelling)
12. [Three-address code](#12-three-address-code)
13. [Basic blocks, the control-flow graph and liveness](#13-basic-blocks-the-control-flow-graph-and-liveness)
14. [Optimisation 2: the TAC optimiser](#14-optimisation-2-the-tac-optimiser)
15. [Register allocation](#15-register-allocation)
16. [Code generation and activation records](#16-code-generation-and-activation-records)
17. [The virtual machine](#17-the-virtual-machine)
18. [The driver, error messages and exit codes](#18-the-driver-error-messages-and-exit-codes)
19. [The build system](#19-the-build-system)
20. [Testing](#20-testing)
21. [Problems we hit and how we fixed them](#21-problems-we-hit-and-how-we-fixed-them)
22. [Course topics: where each one is shown](#22-course-topics-where-each-one-is-shown)
23. [Walkthrough: adding a feature from end to end](#23-walkthrough-adding-a-feature-from-end-to-end)
24. [Where to learn each step, and where the techniques come from](#24-where-to-learn-each-step-and-where-the-techniques-come-from)
25. [Glossary](#25-glossary)
26. [How the project was produced, step by step](#26-how-the-project-was-produced-step-by-step)
27. [What is left to do](#27-what-is-left-to-do)

Appendix A. The JSM machine reference

---

## 1. The big picture

### 1.1 What the compiler does

`jsonc` reads a **JSONC** file: JSON plus comments, expressions, references to other keys
(`@port`) and run-time parameters (`$env`). It checks it, translates it to assembly for a
small register machine called **JSM**, and can run that assembly to print plain JSON.

```jsonc
// tests/valid/running_example.jsonc
{
  "port": num($port) + 1,     // a parameter, converted to a number
  "url": "http://" + $host + ":" + str(@port),
  "big": @port > 1000 && $env == "prod"
}
```

```sh
$ build/jsonc --run tests/valid/running_example.jsonc -D port=8080 -D host=example.org -D env=prod
{
  "port": 8081,
  "url": "http://example.org:8081",
  "big": true
}
```

Think of it like a C compiler: the `.jsonc` file is the program, the JSM assembly is the
machine code, `-D` gives the program its input, and the JSON is the program's output.
The same `.jsm` file can be run again with other parameters without compiling again.

### 1.2 The pipeline

Every stage reads the previous stage's data structure and produces a new one:

| # | Stage | Reads | Produces | File | See it with |
|---|---|---|---|---|---|
| 1 | Scanner | characters | tokens | `src/lexer.l` | `--tokens` |
| 2 | Parser | tokens | abstract syntax tree (AST) | `src/parser.y`, `src/ast.c` | `--ast` |
| 3 | Semantic analysis | AST | checked, typed AST + symbol tables | `src/sema.c`, `src/symtab.c` | `--check` |
| 4 | IR lowering | typed AST | typed IR tree (DAG) | `src/ir.c` | `--ir` |
| 5 | IR optimisation | IR | folded IR, Sethi-Ullman labels | `src/ir.c` | `--ir` |
| 6 | TAC generation | IR | three-address code, one procedure per object/array | `src/tac.c` | `--tac` |
| 7 | CFG + TAC optimisation | TAC | basic blocks, CFG, optimised TAC | `src/cfg.c`, `src/opt.c` | `--cfg`, `--stats` |
| 8 | Register allocation | TAC | a register or frame slot per temporary | `src/regalloc.c` | `--stats` |
| 9 | Code generation | TAC + allocation | JSM assembly text | `src/codegen.c` | (default output) |
| 10 | VM | JSM assembly | JSON | `src/vm.c` | `--run`, `--exec` |

The **front end** is stages 1 to 3 (it understands the source text). The **middle end**
is stages 4 to 7 (it works on a representation that no longer depends on the text). The
**back end** is stages 8 to 10 (it knows about the target machine).

`src/main.c` (the **driver**) calls the stages in order. If a stage finds errors, the
driver stops and later stages never see bad input.

### 1.3 Source file map

| File | Lines | What it does |
|---|---|---|
| `src/lexer.l` | 369 | Flex scanner: tokens, positions, string decoding, nesting limit |
| `src/parser.y` | 261 | Bison grammar, operator precedence, AST building, syntax errors and recovery |
| `src/ast.c` | 279 | AST nodes: constructors, printing, freeing |
| `src/symtab.c` | 87 | hash table from key to number (FNV-1a, open addressing) |
| `src/sema.c` | 351 | duplicate keys, reference resolution, type checking, limits |
| `src/ir.c` | 390 | typed IR, constant folding, Sethi-Ullman labels |
| `src/tac.c` | 320 | three-address code generation |
| `src/cfg.c` | 227 | basic blocks, control-flow graph, liveness analysis |
| `src/opt.c` | 418 | local value numbering, unreachable code, jumps, dead code |
| `src/regalloc.c` | 154 | linear-scan register allocation |
| `src/codegen.c` | 218 | JSM assembly, spill code, peephole optimisation |
| `src/vm.c` | 739 | JSM loader, interpreter and JSON writer |
| `src/eval.c` | 119 | what every operator computes (shared by optimiser and VM) |
| `src/diag.c` | 53 | `file:line:col: error:` messages |
| `src/util.c` | 225 | memory helpers, growing strings, number formatting |
| `src/main.c` | 307 | command line and pipeline |
| `include/*.h` | | one header per module: the interface between stages |

5,168 lines of C, Flex and Bison in total (plus 183 lines of test runner). The headers are short and say what each module promises;
reading `include/` first is a good way to understand the structure.

---

## 2. Why C, Flex and Bison

### 2.1 C
The course requires C. It also fits a compiler well: we control every byte of memory,
the program is fast, and the result runs anywhere `gcc` runs. The price is that we must
manage memory by hand: every `malloc` needs exactly one `free`. That is why `make
memcheck` runs every test under **valgrind**, which reports memory errors and leaks.

We use **C11** (`-std=c11`) with `-Wall -Wextra`, so the compiler warns about suspicious
code. The build has zero warnings.

### 2.2 Flex (scanner generator)
A scanner turns characters into tokens. Writing one by hand means writing many `if`
statements and character loops. With Flex we write **regular expressions** instead, and
Flex turns them into a fast **finite automaton** (a DFA) in C. Each rule is one line,
easy to read and to change.
*Alternative:* a hand-written scanner. It gives more control, but it is longer and easier
to get wrong. Flex is also what the course teaches (Lex is the original tool).

### 2.3 Bison (parser generator)
A parser checks that the tokens follow the grammar and builds the tree. With Bison we
write the grammar in BNF-like rules, and Bison builds an **LALR(1)** parser: a table-driven
machine that reads tokens left to right with one token of lookahead.
*Why not hand-written recursive descent?* It works well (many real compilers use it),
but with Bison the grammar *is* the code: the rules in `parser.y` are the grammar we put
in the report, and Bison proves it has no ambiguity (it reports **conflicts**). Operator
precedence is declared in 8 lines instead of a function per level.
*Alternatives:* ANTLR (Java-based, LL(*)), PEG parser generators. Bison is the course
tool and the standard on Linux.

### 2.4 Our own machine (JSM) instead of x86
Generating real x86 assembly would mean calling conventions, an assembler, a linker and
different behaviour on different machines. A small machine of our own keeps all the
course topics (registers, spills, procedures, activation records) but is simple, fully
documented (Appendix A), the same on every computer, and checks itself while it
runs: it reports a read of an empty register or a jump to a missing label. Real compilers
use the same idea: Java compiles to the JVM, C# to .NET's CIL, and WebAssembly is a
virtual instruction set.

### 2.5 Tools around the code
`make` builds only what changed; `bash` runs the tests; `valgrind` checks memory; `gdb`
debugs; `git` keeps the history. All are standard Ubuntu packages, so the project builds
the same way on any Ubuntu machine.

---

## 3. The design decisions

The project brief left four questions open. For each one the options were compared with
their trade-offs and one was chosen before any real code was written; the choices are
recorded in `CONTEXT.md` in the repository.

### Decision 1: semantic rules (chosen: **strict**)

| Option | Effect |
|---|---|
| **Strict** (chosen) | Duplicate keys are errors; types are checked; references must exist and must not form cycles |
| Lenient | Duplicate keys give a warning and the last one wins (what most JSON libraries do) |
| Strict + same-type arrays | Every array must hold one type of value |

*Why strict:* RFC 8259 says object names "SHOULD be unique" but does not say what happens
when they are not, and real parsers disagree (first wins, last wins, or error). For
a configuration file a duplicate key is almost always a mistake, so an error is the safest
answer, and it shows off the symbol table. Same-type arrays were rejected because ordinary
JSON like `[1, "two", null]` is valid and common.

The full list of rules:
- **Duplicate keys** in one object are an error. The message shows both positions.
  Keys are compared *after* decoding escapes, so `"a"` and `"a"` are the same key.
  The same key in *different* objects is fine (each object is its own scope).
- **Types:** no implicit conversions. `1 + "x"` is an error; write `str(1) + "x"` or
  `1 + num("x")`. Every operator's rule is in section 8.4.
- **References** (`@a.b[0]`) must lead to an existing key or index, must point to a
  string, number, boolean or null (not to an object or array), and must not depend on
  themselves (no cycles).
- **Numbers:** a literal must fit in a double (`1e999` is an error).
- **Strings** must be valid UTF-8 and may not contain `\u0000`.
- **null** is an ordinary value with its own type: it can be stored, referenced and
  compared with `==` and `!=`, but not used in arithmetic.
- **Limits:** nesting at most 1,000 levels; expressions at most 2,000 levels deep and
  100,000 operations after following references (section 8.6).

### Decision 2: IR design (chosen: **both**)

| Option | Good for | Problem |
|---|---|---|
| Typed tree only | type checking, folding | no three-address code, basic blocks or CFG to show |
| Instruction list only | CFG, register allocation | types are hard to see and check |
| **Both** (chosen) | each job uses the right form | two representations to write |

*Why both:* trees are best for anything that follows the structure of expressions:
types, constant folding and Sethi-Ullman labels. A list of simple instructions is best
for anything about the order of execution: basic blocks, the CFG, liveness and register
allocation. Real compilers do the same: GCC has GENERIC/GIMPLE then RTL, and LLVM has
the Clang AST then LLVM IR.

### Decision 3: target output (chosen: **register-machine assembly + VM**)

| Option | Problem |
|---|---|
| C source | gcc would redo register allocation, so ours could not be seen |
| Normalised JSON only | no code generation at all |
| Stack-machine bytecode | a stack machine has no registers: no register allocation, no Sethi-Ullman |
| **Register machine + VM** (chosen) | |

*Why:* it is the only option where every back-end topic of the course does real work:
registers that run out (spills), Sethi-Ullman ordering that saves registers, procedures
with activation records. The VM in the same binary means `make test` checks the *final
result* of the generated code, not just that some text was printed.

### Decision 4: an expression feature (chosen: **yes**)

Plain JSON has no computation: every value is a constant. Then there is nothing to
optimise, no registers to allocate and nothing for Sethi-Ullman to order. So we added a
small expression language to JSON: arithmetic, comparisons, logic, `?:`, references and
parameters. Without parameters (`$name`), the optimiser could compute *every* expression
at compile time and the back end would only ever load constants. Parameters are values
known only at run time, so real code must be generated for them.

### The name "JSONC" and comments
Outside this course, "JSONC" usually means *JSON with Comments* (used by VS Code's
configuration files). We accept both comment styles (`//` and `/* */`) but **not**
trailing commas, so any strict JSON file is also valid JSONC and a JSONC file without
extensions is valid JSON.

---

## 4. The JSONC language

### 4.1 Tokens

| Token | Written as | Notes |
|---|---|---|
| whitespace | space, tab, `\n`, `\r` | the four JSON whitespace characters only |
| comments | `// to end of line`, `/* ... */` | block comments may span lines; they do not nest |
| punctuation | `{ } [ ] ( ) : , ? @ .` | |
| operators | `+ - * / % < <= > >= == != && \|\| !` | |
| literals | `true false null` | lowercase only |
| number | `0`, `-12`, `3.5`, `1e-5`, `2.5E+3` | JSON syntax: no leading zeros, no `+`, no `.5`, no `1.`, no hex |
| string | `"text"` | JSON escapes: `\" \\ \/ \b \f \n \r \t \uXXXX`; no raw control characters or newlines |
| parameter | `$name` | letters, digits, `_`; not starting with a digit |
| identifier | `num`, `str`, a key after `@` | |

### 4.2 Grammar

In BNF (this is exactly what `src/parser.y` implements):

```text
document ::= value
value    ::= object | array | expr
object   ::= "{" "}" | "{" members "}"
members  ::= STRING ":" value | members "," STRING ":" value
array    ::= "[" "]" | "[" elements "]"
elements ::= value | elements "," value
expr     ::= STRING | NUMBER | "true" | "false" | "null" | PARAM
           | ref | call | "(" expr ")"
           | "-" expr | "!" expr
           | expr binop expr
           | expr "?" expr ":" expr
binop    ::= "+" | "-" | "*" | "/" | "%" | "<" | "<=" | ">" | ">=" | "==" | "!=" | "&&" | "||"
ref      ::= "@" path
path     ::= IDENT | STRING | "[" NUMBER "]"
           | path "." IDENT | path "." STRING | path "[" NUMBER "]"
call     ::= IDENT "(" ")" | IDENT "(" args ")"
args     ::= expr | args "," expr
```

Note that objects and arrays are *values* but not *expressions*: you cannot write
`1 + {}`. Expressions compute strings, numbers, booleans and null only.

### 4.3 Types

Five value types: **number** (64-bit IEEE 754 double), **string** (UTF-8), **boolean**,
**null**, and the two containers **object** and **array**. The checker uses a sixth,
internal type, *error*, for an expression that already has an error (section 8.5).

### 4.4 Operators, from loosest to tightest binding

| Level | Operators | Associativity | Operand types → result |
|---|---|---|---|
| 1 | `c ? a : b` | right | c boolean; a and b the same type → that type |
| 2 | `\|\|` | left | boolean, boolean → boolean (short-circuit) |
| 3 | `&&` | left | boolean, boolean → boolean (short-circuit) |
| 4 | `==` `!=` | left | two values of the same type → boolean |
| 5 | `<` `<=` `>` `>=` | left | two numbers or two strings → boolean |
| 6 | `+` `-` | left | `+`: two numbers → number, two strings → string (joined); `-`: numbers |
| 7 | `*` `/` `%` | left | numbers → number (`%` keeps the sign of the left side) |
| 8 | `-x` `!x` | (prefix) | `-`: number; `!`: boolean |

So `2 + 3 * 4` is 14, `10 - 3 - 2` is 5, and `true || false && false` is true. Arithmetic
follows IEEE 754 exactly, like `double` in C: `0.1 + 0.2` is `0.30000000000000004`, and
`1 / 0` is infinity, which cannot be written as JSON and so becomes a runtime error when
it is output.

### 4.5 References

`@path` is the value of another key, starting from the root of the document:

```jsonc
{
  "server": { "host": "example.org", "ports": [80, 443] },
  "tls_port": @server.ports[1],        // 443
  "my key": "x",
  "quoted": @"my key",                 // keys with spaces need quotes
  "forward": @later * 2,               // references may point forward
  "later": 21
}
```

In a top-level array, `@[0]` is the first element. A reference must end at a string,
number, boolean or null.

### 4.6 Parameters and functions

- `$name` is a **run-time parameter**, given as `-D name=VALUE`. It is always a
  *string* (command-line values are text); convert with `num($port)`.
- `num(s)`: string → number. The text must be a JSON number; spaces around it are
  allowed. Otherwise it is a runtime error.
- `str(x)`: number or boolean → string. Numbers use the shortest form that reads back
  exactly (`str(0.1)` is `"0.1"`).

### 4.7 Output

The program prints the document as JSON with two-space indentation: every expression is
replaced by its value and comments are gone. The layout is exactly what JavaScript's
`JSON.stringify(value, null, 2)` produces. Number output: integers below 10^15 are
printed without exponent; other numbers use the shortest text that reads back as the
same double (`1e-5`, `1e+21`, `0.30000000000000004`).

---

## 5. Stage 1: the scanner (Flex)

**In one sentence:** the scanner reads characters and groups them into **tokens**
(the "words" of the language), each with its line and column.

### 5.1 What a Flex file looks like

`src/lexer.l` has three parts separated by `%%`:

```text
%{
   C code copied to the top of the generated scanner (includes, helper functions)
%}
%option noyywrap nounput noinput never-interactive
INT      (0|[1-9][0-9]*)          <- named patterns ("definitions")
%%
pattern     { C action: runs when the pattern matches; usually "return TOKEN;" }
%%
C code copied to the end (here: lexer_begin, lexer_end, lexer_dump_tokens)
```

Flex turns this into `build/lexer.c`, which contains the function `yylex()`. The
parser calls `yylex()` every time it needs the next token.

### 5.2 How a rule is written

A rule is a **regular expression** and a C action. The syntax used in our file:

| Syntax | Meaning | Example from lexer.l |
|---|---|---|
| `"text"` | exactly this text | `"<="` |
| `[abc]`, `[a-z]` | one character from a set | `[0-9]` |
| `[^abc]` | one character not in the set | `[^\n]` |
| `x*` `x+` `x?` | zero or more, one or more, optional | `[0-9]*` |
| `(x\|y)` | x or y | `(0\|[1-9][0-9]*)` |
| `{NAME}` | a named pattern from the definitions | `{INT}{FRAC}?{EXP}?` |
| `.` | any character except newline | the last catch-all rule |
| `<<EOF>>` | end of the input | sets the EOF position |

Our number rule, built from three definitions, is exactly the JSON number syntax
(without the sign: `-` is the minus operator, and the parser glues it back on, see 6.6):

```lex
INT      (0|[1-9][0-9]*)        /* 0, or a non-zero digit then digits: no "01" */
FRAC     (\.[0-9]+)             /* a dot needs at least one digit: no "1." */
EXP      ([eE][-+]?[0-9]+)
%%
{INT}{FRAC}?{EXP}?              { yylval.text = xstrdup(yytext); return TOK_NUMBER; }
```

`yytext` is the matched text and `yylval` carries the token's value to the parser.

### 5.3 The two rules that decide every match

When several patterns could match, Flex uses:
1. **Longest match:** the pattern that matches the most characters wins.
2. **First rule:** if two patterns match the same length, the one written first wins.

These two rules explain most of our scanner:
- `<=` is one token, not `<` then `=`: the two-character rule matches more.
- `true` matches both the `"true"` rule and the identifier rule `{IDENT}`, with the same
  length. `"true"` is written first, so it wins. But `trueish` is longer as an
  identifier, so it becomes the identifier `trueish`, and the parser reports
  *unknown word 'trueish'*.
- `01`: the number rule can only match `0` (one character), but the catch-all rule
  `[0-9][0-9A-Za-z_.]*` matches `01` (two characters), so the longer rule wins and we
  report *invalid number '01'* instead of two confusing tokens `0` and `1`. The same rule
  catches `0x1F`, `1.` and `12abc`.

### 5.4 Positions: line and column

Error messages need positions, so every token records where it starts. Flex runs the
macro `YY_USER_ACTION` before every action; ours calls `update_location()`, which
stores the start position in `yylloc` (Bison's location variable) and then advances the
current line and column over the matched text. Lines and columns start at 1, a column
counts bytes, and a tab counts as one column. The `<<EOF>>` rule sets the position just
after the last character, so *unexpected end of file* points at a real place.

### 5.5 Strings

The pattern `\"(\\.|[^"\\\n])*\"` means: a quote, then any number of either *a backslash
and one character* or *a character that is not a quote, backslash or newline*, then a
quote. That finds the end of the string correctly even with `\"` inside. Then
`decode_string()` turns the escapes into bytes:
- `\n`, `\t` and the others become the real characters;
- `\u00e9` becomes the UTF-8 bytes of é; a **surrogate pair** like `\ud83d\ude00`
  (how JSON writes characters above U+FFFF, here 😀) is combined into one character, and
  a lone surrogate is an error;
- raw bytes must form valid **UTF-8**, and raw control characters (like a tab) must be
  escaped.

If anything is wrong, the error points at the exact bad character, not at the opening
quote: `"ab\x"` reports the column of `\x`.

### 5.6 Comments

`"//"[^\n]*` is easy: two slashes, then everything up to the newline. The block comment
is the hardest regular expression in the file:

```lex
"/*"([^*]|"*"+[^*/])*"*"+"/"
```

Read it as: `/*`, then any number of *(a character that is not `*`)* or *(one or more
stars followed by a character that is neither `*` nor `/`)*, then one or more stars and
`/`. This handles `/* ** */` and `/** stars **/` correctly, which the naive `"/*".*"*/"`
does not (`.*` is greedy and would run to the *last* `*/` in the file). A `/*` that
matches no full comment hits the next rule, `"/*"`, and reports *unterminated comment*.

### 5.7 Nesting limit

Each `{`, `[` and `(` increases a counter, and each closing bracket decreases it. Above
1,000 the scanner reports *nesting is deeper than 1000 levels*. Why the scanner? Because
it sees the brackets *before* the parser has built anything, so very deep input is
stopped before it can use up memory or overflow the C stack in the later recursive
stages. Bison's parser stack is also limited (to 10,000 by default), so without our
limit deep input would end with Bison's less helpful *memory exhausted*.

### 5.8 Errors in the scanner

A lexical error (bad character, bad number, unterminated string) prints the message and
returns the special token `YYerror`. Bison then stops *without* printing a second,
confusing "syntax error" message. Example messages:

```text
f.json:1:2: error: unexpected character ''' (strings use double quotes)
f.json:1:7: error: invalid number '01'
f.json:1:7: error: unknown word 'None' (did you mean 'null'?)
```

A lexical error does not end the scan: the parser's error recovery (section 6.7) skips to
the next `,` or closing bracket, so several bad tokens in one file are all reported. Two
errors are **fatal** and stop at once: an unterminated `/*` comment (everything after it
is inside the comment) and nesting deeper than 1,000 levels.

### 5.9 From regular expressions to an automaton

Flex does not try the patterns one by one. It builds one machine that recognises all of
them at the same time, in three steps (the Dragon Book, sections 3.6 to 3.9):
1. each pattern becomes a small **NFA** (nondeterministic finite automaton) by
   **Thompson's construction**, and the NFAs are joined into one;
2. the **subset construction** turns the NFA into a **DFA** (deterministic: exactly one
   next state for each character), where each DFA state stands for a set of NFA states;
3. the DFA's transition table is compressed and written into `build/lexer.c`.

Our scanner in numbers (`flex -v -o /dev/null src/lexer.l`):

| | Count |
|---|---|
| rules (patterns with actions) | 29 |
| NFA states | 188 |
| DFA states | 65 |

At run time, `yylex()` walks the DFA one character at a time and remembers the last
accepting state it passed; when no move is possible it goes back to that point. That is
exactly the **longest match** rule of 5.3, and it costs constant time per character.

**Try it:**
```sh
build/jsonc --tokens tests/valid/comments.jsonc
build/jsonc --check tests/invalid/lex_bad_escape.json
```

**Learn more:** the flex manual pages [Patterns](https://www.cs.virginia.edu/~cr4bd/flex-manual/Patterns.html)
and [How the input is matched](https://www.cs.virginia.edu/~cr4bd/flex-manual/Matching.html);
[Crafting Interpreters: Scanning](https://craftinginterpreters.com/scanning.html);
[Regular expression](https://en.wikipedia.org/wiki/Regular_expression),
[Thompson's construction](https://en.wikipedia.org/wiki/Thompson%27s_construction),
[Powerset (subset) construction](https://en.wikipedia.org/wiki/Powerset_construction);
the Dragon Book, chapter 3 (section 3.5 is about Lex; 3.6 to 3.9 build the automata).

---

## 6. Stage 2: the parser (Bison)

**In one sentence:** the parser checks that the tokens form a valid document according
to the grammar, and builds the abstract syntax tree.

### 6.1 Grammars

A **context-free grammar** is a set of rules. Each rule says how a **nonterminal** (a
name for a structure, like `object`) can be made from **terminals** (tokens, like `'{'`)
and other nonterminals. A recursive rule (a structure that contains itself, like
`value → array → elements → value`) is what lets values nest to any depth. Regular
expressions cannot do this; that is why scanning and parsing are two separate stages.

### 6.2 How a Bison rule is written

```yacc
object
    : '{' '}'               { $$ = ast_new_object(at(@1)); }
    | '{' members '}'       { $$ = $2; $$->pos = at(@1); }
    ;
```

- `object :` starts the rule; `|` separates alternatives; `;` ends it.
- `'{'` is a single-character token; `members` is another nonterminal.
- The C code in `{ }` is the **semantic action**. It runs when the rule is recognised.
- `$1`, `$2`, … are the values of the parts on the right (here `$2` is the members
  node); `$$` is the value of the left side (what this rule produces).
- `@1` is the **location** of the first part (line and column, from `yylloc`).

Values have types, declared with `%union` (a token's text is a `char *`, a structure is
an `AstNode *`) and `%token <text> STRING` / `%type <node> value`.

### 6.3 How the parser works (LALR(1))

Bison builds a **shift-reduce** parser. It keeps a stack. For each token it does one of:
- **shift:** push the token on the stack;
- **reduce:** the top of the stack matches the right side of a rule, so pop those parts,
  run the action, and push the left side.

It decides which by looking at the state it is in and **one token of lookahead**
(the "(1)" in LALR(1)). For `{ "a": 1 }`: shift `{`, shift `"a"`, shift `:`, shift `1`,
reduce `NUMBER → expr`, reduce `expr → value`, reduce `STRING ':' value → members`,
shift `}`, reduce `'{' members '}' → object`. Bison computes the state tables when it
builds the parser; at run time parsing is a simple loop over the table.

If the grammar is **ambiguous** (some input could be parsed in two ways), the tables
have a **conflict**: a state where both shifting and reducing are possible. Bison reports
every conflict it cannot resolve. Our grammar has **no unresolved conflicts**. The
expression rules are ambiguous on purpose, and the precedence declarations of 6.4 resolve
those conflicts (section 6.9 gives the numbers), so every input has exactly one parse.

### 6.4 Precedence and associativity

The expression rules `expr: expr '+' expr | expr '*' expr | ...` are ambiguous on
purpose: `1 + 2 * 3` could be `(1 + 2) * 3` or `1 + (2 * 3)`. Instead of rewriting the
grammar into many levels (term, factor, …), we tell Bison how to resolve it:

```yacc
%right '?' ':'
%left OR
%left AND
%left EQ NE
%left '<' LE '>' GE
%left '+' '-'
%left '*' '/' '%'
%precedence '!' UMINUS
```

Lines further **down** bind **tighter**. `%left` means `a - b - c` is `(a - b) - c`;
`%right` means `a ? b : c ? d : e` is `a ? b : (c ? d : e)`. Unary minus uses the same
`'-'` token as subtraction, so its rule says `%prec UMINUS` to take the tighter
precedence: `-2 * 3` is `(-2) * 3`.

### 6.5 Left recursion

```yacc
members
    : STRING ':' value
    | members ',' STRING ':' value    /* left recursive: members comes first */
    ;
```

With **left** recursion, Bison reduces after every member, so the stack stays small
however many members an object has. Right recursion (`STRING ':' value ',' members`)
would push every member before reducing anything, so an object with 100,000 members
would need a stack 100,000 entries deep. Bison's manual recommends left recursion for
lists for this reason.

### 6.6 Negative numbers

JSON has negative numbers (`-12`) but our scanner returns `-` and `12` separately,
because `-` is also an operator (`a - 12`). The parser puts them back together: the rule
for unary minus checks whether its operand is a number literal, and if so makes one
literal `-12` instead of a negation node. `- -5` stays a negation of `-5`.

### 6.7 Syntax error messages

```yacc
%define parse.error detailed
```

makes Bison list what it expected: `unexpected string, expecting '}' or ','`. Our
`yyerror()` adds the position of the unexpected token. Examples:

```text
missing_comma.json:3:3: error: unexpected string, expecting '}' or ','
unclosed_brace.json:3:1: error: unexpected end of file, expecting '}' or ','
syn_trailing_comma_object.json:1:9: error: unexpected '}', expecting string
```

The position rule is always the same: **the start of the first token that cannot fit**.
For a missing comma that is the next key, not the end of the previous line, because
the parser only knows something is wrong when it sees the next key.

**Error recovery.** A parser that stops at the first error makes you fix one mistake,
recompile, find the next, and so on. Ours reports every independent error in one run,
using Bison's **panic-mode** recovery. The grammar has four extra rules with the special
token `error`:

```yacc
members  : ... | error            { $$ = ast_new_object(at(@1)); }
               | members ',' error { $$ = $1; }
elements : ... | error            { $$ = ast_new_array(at(@1)); }
               | elements ',' error { $$ = $1; }
```

When a token does not fit, Bison reports it, then **pops its stack** until it reaches a
state where `error` can be shifted (inside the nearest object or array), and **skips
tokens** until one can follow the error rule: a `,` or the closing bracket. Parsing
continues from there. To avoid a cascade, Bison stays quiet until three tokens have been
shifted after an error.

```text
$ build/jsonc --check tests/invalid/syn_recovery_multiple_errors.jsonc
...:5:3: error: unexpected string, expecting '}' or ','      <- missing comma
...:6:14: error: unexpected ']'                               <- trailing comma in [1, 2,]
...:7:12: error: unexpected ','                               <- "d": 1 + ,
```

Three rules keep this honest:
- **Lexical errors recover too.** The scanner returns the token `YYerror`; Bison treats it
  as a syntax error that has already been reported, and recovers silently
  (`tests/invalid/syn_recovery_lexical_errors.json` reports a bad escape and two bad
  numbers).
- **Fatal errors stop.** After an unterminated comment or a nesting overflow the scanner
  reports end of input, because nothing after that point can be trusted.
- **A document with any error is rejected.** Recovery only finds *more* errors; the
  driver never runs semantic analysis on a repaired tree. After 20 errors the report
  stops (`MAX_REPORTED_ERRORS` in `src/diag.c`).

In the actions, an error found *inside* a rule (an unknown word, an array index that is
not a whole number) uses `YYERROR`, which starts recovery like a syntax error. Only the
nesting limit uses `YYABORT`, which stops parsing for good.

### 6.8 Memory when parsing fails

When Bison stops on an error, half-built tree pieces are still on its stack. The
`%destructor` declaration tells Bison how to free each kind of value it throws away, so
no memory leaks even on bad input. `make memcheck` checks this for every invalid test.

**Try it:**
```sh
build/jsonc --ast tests/valid/arithmetic.jsonc      # see the precedence in the tree
build/jsonc --check tests/invalid/missing_comma.json
build/jsonc --check tests/invalid/syn_recovery_multiple_errors.jsonc   # three errors, one run
make debug && JSONC_TRACE=1 build/jsonc --check tests/valid/empty_object.json  # trace
make clean && make                                                   # back to the normal build
```

**Learn more:** Bison manual: [Infix Calc](https://www.gnu.org/software/bison/manual/html_node/Infix-Calc.html),
[Precedence](https://www.gnu.org/software/bison/manual/html_node/Precedence.html),
[Shift/Reduce](https://www.gnu.org/software/bison/manual/html_node/Shift_002fReduce.html),
[The Algorithm](https://www.gnu.org/software/bison/manual/html_node/Algorithm.html),
[Recursive rules](https://www.gnu.org/software/bison/manual/html_node/Recursion.html),
[Locations](https://www.gnu.org/software/bison/manual/html_node/Locations.html),
[Destructor declaration](https://www.gnu.org/software/bison/manual/html_node/Destructor-Decl.html),
[Error Recovery](https://www.gnu.org/software/bison/manual/html_node/Error-Recovery.html),
[Understanding (the .output report)](https://www.gnu.org/software/bison/manual/html_node/Understanding.html);
[LALR parser](https://en.wikipedia.org/wiki/LALR_parser);
[Crafting Interpreters: Parsing Expressions](https://craftinginterpreters.com/parsing-expressions.html);
the Dragon Book, chapter 4 (section 4.1.4 covers error recovery, 4.6 and 4.7 build the
LR and LALR tables, 4.8 covers ambiguous grammars and precedence, 4.9 covers Yacc).

### 6.9 The parser in numbers

The Makefile asks Bison for a report of the automaton it built:
`build/parser.output` (open it with any text editor after `make`). It lists every
grammar rule, every state with its items, and every conflict with how it was resolved.

| | Count |
|---|---|
| grammar rules (rule 0, `$accept: document $end`, is added by Bison) | 54 |
| terminals (token kinds) | 35 |
| nonterminals | 12 |
| LALR(1) states | 95 |
| shift/reduce conflicts resolved by precedence | 224 (143 as reduce, 81 as shift) |
| unresolved conflicts | 0 |

Two resolved conflicts, read from the report. In **state 73** the parser has
`expr '+' expr` on its stack (rule 29) and must decide what to do with the next token:

```text
Conflict between rule 29 and token '*' resolved as shift ('+' < '*').
Conflict between rule 29 and token '+' resolved as reduce (%left '+').
```

With `*` next, it could reduce the `+` now or shift the `*`; `*` binds tighter, so Bison
shifts, and `1 + 2 * 3` becomes `1 + (2 * 3)`. With another `+` next it reduces, because
`+` is left-associative: `1 + 2 + 3` becomes `(1 + 2) + 3`.

**FIRST and FOLLOW** sets, which the table construction uses, for the core JSON part of
the grammar (the Dragon Book, 4.4.2):

| Nonterminal | FIRST | FOLLOW |
|---|---|---|
| `document` | `{ [ STRING NUMBER true false null PARAM @ IDENT ( - !` | `$end` |
| `value` | same as `document` | `, } ] $end` |
| `object` | `{` | `, } ] $end` |
| `members` | `STRING` | `, }` |
| `array` | `[` | `, } ] $end` |
| `elements` | same as `value` | `, ]` |

FOLLOW(`members`) is `, }`: after the members of an object comes either another member
or the end of the object. That is exactly what the error message *expecting '}' or ','*
says: Bison prints the tokens that are allowed in the state where the error occurred.


---

## 7. The abstract syntax tree

**In one sentence:** the AST is the structure of the document without the punctuation:
one node per object, array, value or operator, each with its source position.

`include/ast.h` defines one struct for every node, a **tagged union**: a `kind` field
says which kind of node it is (`AST_OBJECT`, `AST_BINARY`, …), and a `union` holds the
fields for that kind (an object's members, a binary node's operator and two children).

```text
$ build/jsonc --ast tests/valid/running_example.jsonc     # first member shown
OBJECT 1:1
  MEMBER "port" 2:3
    BINARY + 2:22
      CALL num 2:11
        PARAM $port 2:15
      NUMBER 1 2:24
```

Why "abstract"? The `( )`, `,`, `:` and comments are gone: the tree shape already says
what they said. `(2 + 3) * 4` and `2 + 3 * 4` have different trees but no parenthesis
nodes.

Every node keeps its **position**, so every later error message (a type error in stage
3, a warning in stage 5) can still point at the source. Later stages also write into
the node: semantic analysis fills in its `type`.

**Ownership:** a node owns its children. `ast_free()` on the root frees the whole tree
(and the symbol tables attached to objects).

**Learn more:** [Abstract syntax tree](https://en.wikipedia.org/wiki/Abstract_syntax_tree),
[Tagged union](https://en.wikipedia.org/wiki/Tagged_union),
[Crafting Interpreters: Representing Code](https://craftinginterpreters.com/representing-code.html).

---

## 8. Stage 3: semantic analysis and symbol tables

**In one sentence:** semantic analysis finds the errors that the grammar cannot see
(duplicate keys, wrong types, broken references) and gives every expression a type.

A grammar only describes *shape*. `{"a": 1, "a": 2}` and `{"a": 1 + "x"}` have a
perfectly good shape, but they break our rules. That needs information the parser does
not keep: which keys exist, and what type each value has.

### 8.1 Pass 1: scopes and symbol tables

Each object is a **scope** (its own set of names). `build_scopes()` walks the tree and
gives each object a **symbol table** that maps each key to its member number. Inserting
a key that is already in the table fails, and that is how a duplicate is found:

```text
sem_duplicate_key_nested.json:5:5: error: duplicate key "port" in the same object
sem_duplicate_key_nested.json:3:5: note: "port" was first defined here
```

The table (`src/symtab.c`) is a **hash table** with **open addressing**: the key's
FNV-1a hash picks a slot in an array; if the slot is taken, try the next one. Lookup and
insert take constant time on average, so checking an object with *n* keys costs O(n),
not the O(n²) of comparing every key with every other key. The table doubles in size
when it is three-quarters full, so there is always a free slot nearby.

### 8.2 Pass 2: resolving references

`@server.ports[1]` is resolved by starting at the root object, looking up `server` in
its symbol table, then `ports` in that object's table, then index 1 in the array. Each
failure has its own message, pointing at the part of the path that failed:

```text
error: @s.port: there is no key "port" here
error: @l[2]: index 2 is out of range (the array has 2 elements)
error: @o[0]: cannot index an object with [0]
error: @s refers to an object; a reference must point to a string, number, boolean or null
```

### 8.3 Cycles

`{"a": @b + 1, "b": @a + 1}` has no possible value. Type checking is a **depth-first
search**, and each node has a state: *not checked*, *in progress*, *done*. Following a
reference checks its target first. If the target is still *in progress*, we have come
back to a node we are in the middle of checking: a cycle.

```text
sem_ref_cycle.jsonc:3:8: error: circular reference: @a depends on its own value
```

This is the standard three-colour cycle detection used for topological sorting. A
reference to a node that is *done* just reuses its type, so each node is checked once
even if it is referenced many times.

### 8.4 How the type rules are written

Each rule says: *if the operands have these types, the result has this type;
otherwise report this error*. In textbook notation (`e : T` means "e has type T"):

```text
 a : number   b : number          a : string   b : string          c : boolean   a : T   b : T
 ───────────────────────          ───────────────────────          ─────────────────────────────
   a + b : number                   a + b : string                       c ? a : b : T
```

In the code, each rule is a few lines of C in `check_binary()` and its siblings:

```c
case OP_ADD:
    if (tl == TY_NUMBER && tr == TY_NUMBER) return TY_NUMBER;
    if (tl == TY_STRING && tr == TY_STRING) {
        n->as.binary.op = OP_CAT;      /* '+' on strings joins them */
        return TY_STRING;
    }
    diag_error(n->pos, "operator '+' cannot join a %s and a %s (use str() ...)", ...);
    return TY_ERROR;
```

Note that the checker *rewrites* `+` on strings into a separate operator, `OP_CAT`, so
the later stages never need to look at types to know which operation to do. Generating
`cat` instead of `add` is a decision made once, here.

All the rules:

| Expression | Rule |
|---|---|
| literal | its own type; `$name` is a string |
| `@path` | the type of the target value |
| `a + b` | number + number → number; string + string → string |
| `a - b`, `a * b`, `a / b`, `a % b` | number, number → number |
| `a < b` (and `<=`, `>`, `>=`) | two numbers or two strings → boolean |
| `a == b`, `a != b` | same type on both sides → boolean |
| `a && b`, `a \|\| b` | boolean, boolean → boolean |
| `!a` | boolean → boolean |
| `-a` | number → number |
| `c ? a : b` | c boolean, a and b the same type → that type |
| `num(a)` | string → number |
| `str(a)` | number or boolean → string |

### 8.5 Avoiding cascades of errors

When an operand already has an error, its type is the internal type `error`, and every
rule above silently returns `error` again instead of reporting. So `(1 + "x") * 2`
gives one message (about the `+`), not two. After 20 errors the report stops. The
size limit (8.6) is reported once.

### 8.6 Limits

References can make a small file describe a huge computation:

```jsonc
{ "a0": num($x), "a1": @a0 + @a0, "a2": @a1 + @a1, ... "a29": @a28 + @a28 }
```

Each key doubles the size of the previous one, so `a29` stands for about a billion
operations: the same trick as the **billion laughs** attack on XML. The checker
computes, for every expression, its **expanded size** and depth *after following
references*, and rejects anything over 100,000 operations or 2,000 levels
(`tests/invalid/sem_expansion_too_large.jsonc`). These limits also guarantee that the
later stages, which are recursive, cannot overflow the C stack.

**Try it:**
```sh
build/jsonc --check tests/invalid/sem_duplicate_key_escaped.json
build/jsonc --check tests/invalid/sem_ref_cycle.jsonc
build/jsonc --check tests/invalid/sem_param_is_string.jsonc
```

**Learn more:** [Symbol table](https://en.wikipedia.org/wiki/Symbol_table),
[Open addressing](https://en.wikipedia.org/wiki/Open_addressing),
[Fowler–Noll–Vo hash function](https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function),
[Topological sorting](https://en.wikipedia.org/wiki/Topological_sorting) (the DFS
algorithm), [Billion laughs attack](https://en.wikipedia.org/wiki/Billion_laughs_attack),
[Crafting Interpreters: Hash Tables](https://craftinginterpreters.com/hash-tables.html)
and [Resolving and Binding](https://craftinginterpreters.com/resolving-and-binding.html);
the Dragon Book, sections 2.7 (symbol tables) and 6.5 (type checking).

---

## 9. Stage 4: the typed IR

**In one sentence:** the IR is a clean, typed copy of the program in which references
are gone and every node carries its type.

`ir_lower()` copies the checked AST into `IrNode`s. The differences from the AST:
- every node has a **type** (`number`, `string`, …), shown after the colon below;
- a **reference disappears**: `@port` becomes a pointer to the IR node of the value of
  `port`. Two references to the same key point to the *same* node, so the IR is not a
  tree but a **DAG** (directed acyclic graph). Acyclic, because cycles were rejected in
  stage 3;
- `+` on strings is already `++` (concatenation);
- source details (comments, parentheses, how a number was written) are gone.

```text
$ build/jsonc --ir tests/valid/running_example.jsonc      # "url" shown
  "url":
    ++ : string
      ++ : string
        ++ : string
          "http://" : string
          param $host : string
        ":" : string
      str : string
        + : number                 <- this is @port: the same node as the value of "port"
          num : number
            param $port : string
          1 : number
```

Why a separate IR and not just the AST? The AST describes the *text* (it has `REF`
nodes and parentheses positions, and will change if the syntax changes). The IR describes
the *meaning*. The optimiser and code generator work only on the IR, so the syntax can
change without touching them.

---

## 10. Optimisation 1: constant folding on the IR

**In one sentence:** any expression whose operands are all known at compile time is
computed by the compiler and replaced by its result.

`ir_fold()` walks the IR bottom up:
- **Constant folding:** `2 * 3 + 4` becomes `10`; `"a" + "b"` becomes `"ab"`;
  `str(42)` becomes `"42"`; `5 > 3 ? "x" : "y"` becomes `"x"`.
- **Algebraic identities** that hold for *every* double: `x * 1`, `1 * x` and `x / 1`
  become `x`; `x - 0` becomes `x`; `--x` and `!!x` become `x`; `"" ++ x` and `x ++ ""`
  become `x`.
- **Short-circuit folding:** `false && x` becomes `false`, `true || x` becomes `true`,
  `true && x` becomes `x`, and `x && true` becomes `x`.

**Why is `x + 0` not simplified?** Because it is *not* always `x`: with IEEE 754
doubles, `-0 + 0` is `+0`, and JSON can print the difference (`-0` vs `0`). An
optimisation must preserve the meaning for *every* input, including the strange ones.
`x * 0` is not `0` either (`inf * 0` is NaN). These are the kind of details a reviewer
asks about.

**How we guarantee folding is correct:** the folder calls `eval_op()` from
`src/eval.c`, the *same function* the VM calls when it runs the program. A folded value
is therefore bit-for-bit the value the program would have computed.

**Errors stay errors:** `1 / 0` folds to infinity, which cannot be printed as JSON. The
compiler does *not* turn this into a compile error. It warns, and still generates code
that fails at run time:

```text
const.jsonc:2:9: warning: this value is infinite; JSON cannot represent it, so the program will fail when it runs
```

If it were an error, the same file would compile with `-O0` but not with `-O1`, so the
optimiser would change the meaning of the program.

**Try it:**
```sh
build/jsonc --ir tests/valid/arithmetic.jsonc          # everything folded
build/jsonc -O0 --ir tests/valid/arithmetic.jsonc      # nothing folded
build/jsonc --stats tests/valid/arithmetic.jsonc > /dev/null
```

**Learn more:** [Constant folding](https://en.wikipedia.org/wiki/Constant_folding),
[IEEE 754](https://en.wikipedia.org/wiki/IEEE_754),
[What Every Computer Scientist Should Know About Floating-Point Arithmetic](https://docs.oracle.com/cd/E19957-01/806-3568/ncg_goldberg.html).

---

## 11. Sethi-Ullman labelling

**In one sentence:** Sethi-Ullman numbers tell us how many registers each expression
needs, and evaluating the hungrier operand first saves registers.

### 11.1 The idea

To compute `a - b * c`, the machine needs the operands in registers. Two orders:
- **left first:** load `a` (1 register held), then compute `b * c` (2 more) → **3**
  registers at the peak;
- **hungrier side first:** compute `b * c` (2 registers, the result in 1), then load `a`
  (1 more) → **2** registers at the peak.

### 11.2 The labelling rule

Every node gets a **label**: the number of registers needed to evaluate it without
spilling.

```text
leaf (constant or parameter):       label = 1
unary operator:                     label = label of the operand
binary operator, labels l1 and l2:  label = max(l1, l2)   if l1 ≠ l2
                                    label = l1 + 1        if l1 = l2
```

Why `+1` when they are equal? Whichever side goes first, its result must be held in a
register while the other side, which needs just as many, is computed.

Example, `a - b * c` (each leaf is `num($x)`, label 1):

```text
          -  (2)                   b * c: labels 1 and 1 → equal → 2
        /     \                    a - (b*c): labels 1 and 2 → different → max = 2
    a (1)     * (2)
             /   \
          b (1)  c (1)
```

**When generating code** (stage 6), for each binary node we evaluate the child with the
larger label first. The labels are printed as comments in `--tac`.

### 11.3 Our extensions

The classic algorithm is for arithmetic trees. Our language also has `&&`, `||` and
`?:`, which must keep their left-to-right order (short-circuit). They cannot be
reordered, so they get labels that describe their fixed order:
- `a && b`, `a || b`: `max(la, lb + 1)`. The result register is held while `b` runs.
- `c ? a : b`: `max(lc, la, lb + 1)`.

**Is reordering always allowed?** For the *result*, yes: `+`, `*`, comparisons and the
others have no side effects. The only visible difference is *which* runtime error you
see when both operands would fail (two missing parameters). Like C, the language does
not define the evaluation order of operands, only of `&&`, `||` and `?:`.

### 11.4 It works: the numbers

The example above as a file, `su.jsonc` containing `{ "v": num($a) - num($b) * num($c) }`,
compiled for 4 registers (2 for temporaries):

```text
$ build/jsonc --stats su.jsonc > /dev/null
  ... 19 instructions ..., 0 spilled temporaries
$ build/jsonc --no-sethi-ullman --stats su.jsonc > /dev/null
  ... 21 instructions ..., 1 spilled temporaries
```

Without Sethi-Ullman order, `a` is computed first and has to wait in memory
(`st [fp+0]` … `ld`) while `b * c` uses both registers.

For the deeper expression in `tests/valid/sethi_ullman.jsonc` it is 0 spills against 4.

**Learn more:** [Sethi–Ullman algorithm](https://en.wikipedia.org/wiki/Sethi%E2%80%93Ullman_algorithm);
the Dragon Book, section 8.10 ("Optimal Code Generation for Expressions", which calls the
labels *Ershov numbers*); the original paper: R. Sethi and J. D. Ullman, "The Generation
of Optimal Code for Arithmetic Expressions", *Journal of the ACM* 17(4), 1970.

---

## 12. Three-address code

**In one sentence:** three-address code (TAC) is a list of tiny instructions, each with
at most one operator: `t3 = t1 + t2`.

### 12.1 Why

A machine cannot evaluate `"http://" + $host + ":" + str(@port)` in one step. TAC
breaks every expression into steps, and gives every intermediate result a name: a
**temporary** (`t0`, `t1`, …). We have unlimited temporaries; mapping them onto the
few real registers is the job of register allocation (section 15).

### 12.2 The instructions

| TAC | Meaning |
|---|---|
| `t = 5`, `t = "x"`, `t = true`, `t = null` | load a constant |
| `t = param "name"` | read a run-time parameter |
| `t = a` | copy |
| `t = a OP b`, `t = OP(a)` | one operator |
| `L0:` | label |
| `goto L0`, `iffalse t goto L0`, `iftrue t goto L0` | jumps |
| `begin object`, `key "k"`, `emit t`, `end object`, `begin array`, `end array` | output |
| `call p2` | run the procedure for a nested object or array |

### 12.3 Lowering expressions

The running example's first key, `"port": num($port) + 1`:

```text
   1      key "port"
   2      t0 = param "port"
   3      t1 = num(t0)
   4      t2 = 1
   5      t3 = t1 + t2
   6      emit t3        ; Sethi-Ullman label 2
```

### 12.4 Lowering `&&`, `||` and `?:` with jumps

`&&` must not evaluate its right side when the left is false (that is what lets
`false && num($missing) > 0` run without the parameter). So it becomes jumps:

```text
"big": @port > 1000 && $env == "prod"       (from --tac running_example.jsonc)

  16      key "big"
  17      t20 = 1000
  18      t21 = t3 > t20         ; left side (t3 is @port, already computed)
  19      t15 = t21              ; result = left
  20      iffalse t21 goto L0    ; false? then that is the answer: skip the right side
  21      t22 = param "env"      ; right side
  22      t23 = "prod"
  23      t24 = t22 == t23
  24      t15 = t24              ; result = right
  25  L0:
  26      emit t15        ; Sethi-Ullman label 3
```

`c ? a : b` is similar: `iffalse c goto Lelse`, the code for `a`, `goto Lend`,
`Lelse:`, the code for `b`, `Lend:`.

### 12.5 One procedure per object and array

Each object and array becomes its own **procedure** (`p1`, `p2`, …) that writes it, and
a nested container is a `call`. `main` calls the procedure for the whole document. This
is a design choice: it gives the back end real procedure calls, so activation records
(section 16) do real work, and the call stack mirrors the nesting of the document.

**Try it:**
```sh
build/jsonc -O0 --tac tests/valid/running_example.jsonc       # as generated
build/jsonc --tac tests/valid/running_example.jsonc           # after optimisation (section 14)
```

**Learn more:** [Three-address code](https://en.wikipedia.org/wiki/Three-address_code),
[Short-circuit evaluation](https://en.wikipedia.org/wiki/Short-circuit_evaluation);
the Dragon Book, sections 6.2 (three-address code) and 6.6 (control flow and
short-circuit code).

---

## 13. Basic blocks, the control-flow graph and liveness

**In one sentence:** a basic block is a run of instructions that always executes from
start to end, and the control-flow graph (CFG) shows which block can run after which.

### 13.1 Finding basic blocks

The classic **leader** algorithm. An instruction is a *leader* (starts a new block) if:
1. it is the first instruction, or
2. it is a label (something can jump to it), or
3. it comes right after a jump (`goto`, `iffalse`, `iftrue`).

Each block runs from one leader up to the next.

### 13.2 Edges

A block's **successors** are where control can go next: the target of its jump, and the
next block if it can fall through (an `iffalse` has both, a `goto` only its target).

```text
$ build/jsonc --cfg tests/valid/running_example.jsonc
proc p1    ; object at 1:1, 3 basic blocks
  B0  (instructions 0-20)  -> B2 B1        <- ends with "iffalse": two ways out
  B1  (instructions 21-24)  -> B2          <- the right side of &&
  B2  (instructions 25-27)  -> exit
```

`build/jsonc --dot FILE | dot -Tpng -o cfg.png` draws it (needs `graphviz`). A block
that cannot be reached from the entry can never run: the optimiser deletes it.

### 13.3 Liveness

A temporary is **live** at a point if its current value may still be used later. This
is what both dead code elimination and register allocation need. It is computed
**backwards** over the CFG, with the classic data-flow equations:

```text
out[B] = union of in[S] for every successor S of B
in[B]  = use[B] ∪ (out[B] − def[B])
```

`use[B]` = temporaries read in B before being written; `def[B]` = temporaries written in
B. Repeat until nothing changes (a *fixpoint*). Our code always jumps forward, so one or
two rounds are enough, but the loop is the general algorithm. Only temporaries used in
more than one block need this; inside a block a single backward scan is enough.

**Learn more:** [Basic block](https://en.wikipedia.org/wiki/Basic_block),
[Control-flow graph](https://en.wikipedia.org/wiki/Control-flow_graph),
[Live-variable analysis](https://en.wikipedia.org/wiki/Live-variable_analysis),
[Data-flow analysis](https://en.wikipedia.org/wiki/Data-flow_analysis);
the Dragon Book, sections 8.4 (basic blocks and flow graphs) and 9.2 (data-flow
analysis, with live variables in 9.2.5).

---

## 14. Optimisation 2: the TAC optimiser

**In one sentence:** `src/opt.c` removes repeated computations, useless copies, code
that can never run and results that are never used, and repeats until nothing changes.

The brief asks for at least two meaning-preserving optimisations. We have constant
folding on the IR (section 10), the four passes below, and the peephole pass (16.3).

### 14.1 Local value numbering (LVN)

Inside each basic block, give every *value* a number. Two instructions that compute the
same operator on the same value numbers compute the same value. A hash table maps
`(operator, value number of a, value number of b)` to a value number. One pass over the
block does several optimisations at once:
- **common subexpression elimination (CSE):** the second `t12 = t10 + t11` that
  computes the same value as `t3` becomes a copy `t12 = t3`;
- **copy propagation:** later uses of `t12` read `t3` directly, so the copy becomes
  unused;
- **constant folding** on TAC (after propagation, more operands may be constants);
- **branch folding:** `iffalse` on a known constant becomes a `goto` or disappears;
- **commutativity:** `a + b` and `b + a` get the same number (for `+`, `*`, `==`, `!=`;
  but not for string `++`, since `"a" ++ "b"` ≠ `"b" ++ "a"`).

In the running example, `@port` appears three times. With `-O0` it is computed three
times; with `-O1`, LVN finds the copies and the dead code pass removes them:

```text
-O0:  t12 = t10 + t11      (recompute num($port) + 1)        -O1:  t13 = str(t3)
      t13 = str(t12)                                                (reuse t3)
```

`--stats` reports: *6 common subexpressions, 7 copies propagated, 8 dead instructions
removed*.

**Constants are not shared (rematerialisation).** If `1` appears five times, LVN could
reuse the first temporary holding `1`. But that keeps that temporary alive (in a register)
across all five uses, which causes spills. Loading a constant again costs one
instruction; a spill costs a store and a load. So constants keep their value numbers
(folding still sees them) but are always reloaded. This was a real bug: a 2.8 MB test
file had 7,507 spills, and after the fix it had none (section 21).

### 14.2 Unreachable code
Blocks that the CFG shows cannot be reached from the entry are deleted (for example
the `else` branch after branch folding decided the condition).

### 14.3 Jump simplification
A jump to the very next instruction does nothing and is removed. A label nobody jumps
to is removed (which can merge two blocks and give LVN a bigger block to work on).

### 14.4 Dead code elimination (DCE)
Using liveness: an instruction whose result is never used is deleted, **if it has no
side effects**. `param` (it fails if the parameter is missing) and `num()` (it fails on
bad text) are kept even if unused, because removing them could turn a failing program
into a succeeding one. Again: meaning includes errors.

### 14.5 Repeat until nothing changes
Each pass can create work for another (DCE after copy propagation; LVN on blocks merged
by jump simplification). The optimiser runs all of them in rounds until a round changes
nothing (at most 10 rounds).

**How do we know the optimiser is correct?** Every valid test is run with `-O0` and
`-O1`, and the outputs must be identical (section 20).

**Try it:**
```sh
build/jsonc -O0 --tac tests/valid/common_subexpressions.jsonc
build/jsonc --tac tests/valid/common_subexpressions.jsonc
build/jsonc --stats tests/valid/common_subexpressions.jsonc > /dev/null
```

**Learn more:** [Value numbering](https://en.wikipedia.org/wiki/Value_numbering),
[Common subexpression elimination](https://en.wikipedia.org/wiki/Common_subexpression_elimination),
[Dead-code elimination](https://en.wikipedia.org/wiki/Dead-code_elimination),
[Rematerialization](https://en.wikipedia.org/wiki/Rematerialization);
the Dragon Book, section 8.5 (optimisation of basic blocks); Cooper and Torczon,
*Engineering a Compiler*, chapter 8 (local value numbering).

---

## 15. Register allocation

**In one sentence:** register allocation decides which temporaries live in the few
machine registers and which must be **spilled** to memory.

### 15.1 The problem
TAC has as many temporaries as it likes; JSM has `N` registers (default 4, `-r N`
changes it). Two temporaries can share a register if they are never live at the same
time. If more values are live at once than there are registers, some must live in
memory (a frame slot) and be loaded and stored around their uses: a **spill**.

### 15.2 Live intervals
For each temporary, its **interval** is from the first to the last instruction where it
is defined, used or live (from liveness, section 13.3). Our code only jumps forward, so
this interval is exact enough.

### 15.3 Linear scan
We use **linear-scan allocation** (Poletto and Sarkar, 1999):
1. Sort the intervals by start.
2. Walk through them in order. At each new interval, first **expire** old intervals that
   have ended and free their registers.
3. If a register is free, give it to the new interval.
4. If not, **spill** one: of all the active intervals and the new one, spill the one
   that **ends last** (it would block a register the longest).

An interval that ends at an instruction frees its register *for that same instruction's
result*: in `t3 = t1 + t2`, `t3` can take `t1`'s register, because the machine reads
its operands before it writes the result (`add r0, r0, r1`).

*Why linear scan and not graph colouring?* Graph colouring (Chaitin) is the textbook
method and gives slightly better results, but it needs an interference graph and is
much more code. Linear scan is one sorted pass, is used by real JIT compilers (HotSpot
and V8 have used it) for its speed, and is easy to explain and test.

### 15.4 Scratch registers and calls
- With `N` registers, `N − 2` are for temporaries. The last two are **scratch
  registers** for spilled values: `add` may need *both* operands loaded from memory.
  That is why the minimum is `-r 3`.
- A `call` may change every register (all registers are **caller-saved**). A temporary
  that is live across a `call` is therefore always kept in a frame slot.

**Try it:**
```sh
for r in 3 4 8; do build/jsonc -r $r --stats tests/valid/sethi_ullman.jsonc > /dev/null; done
build/jsonc -r 3 tests/valid/config_example.jsonc | less     # look for ld / st
```

**Learn more:** [Register allocation](https://en.wikipedia.org/wiki/Register_allocation)
(includes linear scan); M. Poletto and V. Sarkar, "Linear Scan Register Allocation",
*ACM TOPLAS* 21(5), 1999; the Dragon Book, section 8.8; Appel, *Modern Compiler
Implementation in C*, chapter 11; [Compiler Explorer](https://godbolt.org/) shows how
gcc allocates registers for C code.

---

## 16. Code generation and activation records

**In one sentence:** code generation turns each TAC instruction into JSM instructions,
using the register or slot chosen for each temporary.

### 16.1 Instruction selection

Mostly one TAC instruction becomes one JSM instruction:

| TAC | JSM (if everything is in registers) |
|---|---|
| `t = 5` | `li r0, 5` |
| `t = "x"` / `t = true` / `t = null` | `ls r0, "x"` / `lb r0, true` / `ln r0` |
| `t = param "p"` | `param r0, "p"` |
| `t = a + b` | `add r0, r1, r2` |
| `t = num(a)` | `num r0, r1` |
| `iffalse t goto L` | `jf r0, L1_0` |
| `emit t` | `emit r0` |

A spilled temporary is loaded into a scratch register before use (`ld r2, [fp+0]`) and
stored after it is computed (`st [fp+0], r2`).

### 16.2 Activation records

Every procedure is wrapped in a **prologue** and **epilogue**:

```text
proc p1    ; object at 1:1
    enter 2            ; prologue: this call's frame gets 2 slots
    ...
    st [fp+0], r2      ; slot 0 of *this* frame
    ...
    leave              ; epilogue: free the slots
    ret                ; back to the caller
endproc
```

Each `call` creates an **activation record** (a frame) on the call stack holding the
return address and that call's slots; `fp` (the frame pointer) points at the current
frame. Because each call has its own frame, a procedure can be active many times at once
(our nesting goes 1,000 deep) without the calls overwriting each other's slots. That is
exactly why C needs a stack for local variables in recursive functions.

### 16.3 Peephole optimisation

Looking at a small window of the generated code finds waste that earlier stages cannot
see. Ours removes a reload right after a store:

```text
before:  st [fp+0], r2          after:  st [fp+0], r2
         ld r2, [fp+0]                  emit r2
         emit r2
```

The value is still in `r2`, so the load is dropped (or becomes a `mov` if another
register needs it). A label between the two stops it, because a jump could arrive at the
label with other values in the registers. `-O0` turns it off; `--stats` counts it.

**Learn more:** [Call stack](https://en.wikipedia.org/wiki/Call_stack),
[Instruction selection](https://en.wikipedia.org/wiki/Instruction_selection),
[Peephole optimization](https://en.wikipedia.org/wiki/Peephole_optimization);
the Dragon Book, sections 7.2 (activation records), 8.6 (a simple code generator)
and 8.7 (peephole optimisation); Appel, chapter 6.

---

## 17. The virtual machine

**In one sentence:** the VM loads JSM assembly text and executes it instruction by
instruction, building the JSON output.

### 17.1 Loading
The loader reads one line at a time. Labels and procedure names can be used before they
are defined (a `call` to a later procedure, a jump forward), so it works like a
two-pass assembler: first collect every name with its position, then resolve all jumps
and calls. Names are looked up in hash tables (the same `symtab` as in section 8), so
loading is linear even with 60,000 procedures.

### 17.2 Running
The machine state is `N` registers, a stack of frames (procedure, return address, slot
base) and an array of slots. The main loop is a `switch` on the instruction. Every
instruction checks its inputs: reading an empty register, a slot outside the frame, an
operand of the wrong type, or more than 100,000 nested calls is a clean runtime error,
never a crash, even for hand-written assembly.

### 17.3 Output
`obegin`, `key`, `emit`, … go to a JSON writer that knows where it is (inside an object
waiting for a key, inside an array, …) and rejects anything that would not be valid
JSON. The output is collected in memory and printed only at `halt`, so a program that
fails never prints half a document.

### 17.4 Shared semantics
The VM's arithmetic is `eval_op()` from `src/eval.c`, the same function constant folding
uses (section 10). There is one definition of what `+` means, so the compiler and the
machine cannot disagree.

**Try it:**
```sh
build/jsonc tests/valid/params.jsonc -o /tmp/p.jsm
build/jsonc --exec /tmp/p.jsm -D mode=prod -D port=8080 -D user=ada
build/jsonc --exec /tmp/p.jsm -D mode=dev -D port=1 -D user=bob     # same code, other input
```

**Learn more:** [Crafting Interpreters: A Virtual Machine](https://craftinginterpreters.com/a-virtual-machine.html)
and [Calls and Functions](https://craftinginterpreters.com/calls-and-functions.html);
Appendix A (the JSM reference).

---

## 18. The driver, error messages and exit codes

`src/main.c` reads the options, opens the file, and runs the stages in order:

```text
parse_document → sema_check → ir_lower → ir_fold (if -O1) → tac_generate
  → opt_program (if -O1) → regalloc + codegen_program → write or vm_run
```

Options like `--ast` stop after one stage and print it. After every stage the driver
checks for errors and stops, so a later stage never sees bad input. At the end it frees
everything.

**Error format** (`src/diag.c`) is the one gcc uses, so editors like VS Code can jump to
the position:

```text
FILE:LINE:COL: error: message
FILE:LINE:COL: note: extra information (e.g. where a duplicate key was first defined)
FILE:LINE:COL: warning: message (does not stop the compilation)
```

**Exit codes**, so scripts and the test runner can tell outcomes apart:

| Code | Meaning |
|---|---|
| 0 | success |
| 1 | the input was rejected (lexical, syntax or semantic error) |
| 2 | usage or file error (bad option, missing file, unreadable assembly) |
| 3 | runtime error while running the program |

---

## 19. The build system

`make` reads the `Makefile`, a list of *targets*, what each depends on, and the command
that builds it. It rebuilds a file only when something it depends on is newer.

```make
$(BUILD)/parser.c: src/parser.y | $(BUILD)
	$(BISON) $(BISONFLAGS) -Wall --defines=$(BUILD)/parser.h -o $(BUILD)/parser.c \
	    --report=states,itemsets,lookaheads,solved --report-file=$(BUILD)/parser.output $<
$(BUILD)/lexer.c: src/lexer.l | $(BUILD)
	$(FLEX) -o $@ $<
```

- Bison writes `parser.c` **and** `parser.h` (the token numbers). The scanner needs
  `parser.h`, so every object depends on it. It also writes the report
  `build/parser.output` (section 6.9).
- `-MMD -MP` makes gcc write down which headers each `.c` includes, so changing a header
  rebuilds exactly the files that use it.
- **All generated files go into `build/`**, which git ignores. Generated C is never
  committed: it is rebuilt from `lexer.l` and `parser.y`.
- `CFLAGS`: `-O2 -g` normally (fast, but still debuggable), `-O0 -g3` for `make debug`.
  `-D_POSIX_C_SOURCE=200809L` makes POSIX functions like `fileno()` (used by Flex's
  generated code) visible under strict `-std=c11` (section 21).

Targets: `all` (default), `test`, `memcheck`, `debug`, `clean`.

**Learn more:** [Makefile Tutorial](https://makefiletutorial.com/).

---

## 20. Testing

### 20.1 The three folders

| Folder | Files | Checked |
|---|---|---|
| `tests/valid/` | 24 | compiles, runs, output identical to `NAME.out`; same output with `-O0`, `-r 3`, `-r 16` and `--no-sethi-ullman` |
| `tests/invalid/` | 61 | rejected with exit 1; first error at the exact `LINE:COL` with the expected message text (`NAME.expected`); optionally the exact number of errors (`count N`, for error recovery) |
| `tests/runtime/` | 6 | compiles, then fails with exit 3 and no partial output |

They cover every lexical error (bad escapes, invalid UTF-8, lone surrogates, leading
zeros, hex, unterminated strings and comments, nesting 1,001 deep), every syntax error
(trailing commas, missing values, two documents, empty file), every semantic rule, and
the edge cases of JSON (`-0`, `1e-5`, `5e-324`, surrogate pairs, CRLF line endings, a
1,000-deep valid document, an empty key). 91 tests in total; `make test` runs them in
about 5 seconds.

### 20.2 Why the expected outputs can be trusted
The `.out` files were not just copied from the compiler. When the tests were written,
every valid case was checked against an **independent oracle**: Python's `json` module
for plain JSON files, and values written by hand for the expression tests
(`2 + 3 * 4` must be 14), with a strict comparison where `true` is not equal to `1`.

### 20.3 Differential testing of the optimiser
Running every valid program with optimisation on and off, with 3, 4 and 16 registers,
and with and without Sethi-Ullman order, and requiring the **same output**, tests that
every optimisation and the register allocator preserve meaning, on every test, at no
extra effort. This is called **differential testing**.

### 20.4 Memory
`make memcheck` runs every compiler call under valgrind with `--leak-check=full`. Any
invalid read or write, use of uninitialised memory, or leak fails the test. Result: no
errors, no leaks, including on every error path (91 of 91 tests clean).

### 20.5 Testing the tests
A test runner that always says PASS is worthless. We broke a copy of the tests on
purpose (wrong output, wrong position, an invalid file made valid, a runtime test that
does not fail) and checked that the runner reported exactly those four failures.

### 20.6 Adding a test
Drop `name.jsonc` into the right folder, with `name.out` / `name.expected` /
`name.params` as needed (see the top of `tests/run_tests.sh`). A `.expected` file has the
position on line 1 (`5:3`), a piece of the message on line 2, and optionally `count 3` on
line 3. Write the expected
output *by hand*, then run `make test`.

**Learn more:** [JSONTestSuite](https://github.com/nst/JSONTestSuite) and
[Parsing JSON is a Minefield](https://seriot.ch/security/parsing_json.html) (hundreds of
edge cases JSON parsers get wrong); [Memcheck manual](https://valgrind.org/docs/manual/mc-manual.html).

---

## 21. Problems we hit and how we fixed them

Real problems found while building and testing. These make good defence answers to
"what was hard?".

| Problem | How it showed | Cause | Fix |
|---|---|---|---|
| Build broke on GCC 15 | `implicit declaration of function 'fileno'` | Strict `-std=c11` hides POSIX functions; GCC 14+ makes this an error | `-D_POSIX_C_SOURCE=200809L` |
| `CC ?= gcc` ignored | built with `cc` | make always defines `CC`, so `?=` never applies | check `$(origin CC)` |
| VM was quadratic | 8,000 containers: 2 s; 2.8 MB file: over 2 minutes | each `call` searched procedures by name in a list | hash tables (`symtab`) for procedures and labels |
| CSE made code *worse* | 7,507 spills on a file with only constants | LVN reused the first temporary holding a constant, keeping it alive | constants are reloaded, never shared (rematerialisation) |
| Redundant reload | `st [fp+0], r2` then `ld r2, [fp+0]` | spill code is generated per instruction | peephole pass |
| 14 errors for one mistake | a "billion laughs" input | every key using the too-big key was reported | report the limit once |
| Errors pointed at the string start | `"ab\x"` reported at the quote | the scanner reported the token position | report at the bad byte inside the string |
| Long strings cut off in assembly | strings over 512 bytes | fixed-size buffer in code generation | buffer sized with `vsnprintf(NULL, 0, …)` |
| `- -5` became `--5` | the parser glued `-` onto `-5` | the negative-literal rule did not check the sign | only glue onto a literal without `-` |
| Unhelpful `1e-05` in output | printf writes two exponent digits | `%g` format | strip leading exponent zeros |
| Only the first syntax error was shown | a file with three mistakes needed three runs | the parser stopped at the first error | panic-mode recovery with `error` rules (6.7) |
| Bison warning `unset value: $$` | after switching an action to `YYERROR` | Bison checks that every action sets `$$` | set `$$ = NULL` before `YYERROR` |
| `make debug` printed no parser trace | `yydebug` was compiled in but never switched on | the trace needs a run-time flag too | `JSONC_TRACE=1` sets `yydebug` |

**The general lessons:** measure before guessing (the profiler pointed at the VM loader
straight away); an optimisation can make code worse; and "meaning-preserving" includes
`-0`, NaN, infinity and runtime errors.

---

## 22. Course topics: where each one is shown

The brief says the front end (modules 3 and 4: grammar and parsing) is the main focus,
and that all modules from 1 to 7.2 must be demonstrated. The other module numbers below
follow the usual order of a Compiler Design course (the report's Appendix A uses the
same numbers).

| Topic | Module (usual order) | Where in the code | Show it with |
|---|---|---|---|
| Compiler structure, phases, front/middle/back end | 1 | `src/main.c`, section 1.2 | `build/jsonc --help` |
| Lexical analysis: regular expressions, NFA, DFA, Flex | 2 | `src/lexer.l`, sections 5.1 to 5.9 | `--tokens`, `flex -v` |
| Context-free grammars, BNF, ambiguity, FIRST and FOLLOW | 3 | `src/parser.y`, sections 4.2, 6.1, 6.9 | the grammar |
| LALR(1) parsing, precedence, Bison, error recovery | 4 | `src/parser.y`, sections 6.3 to 6.9 | `--ast`, `build/parser.output`, `make debug` trace |
| Syntax-directed translation, AST | 4 | `src/parser.y` actions, `src/ast.c` | `--ast` |
| Error reporting with positions | 3 and 4 | `lexer.l`, `parser.y`, `diag.c` | `tests/invalid/` |
| Symbol tables, scopes | 5 | `src/symtab.c`, `src/sema.c` | duplicate key tests |
| Semantic analysis, type checking | 5 | `src/sema.c` | `--check`, `sem_*` tests |
| Intermediate representation (typed tree/DAG) | 6 | `src/ir.c` | `--ir` |
| Three-address code | 6 | `src/tac.c` | `--tac` |
| Basic blocks, CFG | 7.1 | `src/cfg.c` | `--cfg`, `--dot` |
| Data-flow analysis (liveness) | 7.1 | `src/cfg.c` | used by DCE and allocation |
| Optimisation (folding, CSE, DCE, peephole) | 7.1 | `src/ir.c`, `src/opt.c`, `src/codegen.c` | `--stats`, `-O0` vs `-O1` |
| Sethi-Ullman labelling | 7.2 | `src/ir.c`, `src/tac.c` | `--no-sethi-ullman --stats` |
| Register allocation | 7.2 | `src/regalloc.c` | `-r 3` / `-r 16` `--stats` |
| Activation records, run-time stack | 7.2 | `src/codegen.c`, `src/vm.c` | `enter`/`leave`/`call`/`ret` in the assembly |
| Code generation | 7.2 | `src/codegen.c` | default output |

---

## 23. Walkthrough: adding a feature from end to end

The best test of understanding is to add something. Here is every step to add a power
operator `a ** b` (number, number → number), binding tighter than `*`.

1. **Scanner** (`src/lexer.l`): add `"**" { return TOK_POW; }` *before* the
   single-character rule (longest match would pick `**` anyway, but keep the
   two-character operators together).
2. **Parser** (`src/parser.y`): declare `%token POW "**"`; add `%right POW` below the
   `'*' '/' '%'` line (power is right-associative: `2 ** 3 ** 2` = `2 ** 9`); add the rule
   `| expr POW expr { $$ = ast_new_binary(at(@2), OP_POW, $1, $3); CHECK_DEPTH($$); }`.
3. **Operator** (`include/common.h`, `src/util.c`): add `OP_POW` to the `Op` enum, its
   symbol `"**"` and its JSM mnemonic `"pow"`.
4. **Type rule** (`src/sema.c`): in `check_binary()`, treat `OP_POW` like `OP_MUL`.
5. **Meaning** (`src/eval.c`): `case OP_POW: result = pow(a, b);`. Constant folding and
   the VM both get it from here, automatically.
6. **VM** (`src/vm.c`): add `OP_POW` to the table of binary instructions so the loader
   accepts `pow`.
7. **Docs and tests**: a valid test (`2 ** 10` → 1024, `2 ** 3 ** 2` → 512), an
   invalid one (`"a" ** 2`), a line in the operator table (section 4.4) and in
   Appendix A.

The IR, TAC, optimiser, register allocator and code generator need **no change**: they
handle any binary operator. That is the point of separating the stages.

---

## 24. Where to learn each step, and where the techniques come from

### 24.1 A note on where this knowledge comes from
The code and these documents were written with Claude Code, an AI coding assistant, at
the direction of the group, which set the requirements, made the four design
decisions, reviewed the results and committed them (section 26). Claude did not take a
compilers course: its knowledge comes from training on a very large amount of text,
which includes the textbooks, tool manuals, research papers and open-source compilers
listed below. Nothing in this project is new: every technique is a standard one with a
known origin, given below so that the report can cite the **original sources**, and
each was checked by tests rather than taken on trust. Section 24.5 is the study path
for learning each step yourself. The short statement handed in with the project is in
the report's Appendix C; give the same answer at the defence (quiz D.8).

### 24.2 Books
- **Aho, Lam, Sethi, Ullman, *Compilers: Principles, Techniques, and Tools*, 2nd ed.,
  2006** (the "Dragon Book"). The standard course text. Chapters 3 (lexical analysis),
  4 (parsing), 5 (syntax-directed translation), 6 (intermediate code, type checking),
  7 (run-time environments, activation records), 8 (code generation: basic blocks,
  peephole, register allocation, Sethi-Ullman) and 9 (data-flow analysis).
  [About the book](https://en.wikipedia.org/wiki/Compilers:_Principles,_Techniques,_and_Tools).
- **Robert Nystrom, *Crafting Interpreters*** (free online): the most readable
  introduction to scanning, parsing, trees, hash tables and virtual machines.
  [craftinginterpreters.com](https://craftinginterpreters.com/)
- **Cooper and Torczon, *Engineering a Compiler***: optimisation (local value numbering)
  and register allocation in practical detail.
- **Andrew Appel, *Modern Compiler Implementation in C***: liveness (ch. 10), register
  allocation (ch. 11), activation records (ch. 6).
- **John Levine, *flex & bison*** (O'Reilly, 2009): the practical guide to both tools.
- **Beej's Guide to C**, for C itself: [beej.us/guide/bgc](https://beej.us/guide/bgc/).

### 24.3 Per stage

| Stage | Read |
|---|---|
| JSON itself | [RFC 8259](https://www.rfc-editor.org/rfc/rfc8259), [json.org](https://www.json.org/json-en.html), [UTF-8](https://en.wikipedia.org/wiki/UTF-8), [UTF-16](https://en.wikipedia.org/wiki/UTF-16) (surrogate pairs) |
| Scanner | [flex manual (2.6)](https://www.cs.virginia.edu/~cr4bd/flex-manual/), [Lexical analysis](https://en.wikipedia.org/wiki/Lexical_analysis), [A Compact Guide to Lex & Yacc](https://www.epaperpress.com/lexandyacc/) |
| Parser | [Bison manual](https://www.gnu.org/software/bison/manual/), [Context-free grammar](https://en.wikipedia.org/wiki/Context-free_grammar), [Backus–Naur form](https://en.wikipedia.org/wiki/Backus%E2%80%93Naur_form), [Bison's lexcalc example](https://github.com/akimd/bison/tree/master/examples/c/lexcalc) |
| AST | [Abstract syntax tree](https://en.wikipedia.org/wiki/Abstract_syntax_tree), [Tagged union](https://en.wikipedia.org/wiki/Tagged_union) |
| Semantic analysis | [Symbol table](https://en.wikipedia.org/wiki/Symbol_table), [Open addressing](https://en.wikipedia.org/wiki/Open_addressing), Dragon Book 6.5 |
| IR | [Directed acyclic graph](https://en.wikipedia.org/wiki/Directed_acyclic_graph), [Three-address code](https://en.wikipedia.org/wiki/Three-address_code), [Static single-assignment form](https://en.wikipedia.org/wiki/Static_single-assignment_form) (what real compilers use next) |
| Optimisation | [Constant folding](https://en.wikipedia.org/wiki/Constant_folding), [Value numbering](https://en.wikipedia.org/wiki/Value_numbering), [Dead-code elimination](https://en.wikipedia.org/wiki/Dead-code_elimination), [Peephole optimization](https://en.wikipedia.org/wiki/Peephole_optimization) |
| CFG and liveness | [Basic block](https://en.wikipedia.org/wiki/Basic_block), [Control-flow graph](https://en.wikipedia.org/wiki/Control-flow_graph), [Live-variable analysis](https://en.wikipedia.org/wiki/Live-variable_analysis) |
| Registers | [Sethi–Ullman algorithm](https://en.wikipedia.org/wiki/Sethi%E2%80%93Ullman_algorithm), [Register allocation](https://en.wikipedia.org/wiki/Register_allocation), [Rematerialization](https://en.wikipedia.org/wiki/Rematerialization) |
| Run time | [Call stack](https://en.wikipedia.org/wiki/Call_stack), [Crafting Interpreters: Calls and Functions](https://craftinginterpreters.com/calls-and-functions.html) |
| Floating point | [IEEE 754](https://en.wikipedia.org/wiki/IEEE_754), [Goldberg's classic article](https://docs.oracle.com/cd/E19957-01/806-3568/ncg_goldberg.html) |
| Tools | [Makefile Tutorial](https://makefiletutorial.com/), [Valgrind Quick Start](https://valgrind.org/docs/manual/quick-start.html), [Beej's Quick Guide to GDB](https://beej.us/guide/bggdb/), [Pro Git](https://git-scm.com/book/en/v2) |

### 24.4 Original sources of the techniques (for the report's references)

| Technique | Original source |
|---|---|
| JSON | T. Bray (ed.), *RFC 8259: The JavaScript Object Notation (JSON) Data Interchange Format*, IETF, 2017 |
| Regular expressions to automata | K. Thompson, "Regular Expression Search Algorithm", *CACM* 11(6), 1968 |
| Lex / Flex | M. E. Lesk and E. Schmidt, "Lex: A Lexical Analyzer Generator", Bell Labs, 1975 |
| LR parsing | D. E. Knuth, "On the Translation of Languages from Left to Right", *Information and Control* 8(6), 1965 |
| LALR parsing | F. DeRemer, *Practical Translators for LR(k) Languages*, PhD thesis, MIT, 1969 |
| Yacc / Bison | S. C. Johnson, "Yacc: Yet Another Compiler-Compiler", Bell Labs, 1975 |
| Basic blocks and flow graphs | F. E. Allen, "Control Flow Analysis", *SIGPLAN Notices* 5(7), 1970 |
| Data-flow analysis | G. A. Kildall, "A Unified Approach to Global Program Optimization", *POPL*, 1973 |
| Value numbering | J. Cocke and J. T. Schwartz, *Programming Languages and Their Compilers*, Courant Institute, 1970 |
| Sethi-Ullman labelling | R. Sethi and J. D. Ullman, "The Generation of Optimal Code for Arithmetic Expressions", *JACM* 17(4), 1970 |
| Peephole optimisation | W. M. McKeeman, "Peephole Optimization", *CACM* 8(7), 1965 |
| Graph-colouring allocation (the alternative) | G. J. Chaitin, "Register Allocation and Spilling via Graph Coloring", *SIGPLAN Symposium on Compiler Construction*, 1982 |
| Linear-scan allocation | M. Poletto and V. Sarkar, "Linear Scan Register Allocation", *ACM TOPLAS* 21(5), 1999 |
| Rematerialisation | P. Briggs, K. D. Cooper and L. Torczon, "Rematerialization", *PLDI*, 1992 |
| FNV-1a hash | G. Fowler, L. C. Noll and K.-P. Vo, 1991 |
| Thompson's construction (regex → NFA) | K. Thompson, "Regular Expression Search Algorithm", *CACM* 11(6), 1968 |
| Subset construction (NFA → DFA) | M. O. Rabin and D. Scott, "Finite Automata and Their Decision Problems", *IBM Journal of Research and Development* 3(2), 1959 |

### 24.5 A study path: how to learn each step

Learn the stages in the order the compiler runs them. For each step: read the source,
then read our code for that stage, then do the exercise. The times are rough estimates
for someone who knows C.

| Step | Study | Then read our code | Exercise (check with the quiz) | Time |
|---|---|---|---|---|
| 0. C tools | Makefile Tutorial; Valgrind Quick Start; Beej's GDB guide | `Makefile`, `tests/run_tests.sh` | `make`, `make test`, `make memcheck` | 2 h |
| 1. What a compiler is | Dragon Book ch. 1; Crafting Interpreters ch. 2 ("A Map of the Territory") | `src/main.c`, guide 1 | name the stages and their outputs | 1 h |
| 2. JSON | RFC 8259 (short); json.org diagrams | `tests/valid/`, guide 4 | write a valid and an invalid file | 1 h |
| 3. Scanning | Dragon Book 3.1 to 3.5; flex manual "Patterns" and "Matching"; Crafting Interpreters ch. 4 | `src/lexer.l`, guide 5 | `--tokens`; explain longest match on `01` | 4 h |
| 4. Automata | Dragon Book 3.6 to 3.9 | guide 5.9 | draw the NFA and DFA for `{INT}` | 2 h |
| 5. Grammars | Dragon Book 4.1 to 4.4; Crafting Interpreters ch. 5 | guide 4.2, 6.1 | FIRST and FOLLOW of the JSON rules | 3 h |
| 6. LR parsing, Bison | Dragon Book 4.5 to 4.9; Bison manual "Infix Calc", "Precedence", "Algorithm", "Error Recovery" | `src/parser.y`, `build/parser.output`, guide 6 | trace `{ "a": 1 }` with `JSONC_TRACE=1` | 6 h |
| 7. AST | Crafting Interpreters ch. 5; Dragon Book 5.3 | `include/ast.h`, `src/ast.c`, guide 7 | `--ast`; draw a tree by hand | 2 h |
| 8. Symbol tables, types | Dragon Book 2.7, 6.3, 6.5; Crafting Interpreters ch. 20 (hash tables) | `src/symtab.c`, `src/sema.c`, guide 8 | write the type rule of `?:` | 4 h |
| 9. IR, folding | Dragon Book 6.1; Wikipedia "Constant folding"; Goldberg (floating point) | `src/ir.c`, `src/eval.c`, guide 9 and 10 | why is `x + 0` not folded? | 3 h |
| 10. TAC | Dragon Book 6.2, 6.6 | `src/tac.c`, guide 12 | lower `a && b` by hand | 2 h |
| 11. Blocks, CFG, liveness | Dragon Book 8.4, 9.2 | `src/cfg.c`, guide 13 | find the leaders in a `--tac` listing | 3 h |
| 12. Optimisation | Dragon Book 8.5, 8.7; Cooper and Torczon ch. 8 | `src/opt.c`, guide 14 | compare `-O0` and `-O1` TAC | 4 h |
| 13. Sethi-Ullman | Dragon Book 8.10; Sethi and Ullman (1970) | `ir.c` labels, guide 11 | label `(a+b)*(c+d)` | 2 h |
| 14. Register allocation | Dragon Book 8.8; Poletto and Sarkar (1999); Appel ch. 11 | `src/regalloc.c`, guide 15 | allocate 3 intervals with 2 registers | 3 h |
| 15. Run time, code generation | Dragon Book 7.1 to 7.2, 8.1 to 8.6; Crafting Interpreters ch. 24 | `src/codegen.c`, `src/vm.c`, Appendix A, guide 16 and 17 | hand-write a JSM program | 4 h |
| 16. Testing | JSONTestSuite; "Parsing JSON is a Minefield" | `tests/`, guide 20 | add a test | 2 h |

About 50 hours in total. If time is short, do steps 3, 5, 6, 8 and 12 first: they are
the front end (the main focus) and the optimisations (a required deliverable).

---

## 25. Glossary

| Term | Meaning |
|---|---|
| **activation record** (frame) | the memory for one call of a procedure: return address and local slots |
| **AST** | abstract syntax tree: the structure of the program without punctuation |
| **basic block** | instructions that always run together from first to last |
| **CFG** | control-flow graph: basic blocks and the possible jumps between them |
| **conflict** (Bison) | a parser state where two actions are possible; ours are all resolved by precedence (6.9) |
| **DFA / NFA** | deterministic / nondeterministic finite automaton: the machines Flex builds from regular expressions (5.9) |
| **error recovery** | continuing to parse after a syntax error to find more errors; ours is panic mode (6.7) |
| **CSE** | common subexpression elimination: compute a repeated value once |
| **DAG** | directed acyclic graph: a tree where nodes can be shared |
| **DCE** | dead code elimination: remove instructions whose result is never used |
| **fixpoint** | repeating an analysis until the result stops changing |
| **folding** | computing a constant expression at compile time |
| **IR** | intermediate representation: the compiler's internal form of the program |
| **LALR(1)** | the parsing method Bison uses: left to right, one token of lookahead |
| **leader** | the first instruction of a basic block |
| **live** | a value that may still be used later |
| **lookahead** | the next token, which the parser looks at before deciding |
| **lowering** | translating to a lower-level representation (AST → IR → TAC → JSM) |
| **LVN** | local value numbering: finds equal values inside a basic block |
| **panic mode** | error recovery that skips tokens until one that can follow the broken part |
| **peephole** | optimising a few neighbouring instructions at a time |
| **rematerialisation** | recomputing a cheap value instead of keeping it in a register |
| **scope** | the region where a name is defined; here, one object |
| **shift / reduce** | the two actions of an LR parser: push a token / replace a rule's right side by its left side |
| **spill** | keeping a temporary in memory because no register is free |
| **TAC** | three-address code: instructions with at most one operator |
| **temporary** | a name for an intermediate result in TAC (`t3`) |
| **token** | a word of the language: `{`, `"key"`, `12`, `&&` |

---

## 26. How the project was produced, step by step

This is the record of how the project was built, in order, so that you can explain the
process and not only the result. Dates are from the git history.

| # | Step | What was done | Result |
|---|---|---|---|
| 1 | Repository created (23 Nov 2026) | GitHub repository with a licence (GPL v3) and a one-line README | commit `32b25ec` |
| 2 | Brief written | The project lead wrote a brief: the project, the pipeline, the deliverables, four open decisions, working rules ("explain before coding", "do not decide for me", "small changes") | the brief became `CONTEXT.md` and `CLAUDE.md` |
| 3 | Inspection | The folder was inspected before anything was changed | only `LICENSE` and `README.md` existed |
| 4 | Toolchain check | Versions checked: gcc 15.2.0, make 4.4.1, gdb 17.1, valgrind 3.26.0, git 2.53.0 on Ubuntu 26.04 | flex and bison were missing |
| 5 | Install | `sudo apt update && sudo apt install -y flex bison` (run by hand, because it needs the password) | flex 2.6.4, bison 3.8.2 |
| 6 | Skeleton | `src/`, `include/`, `tests/valid/`, `tests/invalid/`, `docs/`, `build/` (ignored), a portable `Makefile` (`all`, `clean`, `test`, `debug`), `tests/run_tests.sh`, `.gitignore`, `README.md` | the layout used to this day |
| 7 | Smoke test | A throwaway scanner and parser that accepted only `{}`, marked "NOT THE REAL…" in every file, to prove that Flex, Bison, gcc and make work together | `make test`: 5 passed, 3 failed, as expected (the three bigger valid files could not pass yet) |
| 8 | First build bug | With GCC 15 the generated scanner failed: `implicit declaration of function 'fileno'`. Also `CC ?= gcc` had no effect | `-D_POSIX_C_SOURCE=200809L`; `$(origin CC)` check |
| 9 | Kickoff deck | An 11-slide deck explaining the task, the pipeline and the open decisions (`docs/JSONC_team_kickoff.pptx`) | commit `9f7cc64` "main frame" (9 Dec) |
| 10 | Work split | Three ways to split the work were proposed; task briefs T1 to T5 and a lead brief were written, each with steps, a "done when" list and 47 checked tutorial links | commit `0e5d256` "task distributed" (10 Dec); the briefs are now study guides |
| 11 | The four decisions | Each open decision was presented with its options and trade-offs; the group chose: strict rules, both IRs, register machine + VM, an expression language | recorded in `CONTEXT.md`, explained in section 3 |
| 12 | Interfaces first | One header per stage in `include/`: what each stage takes and gives | stages could be written and tested one at a time |
| 13 | Implementation | The stages were written in pipeline order: scanner, parser and AST, symbol table and semantic analysis, IR and folding, TAC, CFG and liveness, optimiser, register allocator, code generator, VM, driver. Each stage has an option (`--tokens` … `--cfg`) to print its output | 5,168 lines of C, Flex and Bison |
| 14 | Tests with an oracle | A generator script wrote test files and their expected outputs, checked against Python's `json` module and hand-computed values (section 20.2) | valid, invalid and runtime folders |
| 15 | Differential testing | Every valid test is also run with `-O0`, `-r 3`, `-r 16` and `--no-sethi-ullman` and must give the same output | optimiser and allocator bugs cannot hide |
| 16 | Measuring | `time` and valgrind's `callgrind` profiler on a generated 2.8 MB file | found the quadratic VM loader and the constant-sharing spills (section 21) |
| 17 | Fixes | Hash tables in the VM, rematerialised constants, the peephole pass, exact positions inside strings, one message for the size limit, `-O2` by default, `JSONC_TRACE` | 2.8 MB file: from over 2 minutes to about 4 seconds; 7,507 spills to 0 |
| 18 | Documentation | This guide, the quiz, the JSM reference, README, CONTEXT | commit `cafd995` (14 Dec) |
| 19 | Error recovery | Panic-mode recovery so one run reports every independent syntax error; two tests with an exact error count; the Bison report file | 91 tests pass; valgrind clean |
| 20 | Final documents | Word versions of the guide and the quiz, the report draft, the 7-slide defence deck; figures drawn from real compiler output | `docs/*.docx`, `docs/*.pptx` |

**How each stage was checked before moving on.** Build with zero warnings; run the
stage's print option on the examples; add valid and invalid tests for it; run `make test`
and `make memcheck`. A stage was only "done" when all of these passed.

**Working method.** Every change was explained before it was written, kept small, and
tested. Decisions that belong to the group (the language, the rules, the IR, the
target) were never made by the assistant; it laid out the options and waited.

---

## 27. What is left to do

- **Fill in the members table** on the report's title page: name, matricule and
  participation out of 10 for each member. To add a row in Word, click in the last cell
  and press Tab.
- **Read the AI statement** in the report's Appendix C, and answer the AI question at the
  defence in the same way (quiz D.8).
- **Practise the demo** (the speaker notes of the defence slides have a script):
  `--tokens`, `--ast`, an error with its position, error recovery, `--tac`, `--stats`
  with and without `--no-sethi-ullman`, `--run` with parameters.
- **Test yourself** with the quiz until you can answer every question without looking.
- **Commit and push** the last changes (error recovery, figures, logo, Word documents).
