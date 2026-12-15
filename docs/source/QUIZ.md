# Defence preparation quiz

Questions for every section of the guide (JSONC_Guide.docx), to check that you can
explain every part of the compiler and every step of how it was made. Each question is
followed by its answer in a shaded box; cover the box while you answer. Each answer ends
with the guide section to reread if you got it wrong.

**How to use it.** Answer out loud *without* looking, as in the defence, then check.
Mark the questions you missed and come back to them the next day. Spend extra time on
sections 4 to 8 (the front end, the project's main topic) and on section 26 (how the
project was produced). Section D has open questions an examiner is likely to ask;
practise them in under a minute each. Section E has exercises that need a terminal.

---

## 1. The big picture

**1.1** Name the stages of the compiler in order, and what each one produces.
<details><summary>Answer</summary>

Scanner → tokens; parser → AST; semantic analysis → checked, typed AST with symbol tables;
IR lowering → typed IR (a DAG); IR folding → simplified IR with Sethi-Ullman labels;
TAC generation → three-address code, one procedure per object/array; CFG + optimiser →
basic blocks, optimised TAC; register allocation → a register or slot per temporary;
code generation → JSM assembly; VM → the JSON output. (Guide 1.2)
</details>

**1.2** Which stages form the front end, the middle end and the back end? Why does the
split matter?
<details><summary>Answer</summary>

Front end: scanner, parser, semantic analysis (they depend on the source language).
Middle end: IR, folding, TAC, CFG, optimiser (independent of both the syntax and the
machine). Back end: register allocation, code generation, VM (they depend on the target
machine). The split means a change of syntax only touches the front end, and a new
target only touches the back end. (Guide 1.2, 23)
</details>

**1.3** Why does the driver stop after any stage that reports an error?
<details><summary>Answer</summary>

Later stages assume valid input: the IR assumes every reference is resolved and every
type is correct. Stopping early keeps those stages simple and makes it impossible for
them to crash on bad input. (Guide 1.2, 18)
</details>

---

## 2. Why C, Flex and Bison

**2.1** What does Flex take as input, and what does it generate?
<details><summary>Answer</summary>

A `.l` file with regular expressions and C actions. It generates a C file containing
`yylex()`, a scanner driven by a finite automaton (DFA) built from the regular
expressions. (Guide 2.2, 5.1)
</details>

**2.2** Give one advantage of Bison over a hand-written recursive-descent parser, and one
advantage of recursive descent.
<details><summary>Answer</summary>

Bison: the grammar rules *are* the code, Bison proves there is no ambiguity (it reports
conflicts), and precedence is declared in a few lines. Recursive descent: full control,
easier custom error messages and error recovery, no generated code. (Guide 2.3)
</details>

**2.3** Why did we generate code for our own machine instead of real x86?
<details><summary>Answer</summary>

It keeps every course topic (registers, spills, procedures, activation records) but
needs no assembler, linker or platform calling convention; it behaves the same on every
computer; and the VM checks the code while it runs, so `make test` can verify the
final result. Java (JVM) and WebAssembly use the same idea. (Guide 2.4)
</details>

---

## 3. The design decisions

**3.1** Most JSON libraries accept duplicate keys. Why do we reject them?
<details><summary>Answer</summary>

RFC 8259 only says names SHOULD be unique and does not define what happens otherwise;
real parsers disagree (first wins, last wins, error). In a configuration file a duplicate
is almost always a mistake, so an error is safest. It is also a good use of the symbol
table. (Guide 3, decision 1)
</details>

**3.2** Why did we add expressions to JSON? Why were *parameters* (`$name`) needed too?
<details><summary>Answer</summary>

Plain JSON has no computation, so there is nothing to optimise, no registers to allocate
and nothing for Sethi-Ullman to order. With expressions but no parameters, constant
folding would compute everything at compile time and the back end would only load
constants. Parameters are known only at run time, so real code must be generated.
(Guide 3, decision 4)
</details>

**3.3** Why two IRs (a typed tree and three-address code) instead of one?
<details><summary>Answer</summary>

Tasks that follow the structure of expressions (type checking, constant folding,
Sethi-Ullman labels) are easiest on a tree. Tasks about the order of execution (basic
blocks, CFG, liveness, register allocation) need a flat list of instructions. GCC and
LLVM also use several IRs. (Guide 3, decision 2)
</details>

**3.4** Why not a stack machine as the target?
<details><summary>Answer</summary>

A stack machine has no registers, so there would be no register allocation and
Sethi-Ullman ordering would have nothing to save. (Guide 3, decision 3)
</details>

**3.5** Is every JSON file valid JSONC? Is every JSONC file valid JSON?
<details><summary>Answer</summary>

Every JSON file is valid JSONC (we did not add trailing commas, so nothing JSON rejects
is needed). A JSONC file is valid JSON only if it uses none of the extensions: no
comments, expressions, references or parameters. (Guide 3, "The name JSONC")
</details>

---

## 4. The JSONC language

**4.1** What are the values of `10 - 3 - 2`, `2 + 3 * 4`, `true || false && false` and
`false ? 1 : true ? 2 : 3`?
<details><summary>Answer</summary>

`5` (`-` is left-associative), `14` (`*` binds tighter), `true` (`&&` binds tighter than
`||`), `2` (`?:` is right-associative). (Guide 4.4)
</details>

**4.2** Why is `"port": $port + 1` an error, and how do you fix it?
<details><summary>Answer</summary>

Parameters are always strings (command-line values are text), and `+` needs two numbers
or two strings. Write `num($port) + 1` to add, or `$port + str(1)` to join text.
(Guide 4.6, 8.4)
</details>

**4.3** Which of these are valid: `[1, 2,]`, `{"a": .5}`, `{"a": -0}`, `{"a": 01}`?
<details><summary>Answer</summary>

Only `{"a": -0}` (it prints `-0`). Trailing commas are not allowed, numbers cannot start
with `.`, and leading zeros are not allowed: the same rules as JSON. (Guide 4.1)
</details>

**4.4** What can a reference point to, and where does its path start?
<details><summary>Answer</summary>

