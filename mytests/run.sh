#!/bin/bash
# Runs ../inventory on every mytests/T*/ case in a scratch folder and
# compares standard output and any expected saved files.
cd "$(dirname "$0")" || exit 1
prog="${PROG:-$(pwd)/../inventory}"
pass=0; total=0
for t in T*/; do
    t=${t%/}; total=$((total+1))
    run=$(mktemp -d)
    cp "$t"/*.txt "$run"/ 2>/dev/null
    rm -f "$run/expected_output.txt"
    (cd "$run" && "$prog" < input.txt > actual_output.txt); code=$?
    ok=1
    [ $code -eq 0 ] || { echo "  $t: exit code $code"; ok=0; }
    diff -u "$t/expected_output.txt" "$run/actual_output.txt" || ok=0
    for f in "$t"/expected_files/*; do
        [ -f "$f" ] || continue
        diff -u "$f" "$run/$(basename "$f")" || ok=0
    done
    [ $ok -eq 1 ] && { echo "PASS $t"; pass=$((pass+1)); } || echo "FAIL $t"
    rm -rf "$run"
done
echo "Result: $pass of $total tests passed."
[ $pass -eq $total ]
