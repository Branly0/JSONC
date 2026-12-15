# JSM: the JSONC target machine

JSM (JSON Stack-frame Machine) is the small, made-up register machine that
`jsonc` compiles to. The compiler writes JSM **assembly text**. The same binary
contains a **virtual machine (VM)** that loads that text and runs it, so you can
check that the generated code is correct by running it.

```sh
build/jsonc tests/valid/params.jsonc -o params.jsm   # compile to assembly
build/jsonc --exec params.jsm -D mode=prod -D port=8080 -D user=ada   # run it
build/jsonc --run tests/valid/params.jsonc -D ...   # both steps in one
```

A JSM program does one thing: it **writes one JSON value**. Instructions
compute values in registers and send them to a built-in JSON writer.

The code is in [src/codegen.c](../src/codegen.c) (writes the assembly) and
[src/vm.c](../src/vm.c) (loads and runs it).

---

## 1. Machine model

| Part | What it is |
|---|---|
| **Registers** | `r0` … `r(N-1)`, where `N` is set by `.registers N` (3 to 64). Each register holds one **typed value**: a number (64-bit double), a string, a boolean or null. At the start a register holds *no value*; reading it is a runtime error. |
| **Procedures** | Named blocks of code (`proc NAME` … `endproc`). Execution starts at `main`. |
| **Call stack** | One **activation record (frame)** per active call. A frame stores the return address (procedure and instruction), the procedure's **slots** and the slot count. Maximum depth: 100,000 calls. |
| **Slots** | Memory cells in the current frame, written `[fp+K]` (frame pointer + offset K). They hold values that do not fit in registers (**spills**) and values that must survive a call. |
| **Parameters** | Named text values given on the command line with `-D NAME=VALUE`. |
| **JSON writer** | Receives `obegin`/`key`/`emit`/`oend`/… and builds the output. It checks that the instructions form exactly one valid JSON value (for example, a key is only allowed directly inside an object). The output is printed only when `halt` succeeds, so a failed run never prints half a document. |

**All registers are caller-saved:** a `call` may change every register. The
compiler therefore keeps any value that must live across a call in a frame slot.

---

## 2. File format

```text
; a comment runs from ';' to the end of the line
.registers 4                ; must come before any code

proc main    ; the comment after the name says where it came from
    enter 0
    call p1
    leave
    halt
endproc

proc p1
    enter 1
    ...
  L1_0:                     ; a label: a name followed by ':'
    ...
    ret
endproc
```

- One instruction per line. Blank lines and comments are ignored.
- Operands are separated by commas (commas are optional; spaces also work).
- Registers: `r0`, `r1`, … (must be below `.registers`).
- Strings are written like JSON strings, with the same escapes: `"a\"b"`, `"\u00e9"`.
- Numbers are written like C/JSON numbers; `inf`, `-inf` and `nan` are also
  accepted (the optimiser may produce them, see section 6).
- Labels are local to their procedure. The compiler names them `L<proc>_<n>`.
- Loading fails (exit code 2) with `file:line: error: …` if a register number
  is too high, a label or procedure is unknown or defined twice, there is no
  `main`, `.registers` is missing, or a line cannot be read.

---

## 3. Instructions

`rD` is the destination register, `rA` and `rB` are source registers.

### Load values

| Instruction | Effect |
|---|---|
| `li rD, NUMBER` | rD = the number |
| `ls rD, "TEXT"` | rD = the string |
| `lb rD, true` / `lb rD, false` | rD = the boolean |
| `ln rD` | rD = null |
| `param rD, "NAME"` | rD = the text given with `-D NAME=VALUE`; runtime error if it was not given. The last `-D` for a name wins. |
| `mov rD, rA` | rD = rA |

### Arithmetic and logic

Binary: `OP rD, rA, rB` (rD = rA OP rB). Unary: `OP rD, rA`.

| Instruction | Operands → result | Meaning |
|---|---|---|
| `add` `sub` `mul` `div` | number, number → number | IEEE 754 double arithmetic (`1/0` gives infinity, see `emit`) |
| `mod` | number, number → number | C `fmod`: the result has the sign of the left operand (`-7 mod 3 = -1`) |
| `cat` | string, string → string | joins two strings |
| `lt` `le` `gt` `ge` | two numbers or two strings → boolean | strings compare byte by byte (`strcmp`); any comparison with NaN is false |
| `eq` `ne` | two values of the same type → boolean | null == null is true |
| `neg` | number → number | −x |
| `not` | boolean → boolean | logical not |
| `num` | string → number | reads a JSON number, allowing spaces or tabs before and after; runtime error if the text is not a number |
| `str` | number or boolean → string | shortest text that reads back as the same number (`0.1+0.2` → `"0.30000000000000004"`), or `"true"`/`"false"` |