A string, number, boolean or null, never an object or array. The path always starts at
the root of the document (`@name` inside a nested object still means the top-level
`name`). Keys with spaces need quotes: `@"my key"`. (Guide 4.5)
</details>

---

## 5. Stage 1: the scanner

**5.1** State Flex's two matching rules. Use them to explain what happens with `true`,
`trueish` and `01`.
<details><summary>Answer</summary>

(1) Longest match wins; (2) on a tie, the rule written first wins. `true` matches the
`"true"` rule and the identifier rule with the same length; `"true"` comes first, so it
is the keyword. `trueish` is longer as an identifier, so it is an identifier (then
reported as an unknown word). For `01`, the number rule matches only `0`, but the
catch-all `[0-9][0-9A-Za-z_.]*` matches `01`, which is longer, so we report
*invalid number '01'*. (Guide 5.3)
</details>

**5.2** How does every token get its line and column?
<details><summary>Answer</summary>

Flex runs the macro `YY_USER_ACTION` before every action. Ours calls `update_location()`,
which stores the start position in `yylloc` and advances the current line/column over
the matched text (newline → next line, column 1). (Guide 5.4)
</details>

**5.3** Why is the block comment pattern not simply `"/*".*"*/"`?
<details><summary>Answer</summary>

`.` does not match newlines, so multi-line comments would fail; and with longest match,
`.*` would run on to the *last* `*/` on the line, swallowing code between two comments.
Our pattern `"/*"([^*]|"*"+[^*/])*"*"+"/"` stops at the first `*/` and handles runs of
stars. (Guide 5.6)
</details>

**5.4** Why is the nesting limit checked in the scanner?
<details><summary>Answer</summary>

The scanner sees the brackets before anything is built, so absurdly deep input is
stopped before it uses memory or can overflow the C stack in the recursive later
stages. Without it, deep input would hit Bison's stack limit with the unhelpful
*memory exhausted*. (Guide 5.7)
</details>

**5.5** What is a surrogate pair, and what do we do with `"\ud83d\ude00"` and `"\udc00"`?
<details><summary>Answer</summary>

JSON's `\u` escape has only 4 hex digits, so characters above U+FFFF are written as two
escapes (a high and a low surrogate, as in UTF-16). We combine the pair into one
character (😀) and write it as UTF-8. A lone surrogate like `\udc00` is not a character,
so it is an error. (Guide 5.5)
</details>

**5.6** How does Flex turn our 29 patterns into C code? Name the two constructions and give our numbers.
<details><summary>Answer</summary>

Each pattern becomes an NFA by **Thompson's construction**, and the NFAs are joined into
one (188 NFA states). The **subset construction** turns it into a DFA, where each state
stands for a set of NFA states (65 DFA states). The table is compressed into
`build/lexer.c`. The numbers come from `flex -v -o /dev/null src/lexer.l`. (Guide 5.9)
</details>

**5.7** How does the DFA implement "longest match"?
<details><summary>Answer</summary>

It moves one character at a time and remembers the last accepting state it passed. When
no move is possible it backs up to that point and runs that pattern's action, so the
longest possible token wins, in constant time per character. (Guide 5.9)
</details>

**5.8** Which two scanner errors are fatal, and why can parsing not continue after them?
<details><summary>Answer</summary>

An unterminated `/*` comment (everything after it is inside the comment, so nothing can
be trusted) and nesting deeper than 1,000 levels (the limit exists to stop processing).
The scanner then reports end of input. Every other lexical error lets error recovery
continue. (Guide 5.8)
</details>

---

## 6. Stage 2: the parser

**6.1** In `object : '{' members '}' { $$ = $2; $$->pos = at(@1); }`, what are `$$`,
`$2` and `@1`?
<details><summary>Answer</summary>

`$$` is the value this rule produces (the object node), `$2` is the value of the second
symbol (`members`, the node built by the members rule), and `@1` is the location of the
first symbol, the `{`, so the object's position is its opening brace. (Guide 6.2)
</details>

**6.2** What are "shift" and "reduce"? Describe how `{ "a": 1 }` is parsed.
<details><summary>Answer</summary>

Shift pushes the next token on the stack; reduce replaces the right side of a rule on
top of the stack by its left side (and runs the action). For `{ "a": 1 }`: shift `{`,
`"a"`, `:`, `1`; reduce `NUMBER → expr → value`; reduce `STRING ':' value → members`;
shift `}`; reduce `'{' members '}' → object`. The parser picks shift or reduce from its
state and one lookahead token. (Guide 6.3)
</details>

**6.3** The expression grammar is ambiguous. How does Bison know that `1 + 2 * 3` is
`1 + (2 * 3)`? What is `%prec UMINUS` for?
<details><summary>Answer</summary>

Precedence declarations: lines further down bind tighter (`%left '*'` is below
`%left '+'`), and `%left`/`%right` give associativity. Bison uses them to resolve the
shift/reduce conflicts. Unary minus uses the same `'-'` token as subtraction, so its
rule says `%prec UMINUS` to take a tighter precedence. (Guide 6.4)
</details>

**6.4** Why do the list rules use left recursion (`members ',' STRING ':' value`)?
<details><summary>Answer</summary>

With left recursion the parser reduces after each element, so the stack stays small for
any length of list. Right recursion pushes every element before reducing, so a long list
needs a stack as deep as the list. (Guide 6.5)
</details>

**6.5** In
```
{
  "a": 1
  "b": 2
}
```
where is the error reported, and why there?
<details><summary>Answer</summary>

At 3:3, the start of `"b"`: *unexpected string, expecting '}' or ','*. The parser only
knows something is wrong when it sees a token that cannot fit, and that is the next
key, not the end of line 2. (Guide 6.7)
</details>

**6.6** What happens to half-built AST nodes when parsing fails?
<details><summary>Answer</summary>

Bison calls the `%destructor` for every value it discards from its stack, so they are
freed (`ast_free` for nodes, `free` for token text). `make memcheck` confirms no leaks
on invalid input. (Guide 6.8)
</details>

**6.7** What is panic-mode error recovery? Write the grammar rules we added for it.
<details><summary>Answer</summary>

