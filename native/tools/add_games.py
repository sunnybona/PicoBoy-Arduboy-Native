#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 native/src/<Game> 里的游戏自有文件镜像到 native/games_src/<Game>，
   剔掉每个游戏自带的 Arduboy2 库副本（否则头文件会和 native/lib/arduboy 打架），
   再生成一个 .cpp 编译单元 —— 等价于 Arduino IDE 干的事：
     先 include Arduino.h/Arduboy2.h，再把 .ino 拼起来，并在第一个"代码行"之前
     插入所有顶层函数的原型（GCC 没有 Arduino 那套自动原型机制）。

用法: python tools/add_games.py
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from proto_lib import protos_of  # noqa: E402

NAT = os.path.dirname(HERE)
SRC = os.path.join(NAT, "src")
DST = os.path.join(NAT, "games_src")
WRAP = os.path.join(NAT, "games")

# 每款游戏都自带一份的库副本（编译必须用 native/lib 里的那一份）
LIB_NAMES = {
    "Arduboy2.cpp", "Arduboy2.h",
    "Arduboy2Audio.cpp", "Arduboy2Audio.h",
    "Arduboy2Beep.cpp", "Arduboy2Beep.h",
    "Arduboy2Core.cpp", "Arduboy2Core.h",
    "Arduboy2Data.cpp", "Arduboy2Data.h",
    "ArduboyTones.cpp", "ArduboyTones.h",
    "ArduboyTonesPitches.h",
    "ArduboyPlaytune.cpp", "ArduboyPlaytune.h",
    "Sprites.cpp", "Sprites.h",
    "SpritesB.cpp", "SpritesB.h",
    "SpritesCommon.h",
    "glcdfont.c",
    "ab_logo.c",
    "Arduboy2ESP.h",
}

# 子目录里同名文件是否真的是库副本（Astarok 有自己的 src/images/Sprites.h，必须留）
LIB_MARK = re.compile(
    r'\b(?:class|namespace)\s+(Arduboy2|Arduboy2Base|Arduboy2Core|Sprites|SpritesB|ArduboyTones|ArduboyPlaytune)\b'
    r'|\b(?:Arduboy2|Arduboy2Base|Sprites|ArduboyTones|ArduboyPlaytune)::')


def _read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


def mirror(game):
    s = os.path.join(SRC, game)
    d = os.path.join(DST, game)
    if os.path.isdir(d):
        shutil.rmtree(d)
    kept = 0
    for root, dirs, files in os.walk(s):
        dirs[:] = [x for x in dirs if x not in (".git", "build", "__pycache__")]
        rel = os.path.relpath(root, s)
        for fn in files:
            src = os.path.join(root, fn)
            if fn in LIB_NAMES:
                if rel == ".":
                    continue                      # 根目录的同名文件 = 库副本
                head = _read(src)[:4000]
                if LIB_MARK.search(head):
                    continue                  # 子目录里的库副本
            if fn.endswith((".hex", ".uf2", ".elf", ".bin", ".zip", ".pgm")):
                continue
            tdir = d if rel == "." else os.path.join(d, rel)
            os.makedirs(tdir, exist_ok=True)
            shutil.copy2(src, os.path.join(tdir, fn))
            kept += 1
    return kept


def ino_files(game, d):
    main = game + ".ino"
    allino = []
    for root, dirs, files in os.walk(d):
        for fn in files:
            if fn.endswith(".ino"):
                allino.append(os.path.relpath(os.path.join(root, fn), d).replace("\\", "/"))
    allino.sort()
    if main in allino:
        allino.remove(main)
        allino.insert(0, main)
    return allino


def included_set(d):
    """游戏目录里被 #include "xxx" 引用的文件（这些不能再单独编译，否则重复定义）。"""
    inc = set()
    for root, dirs, files in os.walk(d):
        for fn in files:
            if not fn.endswith((".ino", ".cpp", ".c", ".h", ".hpp")):
                continue
            p = os.path.join(root, fn)
            for m in re.finditer(r'#\s*include\s+"([^"]+)"', _read(p)):
                cand = os.path.normcase(os.path.normpath(os.path.join(root, m.group(1))))
                if os.path.isfile(cand):
                    inc.add(cand)
    return inc


