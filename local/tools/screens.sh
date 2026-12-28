#!/bin/bash
# Vẽ cả cửa sổ app ra PNG ở build/local/screens mà không mở cửa sổ, để xem bố cục.
cd "$(dirname "$0")/../.." || exit 1
R=$PWD; out=$R/build/local/screens; I=$R/3rd/imgui
bash local/sims/run.sh interact > /dev/null || exit 1  # để có sẵn các file .o mới nhất
mkdir -p "$out"
F="-std=c++20 -O1 -w -D_GLIBCXX_ASSERTIONS -I$R/src -I$I -I$I/backends -isystem $R/3rd/json/single_include -isystem $R/3rd/portable-file-dialogs"
g++ $F local/tools/screens.cpp $(ls build/local/sims/inc/{core,nodes,project,editor}_*.o) build/local/sims/inc/null.o build/debug/libimgui.a -lcrypto -lglfw -lGL -lEGL -o "$out/screens.bin" || exit 1
cd "$out" && rm -f ./*.png cfg/drafts/draft-*.json && env PATH=/nonexistent ./screens.bin