Operands of the wrong type cause a runtime error. The compiler's type checker
guarantees this cannot happen in compiled code; only hand-written assembly
can trigger it.

The optimiser and the VM use **the same evaluator**
([src/eval.c](../src/eval.c)), so a value computed at compile time is always
bit-for-bit the value the VM would have computed.

### Jumps

| Instruction | Effect |
|---|---|
| `jmp L` | go to label L |
| `jf rA, L` | if rA is false, go to L (rA must be a boolean) |
| `jt rA, L` | if rA is true, go to L |

### Procedures and activation records

| Instruction | Effect |
|---|---|
| `call NAME` | push a new frame (return address = the next instruction) and jump to the start of procedure NAME |
| `enter K` | **prologue**: reserve K slots in the current frame (all start as null) |
| `ld rD, [fp+K]` | rD = slot K of the current frame |
| `st [fp+K], rA` | slot K of the current frame = rA |
| `leave` | **epilogue**: release this frame's slots |
| `ret` | pop the frame and continue after the `call` |
| `halt` | stop; the JSON value must be complete; print it |

Using a slot number at or above K (from `enter K`) is a runtime error. So is
reaching `endproc` without `ret` or `halt`.

### JSON output

| Instruction | Effect |
|---|---|
| `obegin` / `oend` | start / end an object |
| `abegin` / `aend` | start / end an array |
| `key "NAME"` | the next value belongs to this key (only directly inside an object) |
| `emit rA` | write the value in rA. Runtime error if it is infinite or NaN: JSON has no way to write those. |

The writer prints JSON with two-space indentation and one value per line, the
same layout as `JSON.stringify(value, null, 2)` in JavaScript.

---

## 4. How the compiler uses the machine

- **One procedure per object or array** in the source, plus `main`, which calls
  the procedure for the whole document and then halts. Nested containers
  become nested calls, so the call stack mirrors the document's nesting.
- **Registers:** with `.registers N`, the allocator gives `r0` … `r(N-3)` to
  temporaries. The last two registers are **scratch registers** that code
  generation uses to load spilled operands, since a binary instruction may
  need both of its operands loaded from slots at once. `jsonc -r N` chooses N.
- **Slots:** a temporary that does not get a register, or that is live
  across a `call`, lives in a slot. `enter K` reserves exactly the slots the
  procedure needs.
- Every procedure starts with a comment that says which source object or array
  it came from and how many registers it uses.

---

## 5. Example

Source:

```jsonc
{ "port": num($p) + 1, "tags": ["a", "b"] }
```

`build/jsonc example.jsonc` (comments added by hand after `;;`):

```text
; JSM assembly generated by jsonc
; source: example.jsonc
.registers 4

proc main    ; entry point: writes the document
    ; registers used: 0 of 2, spilled temporaries: 0
    enter 0
    call p1                ;; write the top-level object
    leave
    halt                   ;; print the result
endproc

proc p1    ; object at 1:1
    ; registers used: 2 of 2, spilled temporaries: 0
    enter 0
    obegin
    key "port"
    param r0, "p"          ;; r0 = $p (text)
    num r0, r0             ;; r0 = num($p)
    li r1, 1
    add r0, r0, r1         ;; r0 = num($p) + 1
    emit r0
    key "tags"
    call p2                ;; the array is its own procedure
    oend
    leave
    ret
endproc

proc p2    ; array at 1:32
    ; registers used: 1 of 2, spilled temporaries: 0
    enter 0
    abegin
    ls r0, "a"
    emit r0
    ls r0, "b"             ;; r0 is free again, so it is reused
    emit r0
    aend
    leave
    ret
endproc
```

Running it with `--run -D p=8080` prints:

```json
{
  "port": 8081,
  "tags": [
    "a",
    "b"
  ]
}
```

---

## 6. Runtime errors

A runtime error stops the program, prints nothing on standard output, and exits
with code 3:

```text
jsonc: runtime error: the value infinity cannot be written as JSON (division by zero or overflow?) (procedure p1, assembly line 19)
```

| Cause | Example source |
|---|---|
| a number that JSON cannot represent | `num($x) / 0`, `num($x) * 1e308`, `num($x) % 0` (NaN) |
| `num()` on text that is not a number | `num($x)` with `-D x=abc` |
| a parameter that was not given | `$port` without `-D port=…` |

Constant expressions such as `1 / 0` are folded at compile time. The compiler
then **warns**, but still produces the code (`li r0, inf`), so the error
happens at run time exactly as it would without optimisation. The optimiser
must never change whether a program succeeds.
