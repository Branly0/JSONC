# JSONC Compiler

## Abstract

This report describes `jsonc`, a compiler written in C with Flex and Bison for JSONC, a
configuration language that extends JSON with comments, expressions, references to other
keys and run-time parameters. The front end scans the input with a Flex-generated DFA,
parses it with a Bison LALR(1) parser that recovers from errors, builds an abstract
syntax tree, and checks it with symbol tables and type rules. The middle end lowers the
checked tree to a typed intermediate representation, folds constants, and generates
three-address code organised into basic blocks and a control-flow graph. It then
optimises that code with local value numbering, dead-code elimination and jump
simplification. The back end orders evaluation with Sethi-Ullman labels, allocates
registers by linear scan, and emits assembly for JSM, a small register machine with
activation records. A virtual machine in the same program runs the code and prints the
resulting JSON. Malformed input is rejected with its exact line and column, and every
independent syntax error is reported in one run. All 91 tests pass, including
differential tests across optimisation levels and register counts, and valgrind reports
no memory errors or leaks.

## 1. Introduction

JSON [6] is the most common format for configuration files, but every value in it is a
constant. A port number that also appears in a URL must be written twice, and a value
that depends on the environment (development or production) needs a separate file. The
project brief (topic T10) asks for a compiler for a JSON-like configuration language: it
must read JSON text, check it, convert it into a typed internal representation and
produce a target output. The compiler must be written in C with Flex and Bison, and it
must demonstrate every course module from 1 to 7.2. Grammar and parsing (modules 3 and
4) are the main focus.

The acceptance target was: nested JSON produces a correct abstract syntax tree (AST),
and malformed input is rejected with its position. The brief also asks for at least two
meaning-preserving optimisations, code generation from the IR, one driver program, a
Makefile and tests with valid and invalid inputs. It names three hard parts: deeply
nested input, duplicate keys and error positions.

The result is a ten-stage compiler of 5,168 lines of C, Flex and Bison in 16 source files,
described stage by stage in sections 4 to 7 and evaluated in section 8.

## 2. The language and the design decisions

JSONC is JSON plus four extensions: `//` and `/* */` comments; expressions with
arithmetic, comparison, logical and conditional operators on eight precedence levels;
references to other keys (`@server.ports[1]`); and run-time parameters (`$env`), with
`num()` and `str()` to convert between strings and numbers. Trailing commas are not
allowed, so every JSON file is also a JSONC file. The program below is the running
example of this report:

```text
{                                          // tests/valid/running_example.jsonc
  "port": num($port) + 1,                  // a parameter, converted to a number
  "url": "http://" + $host + ":" + str(@port),
  "big": @port > 1000 && $env == "prod"
}
$ jsonc --run running_example.jsonc -D port=8080 -D host=example.org -D env=prod
{ "port": 8081, "url": "http://example.org:8081", "big": true }      (indented in reality)
```

The brief left four decisions open. Each was presented with its options and trade-offs
before any real code was written (Table 1).

*Table 1. The four design decisions.*

| Decision | Options considered | Chosen | Main reason |
|---|---|---|---|
| Semantic rules | strict; lenient (last duplicate wins); strict with same-type arrays | strict | RFC 8259 leaves duplicate names undefined, and in a configuration file they are almost always mistakes |
| IR design | typed tree; instruction list; both | both | a tree suits types, folding and Sethi-Ullman; a list suits basic blocks, the CFG and register allocation |
| Target | C source; normalised JSON; stack bytecode; register machine and VM | register machine and VM | the only target where register allocation, Sethi-Ullman order and activation records all do real work |
| Expressions | plain JSON; JSON with expressions | expressions | plain JSON has nothing to compute, optimise or allocate; run-time parameters force real code |

## 3. Architecture and development process

