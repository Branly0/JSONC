# T1: Test files

| | |
|---|---|
| **Owner** | |
| **Size** | about one evening |
| **You need** | to know JSON and use a text editor. No C. |
| **Files you change** | `tests/valid/` and `tests/invalid/` only |
| **Wait for** | the lead to confirm the [shared conventions](README.md#3-shared-conventions-proposal-the-lead-confirms-before-t1-t2-and-t4-start) |

## Why this task matters

Our first milestone is that nested JSON gives a correct AST and that malformed input is
rejected with its line and column. Your files are how we prove it. Because you write them
before the code exists, they tell the lead and the scanner author exactly what to build.
`make test` then runs them automatically after every change.

## What to do

1. **Learn the grammar.** Read the railroad diagrams on
   [json.org](https://www.json.org/json-en.html) and keep them open while you work.

2. **Name files** as `<area>_<what>.json`, in lowercase with underscores. For example:
   `number_leading_zero.json`, `string_bad_escape.json`.

3. **Valid files** go in `tests/valid/`. Each file tests one feature. Ideas:
   - strings: every escape (`\" \\ \/ \b \f \n \r \t`), `é`, an empty string `""`
   - numbers: `0`, `-0`, `12`, `-3.5`, `1e5`, `1E+2`, `2.5e-3`
   - structure: `[]`, `{}`, `[[]]`, `{"a":{}}`, an object with 20 or more members, an
     array that mixes every kind of value
   - whitespace: tabs, Windows line endings (CRLF), spaces around every token
   - deep nesting, 1,000 levels:
     ```sh
     python3 -c "print('[' * 1000 + ']' * 1000)" > tests/valid/nesting_depth_1000.json
     ```
   Editors sometimes change tabs and line endings. Use `printf` when the exact bytes
   matter:
   ```sh
   printf '{\r\n\t"a": 1\r\n}\r\n' > tests/valid/whitespace_crlf_tab.json
   ```

4. **Invalid files** go in `tests/invalid/`. Each file has **exactly one** error, so its
   position is clear. Ideas:
   - numbers: `[01]`, `[1.]`, `[.5]`, `[+1]`, `[0x1F]`, `[1e]`, `[-]`
   - strings: single quotes `['a']`, a missing closing quote, a bad escape `["\x41"]`, a
     real line break inside a string
   - literals: `[True]`, `[NULL]`, `[nul]`, `[NaN]`
   - structure: `{1: 2}` (the key is not a string), `[1]]`, `{} {}` (two values),
     `[1 2]`, `{"a"}`, `{,}`
   - an empty file, and a file with only spaces

   Put some of the errors on line 2 or later, after spaces or a tab. That way line and
   column counting is really tested.

5. **Expected positions.** Next to each invalid file, add a `.expected` file containing
   one line, `line:column`, worked out with the position rule in the shared conventions.
   For example, `number_leading_zero.json` contains `[01]`, so
   `number_leading_zero.expected` contains `1:2`.

   Also add `.expected` files for the four invalid files that already exist:

   | File | `.expected` | Why |
   |---|---|---|
   | `missing_comma.json` | `3:3` | `"b"` on line 3 starts at column 3 |
   | `missing_colon.json` | `1:7` | `1` stands where the `:` should be |
   | `bad_literal.json` | `1:11` | the wrong word `tru` starts at column 11 |
   | `unclosed_brace.json` | `3:1` | the file ends (after the last line break) while `}` is still missing |

6. **Don't guess.** Some cases have no agreed answer yet. Keep them out of `valid/` and
   `invalid/`, and list them in your PR description instead:
   - trailing commas `[1,2,]` and comments `// ...` (we still have to decide whether
     comments are allowed)
   - duplicate keys `{"a":1,"a":2}` (open decision 1)
   - a single plain value at the top level, like `42` or `"hi"`. That is valid JSON, but
     maybe not a valid configuration file (decision 1).
   - numbers too big for a double, like `1e400` or a 30-digit integer (decision 1)
   - very deep nesting, such as 100,000 levels
   - a byte-order mark at the start of the file, invalid UTF-8 bytes, `"\ud800"` (half of
     a surrogate pair)

7. **Run** `make test`. With today's placeholder most of your valid files will fail, which
   is fine. Only check that the runner picks up your files and that nothing crashes. The
   `.expected` files are not checked until T2 is done.

## Done when

- [ ] about 15 new valid files and 15 new invalid files, one feature or one error each
- [ ] every invalid file has a `.expected` file, including the four existing ones
- [ ] every file name says what it tests
- [ ] open questions are listed in the PR description
- [ ] the PR changes only files under `tests/`

## Learn

Start here:
- [json.org](https://www.json.org/json-en.html): all of JSON on one page.
- [RFC 8259](https://www.rfc-editor.org/rfc/rfc8259): the official JSON standard.
  Sections 2 to 7 are short and say exactly what is valid.

Go deeper:
- [Parsing JSON is a Minefield](https://seriot.ch/security/parsing_json.html): how real
  parsers disagree on edge cases. It's a great source of test ideas.
- [JSONTestSuite](https://github.com/nst/JSONTestSuite): hundreds of test files named
  `y_` (must accept), `n_` (must reject) and `i_` (the implementation decides). That's the
  same idea as our valid, invalid and open-questions split. Use it for ideas, but write
  our own files.
