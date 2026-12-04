#!/bin/bash
# Run with blabla on PATH. Set BLABLA_TEST_WINDOW=1 to open the graphics window.
set -euo pipefail

test_dir=$(cd "$(dirname "$0")" && pwd)
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"
mkdir "path with spaces"
cd "path with spaces"

blabla init demo
cd demo
blabla run | tee "$scratch/hello"
grep -Fq 'Hello from demo!' "$scratch/hello"
cp CMakeLists.txt "$scratch/original.cmake"
blabla install raylib
blabla install libpcap niklasxi/greeting ftxui fmt eigen neargye/magic-enum
cp "$test_dir/consumer.cpp" src/main.cpp
blabla run
if [[ ${BLABLA_TEST_WINDOW:-0} == 1 ]]; then blabla run -- open-window; fi

cp blabla.toml "$scratch/pins"
blabla install raylib
if blabla install unknown-pkg-for-smoke-test; then exit 1; fi
if blabla install fmt@0.0.0; then exit 1; fi
cmp "$scratch/pins" blabla.toml
cmp "$scratch/original.cmake" CMakeLists.txt

# Only tracked project inputs go into this checkout.
mkdir "$scratch/restore"
cp -R src CMakeLists.txt blabla.toml "$scratch/restore"
cd "$scratch/restore"
code=0
blabla run -- "return 23" || code=$?
test "$code" = 23
echo "Passed CLI integration checks"