def sources_of(d):
    """返回该游戏需要交给编译器单独编译的 .cpp/.c 列表（相对 d）。"""
    inc = included_set(d)
    out = []
    for root, dirs, files in os.walk(d):
        for fn in files:
            if not fn.endswith((".cpp", ".c")):
                continue
            p = os.path.join(root, fn)
            if os.path.normcase(os.path.normpath(p)) in inc:
                continue
            # 子目录里没有任何 #include 的孤立 .c（例如 Nineteen43 的 MIDI 数据，
            # 实际没人引用）—— Arduino 也不会编它，跳过，免得缺宏报错。
            rel = os.path.relpath(p, d)
            if os.sep in rel and "#include" not in _read(p):
                continue
            out.append(rel.replace("\\", "/"))
    out.sort()
    return out


def insert_protos(text, protos):
    """像 Arduino IDE 那样，把原型插到开头那段 #include/#define/注释的末尾。"""
    lines = text.split("\n")
    i = 0
    in_block = False
    while i < len(lines):
        ln = lines[i]
        s = ln.strip()
        if in_block:
            if "*/" in s:
                in_block = False
            i += 1
            continue
        if s == "" or s.startswith("//"):
            i += 1
            continue
        if s.startswith("/*"):
            if "*/" not in s:
                in_block = True
            i += 1
            continue
        if s.startswith("#"):
            # 预处理行可能用反斜杠续行
            while s.endswith("\\") and i + 1 < len(lines):
                i += 1
                s = lines[i].strip()
            i += 1
            continue
        break
    block = ["", "// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）====="]
    block += protos
    block.append("// ===== 原型结束 =====")
    block.append("")
    return "\n".join(lines[:i] + block + lines[i:])


def main():
    games = sorted([x for x in os.listdir(SRC)
                    if os.path.isdir(os.path.join(SRC, x))
                    and any(f.endswith(".ino") for f in os.listdir(os.path.join(SRC, x)))])
    os.makedirs(WRAP, exist_ok=True)
    # 清掉旧一轮生成的原型头
    gen = os.path.join(WRAP, "gen")
    if os.path.isdir(gen):
        shutil.rmtree(gen)
    report = []
    for g in games:
        n = mirror(g)
        d = os.path.join(DST, g)
        inos = ino_files(g, d)

        seen, protos = set(), []
        for rel in inos:
            for s in protos_of(os.path.join(d, rel)):
                if s not in seen:
                    seen.add(s)
                    protos.append(s)

        head = ["// %s —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元" % g,
                "#include <Arduino.h>",
                "#include <Arduboy2.h>"]
        body = insert_protos(_read(os.path.join(d, inos[0])), protos)
        tail = []
        for rel in inos[1:]:
            tail.append("// ---- %s ----" % rel)
            tail.append(_read(os.path.join(d, rel)))
        out = "\n".join(head) + "\n" + body + "\n" + "\n".join(tail) + "\n"
        # 报错时行号还能对回原文件
        with open(os.path.join(WRAP, g + ".cpp"), "w", encoding="utf-8", newline="\n") as f:
            f.write(out)

        srcs = sources_of(d)
        sc = ["# 自动生成，勿手改 —— by tools/add_games.py", "set(GAME_SRCS"]
        for rel in srcs:
            sc.append('    "%s"' % os.path.join(d, rel).replace("\\", "/"))
        sc.append(")")
        with open(os.path.join(WRAP, g + "_sources.cmake"), "w",
                  encoding="utf-8", newline="\n") as f:
            f.write("\n".join(sc) + "\n")
        report.append((g, n, len(inos), len(protos), len(srcs)))
    print("%-26s %6s %4s %5s %5s" % ("game", "files", "ino", "proto", "srcs"))
    for g, n, ni, np_, ns in report:
        print("%-26s %6d %4d %5d %5d" % (g, n, ni, np_, ns))
    print("\n共 %d 款" % len(report))


if __name__ == "__main__":
    sys.exit(main())
