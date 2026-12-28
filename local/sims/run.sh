#!/bin/bash
# Biên dịch những gì đã đổi rồi chạy các bài giả lập song song. Không mở cửa sổ nào.
# Dùng lại thư viện của bản debug, nên build bản debug trước (check.sh tự lo việc đó).
#   run.sh              mọi bài
#   run.sh interact28   chỉ những bài được nêu tên
src=$(cd "$(dirname "$0")" && pwd)
out=$src/../../build/local/sims
mkdir -p "$out/inc" "$out/sim" "$out/run" && cd "$out" || exit 1
sims=${*:-$(cd "$src" && ls interact*.cpp | sed 's/.cpp//')}
make -s -j"${JOBS:-6}" -f "$src/Makefile" sims.bin > make.log 2>&1
if [ $? != 0 ]; then grep -E -A3 'error|Error' make.log | head -40; echo "BUILD FAILED"; exit 1; fi

# Mỗi bài chạy trong một thư mục mới, nên không bị ảnh hưởng bởi lần chạy trước.
# PATH trống để không bài nào mở được hộp thoại chọn file.
run_one() {
    rm -rf "run/$1"
    mkdir -p "run/$1/cfg/$1"
    (cd "run/$1" && timeout 60 /usr/bin/stdbuf -o0 env PATH=/nonexistent ../../sims.bin "$1") > "$1.log" 2>&1
    echo "exit $?" >> "$1.log"
}
export -f run_one
# 6 bài một lúc: chạy tất cả cùng lúc thì chậm hơn và dễ quá giờ.
printf '%s\n' $sims | xargs -P "${JOBS:-6}" -I{} bash -c 'run_one {}'

ok=0
total=0
for t in $sims; do
    total=$((total + 1))
    if tail -n 1 "$t.log" | grep -qx 'exit 0'; then
        ok=$((ok + 1))
        continue
    fi
    echo "FAIL $t"
    tail -n 30 "$t.log"
done
echo "$ok of $total simulations OK"
[ "$ok" = "$total" ]
