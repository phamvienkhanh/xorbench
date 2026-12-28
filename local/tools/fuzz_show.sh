#!/bin/bash
# Tóm tắt các lần chạy fuzz mới nhất của từng seed: hành động cuối và ngăn xếp hàm.
cd "$(dirname "$0")/../../build/local/fuzz/run" || exit 1
for seed in $(ls | sed 's/-.*//' | sort -un); do
    d=$(ls -d "$seed"-* | sort -t- -k2 -n | tail -1)
    [ -n "$1" ] && [ "$seed" != "$1" ] && continue
    grep -aq '^OK' "$d/log.txt" && { echo "#### $d OK: $(grep -a 'steps,' "$d/log.txt")"; continue; }
    echo "#### $d"
    grep -a 'FAILED' "$d/log.txt" | sort | uniq -c | head -4
    grep -av '\[0x\|FAILED' "$d/log.txt" | tail -7 | cut -c1-240
    grep -a 'fuzz[a-z_]*.bin(.*+0x' "$d/log.txt" | sed 's/.*fuzz[a-z_]*.bin(\([^+]*\)+.*/\1/' | c++filt | cut -c1-150 | head -9
done
