#!/bin/bash
# Sinh hàm main chọn bài theo tên: sims.bin interact3
echo '#include <cstring>'
for t in "$@"; do echo "extern \"C\" int run_$t();"; done
echo 'int main(int argc, char** argv) {'
for t in "$@"; do echo "    if (argc == 2 && std::strcmp(argv[1], \"$t\") == 0) return run_$t();"; done
echo '    return 2;'
echo '}'
