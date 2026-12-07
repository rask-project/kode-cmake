#!/bin/sh
# Gives Kode's demo project (a copy, never Kode's own) presets and a test
# suite with one failing case, for the guide's images.
set -eu
[ $# -eq 1 ] || { echo "usage: $0 AURORA_COPY" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
cp -R "$here/demo/tests" "$here/demo/CMakePresets.json" "$1/"
grep -q 'add_subdirectory(tests)' "$1/CMakeLists.txt" ||
    printf '\nenable_testing()\nadd_subdirectory(tests)\n' >>"$1/CMakeLists.txt"
