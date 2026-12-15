#!/usr/bin/env bash
# Runs the compiler over every test folder and reports pass/fail.
#
#   tests/valid/     NAME.json / NAME.jsonc must compile (exit 0) and run (exit 0).
#                    NAME.out     (optional) the exact output the program must print.
#                    NAME.params  (optional) one NAME=VALUE per line, passed as -D.
#                    Every valid file is also run with -O0, -r 3, -r 16 and
#                    --no-sethi-ullman: the output must not change. This checks
#                    that the optimiser and the register allocator preserve meaning.
#   tests/invalid/   must be rejected (exit 1) with an "error:" message.
#                    NAME.expected (optional) line 1: "LINE:COL" of the first error;
#                                  line 2 (optional): text the message must contain;
#                                  line 3 (optional): "count N", the number of errors
#                                  (checks that error recovery finds them all).
#   tests/runtime/   must compile (exit 0) but fail when run (exit 3).
#                    NAME.params as above.
#
# A crash (exit >= 128, e.g. segfault = 139) is always a FAIL: rejecting bad
# input means reporting an error, not dying.
#
# Usage: bash tests/run_tests.sh [--memcheck] [path/to/jsonc]   (default: build/jsonc)
#   --memcheck  run every compiler call under valgrind; any memory error or
#               leak is a FAIL (slow: use it before handing in, not every time).

set -u

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MEMCHECK=0
if [ "${1:-}" = "--memcheck" ]; then
    MEMCHECK=1
    shift
fi
BIN="${1:-build/jsonc}"

if [ ! -x "$BIN" ]; then
    echo "error: compiler binary '$BIN' not found or not executable (run 'make' first)" >&2
    exit 2
fi

RUN=("$BIN")
if [ "$MEMCHECK" -eq 1 ]; then
    if ! command -v valgrind >/dev/null; then
        echo "error: --memcheck needs valgrind (sudo apt install valgrind)" >&2
        exit 2
    fi
    # Exit code 99 means valgrind found a problem; the compiler never uses 99.
    RUN=(valgrind -q --leak-check=full --errors-for-leak-kinds=definite,possible
         --error-exitcode=99 "$BIN")
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

pass=0
fail=0
why=""     # reason for the current failure; empty while the test passes

# jsonc ARGS...: run the compiler; stdout -> $TMP/out, stderr -> $TMP/err.
# Sets $status. Records a failure reason if it crashed or valgrind complained.
jsonc() {
    "${RUN[@]}" "$@" >"$TMP/out" 2>"$TMP/err"
    status=$?
    if [ "$status" -ge 128 ]; then
        why="${why:-crashed (exit $status) running: jsonc $*}"
    elif [ "$status" -eq 99 ]; then
        why="${why:-valgrind found a memory error or leak running: jsonc $*}"
    fi
}

# Reads NAME.params (if any) into the array DEFS as -D arguments.
load_params() {
    DEFS=()
    local file="$1" line
    [ -f "$file" ] || return 0
    while IFS= read -r line || [ -n "$line" ]; do
        case "$line" in ''|'#'*) continue ;; esac
        DEFS+=(-D "$line")
    done <"$file"
}

report() {
    local name="$1"
    if [ -z "$why" ]; then
        pass=$((pass + 1))
        printf '  PASS  %s\n' "$name"
    else
        fail=$((fail + 1))
        printf '  FAIL  %s: %s\n' "$name" "$why"
        [ -s "$TMP/err" ] && sed 's/^/        | /' "$TMP/err" | head -n 8
    fi
}

