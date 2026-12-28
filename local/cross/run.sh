#!/bin/bash
# So các node mật mã với openssl và Python (cần gói cryptography). Chạy song song.
src=$(cd "$(dirname "$0")" && pwd)
root=$src/../..
out=$root/build/local/cross
mkdir -p "$out/work" && cd "$out" || exit 1
g++ -std=c++20 -O1 -I"$root/src" "$src/drive.cpp" "$root"/src/core/*.cpp "$root"/src/nodes/*.cpp -lcrypto -o drive || exit 1
for t in cross kdf chacha raw; do python3 "$src/$t.py" > "$t.log" 2>&1 & done
wait
for t in cross kdf chacha raw; do
    echo "== $t"
    tail -n 8 "$t.log"
done
