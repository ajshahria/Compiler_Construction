#!/bin/bash
# Runs every tests/<category>/*.cpp through the compiler and compares with the .expected file.
#   bash tests/run_tests.sh            run all tests
#   bash tests/run_tests.sh --update   regenerate .expected files (review them with git diff!)
cd "$(dirname "$0")/.."
COMPILER=build/compiler.exe
pass=0; fail=0
for f in tests/*/*.cpp; do
    exp="${f%.cpp}.expected"
    # a test can opt out of the header rule with a first line:  // flags: --allow-no-header
    extra=$(head -1 "$f" | sed -n 's#^// flags: ##p' | tr -d '\r')
    # strip '\r' so Windows (CRLF) output and checkouts compare equal to the LF .expected files
    if [[ "$extra" == *--run* ]]; then
        # a --run test gives the program's input on its second line:  // input: 41 1.25
        input=$(sed -n '2s#^// input: *##p' "$f" | tr -d '\r')
        actual=$(printf '%s\n' "$input" | $COMPILER $extra "$f" 2>&1 | tr -d '\r')
    else
        actual=$($COMPILER $extra --headers --tac --opt "$f" 2>&1 | tr -d '\r')
    fi
    if [ "$1" == "--update" ]; then echo "$actual" > "$exp"; continue; fi
    if [ "$actual" == "$(tr -d '\r' < "$exp" 2>/dev/null)" ]; then
        pass=$((pass+1)); echo "PASS  $f"
    else
        fail=$((fail+1)); echo "FAIL  $f"
    fi
done
[ "$1" == "--update" ] && { echo "expected files updated"; exit 0; }
echo "Passed: $pass  Failed: $fail"
[ $fail -eq 0 ]
