#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 .ino 生成函数原型头（替代 Arduino IDE 自动加原型的机制）。
用法: gen_proto.py <in.ino> <out.h> [额外 .ino ...]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from proto_lib import protos_of  # noqa: E402


def main():
    src, dst = sys.argv[1], sys.argv[2]
    lines = ["// 自动生成，勿手改 —— 由 tools/gen_proto.py 从 .ino 提取", "#pragma once"]
    seen = set()
    for p in [src] + sys.argv[3:]:
        for s in protos_of(p):
            if s not in seen:
                seen.add(s)
                lines.append(s)
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %s (%d protos)" % (dst, len(seen)))


if __name__ == "__main__":
    main()