After a syntax error, the parser pops its stack until it reaches a state where the
special token `error` can be shifted, then discards tokens until one that can follow
the error rule, and continues. Our rules: `members: error | members ',' error` and
`elements: error | elements ',' error`, so recovery resumes at the next `,` or closing
bracket of the nearest object or array. (Guide 6.7)
</details>

**6.8** A file has a missing comma on line 5, a trailing comma in an array on line 6 and `1 + ,` on line 7. What does `--check` print, and what is the exit code?
<details><summary>Answer</summary>

Three errors, in one run: 5:3 *unexpected string, expecting '}' or ','*; 6:14
*unexpected ']'*; 7:12 *unexpected ','*. Exit code 1. This is
`tests/invalid/syn_recovery_multiple_errors.jsonc`, whose `.expected` file says
`count 3`. (Guide 6.7, 20.6)
</details>

**6.9** After error recovery the parser has built a tree. Why is it not checked or compiled?
<details><summary>Answer</summary>

Recovery only exists to find *more* errors. The repaired tree contains placeholder nodes
and would produce wrong or misleading semantic errors. `parse_document` returns NULL if
any error was reported, so the driver stops with exit 1. (Guide 6.7)
</details>

**6.10** What happens when the scanner finds a lexical error, from Bison's point of view? Why is there no second "syntax error" message?
<details><summary>Answer</summary>

The scanner prints its message and returns the token `YYerror`. Bison treats it as an
error that has already been reported: it skips `yyerror` and goes straight to error
recovery. (Guide 5.8, 6.7)
</details>

**6.11** What is the difference between `YYERROR` and `YYABORT` in an action? Where do we use each?
<details><summary>Answer</summary>

`YYERROR` starts error recovery as if a syntax error had happened. We use it for an
unknown word and for a bad array index. `YYABORT` stops parsing for good; we use it only
when the nesting limit is exceeded. (Guide 6.7)
</details>

**6.12** Does our grammar have conflicts? Give the numbers from `build/parser.output`.
<details><summary>Answer</summary>

