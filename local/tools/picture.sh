#!/bin/bash
# Vẽ các project mẫu ra PNG ở build/local/picture mà không mở cửa sổ, rồi giải nén lại bằng ImageMagick để so từng điểm.
#   picture.sh [project.json...]
cd "$(dirname "$0")/../.." || exit 1
R=$PWD; out=$R/build/local/picture; I=$R/3rd/imgui
bash local/sims/run.sh interact > /dev/null || exit 1  # để có sẵn các file .o mới nhất
mkdir -p "$out/a" "$out/b"
F="-std=c++20 -O1 -D_GLIBCXX_ASSERTIONS -I$R/src -I$I -I$I/backends -isystem $R/3rd/json/single_include -isystem $R/3rd/portable-file-dialogs"
g++ $F -O2 local/tools/picture.cpp src/app/render_picture.cpp $(ls build/local/sims/inc/{core,nodes,project,editor}_*.o) build/local/sims/inc/null.o build/debug/libimgui.a -lcrypto -lglfw -lGL -lEGL -o "$out/picture.bin" || exit 1
# Hai cỡ ô khác nhau phải cho cùng một ảnh, trừ vài điểm bị làm tròn khác ở mép dây.
(cd "$out" && ./picture.bin a 700 "$@") & (cd "$out" && ./picture.bin b 2048 "$@" > b/log) & wait
bad=0
for f in "$out"/a/*.png; do
    n=$(basename "$f" .png)
    magick "$f" -depth 8 "rgb:$out/$n.decoded" && cmp "$out/$n.decoded" "${f%.png}.rgb" || { echo "$n: PNG does not decode to the drawn picture"; bad=1; }
    differ=$(cmp -l "$out/a/$n.rgb" "$out/b/$n.rgb" | awk '{a=strtonum("0"$2); b=strtonum("0"$3); d=a>b?a-b:b-a; if (d>8) n++} END {print n+0}')
    [ "$differ" -lt 500 ] || { echo "$n: tile sizes differ in $differ values"; bad=1; }
done
[ $bad = 0 ] && echo "$(ls "$out"/a/*.png | wc -l) pictures OK"
exit $bad
