#!/bin/bash
# Thao tác ngẫu nhiên trên app chạy ẩn, dừng ở lỗi đầu tiên của mỗi seed: fuzz.sh [giây] [seed...]
root=$(cd "$(dirname "$0")/../.." && pwd)
out=$root/build/local/fuzz
seconds=${1:-50}
shift
mkdir -p "$out/inc" && cd "$out" || exit 1
sed -e "s|^SRC := .*|SRC := $root/local/sims/|" -e 's/-O1 -D_GLIBCXX_ASSERTIONS/-O1 -g1 -D_GLIBCXX_DEBUG -fsanitize=undefined -fsanitize-trap=all -fno-omit-frame-pointer/' \
    -e 's/; g++ \$^/; g++ -rdynamic $^/' "$root/local/sims/Makefile" > fuzz.mk
bin=${FUZZ:-fuzz}  # hoặc fuzz_import: mở file project hỏng
make -s -j5 -f fuzz.mk $bin.bin || exit 1
for seed in ${*:-1 2 3}; do
    run=$out/run/$seed-$(date +%s)
    mkdir -p "$run/cfg/$bin"
    (cd "$run" && ulimit -v 3000000 && SEED=$seed SECONDS_=$seconds timeout $((seconds + 60)) env PATH=/nonexistent "$out/$bin.bin" > log.txt 2>&1
     code=$?; echo "== seed $seed: exit $code, $(grep -a 'steps,' log.txt)"
     [ $code = 0 ] || { echo "   $run/log.txt"; grep -a FAILED log.txt | sort | uniq -c | head -5; grep -av '^\./\|fuzz.bin(' log.txt | tail -8; grep -a 'fuzz.bin(' log.txt | grep -ao '+0x[0-9a-f]*) *\[0x[0-9a-f]*\]\|\[0x[0-9a-f]*\]' | grep -ao '\[0x[0-9a-f]*' | tr -d '[' | head -14 > frames.txt; }) &
done
wait