Each stage reads the previous stage's data structure and produces a new one
(Figure 1). The front end (scanner, parser, semantic analysis) depends on the source
language. The middle end (IR, folding, three-address code, CFG and optimiser) depends
on neither the syntax nor the machine. The back end (register allocation, code
generation, VM) depends on the target. The driver (`main.c`) runs the stages in order
and stops after any stage that reports an error. Every stage can be inspected with an
option (`--tokens`, `--ast`, `--check`, `--ir`, `--tac`, `--cfg`, `--stats`). The exit
code tells outcomes apart: 0 for success, 1 for rejected input, 2 for a usage error and
3 for a runtime error.

![Figure 1. The compiler pipeline. Colours mark the front, middle and back end.](../figures/fig_pipeline.png){width=16}

**Development process.** The repository was set up first: a check of the toolchain
(gcc 15.2.0, GNU make 4.4.1, Flex 2.6.4, Bison 3.8.2, gdb 17.1, valgrind 3.26.0 on
Ubuntu 26.04), a portable Makefile and a test runner. A throwaway smoke-test parser that
accepted only `{}` proved that Flex, Bison and gcc worked together through the Makefile.
It also exposed the first build bug: GCC 15 rejects the generated scanner's call to
`fileno()` under `-std=c11`, which was fixed with `-D_POSIX_C_SOURCE=200809L`. The four
decisions were then made and recorded. Next, one header per stage fixed the interfaces,
and the stages were implemented in pipeline order. A stage counted as finished when it
built without warnings, printed the right output on the examples, had valid and invalid
tests, and passed `make test` and `make memcheck`. Git kept the history, and the README gives the commands to build, test and run. The
statement in Appendix C describes how an AI assistant was used.

## 4. Front end

### 4.1 Lexical analysis

The scanner (`lexer.l`) has 29 rules. Flex builds one automaton for all of them: an NFA
of 188 states by Thompson's construction [11], which the subset construction [12] turns
into a DFA of 65 states [1, ch. 3]. Two rules decide every match: the longest match
wins, and on a tie the rule written first wins. So `<=` is one token, `true` is a
keyword while `trueish` is an identifier, and a catch-all rule `[0-9][0-9A-Za-z_.]*`
turns `01`, `0x1F` and `1.` into one clear *invalid number* error. Numbers follow the
JSON syntax exactly: `(0|[1-9][0-9]*)(\.[0-9]+)?([eE][-+]?[0-9]+)?`. The sign is a
separate token, and the parser puts it back. Strings are decoded in the scanner: escapes,
`\uXXXX` with surrogate pairs, and UTF-8 validation. An error inside a string points at
the bad byte. The block comment pattern `"/*"([^*]|"*"+[^*/])*"*"+"/"` stops at the
first `*/`. Every token records its start line and column through `YY_USER_ACTION`. The
scanner also counts brackets and rejects nesting deeper than 1,000 levels before any
memory is used.

### 4.2 Syntax analysis

The grammar has six nonterminals for JSON (`document`, `value`, `object`, `members`,
`array`, `elements`) and five for expressions, references and calls (`expr`, `ref`,
`path`, `call`, `args`); Bison adds a twelfth, `$accept`. The core rules are:

```text
value    ::= object | array | expr
object   ::= "{" "}" | "{" members "}"
members  ::= STRING ":" value | members "," STRING ":" value
array    ::= "[" "]" | "[" elements "]"
elements ::= value | elements "," value
expr     ::= STRING | NUMBER | true | false | null | PARAM | "@" path | IDENT "(" args ")"
           | "(" expr ")" | "-" expr | "!" expr | expr binop expr | expr "?" expr ":" expr
```

The rules `value → array → elements → value` are recursive, so values nest to any depth.
Lists use left recursion, which keeps Bison's stack constant for any list length. The
expression rules are ambiguous on purpose; eight precedence and associativity lines
(`%left`, `%right`, `%precedence`) resolve them, as in the Bison manual's calculator
[8]. Bison's report on the automaton (`build/parser.output`) gives the numbers in
Table 2. For example, in state 73, with `expr '+' expr` on the stack, the parser shifts
a following `*` (higher precedence) and reduces before a following `+` (left
associativity).

*Table 2. The LALR(1) parser built by Bison 3.8.2.*

