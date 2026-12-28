#!/bin/bash
# check.sh quick [interact3 ...]  khi đang làm: bản debug, unit test, và những bài giả lập được nêu tên
# check.sh                        trước khi commit: thêm bản release và mọi bài giả lập
# Code không đổi từ lần đạt trước thì không chạy lại; muốn ép chạy thì xóa build/local/passed.
cd "$(dirname "$0")/.." || exit 1
out=build/local
mkdir -p $out
export JOBS=6  # máy 7 GB RAM: nhiều hơn thì phải dùng swap và chậm hẳn

step() {  # step <tên> <lệnh...>
    local name=$1 start=$SECONDS
    shift
    "$@" > "$out/$name.log" 2>&1
    local code=$?
    echo "== $name: $([ $code = 0 ] && echo OK || echo FAILED), $((SECONDS - start)) s"
    [ $code = 0 ] || { tail -n 40 "$out/$name.log" | cut -c1-300; exit 1; }
}
build() {
    [ -f "build/$1/build.ninja" ] || cmake --preset "$1" || return 1
    cmake --build --preset "$1" -j$JOBS || return 1
    # Có cảnh báo là không đạt. Xóa file .o đó để lần sau nó được biên dịch lại, cảnh báo không bị mất.
    local warned=$(awk '/Building CXX object/ {o = $NF} /warning:/ {print o}' "$out/$1-build.log" | sort -u)
    [ -z "$warned" ] || { (cd "build/$1" && rm -f $warned); return 1; }
}
unit() { ctest --test-dir "build/$1" -j$JOBS --output-on-failure; }

if [ "$1" = quick ]; then
    shift
    step debug-build build debug
    step debug-tests unit debug
    [ $# = 0 ] || step sims bash local/sims/run.sh "$@"
    exit 0
fi

now=$(find src tests data 3rd/*/.git CMakeLists.txt CMakePresets.json local/sims local/check.sh -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum)
if [ "$now" = "$(cat $out/passed 2>/dev/null)" ]; then
    echo "nothing changed since the last full check passed"
    exit 0
fi
step debug-build build debug
step debug-tests unit debug
step sims bash local/sims/run.sh
step release-build build release
step release-tests unit release
tail -n 1 $out/sims.log
echo "$now" > $out/passed
