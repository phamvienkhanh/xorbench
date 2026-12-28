#!/bin/bash
# Kiểm tra mọi thứ rồi mới commit: verify.sh "tiêu đề" "nội dung". Không đạt thì dừng, không commit.
cd "$(dirname "$0")/.." || exit 1
bash local/check.sh > build/local/check.log 2>&1
bad=$?
cut -c1-300 build/local/check.log | tail -n 40
if [ $bad != 0 ]; then echo "NOT COMMITTED"; exit 1; fi
git diff --check || exit 1
[ $# = 0 ] && exit 0
git add CLAUDE.md README.md docs/SPEC src tests data local CMakeLists.txt CMakePresets.json && git commit -q -m "$1" -m "$2" -m "Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>"
git log --oneline | head -1; git status --short