| Rules | Terminals | Nonterminals | States | Conflicts resolved by precedence | Unresolved conflicts |
|---|---|---|---|---|---|
| 54 | 35 | 12 | 95 | 224 (143 reduce, 81 shift) | 0 |

### 4.3 Error reporting and recovery

Every message uses the gcc format `file:line:col: error: message`, so editors can jump
to it. A syntax error is reported at the start of the first token that cannot fit, and
`parse.error detailed` lists the tokens that could: *unexpected string, expecting '}'
or ','*. This list is FOLLOW(members) in practice. Panic-mode recovery [1, sec. 4.1.4]
uses four rules with the token `error`, such as `members: members ',' error`. After an
error, Bison pops its stack to the nearest object or array and skips tokens to the next
`,` or closing bracket, so one run reports every independent error:

```text
syn_recovery_multiple_errors.jsonc:5:3: error: unexpected string, expecting '}' or ','
syn_recovery_multiple_errors.jsonc:6:14: error: unexpected ']'
syn_recovery_multiple_errors.jsonc:7:12: error: unexpected ','
```

A lexical error makes the scanner return the token `YYerror`, which enters recovery
without a second message. Two errors are fatal: an unterminated comment and nesting
overflow. A document with any error is never passed to semantic analysis. Bison's
`%destructor` frees the partial trees that recovery discards, so error paths leak no
memory.

### 4.4 Abstract syntax tree

The AST is a tagged union: a `kind` field and a union of per-kind fields. Parentheses,
commas and comments disappear, and every node keeps its source position for later
messages (Figure 2). Each node owns its children, and one call frees the tree.

![Figure 2. The AST of two members of the running example, with line:column positions (--ast).](../figures/fig_ast.png){width=16}

## 5. Middle end

### 5.1 Semantic analysis

The grammar cannot see that `{"a": 1, "a": 2}` repeats a key or that `1 + "x"` mixes
types. The first pass gives each object a symbol table: a hash table with FNV-1a hashing
and open addressing that doubles when three-quarters full. Insertion fails on a
duplicate, which is reported with both positions. Keys are compared after decoding, and
checking costs O(n) per object. The second pass resolves each reference by walking the
symbol tables from the root. A depth-first search with three node states (not checked,
in progress, done) gives every expression a type and detects circular references. The
type rules allow no implicit conversion: `+` takes two numbers or two strings, `?:`
needs a boolean condition and two branches of the same type, and so on [1, sec. 6.5]. An
operand that already failed has the internal type *error*, which suppresses follow-on
messages. References can describe exponential work, as in the billion laughs attack
(`"a1": @a0 + @a0`, …). So the checker computes each expression's size after expanding
references, and rejects anything over 100,000 operations or 2,000 levels.

### 5.2 Typed IR and three-address code

The typed IR is a copy of the checked tree in which every node has a type and each
reference becomes a pointer to the referenced value. Shared values make the IR a
directed acyclic graph (DAG), not a tree. The IR is lowered to three-address code (TAC):
instructions with at most one operator, such as `t3 = t1 + t2`, using unlimited
temporaries. Each object and array becomes a procedure that writes it, and a nested
container becomes a `call`, so the call stack mirrors the document's nesting. `&&`,
`||` and `?:` become conditional jumps, so their right side runs only when needed.

### 5.3 Basic blocks, control-flow graph and liveness

Basic blocks are found with the leader algorithm. A leader is the first instruction, a
label, or the instruction after a jump. Edges go to the jump target and, if control can
fall through, to the next block (Figure 3). Liveness is computed backwards to a fixpoint
with `in[B] = use[B] ∪ (out[B] − def[B])` [1, sec. 9.2], [16]. It is the input to both
dead-code elimination and register allocation.

![Figure 3. The control-flow graph of the running example: the && in "big" splits the procedure into three blocks (--cfg).](../figures/fig_cfg.png){width=13}

## 6. Optimisation