check_valid() {
    local src="$1" base="${1%.*}"
    load_params "$base.params"

    jsonc -o "$TMP/prog.jsm" "$src"
    [ -z "$why" ] && [ "$status" -ne 0 ] && why="compile failed (exit $status)"
    if [ -z "$why" ]; then
        jsonc --exec "$TMP/prog.jsm" "${DEFS[@]}"
        [ -z "$why" ] && [ "$status" -ne 0 ] && why="running the program failed (exit $status)"
    fi
    [ -z "$why" ] && cp "$TMP/out" "$TMP/expected_run"
    if [ -z "$why" ] && [ -f "$base.out" ] && ! cmp -s "$TMP/out" "$base.out"; then
        why="output differs from $(basename "$base.out"):"$'\n'"$(diff "$base.out" "$TMP/out" | head -n 10 | sed 's/^/        > /')"
    fi
    local cfg
    for cfg in "-O0" "-r 3" "-r 16" "--no-sethi-ullman"; do
        [ -n "$why" ] && break
        # $cfg is split into words on purpose ("-r 3" -> "-r" "3").
        # shellcheck disable=SC2086
        jsonc $cfg --run "$src" "${DEFS[@]}"
        if [ -z "$why" ] && { [ "$status" -ne 0 ] || ! cmp -s "$TMP/out" "$TMP/expected_run"; }; then
            why="output changes with $cfg (exit $status): an optimisation or the register allocator changed the meaning"
        fi
    done
}

check_invalid() {
    local src="$1" base="${1%.*}"
    jsonc -o "$TMP/prog.jsm" "$src"
    if [ -z "$why" ] && [ "$status" -ne 1 ]; then
        why="expected to be rejected with exit 1, got exit $status"
    fi
    local first
    first="$(grep -m1 -E ':[0-9]+:[0-9]+: error: ' "$TMP/err")"
    if [ -z "$why" ] && [ -z "$first" ]; then
        why="no 'file:line:col: error:' message on stderr"
    fi
    if [ -z "$why" ] && [ -f "$base.expected" ]; then
        local want_pos want_text want_count got_pos got_count
        want_pos="$(sed -n 1p "$base.expected" | tr -d '[:space:]')"
        want_text="$(sed -n 2p "$base.expected")"
        want_count="$(sed -n 3p "$base.expected" | sed -n 's/^count[[:space:]]*//p')"
        got_count="$(grep -cE ':[0-9]+:[0-9]+: error: ' "$TMP/err")"
        got_pos="$(printf '%s\n' "$first" | sed -E 's/^.*:([0-9]+:[0-9]+): error: .*$/\1/')"
        if [ "$got_pos" != "$want_pos" ]; then
            why="first error at $got_pos, expected $want_pos"
        elif [ -n "$want_text" ] && ! printf '%s\n' "$first" | grep -qF -- "$want_text"; then
            why="message does not contain: $want_text"
        elif [ -n "$want_count" ] && [ "$got_count" != "$want_count" ]; then
            why="$got_count errors reported, expected $want_count"
        fi
    fi
}

check_runtime() {
    local src="$1" base="${1%.*}"
    load_params "$base.params"
    jsonc -o "$TMP/prog.jsm" "$src"
    [ -z "$why" ] && [ "$status" -ne 0 ] && why="compile failed (exit $status); it should compile and fail only when run"
    if [ -z "$why" ]; then
        jsonc --exec "$TMP/prog.jsm" "${DEFS[@]}"
        if [ -z "$why" ] && [ "$status" -ne 3 ]; then
            why="expected a runtime error (exit 3), got exit $status"
        elif [ -z "$why" ] && ! grep -q 'runtime error' "$TMP/err"; then
            why="exit 3 but no 'runtime error' message"
        elif [ -z "$why" ] && [ -s "$TMP/out" ]; then
            why="printed partial output before the runtime error"
        fi
    fi
}

shopt -s nullglob
[ "$MEMCHECK" -eq 1 ] && echo "(memcheck: every run goes through valgrind, this is slow)"

for kind in valid invalid runtime; do
    case "$kind" in
        valid)   echo "== valid inputs (must compile and run; output checked) ==" ;;
        invalid) echo "== invalid inputs (must be rejected at the right position) ==" ;;
        runtime) echo "== runtime errors (must compile, then fail when run) ==" ;;
    esac
    for f in "$HERE/$kind"/*.json "$HERE/$kind"/*.jsonc; do
        why=""
        : >"$TMP/err"
        "check_$kind" "$f"
        report "$kind/$(basename "$f")"
    done
done

echo
echo "Result: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
