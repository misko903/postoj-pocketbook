#!/bin/sh
# The tests on Windows without CMake: needs "pip install ziglang". Elsewhere use CMake. Files are compiled side by side.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/win
new=$(ls -t src/core/*.h tests/*.h | head -1)
pids=""
for f in src/core/*.cpp tests/*.cpp; do
    o="build/win/$(basename "$f" .cpp).o"
    if [ -e "$o" ] && [ "$o" -nt "$f" ] && [ "$o" -nt "$new" ]; then continue; fi
    python -m ziglang c++ -std=c++14 -O1 -g0 -Wall -Wextra -include cstdio -include string -include vector -include fstream \
        -include tests/win_compat.h -Isrc/core -isystem third_party/stb -DTEST_DATA='"tests/data"' -c "$f" -o "$o" &
    pids="$pids $!"
done
for p in $pids; do wait "$p"; done
python -m ziglang c++ build/win/*.o -o build/win/tests.exe
build/win/tests.exe "$@"