The compiler has six meaning-preserving optimisations. Constant folding on the IR
computes constant expressions, applies identities that hold for every IEEE 754 double
(`x * 1`, `x - 0`, `!!x`), and folds `false && x`. It deliberately leaves `x + 0`
alone, because `-0 + 0` is `+0`, and `x * 0`, because infinity times zero is NaN [23].
Folding calls the VM's own evaluator, so a folded value is exactly the value the
program would compute. Local value numbering [17], [2, ch. 8] performs common
subexpression elimination, copy propagation, folding and branch folding within each
block. Constants are reloaded rather than shared (rematerialisation [22]). Sharing them
had caused 7,507 spills on a large file; after the change it had none. Unreachable-block
removal, jump simplification and dead-code elimination run with value numbering until
nothing changes. Instructions with side effects (`param`, `num()`) are kept, because
removing them could turn a failing program into a succeeding one. Finally, a peephole
pass [18] removes a reload that directly follows a store of the same value. Table 3
shows the effect.

*Table 3. JSM instructions without (-O0) and with (-O1) optimisation, 4 registers.*

| Program | -O0 | -O1 | Change | Main effect |
|---|---|---|---|---|
| arithmetic.jsonc | 77 | 45 | −42% | 17 IR constant folds |
| common_subexpressions.jsonc | 35 | 19 | −46% | 9 common subexpressions, 12 dead instructions, spills 2 → 0 |
| short_circuit.jsonc | 57 | 39 | −32% | 2 short-circuit folds, spills 3 → 1 |
| running_example.jsonc | 46 | 38 | −17% | 6 common subexpressions (`@port` computed once) |
| config_example.jsonc | 108 | 94 | −13% | 4 folds, 1 subexpression, 1 reload removed |

## 7. Back end

### 7.1 Sethi-Ullman labelling

Each IR node is labelled with the number of registers needed to evaluate it without
spilling. A leaf gets 1. A binary node gets `max(l1, l2)` if its children's labels
differ and `l1 + 1` if they are equal [19], [1, sec. 8.10]. The child with the larger
label is evaluated first (Figure 4). The short-circuit operators cannot be reordered, so
they get labels that describe their fixed order (`max(la, lb + 1)`). Table 4 shows the
effect on `num($a) + num($b) * (num($c) - num($d) * (num($e) + 1))`. With 4 to 6
registers the labels remove every spill. With 3 registers no order avoids spilling, and
with 8 both orders fit.

![Figure 4. Sethi-Ullman labels for a - b * c: evaluating the hungrier side first needs 2 registers instead of 3.](../figures/fig_sethi_ullman.png){width=15}

*Table 4. Spilled temporaries and instructions for sethi_ullman.jsonc.*

| Registers (-r) | 3 | 4 | 5 | 6 | 8 |
|---|---|---|---|---|---|
| Left to right | 5 spills, 37 instr. | 4 spills, 35 instr. | 3 spills, 33 instr. | 2 spills, 31 instr. | 0 spills, 27 instr. |
| Sethi-Ullman order | 5 spills, 37 instr. | 0 spills, 27 instr. | 0 spills, 27 instr. | 0 spills, 27 instr. | 0 spills, 27 instr. |

### 7.2 Register allocation

Temporaries are mapped to registers by linear scan [21]. Each temporary's live interval
comes from liveness. The intervals are sorted by start and walked once: expired
intervals free their registers, and when none is free, the interval that ends last is
spilled to a frame slot. Graph colouring [20] gives slightly better results but needs an
interference graph. Linear scan is one sorted pass and is used by just-in-time
compilers for its speed. With N registers, N − 2 hold temporaries and two are scratch
registers for loading spilled operands. All registers are caller-saved, so a value live
across a `call` is kept in a slot.

### 7.3 Code generation, activation records and the virtual machine

Most TAC instructions become one JSM instruction (`t3 = t1 + t2` becomes
`add r0, r0, r1`). Spilled values get `ld` and `st` around their uses. Each procedure has
a prologue `enter K`, which reserves K slots in the new activation record, and an
epilogue `leave` / `ret` [1, sec. 7.2], [3, ch. 6]. `call` pushes a frame with the return
address, and `fp` addresses the current frame's slots, so the 1,000 nested procedures of
a deep document never overwrite each other (Figure 5). The VM loads the assembly like a
two-pass assembler, with hash tables for names. Every instruction checks its operands,
so even hand-written assembly fails cleanly instead of crashing. Output is collected and
printed only at `halt`, so a failing program prints nothing.

