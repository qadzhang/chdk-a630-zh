#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
check_lng.py — CHDK 语言文件自检（AGENTS.md §5/§6 的机器校验）

校验 CHDK/LANG/chinese.lng 相对 CHDK/LANG/english.lng：
  1. ID 集合完全一致（不漏、不多）
  2. 每条的 printf 占位符序列一致（数量、顺序、宽度）
  3. 每条的 \\n 数量一致
  4. 文本内没有未转义的半角 "（解析器会在第一个未转义引号处截断）
  5. UTF-8 编码合法且无 BOM（english.lng 也已转为 UTF-8）
  6. 宽度预算（文本单位：ASCII 1，CJK 2；1 单位 = FONT_WIDTH = 8px）
  7. 报告未翻译条目（中文与英文相同，多为技术词，属预期）

用法: python3 zh/check_lng.py
"""
import os
import re
import sys

EN = "CHDK/LANG/english.lng"
ZH = "CHDK/LANG/chinese.lng"

LINE_RE = re.compile(r'^\s*(\d+)\s+"((?:[^"\\]|\\.)*)"\s*(?://.*)?$')
# printf 说明符。注意标志位里不含空格：CHDK 的格式串不用空格标志，而
# "battery % level" 这类字面 % 必须不被当成说明符。
FMT_RE = re.compile(r'%[-+#0]*[0-9]*(?:\.[0-9]+)?[a-zA-Z%]')

# 宽度预算：id -> (最大文本单位, 说明)
BUDGET = {
    137: (6, "消息框按钮"),
    138: (6, "消息框按钮"),
    139: (6, "消息框按钮"),
    140: (6, "消息框按钮"),
    559: (20, "ALT 帮助屏首列"),
    560: (20, "ALT 帮助屏首列"),
    561: (14, "ALT 帮助屏次列"),
    562: (14, "ALT 帮助屏次列"),
    563: (35, "ALT 帮助屏整行"),
    564: (35, "ALT 帮助屏整行"),
    567: (35, "ALT 帮助屏整行"),
    642: (15, "数独菜单项"),
    643: (15, "数独菜单项"),
    644: (15, "数独菜单项"),
    645: (15, "数独菜单项"),
    646: (15, "数独菜单项"),
    647: (15, "数独菜单项"),
    648: (15, "数独菜单项"),
    649: (15, "数独菜单项"),
}
BENCH_CONTROLS = (634, 635, 636)      # 三个控件合计 < 31 单位


def parse(path, encoding):
    entries = {}
    problems = []
    with open(path, "rb") as f:
        raw = f.read()
    if encoding == "utf-8":
        if raw.startswith(b"\xef\xbb\xbf"):
            problems.append("%s: 含 UTF-8 BOM" % path)
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError as e:
            problems.append("%s: UTF-8 解码失败 %s" % (path, e))
            return entries, problems
    else:
        text = raw.decode(encoding)

    for no, line in enumerate(text.split("\n"), 1):
        if not line.strip() or line.lstrip().startswith("//"):
            continue
        m = LINE_RE.match(line.rstrip("\r"))
        if not m:
            problems.append("%s:%d 无法解析: %r" % (path, no, line[:60]))
            continue
        i = int(m.group(1))
        if i in entries:
            problems.append("%s:%d ID %d 重复" % (path, no, i))
        entries[i] = m.group(2)
    return entries, problems


def units(s):
    """与 lib/font/cjk_font.c 的 utf8_units() 同一规则"""
    return sum(2 if ord(c) >= 0x2000 else 1 for c in s)


def main():
    en, en_problems = parse(EN, "utf-8")
    zh, zh_problems = parse(ZH, "utf-8")
    problems = en_problems + zh_problems

    missing = sorted(set(en) - set(zh))
    extra = sorted(set(zh) - set(en))
    if missing:
        problems.append("chinese.lng 缺少 ID: %s" % missing)
    if extra:
        problems.append("chinese.lng 多出 ID: %s" % extra)

    untranslated = []
    for i in sorted(set(en) & set(zh)):
        e, z = en[i], zh[i]

        # 2) 占位符序列
        fe, fz = FMT_RE.findall(e), FMT_RE.findall(z)
        if fe != fz:
            problems.append("ID %d 占位符不一致: 英文 %s / 中文 %s" % (i, fe, fz))

        # 3) \n 数量
        if e.count("\\n") != z.count("\\n"):
            problems.append("ID %d \\n 数量不一致: 英文 %d / 中文 %d"
                            % (i, e.count("\\n"), z.count("\\n")))

        # 4) 未转义引号（正则已保证解析正确，这里再确认没有裸引号残留）
        if '"' in z.replace('\\"', ""):
            problems.append("ID %d 文本内含未转义的半角引号" % i)

        # 6) 宽度预算
        if i in BUDGET:
            limit, what = BUDGET[i]
            if units(z) > limit:
                problems.append("ID %d (%s) 超宽: %d > %d 单位  %r"
                                % (i, what, units(z), limit, z))

        if e == z:
            untranslated.append(i)

    # 跑分三个控件合计
    if all(i in zh for i in BENCH_CONTROLS):
        total = sum(units(zh[i]) for i in BENCH_CONTROLS)
        if total >= 31:
            problems.append("跑分控件 634+635+636 合计 %d 单位，应 < 31" % total)

    # 8) 本固件只支持 UTF-8 语言包（lib/lang/lang.c 会拒绝其余的）
    utf8_packs, legacy = [], []
    langdir = os.path.dirname(EN)
    for name in sorted(os.listdir(langdir)):
        if not name.endswith(".lng"):
            continue
        with open(os.path.join(langdir, name), "rb") as f:
            data = f.read()
        try:
            data.decode("utf-8")
            utf8_packs.append(name)
        except UnicodeDecodeError:
            legacy.append(name)
    for must in ("chinese.lng", "english.lng"):
        if must not in utf8_packs:
            problems.append("%s 必须是 UTF-8（当前不是）" % must)
    print("可切换的 UTF-8 语言包: %s" % utf8_packs)
    print("单字节语言包（运行时会被拒绝）: %d 个" % len(legacy))

    print("english.lng: %d 条   chinese.lng: %d 条" % (len(en), len(zh)))
    print("未翻译（与英文相同，多为技术词）: %d 条 %s"
          % (len(untranslated), untranslated))

    if problems:
        print("\n发现 %d 个问题:" % len(problems))
        for p in problems:
            print("  -", p)
        return 1

    print("\nOK: ID 覆盖、占位符、\\n 数量、引号转义、编码、宽度预算全部通过")
    return 0


if __name__ == "__main__":
    sys.exit(main())
