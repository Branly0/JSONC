#!/usr/bin/env bash

LEXER="./build/test_lexer"
pass=0
fail=0

run_test() {
    name="$1"
    input="$2"
    expected="$3"
    expected_status="$4"

    output=$(printf '%s\n' "$input" | "$LEXER" 2>&1)
    status=$?

    if [[ "$status" -eq "$expected_status" && "$output" == *"$expected"* ]]; then
        echo "PASS: $name"
        ((pass += 1))
    else
        echo "FAIL: $name"
        echo "Expected status: $expected_status"
        echo "Actual status: $status"
        echo "Expected output: $expected"
        echo "Actual output:"
        echo "$output"
        ((fail += 1))
    fi
}

run_test "Opening brace" "{" "LBRACE" 0
run_test "Closing brace" "}" "RBRACE" 0
run_test "String recognition" '"hello"' "STRING: hello" 0
run_test "Number recognition" "123.45" "NUMBER: 123.45" 0
run_test "Negative exponent" "-12.5e2" "NUMBER: -12.5e2" 0
run_test "True keyword" "true" "TRUE" 0
run_test "False keyword" "false" "FALSE" 0
run_test "Null keyword" "null" "NULL_TOKEN" 0
run_test "Invalid number" "01" "invalid number" 1
run_test "Invalid escape" '"bad\q"' "invalid string escape" 1

echo "-------------------------"
echo "Passed: $pass"
echo "Failed: $fail"

[[ "$fail" -eq 0 ]]