![Figure 5. Activation records on the JSM call stack for {"a":1,"b":[2,{"c":3}]}.](../figures/fig_activation.png){width=15}

## 8. Testing and evaluation

The suite has 91 tests (`make test`, about 5 seconds). The 24 valid programs are
compiled and run, and the output must equal a stored file. The output must also be the
same with `-O0`, with 3 and 16 registers, and without Sethi-Ullman order. This
differential testing checks every optimisation and the allocator on every test. The 61
invalid inputs must be rejected with exit code 1, the exact first `line:column` and the
expected message. The recovery tests also check the exact number of errors. The 6
runtime tests must fail with exit code 3 and print nothing. Expected outputs were checked
against an independent oracle: Python's `json` module for plain JSON, and
hand-computed values for expressions. The runner was itself tested by breaking copies
of the tests on purpose. `make memcheck` runs the whole suite under valgrind [27]: 91
of 91 tests show no errors and no leaks. The tests cover the edge cases collected in
[25], [26]: `-0`, `1e-5`, `5e-324`, surrogate pairs, CRLF line endings and 1,000-level
nesting.

Performance was measured on a generated 2.8 MB file that compiles to 62,203 procedures
(Intel Core i7-10610U, Ubuntu 26.04). Checking takes 0.72 s, compiling to assembly
2.64 s, and compiling and running 3.39 s. The code has 1,182,466 instructions and no
spills. Profiling with valgrind's callgrind showed that the VM loader had been
quadratic, taking over two minutes before names were stored in hash tables. Table 5
compares the result with the acceptance targets.

*Table 5. Acceptance targets and evidence.*

| Target | Evidence |
|---|---|
| Nested JSON gives a correct AST | `--ast`; 1,000-level valid test; all valid outputs equal the oracle |
| Malformed input rejected with position | 61 invalid tests with exact `line:column`; several errors per run |
| Duplicate keys, deep nesting | symbol tables (O(n)); limits of 1,000 levels, 2,000 depth and 100,000 operations |
| At least two optimisations | six optimisations (section 6), checked by differential tests |
| Code generation from the IR | JSM assembly, run by the VM on every valid test |
| Driver, Makefile, tests | `main.c`; `make`, `make test`, `make memcheck`, `make debug` |

## 9. Discussion

**Challenges.** The hardest parts were exact error positions and meaning preservation.
Positions required tracking columns through every token, placing errors inside strings
on the bad byte, and giving end of file a real position. Meaning preservation required
care with `-0`, NaN and runtime errors: `1 / 0` folds to infinity and is reported as a
warning, not as a compile error, so `-O0` and `-O1` accept the same programs. Two
lessons came from measuring rather than guessing. An optimisation can make code worse:
sharing constants caused spills. And the slowest stage was not the compiler but the VM
loader.

**Limitations.** The language has no loops or user-defined functions, so every CFG is
acyclic and liveness converges in one or two rounds. Value numbering is local to basic
blocks. Linear scan is simpler than graph colouring. The target is a virtual machine,
not real hardware. Error recovery is panic mode only, and columns count bytes, so a
non-ASCII character counts as two or more columns.

**Future work.** Global value numbering on SSA form, a graph-colouring allocator for
comparison, error messages that suggest the missing token, and loops in the language,
which would make the data-flow analysis do real iteration.

## 10. Conclusion

`jsonc` meets the acceptance targets. Nested JSON produces a correct AST, and malformed
input is rejected with its exact position, with every independent error reported in one
run. Extending JSON with expressions, references and run-time parameters gave every
course topic real work to do: an LALR(1) grammar with precedence, symbol tables and type
rules, a typed IR, three-address code, basic blocks, a CFG and liveness, six
optimisations, Sethi-Ullman ordering, linear-scan allocation, activation records and
code generation for a register machine. Differential testing, an independent oracle and
valgrind give confidence that the optimisations preserve meaning and that the compiler
does not leak memory.