It has 224 shift/reduce conflicts, **all resolved** by the precedence declarations (143
as reduce, 81 as shift), and **0 unresolved** conflicts. Other numbers: 95 LALR(1) states,
54 rules (counting Bison's rule 0), 35 terminals and 12 nonterminals. The conflicts come
from the deliberately ambiguous `expr: expr '+' expr | …` rules. (Guide 6.3, 6.9)
</details>

**6.13** In state 73 the stack holds `expr '+' expr`. What does the parser do if the next token is `*`, and if it is `+`? Why?
<details><summary>Answer</summary>

With `*` it **shifts**, because `*` has higher precedence than `+` (the report says
`resolved as shift ('+' < '*')`), giving `1 + (2 * 3)`. With `+` it **reduces**, because
`+` is `%left`, giving `(1 + 2) + 3`. (Guide 6.9)
</details>

**6.14** What is FOLLOW(members), and how does it show up in our error messages?
<details><summary>Answer</summary>

FOLLOW(members) = `, }`: after the members of an object comes another member or the
closing brace. That is why a missing comma gives *expecting '}' or ','*: Bison lists the
tokens allowed in that state. (Guide 6.9)
</details>

**6.15** How do you see what Bison built, and how do you watch the parser run?
<details><summary>Answer</summary>

`make` writes `build/parser.output` (states, items, lookaheads, resolved conflicts)
because the Makefile passes `--report=states,itemsets,lookaheads,solved`. To watch it run:
`make debug`, then `JSONC_TRACE=1 build/jsonc --check FILE` prints every shift and reduce.
(Guide 6.9, 19)
</details>

---

## 7. The abstract syntax tree

**7.1** What makes the tree "abstract"? What is a tagged union?
<details><summary>Answer</summary>

Punctuation and comments are gone: brackets, commas, colons and parentheses are implied
by the tree's shape. A tagged union is a struct with a `kind` field and a `union`
holding the fields for that kind, so one node type can be any of the node kinds.
(Guide 7)
</details>

**7.2** Why does every node keep its source position?
<details><summary>Answer</summary>

So that errors and warnings in later stages (type errors, reference errors, folding
warnings) can still point at the exact line and column. (Guide 7)
</details>

---

## 8. Stage 3: semantic analysis

**8.1** How are duplicate keys found, and why is it O(n) and not O(n²)?
<details><summary>Answer</summary>

Each object gets a symbol table (a hash table). Inserting each key fails if it is
already there. Hash insert and lookup take constant time on average, so n keys cost
O(n), instead of comparing every pair of keys. (Guide 8.1)
</details>

**8.2** Are `"a"` and `"a"` duplicate keys?
<details><summary>Answer</summary>

Yes. Keys are compared after the scanner has decoded the escapes, and `a` is `a`.
Test: `tests/invalid/sem_duplicate_key_escaped.json`. (Guide 3, 8.1)
</details>

**8.3** How is the cycle in `{"a": @b, "b": @a}` detected?
<details><summary>Answer</summary>

Type checking is a depth-first search with three states per node: not checked,
in progress, done. Following a reference checks the target first; if the target is
*in progress*, we have come back to a node still being checked, which is a cycle.
(Guide 8.3)
</details>

**8.4** Write the type rule for `c ? a : b`.
<details><summary>Answer</summary>

If `c` is boolean and `a` and `b` have the same type T, then `c ? a : b` has type T.
Otherwise: *the condition before '?' must be a boolean*, or *both choices of '?:' must
have the same type*. (Guide 8.4)
</details>

**8.5** What is the "billion laughs" problem for our language, and how do we stop it?
<details><summary>Answer</summary>

Each key can reference the previous one twice (`"a1": @a0 + @a0`, …), doubling the size
each time, so 30 lines describe about a billion operations. Code generation expands
references, so it would explode. The checker computes each expression's size after
following references and rejects anything over 100,000 operations (and depth over 2,000).
(Guide 8.6)
</details>

**8.6** Why does `(1 + "x") * 2` give only one error message?
<details><summary>Answer</summary>

The `+` is reported and gets the internal type *error*. Every rule receiving an *error*
operand returns *error* again without reporting, so the `*` adds no second message.
(Guide 8.5)
</details>

---

## 9. The typed IR

**9.1** Why is the IR a DAG and not a tree? Why can it not have cycles?
<details><summary>Answer</summary>

A reference becomes a pointer to the IR node of its target, so several places share
one node. Cycles were rejected by semantic analysis, so the graph is acyclic.
(Guide 9)
</details>

**9.2** Why have a separate IR instead of optimising the AST?
<details><summary>Answer</summary>

The AST describes the text (reference nodes, how things were written) and changes when
the syntax changes. The IR describes only the meaning, with types; the optimiser and
code generator work on it and do not depend on the syntax. (Guide 9)
</details>

---

## 10. Constant folding

**10.1** Why do we *not* simplify `x + 0` to `x`, or `x * 0` to `0`?
<details><summary>Answer</summary>

They are not true for every double: `-0 + 0` is `+0` (and JSON prints `-0` and `0`
differently), and `inf * 0` and `NaN * 0` are NaN. An optimisation must keep the meaning
for every input. `x * 1` and `x - 0` are exact, so those are simplified. (Guide 10)
</details>

**10.2** How do we guarantee that folding computes exactly what the program would?
<details><summary>Answer</summary>

The folder and the VM call the same function, `eval_op()` in `src/eval.c`. There is one
definition of every operator. (Guide 10, 17.4)
</details>

**10.3** Why is `{"a": 1 / 0}` only a warning, not a compile error?
<details><summary>Answer</summary>

Without optimisation the program compiles and fails at run time. If folding turned it
into a compile error, `-O1` would change the behaviour of the program. So the compiler
warns and still generates code that fails at run time. (Guide 10)
</details>

---

## 11. Sethi-Ullman labelling

**11.1** Compute the labels for `(a + b) * (c + d)`, where every leaf has label 1.
<details><summary>Answer</summary>

Each `+`: labels 1 and 1 are equal → 2. The `*`: labels 2 and 2 are equal → 3. It needs
3 registers. (Guide 11.2)
</details>

**11.2** State the labelling rule. Why `+1` when both labels are equal?
<details><summary>Answer</summary>

Leaf: 1. Unary: the operand's label. Binary: `max(l1, l2)` if different, `l1 + 1` if
equal. If equal, whichever side goes first must keep its result in a register while the
other side, which needs just as many registers, is computed. (Guide 11.2)
</details>

**11.3** Why can the operands of `&&` not be reordered? Is reordering `+` safe?
<details><summary>Answer</summary>

`&&` must not evaluate its right side when the left is false (short-circuit), so its
order is part of its meaning. `+` has no side effects, so the result is the same in
either order; only *which* runtime error appears could change if both sides fail. Like C,
the language does not define the operand order except for `&&`, `||` and `?:`.
(Guide 11.3)
</details>

**11.4** What did Sethi-Ullman ordering change in our measurements?
<details><summary>Answer</summary>

For `num($a) - num($b) * num($c)` with 2 registers for temporaries: 0 spills and
19 instructions instead of 1 spill and 21 instructions. For
`tests/valid/sethi_ullman.jsonc`: 0 spills instead of 4. (Guide 11.4)
</details>

---

## 12. Three-address code

**12.1** Translate `num($x) * 2 + 1` into TAC.
<details><summary>Answer</summary>

```
t0 = param "x"
t1 = num(t0)
t2 = 2
t3 = t1 * t2
t4 = 1
t5 = t3 + t4
```
(Guide 12.3)
</details>

**12.2** How is `a && b` lowered, and why does it need jumps?
<details><summary>Answer</summary>

`t = a; iffalse t goto L; t = b; L:`. The right side must be skipped when the left is
false (short-circuit), which straight-line code cannot do. (Guide 12.4)
</details>

**12.3** Why does every object and array become its own procedure?
<details><summary>Answer</summary>

It gives the back end real calls, so activation records (frames, `enter`/`leave`,
`call`/`ret`) do real work, and the call stack mirrors the nesting of the document.
(Guide 12.5)
</details>

---

## 13. Basic blocks, CFG, liveness

**13.1** What are the three rules for leaders?
<details><summary>Answer</summary>

The first instruction; any label (a jump target); any instruction right after a jump.
A basic block runs from a leader to just before the next one. (Guide 13.1)
</details>

**13.2** Write the liveness equations. Why is liveness computed backwards?
<details><summary>Answer</summary>

`out[B] = ∪ in[S]` over successors S; `in[B] = use[B] ∪ (out[B] − def[B])`. Whether a
value is needed depends on what happens *later*, so information flows from the end of
the program towards the start. Repeat until nothing changes (fixpoint). (Guide 13.3)
</details>

**13.3** What do we use liveness for?
<details><summary>Answer</summary>

Dead code elimination (a result that is never live is not needed) and register
allocation (live intervals; two temporaries never live at the same time can share a
register). (Guide 13.3, 14.4, 15.2)
</details>

---

## 14. The TAC optimiser

**14.1** What does local value numbering do? Name four optimisations it performs in one
pass.
<details><summary>Answer</summary>

It gives every value in a basic block a number; equal (operator, operand numbers) means
equal value. In one pass: common subexpression elimination, copy propagation, constant
folding and branch folding (plus treating `a + b` and `b + a` as the same). (Guide 14.1)
</details>

**14.2** Why are repeated constants not shared? What happened before this rule?
<details><summary>Answer</summary>

Sharing a constant keeps one temporary live across all its uses, which needs a register
for a long time and causes spills. Reloading a constant costs one instruction; a spill
costs a store and a load. Before the fix, a 2.8 MB file had 7,507 spills; after, none.
This is called rematerialisation. (Guide 14.1, 21)
</details>

**14.3** Why does dead code elimination keep `t = param "x"` even if `t` is unused?
<details><summary>Answer</summary>

It has a side effect: it fails if the parameter was not given. Removing it could turn a
failing program into a succeeding one, which changes the meaning. The same holds for
`num()`. (Guide 14.4)
</details>

**14.4** How do we know the optimisations preserve meaning?
<details><summary>Answer</summary>

Every valid test is run with `-O0` and `-O1` (and with 3, 4 and 16 registers, with and
without Sethi-Ullman), and all outputs must be identical: differential testing. Constant
folding also uses the same evaluator as the VM. (Guide 14.5, 20.3)
</details>

---

## 15. Register allocation

**15.1** Explain linear scan. When registers run out, which interval is spilled and why?
<details><summary>Answer</summary>

Sort live intervals by start. For each interval: expire the intervals that have ended
(freeing their registers); give it a free register if there is one; otherwise spill the
interval (among the active ones and the new one) that ends last, because it would block
a register the longest. (Guide 15.3)
</details>

**15.2** With `-r 4`, only 2 registers hold temporaries. Why? Why is 3 the minimum?
<details><summary>Answer</summary>

The last two registers are scratch registers for spilled values: a binary instruction
may need both operands loaded from memory at once. So at least one register is left for
temporaries only when N ≥ 3. (Guide 15.4)
</details>

**15.3** What happens to a temporary that is live across a `call`?
<details><summary>Answer</summary>

It is kept in a frame slot, because the callee may change every register (all registers
are caller-saved). (Guide 15.4)
</details>

**15.4** Why linear scan and not graph colouring?
<details><summary>Answer</summary>

Graph colouring (Chaitin) gives slightly better code but needs an interference graph and
much more code. Linear scan is one sorted pass, fast (JIT compilers such as HotSpot have
used it), and easy to explain and test. (Guide 15.3)
</details>

---

## 16. Code generation and activation records

**16.1** What do `enter`, `leave`, `call` and `ret` do? What is an activation record?
<details><summary>Answer</summary>

`call` pushes a frame (return address) and jumps; `enter K` (prologue) reserves K slots
in it; `leave` (epilogue) frees them; `ret` pops the frame and returns. The frame is the
activation record: the memory of one call. Each call has its own, so a procedure can be
active many times at once (nesting) without the calls overwriting each other's slots.
(Guide 16.2)
</details>

**16.2** What does our peephole optimisation remove? Why does a label stop it?
<details><summary>Answer</summary>

`st [fp+K], rX` directly followed by `ld rY, [fp+K]`: the value is still in rX, so the
load is dropped (or becomes `mov rY, rX`). A jump may arrive at a label with different
register contents, so after a label we cannot assume rX still holds the value.
(Guide 16.3)
</details>

---

## 17. The virtual machine

**17.1** Why does the loader resolve jumps and calls only after reading all the lines?
<details><summary>Answer</summary>

A jump or call can name a label or procedure that is defined further down. Like a
two-pass assembler, it first records every name and position, then resolves the uses.
(Guide 17.1)
</details>

**17.2** Why does the VM print the output only at `halt`?
<details><summary>Answer</summary>

So a program that fails with a runtime error never prints half a JSON document. The
output is collected in memory first. (Guide 17.3)
</details>

**17.3** The VM once took over 2 minutes on a 2.8 MB file. Why, and what was the fix?
<details><summary>Answer</summary>

Every `call` looked up the procedure name in a list (linear search), and the file had
62,000 procedures: O(n²). We replaced the lists with hash tables, and run time became
linear. (Guide 17.1, 21)
</details>

---

## 18. Driver, errors, exit codes

**18.1** What are the four exit codes?
<details><summary>Answer</summary>

0 success, 1 input rejected (lexical, syntax or semantic error), 2 usage or file error,
3 runtime error. Distinct codes let scripts and the test runner tell the outcomes apart.
(Guide 18)
</details>

**18.2** Why do our messages look like `file:line:col: error: message`?
<details><summary>Answer</summary>

It is gcc's format, so editors and IDEs recognise it and can jump to the position.
(Guide 18)
</details>

---

## 19. The build system

**19.1** Why do generated files go into `build/`, and why are they never committed?
<details><summary>Answer</summary>

They are rebuilt from `lexer.l` and `parser.y` on every machine; committing them causes
merge conflicts and stale copies that differ from the sources. One folder keeps `src/`
clean and makes `make clean` trivial. (Guide 19)
</details>

**19.2** What was the `fileno` build error, and the fix?
<details><summary>Answer</summary>

Flex's generated code calls `fileno()`, a POSIX function. With strict `-std=c11` it is
not declared, and GCC 14+ treats the implicit declaration as an error. Defining
`_POSIX_C_SOURCE=200809L` makes it visible. (Guide 19, 21)
</details>

**19.3** What are the Makefile targets, and what does each one do?
<details><summary>Answer</summary>

`all` (default: runs Flex and Bison, compiles with `-O2 -g -Wall -Wextra -std=c11`, links
`build/jsonc`); `test` (runs `tests/run_tests.sh`); `memcheck` (the same tests under
valgrind); `debug` (`-O0 -g3` and the parser trace compiled in); `clean` (deletes
`build/`). (Guide 19)
</details>

---

## 20. Testing

**20.1** What is differential testing, and how do we use it?
<details><summary>Answer</summary>

Running the same input through different configurations and requiring identical output.
Every valid test is run with `-O0`/`-O1`, `-r 3`/`-r 4`/`-r 16` and with/without
Sethi-Ullman. (Guide 20.3)
</details>

**20.2** How do we know the expected `.out` files are right, and not just whatever the
compiler printed?
<details><summary>Answer</summary>

They were checked against an independent oracle: Python's `json` module for plain JSON,
and hand-computed values for expressions, with a strict comparison (`true ≠ 1`).
(Guide 20.2)
</details>

**20.3** How did we check that the test runner itself works?
<details><summary>Answer</summary>

We broke a copy of the tests on purpose (wrong output, wrong position, an invalid file
made valid, a runtime test that succeeds) and checked that exactly those four failed.
(Guide 20.5)
</details>

**20.4** How many tests are there, in which folders, and what does each kind check?
<details><summary>Answer</summary>

91: 24 valid (compiled, run, output compared with `.out`, and the same output under
`-O0`, `-r 3`, `-r 16`, `--no-sethi-ullman`), 61 invalid (exit 1, the exact first
`LINE:COL` and a piece of the message; optionally the exact number of errors) and 6
runtime (compile, then fail with exit 3 and no output). (Guide 20.1)
</details>

**20.5** What is in a `.expected` file?
<details><summary>Answer</summary>

Line 1: the position of the first error (`5:3`). Line 2: a piece of the message
(`expecting '}' or ','`). Optional line 3: `count N`, the exact number of errors, used for
the error recovery tests. (Guide 20.6)
</details>

**20.6** What does `make memcheck` prove, and what was the result?
<details><summary>Answer</summary>

Every test is run under valgrind with `--leak-check=full`; any invalid read or write,
use of uninitialised memory, or leak fails the test. Result: 91 of 91 clean, including
every error path. (Guide 20.4)
</details>

---

## 21. Problems we hit

**21.1** Tell the story of one problem: symptom, cause, fix, lesson.
<details><summary>Answer</summary>

Example: CSE made code worse. Symptom: a file with only constants had 7,507 spills.
Cause: value numbering reused the first temporary holding each constant, keeping it
alive across the whole object. Fix: reload constants instead of sharing them
(rematerialisation). Lesson: an optimisation can interact badly with a later stage;
measure. (Guide 21)
</details>

**21.2** Give an example of "measure before guessing" from the project.
<details><summary>Answer</summary>

When the large file was slow, timing each stage showed the compiler was linear and the
VM quadratic; the profiler then pointed at the procedure lookup. (Guide 21)
</details>

**21.3** Why did `make debug` first print no parser trace, and what was the fix?
<details><summary>Answer</summary>

The trace code was compiled in (`YYDEBUG`), but Bison only prints it when the variable
`yydebug` is non-zero at run time, and nothing set it. Now the driver sets it when the
environment variable `JSONC_TRACE` is present. (Guide 21)
</details>

**21.4** Why did Bison warn `unset value: $$` after an action was changed to use `YYERROR`?
<details><summary>Answer</summary>

Bison checks that every action gives the rule a value. The action reported an unknown
word and called `YYERROR` without setting `$$`. Setting `$$ = NULL` first removed the
warning; the value is discarded anyway. (Guide 21)
</details>

---

## 22. Course topics

**22.1** For each topic, which command shows it? Basic blocks; Sethi-Ullman; register
allocation; activation records; error positions.
<details><summary>Answer</summary>

`--cfg`; `--stats` with and without `--no-sethi-ullman`; `-r 3`/`-r 16` with `--stats`;
the `enter`/`leave`/`call`/`ret` lines in the assembly; `--check` on a file in
`tests/invalid/`. (Guide 22)
</details>

**22.2** Which course modules does the project demonstrate, and which are its main focus?
<details><summary>Answer</summary>

All of modules 1 to 7.2: compiler structure (1), lexical analysis (2), grammars and
parsing (3 and 4, the main focus: grammar, LALR(1), precedence, error positions and
recovery, AST), semantic analysis and symbol tables (5), IR and three-address code (6),
then optimisation, basic blocks, CFG and liveness (7.1) and Sethi-Ullman, register
allocation, activation records and code generation (7.2). Numbers other than 3 and 4
follow the usual course order. (Guide 22)
</details>

---

## 23. Adding a feature

**23.1** Which files change to add a power operator `**`, and which stages need no change?
<details><summary>Answer</summary>

Change: `lexer.l` (token), `parser.y` (token, `%right` precedence, rule), `common.h` and
`util.c` (operator, symbol, mnemonic), `sema.c` (type rule), `eval.c` (meaning), `vm.c`
(accept `pow`), plus tests and docs. No change: IR, TAC, optimiser, register allocator,
code generator, because they handle any binary operator. (Guide 23)
</details>

---

## 24. Sources

**24.1** Who invented LR parsing, Sethi-Ullman labelling and linear-scan allocation?
<details><summary>Answer</summary>

LR parsing: Knuth, 1965 (LALR: DeRemer, 1969). Sethi-Ullman: Sethi and Ullman, *JACM*,
1970. Linear scan: Poletto and Sarkar, *TOPLAS*, 1999. (Guide 24.4)
</details>

**24.2** Which textbook chapters cover activation records and register allocation?
<details><summary>Answer</summary>

Dragon Book (2nd ed.): 7.2 (activation records) and 8.8 (register allocation), 8.10
(Sethi-Ullman). Appel: chapters 6 and 11. (Guide 24.2)
</details>

**24.3** Who invented Lex and Yacc, and where does the regex-to-automaton method come from?
<details><summary>Answer</summary>

Lex: M. E. Lesk and E. Schmidt, Bell Labs, 1975 (Flex is a free rewrite). Yacc:
S. C. Johnson, Bell Labs, 1975 (Bison is GNU's version). Regular expression to NFA:
K. Thompson, 1968. NFA to DFA (subset construction): M. O. Rabin and D. Scott, 1959.
(Guide 24.4)
</details>

**24.4** Where do basic blocks, data-flow analysis, value numbering and peephole optimisation come from?
<details><summary>Answer</summary>

Basic blocks and flow graphs: F. E. Allen, 1970. Data-flow analysis: G. A. Kildall,
POPL 1973. Value numbering: J. Cocke and J. T. Schwartz, 1970. Peephole optimisation:
W. M. McKeeman, CACM 1965. (Guide 24.4)
</details>

**24.5** Which textbook is the main reference, and which chapters match which stages?
<details><summary>Answer</summary>

Aho, Lam, Sethi and Ullman, *Compilers: Principles, Techniques, and Tools*, 2nd ed.,
2006 (the "Dragon Book"): ch. 3 scanning, ch. 4 parsing, ch. 5 syntax-directed
translation, ch. 6 intermediate code and type checking, ch. 7 run-time environments,
ch. 8 code generation, ch. 9 data-flow analysis. (Guide 24.2)
</details>

**24.6** If you had one week to learn the whole project, in what order would you study, and what would you do first if time were short?
<details><summary>Answer</summary>

In pipeline order, following the study path: tools, JSON, scanning, automata, grammars,
LR parsing and Bison, AST, symbol tables and types, IR and folding, TAC, blocks and CFG,
optimisation, Sethi-Ullman, register allocation, run time, testing (about 50 hours).
If short of time: scanning, grammars, LR parsing, semantic analysis and optimisation
first. (Guide 24.5)
</details>

**24.7** Where did the knowledge in this project come from, and how was it checked?
<details><summary>Answer</summary>

The code and documents were written with Claude Code, an AI coding assistant, directed
by the group. Its knowledge comes from training on textbooks, manuals, papers and
open-source compilers; every technique is standard and has a citable original source.
Nothing was taken on trust: each stage has tests, every optimisation is checked by
differential testing, and memory by valgrind. (Guide 24.1)
</details>

---

## 26. How the project was produced

**26.1** What did the project brief contain, and where is it kept now?
<details><summary>Answer</summary>

The project (a JSONC compiler in C with Flex and Bison, Group 10, topic T10), the
pipeline, the deliverables (repo, README, 6 to 10 page report, at most 7 slides, a
10 + 5 minute defence, modules 1 to 7.2), four open decisions and working rules. It is
kept in `CONTEXT.md`; the working rules are in `CLAUDE.md`. (Guide 26, steps 2 and 11)
</details>

**26.2** What was in the repository before any work started, and when was it created?
<details><summary>Answer</summary>

Only a GPL v3 `LICENSE` and a one-line `README.md`, from the GitHub "Initial commit"
of 23 November 2026 (`32b25ec`). (Guide 26, steps 1 and 3)
</details>

**26.3** Which tools were checked, with which versions? What was missing and how was it installed?
<details><summary>Answer</summary>

gcc 15.2.0, make 4.4.1, gdb 17.1, valgrind 3.26.0, git 2.53.0 on Ubuntu 26.04. Flex
and Bison were missing and were installed with
`sudo apt update && sudo apt install -y flex bison` (flex 2.6.4, bison 3.8.2). (Guide 26,
steps 4 and 5)
</details>

**26.4** What was the smoke test, why was it done, and why did 3 tests fail?
<details><summary>Answer</summary>

A throwaway scanner and parser that accepted only `{}`, clearly marked as not the real
implementation. It proved that Flex, Bison, gcc and make work together through the
Makefile before real code was written. `make test` gave 5 passed and 3 failed: the three
larger valid files could not be accepted by a parser that knows only `{}`, which also
showed that the test runner really detects failures. (Guide 26, step 7)
</details>

**26.5** What build error appeared at the very start, and what does it teach?
<details><summary>Answer</summary>

With GCC 15 the generated scanner failed with *implicit declaration of function
'fileno'*: strict `-std=c11` hides POSIX functions and GCC 14+ makes this an error. Fix:
`-D_POSIX_C_SOURCE=200809L`. Also `CC ?= gcc` had no effect, because make always
defines `CC`. Lesson: test the build on the newest compiler, and know what your flags
mean. (Guide 26, step 8; 21)
</details>

**26.6** What are the four commits, and what does each contain?
<details><summary>Answer</summary>

`32b25ec` Initial commit (23 Nov): licence and README. `9f7cc64` "main frame" (9 Dec):
the skeleton, Makefile, smoke test, tests, README, CONTEXT, CLAUDE and the kickoff deck.
`0e5d256` "task distributed" (10 Dec): the task briefs T1 to T5 and the lead brief.
`cafd995` (14 Dec): the whole compiler, its tests and the documentation. (Guide 26)
</details>

**26.7** The work was first planned for three people. What was planned, and what happened?
<details><summary>Answer</summary>

A kickoff deck explained the task; three ways to split the work were proposed; task
briefs (test files, test runner, AST module, Flex scanner, course mapping, and a lead
brief) were written with steps, "done when" lists and 47 checked tutorial links. The
briefs are now study guides. (Guide 26, steps
9 and 10)
</details>

**26.8** In what order was the compiler written, and why define the headers first?
<details><summary>Answer</summary>

Headers in `include/` first, one per stage, stating what each stage takes and gives;
then the stages in pipeline order (scanner, parser and AST, semantic analysis, IR and
folding, TAC, CFG, optimiser, register allocation, code generation, VM, driver). Fixed
interfaces let each stage be written and tested alone, and its print option (`--tokens`,
`--ast`, …) shows its output before the next stage exists. (Guide 26, steps 12 and 13)
</details>

**26.9** When was a stage considered "done"?
<details><summary>Answer</summary>

When it built with zero warnings, its print option gave the right output on the
examples, it had valid and invalid tests, and `make test` and `make memcheck` passed.
(Guide 26)
</details>

**26.10** How were the expected test outputs produced without trusting the compiler?
<details><summary>Answer</summary>

A generator script wrote the test files and their expected outputs, and checked them
against an independent oracle: Python's `json` module for plain JSON, hand-computed
values for expressions, compared strictly (`true` is not `1`). (Guide 20.2; 26, step 14)
</details>

**26.11** How were the performance problems found? Give the before and after numbers.
<details><summary>Answer</summary>

By measuring: `time` on each stage and valgrind's `callgrind` profiler on a generated
2.8 MB file. The VM loader was quadratic (procedure lookup by name in a list): over
2 minutes before, about 4 seconds after switching to hash tables. Sharing constants in
CSE caused 7,507 spills: 0 after rematerialisation. (Guide 21; 26, steps 16 and 17)
</details>

**26.12** What changed in the last phase, after the main commit?
<details><summary>Answer</summary>

Panic-mode error recovery (several syntax errors in one run, two new tests with
`count N`), the Bison report file, fixes to the guide (conflict numbers, escapes), and
the final documents: the Word guide and quiz, the report draft and the defence slides,
with figures drawn from real compiler output. (Guide 26, steps 19 and 20)
</details>

**26.13** Who did what: what did you decide, and what did the AI assistant do?
<details><summary>Answer</summary>

The group wrote the brief and the working rules, installed the tools, chose all four
design decisions, reviewed the work, and committed and pushed it. Claude Code (the AI
assistant) inspected, proposed options with trade-offs, wrote the code, tests and
documents, and ran the checks. It was not allowed to make the design decisions. Say this
honestly and follow your course's rules on AI use. (Guide 24.1, 26)
</details>

**26.14** What are the working rules from `CLAUDE.md`, and why do they matter?
<details><summary>Answer</summary>

Explain the reasoning before writing code; never make the open design decisions for the
group; keep changes small and say what each file is for; no machine-specific paths or
tools (it must build on plain Ubuntu with gcc, make, flex and bison); record decisions in
`CONTEXT.md`; keep `make test` passing and add a test for every fix or feature; never
commit generated C. They keep the project understandable, reproducible and tested at
every step. (CLAUDE.md)
</details>

---

## D. Defence-style questions

Open questions an examiner is likely to ask. There is no single right answer: practise
answering in under a minute each.

**D.1** "Your input is JSON. Where is the compiler in that?"
<details><summary>Answer (outline)</summary>

JSON alone has nothing to compute, so we extended it (decision 4) with expressions,
references and run-time parameters. The program is compiled through every classic stage
to code for a register machine; the JSON output is that program's result. Show
`--tac` and the assembly of `tests/valid/config_example.jsonc`.
</details>

**D.2** "How do you handle deeply nested input?"
<details><summary>Answer (outline)</summary>

Limits at three levels: the scanner stops nesting over 1,000; the parser uses left
recursion (constant stack for long lists) and checks AST depth; the checker limits
expression depth (2,000) and expanded size (100,000) after references. So the recursive
later stages cannot overflow the C stack. Tests: `deep_nesting_1000.json` (accepted),
`lex_nesting_1001.json` (rejected at 1:1001).
</details>

**D.3** "How accurate are your error positions? Show me."
<details><summary>Answer (outline)</summary>

Line and column of the first token that cannot fit (or the exact bad byte inside a
string), checked by 61 tests that compare the exact `LINE:COL`. With error recovery, every
independent syntax error in the file is reported in one run. Demo:
`build/jsonc --check tests/invalid/missing_comma.json` → 3:3.
</details>

**D.4** "How do you know your optimisations are correct?"
<details><summary>Answer (outline)</summary>

By construction: folding uses the VM's own evaluator; we only apply identities that hold
for every double; side-effecting instructions are never deleted. By testing:
differential testing across optimisation levels, register counts and evaluation orders.
</details>

**D.5** "What would you improve with more time?"
<details><summary>Answer (outline)</summary>

Global (cross-block) value numbering or SSA form; graph-colouring register allocation for
comparison; smarter error recovery that suggests the missing token; loops or
user-defined functions in the language, which would make the CFG and liveness more
interesting (now all jumps go forward).
</details>

**D.6** "What was the hardest part?"
<details><summary>Answer (outline)</summary>

Pick one you can explain in depth: exact error positions (tokens, string escapes, EOF);
keeping optimisations meaning-preserving (`-0`, NaN, runtime errors); or the performance
bug in the VM. Use section 21.
</details>

**D.7** "Why Flex and Bison, and not a hand-written parser?"
<details><summary>Answer (outline)</summary>

See 2.2 and 2.3: the grammar is the code, conflicts are detected, precedence is
declarative, it is the course's tool. Mention the trade-off: hand-written parsers give
better control over error messages.
</details>

**D.8** "Did you use AI tools? How?"
<details><summary>Answer (outline)</summary>

Give the same answer as the report's Appendix C: an AI assistant (Claude Code) was used
for research, to find and explain techniques and their sources, and to help write and
check the code, tests and documents; the group set the requirements, made the four
design decisions and reviewed the results. Then show that you understand the code: the
examiner will test understanding, which is what this quiz is for.
</details>

**D.9** "Who did the work, and how did you organise it?"
<details><summary>Answer (outline)</summary>

Say who did what, as the participation list on the report's title page shows. The work
was planned for three people (kickoff deck, three ways to split it, task briefs).
Organisation: a written brief with working rules; the four decisions made first; headers
before code; stages in pipeline order, each tested before the next; frequent
`make test` and `make memcheck`. Mention the AI assistant as in D.8. (Guide 26)
</details>

**D.10** "Show me how your parser recovers from errors."
<details><summary>Answer (outline)</summary>

Run `build/jsonc --check tests/invalid/syn_recovery_multiple_errors.jsonc`: three errors,
one run. Explain the `error` rules in `members` and `elements`, popping the stack and
skipping to `,` or the closing bracket, and why the document is still rejected. (Guide 6.7)
</details>

**D.11** "Your expression grammar is ambiguous. Is that a problem?"
<details><summary>Answer (outline)</summary>

No: it is a deliberate choice, as in the Bison manual's calculator. The ambiguity gives
224 shift/reduce conflicts, all resolved by 8 lines of precedence declarations, and 0 are
left unresolved. The alternative, a grammar with one nonterminal per precedence level, is
longer and harder to read. Show state 73 in `build/parser.output`. (Guide 6.4, 6.9)
</details>

---

## E. Hands-on exercises

Do these in a terminal after `make`.

1. Run `build/jsonc --tokens tests/valid/comments.jsonc`. Why do no comment tokens
   appear?
2. Run `build/jsonc --ast tests/valid/arithmetic.jsonc`. Find `10 - 3 - 2` in the tree
   and show where left associativity is visible.
3. Write a file with a duplicate key three levels deep. Predict the line and column of
   the error before running `--check`.
4. Compare `build/jsonc -O0 --tac` and `build/jsonc --tac` on
   `tests/valid/common_subexpressions.jsonc`. Point at the instruction that CSE removed.
5. Run `build/jsonc -O0 --cfg tests/valid/short_circuit.jsonc` and draw the CFG of
   procedure `p1` on paper (10 blocks). Then run it without `-O0` (6 blocks). Which two
   keys lost their blocks, and which optimisation removed them? *(Answer: `"and"` and
   `"or"`: short-circuit folding on the IR turned `false && …` into `false` and
   `true || …` into `true`, so their jumps were never generated.)*
6. Run `for r in 3 4 5 8; do build/jsonc -r $r --stats tests/valid/sethi_ullman.jsonc >/dev/null; done`.
   Explain why the number of spills changes.
7. Compile `tests/valid/params.jsonc` to a `.jsm` file once, and run it twice with
   different `-D` values. Which stages ran the second time?
8. Hand-write a JSM program (see Appendix A of the guide) that prints `[1, 2]` and run it with
   `--exec`.
9. Add a test for a case not covered yet, and make it pass.
