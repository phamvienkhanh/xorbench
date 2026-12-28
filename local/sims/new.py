#!/usr/bin/env python3
"""Tạo bài giả lập mới từ khung chung: new.py interact30, rồi viết phần thân vào chỗ TODO."""
import pathlib
import sys

here = pathlib.Path(__file__).parent
name = sys.argv[1]
target = here / f"{name}.cpp"
if target.exists():
    sys.exit(f"{target} already exists")
head = (here / "head.txt").read_text().replace("@NAME@", name)
target.write_text(head + "        // TODO\n" + (here / "tail.txt").read_text())
print(target)