## References

[1] A. V. Aho, M. S. Lam, R. Sethi, and J. D. Ullman, *Compilers: Principles, Techniques, and Tools*, 2nd ed. Boston, MA, USA: Addison-Wesley, 2006.

[2] K. D. Cooper and L. Torczon, *Engineering a Compiler*, 2nd ed. Burlington, MA, USA: Morgan Kaufmann, 2011.

[3] A. W. Appel, *Modern Compiler Implementation in C*. Cambridge, U.K.: Cambridge Univ. Press, 1998.

[4] R. Nystrom, *Crafting Interpreters*. Genever Benning, 2021. [Online]. Available: https://craftinginterpreters.com/

[5] J. Levine, *flex & bison*. Sebastopol, CA, USA: O'Reilly Media, 2009.

[6] T. Bray, Ed., "The JavaScript Object Notation (JSON) data interchange format," IETF, RFC 8259, Dec. 2017.

[7] V. Paxson, W. Estes, and J. Millaway, "Lexical analysis with Flex," manual for Flex 2.6. [Online]. Available: https://www.cs.virginia.edu/~cr4bd/flex-manual/

[8] C. Donnelly and R. Stallman, "GNU Bison: The Yacc-compatible parser generator," Free Software Foundation, manual for Bison 3.8. [Online]. Available: https://www.gnu.org/software/bison/manual/

[9] M. E. Lesk and E. Schmidt, "Lex: A lexical analyzer generator," Bell Laboratories, Murray Hill, NJ, USA, Comput. Sci. Tech. Rep. 39, 1975.

[10] S. C. Johnson, "Yacc: Yet another compiler-compiler," Bell Laboratories, Murray Hill, NJ, USA, Comput. Sci. Tech. Rep. 32, 1975.

[11] K. Thompson, "Regular expression search algorithm," *Commun. ACM*, vol. 11, no. 6, pp. 419–422, 1968.

[12] M. O. Rabin and D. Scott, "Finite automata and their decision problems," *IBM J. Res. Develop.*, vol. 3, no. 2, pp. 114–125, 1959.

[13] D. E. Knuth, "On the translation of languages from left to right," *Inf. Control*, vol. 8, no. 6, pp. 607–639, 1965.

[14] F. L. DeRemer, "Practical translators for LR(k) languages," Ph.D. dissertation, MIT, Cambridge, MA, USA, 1969.

[15] F. E. Allen, "Control flow analysis," *SIGPLAN Not.*, vol. 5, no. 7, pp. 1–19, 1970.

[16] G. A. Kildall, "A unified approach to global program optimization," in *Proc. 1st ACM Symp. Principles of Programming Languages (POPL)*, 1973, pp. 194–206.

[17] J. Cocke and J. T. Schwartz, *Programming Languages and Their Compilers: Preliminary Notes*, 2nd rev. ed. New York, NY, USA: Courant Inst. of Mathematical Sciences, New York Univ., 1970.

[18] W. M. McKeeman, "Peephole optimization," *Commun. ACM*, vol. 8, no. 7, pp. 443–444, 1965.

[19] R. Sethi and J. D. Ullman, "The generation of optimal code for arithmetic expressions," *J. ACM*, vol. 17, no. 4, pp. 715–728, 1970.

[20] G. J. Chaitin, "Register allocation & spilling via graph coloring," in *Proc. SIGPLAN Symp. Compiler Construction*, 1982, pp. 98–105.

[21] M. Poletto and V. Sarkar, "Linear scan register allocation," *ACM Trans. Program. Lang. Syst.*, vol. 21, no. 5, pp. 895–913, 1999.

[22] P. Briggs, K. D. Cooper, and L. Torczon, "Rematerialization," in *Proc. ACM SIGPLAN Conf. Programming Language Design and Implementation (PLDI)*, 1992, pp. 311–321.

[23] D. Goldberg, "What every computer scientist should know about floating-point arithmetic," *ACM Comput. Surv.*, vol. 23, no. 1, pp. 5–48, 1991.

