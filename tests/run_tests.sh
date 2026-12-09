#!/usr/bin/env bash
# Runs the compiler over tests/valid and tests/invalid and reports pass/fail.
#
#   tests/valid/*.json    must be ACCEPTED  (exit code 0)
#   tests/invalid/*.json  must be REJECTED  (exit code 1..127)
#
# A crash (exit >= 128, e.g. segfault = 139) is always a FAIL, even for invalid
# input: rejecting bad input means reporting an error, not dying.
#
# Usage: bash tests/run_tests.sh [path/to/jsonc]   (default: build/jsonc)

set -u

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="${1:-build/jsonc}"

if [ ! -x "$BIN" ]; then
    echo "error: compiler binary '$BIN' not found or not executable (run 'make' first)" >&2
    exit 2
fi

ERR="$(mktemp)"
trap 'rm -f "$ERR"' EXIT

pass=0
fail=0

run_case() {
    local expect="$1" file="$2" status verdict
    "$BIN" "$file" >/dev/null 2>"$ERR"
    status=$?

    if [ "$status" -ge 128 ]; then
        verdict="FAIL (crashed, exit $status)"
    elif [ "$expect" = accept ] && [ "$status" -eq 0 ]; then
        verdict="PASS"
    elif [ "$expect" = reject ] && [ "$status" -ne 0 ]; then
        verdict="PASS"
    else
        verdict="FAIL (expected $expect, exit $status)"
    fi

    if [ "$verdict" = PASS ]; then
        pass=$((pass + 1))
        printf '  PASS  %s\n' "$file"
    else
        fail=$((fail + 1))
        printf '  %s  %s\n' "$verdict" "$file"
        sed 's/^/        | /' "$ERR"
    fi
}

shopt -s nullglob

echo "== valid inputs (must be accepted) =="
for f in "$HERE"/valid/*.json; do run_case accept "${f#"$PWD"/}"; done

echo "== invalid inputs (must be rejected) =="
for f in "$HERE"/invalid/*.json; do run_case reject "${f#"$PWD"/}"; done

echo
echo "Result: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
