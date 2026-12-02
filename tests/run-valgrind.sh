#!/bin/bash
# Runs every unit test under valgrind memcheck; fails if a test fails or valgrind reports an error.
# Usage: tests/run-valgrind.sh BUILD_DIR
BUILD_DIR=$1
SUPP=$(dirname "$(realpath "$0")")/valgrind.supp
FAILED=0
for test in "$BUILD_DIR"/tests/ut_*/ut_*; do
    [ -x "$test" ] && [ -f "$test" ] || continue
    name=$(basename "$test")
    if QT_QPA_PLATFORM=offscreen valgrind -q --error-exitcode=99 --leak-check=no --suppressions="$SUPP" \
        "$test" > "$BUILD_DIR/$name.valgrind.log" 2>&1; then
        echo "PASS  $name"
    else
        echo "FAIL  $name (log: $BUILD_DIR/$name.valgrind.log)"
        FAILED=1
    fi
done
exit $FAILED