[24] *IEEE Standard for Floating-Point Arithmetic*, IEEE Std 754-2019, 2019.

[25] N. Seriot, "Parsing JSON is a minefield," 2016. [Online]. Available: https://seriot.ch/security/parsing_json.html

[26] N. Seriot, "JSONTestSuite," GitHub repository. [Online]. Available: https://github.com/nst/JSONTestSuite

[27] N. Nethercote and J. Seward, "Valgrind: A framework for heavyweight dynamic binary instrumentation," in *Proc. ACM SIGPLAN Conf. Programming Language Design and Implementation (PLDI)*, 2007, pp. 89–100.

[28] G. Fowler, L. C. Noll, and K.-P. Vo, "FNV hash," 1991. [Online]. Available: http://www.isthe.com/chongo/tech/comp/fnv/

[29] Anthropic, "Claude Code," AI coding assistant, 2026. [Online]. Available: https://claude.com/claude-code

## Appendix A. Coverage of the course modules

Modules 3 and 4 (grammar and parsing) are named in the project brief. The other modules
are listed in the usual order of a Compiler Design course.

| Module | Topic | Where it is demonstrated |
|---|---|---|
| 1 | Compiler structure and phases | pipeline and driver (section 3, Figure 1) |
| 2 | Lexical analysis, regular expressions, finite automata | Flex scanner; NFA 188 / DFA 65 states (4.1) |
| 3 | Context-free grammars, BNF, ambiguity | JSONC grammar; FIRST and FOLLOW (4.2, 4.3) |
| 4 | LALR(1) parsing, precedence, error handling, AST | Bison parser, 95 states, panic-mode recovery, AST (4.2 to 4.4) |
| 5 | Symbol tables, semantic analysis, type checking | hash-table scopes, type rules, cycle detection (5.1) |
| 6 | Intermediate representations, three-address code | typed IR (DAG), TAC with short-circuit jumps (5.2) |
| 7.1 | Basic blocks, CFG, data-flow analysis, optimisation | leaders, CFG, liveness, six optimisations (5.3, 6) |
| 7.2 | Code generation, Sethi-Ullman, register allocation, activation records | labels, linear scan, `enter`/`leave`/`call`/`ret`, VM (7) |

## Appendix B. Sources used for study, by stage

| Stage | Main sources |
|---|---|
| Whole course | Aho, Lam, Sethi and Ullman [1]; Nystrom [4] for a gentle introduction |
| JSON and its edge cases | RFC 8259 [6]; Seriot [25], [26] |
| Scanner | [1, ch. 3]; Flex manual [7]; Levine [5]; Lesk and Schmidt [9]; Thompson [11]; Rabin and Scott [12] |
| Parser | [1, ch. 4]; Bison manual [8]; Levine [5]; Johnson [10]; Knuth [13]; DeRemer [14] |
| Semantic analysis | [1, secs. 2.7, 6.3, 6.5]; Nystrom [4, ch. 20]; FNV [28] |
| IR, TAC, CFG, liveness | [1, chs. 6, 8, 9]; Allen [15]; Kildall [16] |
| Optimisation | [1, secs. 8.5, 8.7]; Cooper and Torczon [2, ch. 8]; Cocke and Schwartz [17]; McKeeman [18]; Briggs et al. [22]; Goldberg [23]; IEEE 754 [24] |
| Back end | [1, secs. 7.2, 8.6 to 8.10]; Appel [3, chs. 6, 10, 11]; Sethi and Ullman [19]; Chaitin [20]; Poletto and Sarkar [21] |
| Tools and testing | valgrind [27]; GNU make and gdb manuals |

## Appendix C. Statement on the use of AI assistance

An AI assistant, Claude Code [29], was used in this project for research: to find and
explain compiler techniques and their original sources. It was also used to help write
and check the code, the tests and the documentation. It was not used for everything: the
group set the requirements and the working rules, made the four design decisions in
Table 1, and reviewed the results. Every technique used is credited to its original
source in the references, and every claim about correctness rests on the tests and
measurements in section 8.
