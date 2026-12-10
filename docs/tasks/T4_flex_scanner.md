# T4: Flex scanner

| | |
|---|---|
| **Owner** | |
| **Size** | about two evenings |
| **You need** | basic C and regular expressions. You'll learn Flex as you go. |
| **Files you change** | `src/lexer.l` |
| **Wait for** | the lead to commit `src/parser.y` with the agreed token names and `%locations` (the grammar can still be a stub), and to confirm the [shared conventions](README.md#3-shared-conventions-proposal-the-lead-confirms-before-t1-t2-and-t4-start) |

## Why this task matters

The scanner is the first stage of the compiler (course module 3, lexical analysis). It
turns characters into tokens. It is also the only part that sees lines and columns, so
every error position in the whole compiler starts here.

## What to build

Replace the throwaway placeholder in `src/lexer.l` with the real scanner.

- **Tokens:** `{ } [ ] : ,`, STRING, NUMBER, `true`, `false`, `null`.
- **Whitespace:** exactly space, tab, `\n` and `\r`. JSON allows no other whitespace.
- **NUMBER:** the exact JSON format:
  ```
  -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][-+]?[0-9]+)?
  ```
  Pass the text as written to the parser. Don't convert it to a number; that is the
  middle end's job.
- **STRING:** text between double quotes. Any character is allowed except `"`, `\` and
  control characters (bytes below 0x20). The escapes are `\" \\ \/ \b \f \n \r \t \uXXXX`.
  Hand the parser the **decoded** text, so that `"a"` and `"a"` compare as equal later
  (this matters for duplicate keys). For `\uXXXX`, turn the code point into UTF-8 bytes.
- **Positions:** for every token, set the line and column where it starts and ends in
  `yylloc`. Flex's `YY_USER_ACTION` macro runs before every rule, which makes it the usual
  place to advance the column. Matches that contain a line break (whitespace, for example)
  must advance the line and reset the column.
- **Errors:** follow the position rule in the shared conventions. Add catch-all rules for
  number-like words (`[-+.0-9eE]+`) and letter words (`[a-zA-Z]+`). Then `01`, `1.` and
  `tru` each become one wrong token reported at its start. Flex takes the **longest**
  match, and when two rules match the same length the rule written **first** wins. So put
  the correct NUMBER and keyword rules **above** the catch-alls.
- **Strings with errors** (a bad escape, a line break inside, a missing closing quote) are
  reported at the opening `"`. Start conditions are the clean way to scan a string piece
  by piece. One regex for a valid string plus one for a broken string also works.

Agree these with the lead:
- how the scanner reports an error: either print it and return a special error token
  that no grammar rule accepts, or call a shared error function
- who frees the text of STRING and NUMBER tokens (normally the AST takes ownership)
- a `--tokens` option in the driver that prints one token per line with its position,
  for example `1:3 STRING "port"`. You write the printing loop in the last section of
  `lexer.l`, and the lead adds the option to `main.c`. That is how you test without the
  real parser, and it makes a good demo of module 3 at the defence.

Stretch goal: surrogate pairs. `"😀"` is one character (😀) and must become a
single 4-byte UTF-8 sequence. A lone half (`"\ud800"`) is an open question for the lead.

## Done when

- [ ] all tokens, the exact number rule, and strings with every escape
- [ ] every token has the correct line and column (check with `--tokens` on files with tabs and several lines)
- [ ] wrong tokens are reported according to the shared conventions
- [ ] T1's invalid files with lexical errors report the right position (checked by `make test` once T2 is done)
- [ ] no warnings, and valgrind is clean
- [ ] the PR changes only `src/lexer.l`

## Learn

Start here:
- [Crafting Interpreters: Scanning](https://craftinginterpreters.com/scanning.html): what
  a scanner does and why. The examples are in Java; the ideas are the same.
- [A Compact Guide to Lex & Yacc](https://www.epaperpress.com/lexandyacc/) by Tom
  Niemann: short, with Flex and Bison used together.

Flex manual. These links point to the version 2.6 manual, which matches the flex 2.6.4
that Ubuntu installs. The official flex website documents a newer, unreleased version.
- [Patterns](https://www.cs.virginia.edu/~cr4bd/flex-manual/Patterns.html): the regex syntax.
- [How the input is matched](https://www.cs.virginia.edu/~cr4bd/flex-manual/Matching.html):
  longest match, and the first rule wins ties.
- [Start conditions](https://www.cs.virginia.edu/~cr4bd/flex-manual/Start-Conditions.html):
  for scanning strings.
- [Misc macros](https://www.cs.virginia.edu/~cr4bd/flex-manual/Misc-Macros.html):
  `YY_USER_ACTION`, for column tracking.

Flex with Bison:
- [Bison's lexcalc example](https://github.com/akimd/bison/tree/master/examples/c/lexcalc):
  a Flex scanner that fills in `yylloc` with `YY_USER_ACTION`. See `scan.l`. It uses the
  reentrant ("pure") style, so `yylloc` is a pointer there.
- [Bison manual: Location Tracking Calc](https://www.gnu.org/software/bison/manual/html_node/Location-Tracking-Calc.html):
  how the parser uses the positions you give it.

Text encoding:
- [RFC 8259](https://www.rfc-editor.org/rfc/rfc8259): sections 6 (numbers) and 7 (strings).
- [UTF-8](https://en.wikipedia.org/wiki/UTF-8): how to turn a code point into bytes.
- [UTF-16](https://en.wikipedia.org/wiki/UTF-16): what surrogate pairs are.
