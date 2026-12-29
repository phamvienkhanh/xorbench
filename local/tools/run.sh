#!/bin/bash
# run.sh bench | run.sh analysis | run.sh repeat [speed] | run.sh crack_rate file.txt... | run.sh contrast_accent | run.sh contrast_note
src=$(cd "$(dirname "$0")" && pwd)
root=$src/../..
out=$root/build/local/tools
name=$1
shift
mkdir -p "$out"
if [ "$name" = bench ]; then  # khung hình với nhiều node và file 100 MB, biên dịch tối ưu
    dir=$root/build/local/bench
    mkdir -p "$dir/inc" "$dir/cfg/bench" && cd "$dir" || exit 1
    make -s -j5 -f "$root/local/sims/Makefile" BENCH=1 bench.bin && ./bench.bin
    exit
fi
case $name in
    contrast_accent | contrast_note) lib=("$root/src/editor/theme.cpp" "$root/build/debug/libimgui.a") ;;
    crack_rate) lib=("$root"/src/core/*.cpp "$root"/src/nodes/*.cpp -lcrypto) ;;
    repeat | analysis) lib=("$root"/src/core/*.cpp "$root"/src/nodes/*.cpp "$root"/src/project/*.cpp -lcrypto) ;;
    *) sed -n 2p "$0"; exit 1 ;;
esac
g++ -std=c++20 -O2 -I"$root/src" -I"$root/tests" -I"$root/3rd/imgui" -isystem "$root/3rd/json/single_include" \
    "$src/$name.cpp" "${lib[@]}" -o "$out/$name" && "$out/$name" "$@"
