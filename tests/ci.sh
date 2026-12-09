#!/bin/bash
# Builds lipstick and runs the unit tests; GitHub CI runs it in each job of .github/workflows/tests.yml.
# Usage: tests/ci.sh plain|asan|valgrind [BUILD_DIR]
set -e
cd "$(dirname "$0")/.."
VARIANT=$1
BUILD_DIR=${2:-build}
FLAGS="-Wno-error=sfinae-incomplete"
case "$VARIANT" in
    plain | valgrind) ;;
    asan) FLAGS="$FLAGS -fsanitize=address -fno-omit-frame-pointer" ;;
    *)
        echo "Usage: $0 plain|asan|valgrind [BUILD_DIR]" >&2
        exit 2
        ;;
esac
set -x
cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="$FLAGS"
cmake --build "$BUILD_DIR"
export QT_QPA_PLATFORM=offscreen
# The tests compile some classes that liblipstick also contains: ASan would report them as ODR violations.
export ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0
if [ "$VARIANT" = valgrind ]; then
    tests/run-valgrind.sh "$BUILD_DIR"
else
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi
