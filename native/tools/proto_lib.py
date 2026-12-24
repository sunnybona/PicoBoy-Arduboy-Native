#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 Arduino .ino 里提取顶层函数定义的原型（替代 Arduino IDE 的自动原型机制）。

GCC 直接用编译器编 .ino 时，文件里"先调用后定义"的函数没有声明，会报
'xxx' was not declared。Arduino IDE 会在预处理阶段自动加原型，这里做同一件事。

难点（都是真踩过的）：
  * 定义后面跟行尾注释： void spawnPortal() // 造传送门   —— 旧版正则在这里漏掉
  * 签名跨行：            void foo(uint8_t a,
                                  uint8_t b)
  * 注释里的假函数、字符串里的括号、条件编译块
"""

import re

SKIP_KW = {
    "if", "for", "while", "switch", "return", "else", "do", "case", "class",
    "struct", "namespace", "typedef", "using", "template", "enum", "union",
    "public", "private", "protected", "extern", "static_assert", "sizeof",
}

# 顶层语句到 '{' 之前的整段文本应当就是 "返回类型 名字(参数)"
SIG = re.compile(r'^([A-Za-z_][\w:<>,\*&\s]*?[\s\*&])([A-Za-z_]\w*)\s*\((.*)\)$', re.S)


def strip_comments(text):
    """去掉 // 与 /* */ 注释，保留字符串/字符字面量。"""
    out = []
    i, n = 0, len(text)
    quote = None
    while i < n:
        c = text[i]
        if quote:
            out.append(c)
            if c == "\\" and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if c == quote:
                quote = None
            i += 1
            continue
        if c in "\"'":
            quote = c
            out.append(c)
            i += 1
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            if j < 0:
                break
            i = j
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
            continue
        out.append(c)
        i += 1
    return "".join(out)


def _drop_preprocessor(text):
    """把 # 开头的预处理行整行换成空行（保留行数意义不大，但要保住换行）。"""
    lines = []
    cont = False
    for ln in text.split("\n"):
        if cont or ln.lstrip().startswith("#"):
            cont = ln.rstrip().endswith("\\")
            lines.append("")
        else:
            lines.append(ln)
    return "\n".join(lines)


def protos_of(path):
    """返回该文件里所有顶层函数定义的 'ret name(args);' 列表（顺序同文件）。"""
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read().replace("\r\n", "\n")
    text = _drop_preprocessor(strip_comments(text))

    out = []
    n = len(text)
    i = 0
    depth = 0
    start = 0

    def emit(chunk):
        chunk = chunk.strip()
        if not chunk or ";" in chunk or "(" not in chunk:
            return
        m = SIG.match(chunk)
        if m is None or "(" in m.group(3) or ")" in m.group(3):
            # 签名被条件编译撕成了两行（Bomberboy 的 #ifdef ESP8266 / #else / void setup()），
            # 真正的签名是最后一个分支，那就只取最后一行。
            tail = [ln for ln in chunk.split("\n") if ln.strip()]
            if not tail:
                return
            chunk = tail[-1].strip()
            m = SIG.match(chunk)
            if m is None or "(" in m.group(3) or ")" in m.group(3):
                return
        ret, name, args = m.group(1).strip(), m.group(2), m.group(3)
        if not ret or ret in SKIP_KW or name in SKIP_KW or name == ret:
            return
        if "::" in ret or "::" in name or name.startswith("~"):
            return
        if ret.split()[-1] in SKIP_KW:
            return
        # 原型里去掉默认实参，避免"重复指定默认值"报错
        args = ",".join(a.split("=")[0].strip() for a in args.split(",") if a.strip())
        proto = "%s %s(%s);" % (ret, name, args)
        if proto not in out:
            out.append(proto)

    while i < n:
        c = text[i]
        if c == "{":
            if depth == 0:
                emit(text[start:i])
            depth += 1
        elif c == "}":
            depth = max(0, depth - 1)
            if depth == 0:
                start = i + 1
        elif c == ";" and depth == 0:
            start = i + 1
        i += 1
    return out


if __name__ == "__main__":
    import sys
    for p in sys.argv[1:]:
        protos_of(p)
        print("%s: %d" % (p, len(protos_of(p))))
