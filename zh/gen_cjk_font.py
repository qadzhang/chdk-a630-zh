#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
gen_cjk_font.py — 生成 CHDK 中文点阵字库 CHDK/FONTS/CJK.RBF 与 CJK16.RBF

WHAT : 扫描 CHDK 源码（core/ modules/ platform/ loader/ lib/ 的 C 字符串字面量）
       与运行时文本（CHDK/LANG/*.lng、CHDK/SCRIPTS、CHDK/LUALIB 的 Lua 字符串），
       收集 >= 0x2000 的 Unicode 码点，用 Noto Sans CJK SC Medium 光栅化为 1-bit 点阵，
       打包成 CJK1 私有格式，供 lib/font/cjk_font.c 在相机上加载。
WHY  : RBF 字库与内置 8x16 字库都只覆盖单字节字符集；中文字形必须由独立字库提供。
       字符集从源码与语言文件自动派生 —— 译文改了，重跑本脚本即可，永不脱节。
HOW  : 文件格式（小端，与 include/cjk_font.h 严格一致）:
         u32 magic 0x314B4A43 ("CJK1")
         u16 height   u16 wbytes
         u32 count    u32 index_off (20)   u32 glyphs_off
         u16 index[count]                     码点升序
         u8  glyphs[count * height * wbytes]  行主序、字节内 LSB 在前
       两套字库:
         CJK.RBF    24x24  菜单路径（lib/font/rbf_font.c 按当前字体高度缩放绘制）
         CJK16.RBF  16x16  8x16 路径（core/gui_draw.c，OSD / 消息框 / 对话框，1:1 绘制）
用法 :
       python3 zh/gen_cjk_font.py                 # 生成两套字库 + 预览图
       python3 zh/gen_cjk_font.py --size 16       # 只生成 16px
       python3 zh/gen_cjk_font.py --check         # 只校验：源码/语言文件里的码点是否都在字库里
       python3 zh/gen_cjk_font.py --charset-out zh/charset.txt
依赖 : python3-pil + fonts-noto-cjk
"""
import argparse
import glob
import os
import re
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(REPO, "CHDK", "FONTS")

MAGIC = 0x314B4A43
THRESHOLD = 96            # 抗锯齿灰度 -> 1bit 的阈值
CODEPOINT_MIN = 0x2000    # 低于此值由基础字库（codepage）负责

# 始终包含的中文标点与常用符号（>= 0x2000）；译文实际用到的字符由扫描补齐
ALWAYS_INCLUDE = "，。、：；！？（）—…·“”‘’《》【】～、"

# 扫描范围：C 源码字符串字面量 + 运行时文本
C_ROOTS = ["core", "modules", "platform", "loader", "lib"]
TEXT_GLOBS = ["CHDK/LANG/*.lng", "CHDK/SCRIPTS/*.lua", "CHDK/LUALIB/*.lua"]

# 剥离 C 注释但保留字符串字面量
C_COMMENT_OR_STRING = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"?', re.S)
STRING_LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*"?)')


def find_cjk_font():
    """通过 fontconfig 找 Noto Sans CJK SC Medium 的文件与 face index

    经验（魔灯项目实测）：Regular 字重 1bit 光栅化后笔画只有 1px、全角标点过细；
    Medium 字重笔画约 2px，相机小屏可读性显著更好。
    """
    import subprocess
    for name in ("Noto Sans CJK SC Medium", "Noto Sans CJK SC"):
        try:
            out = subprocess.run(
                ["fc-match", "-f", "%{file}|%{index}", name],
                capture_output=True, text=True, timeout=10).stdout.strip()
            path, idx = out.split("|")
            if os.path.exists(path):
                return path, int(idx)
        except Exception:
            pass
    for cand in ("/usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc",
                 "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"):
        if os.path.exists(cand):
            return cand, 0
    sys.exit("找不到 CJK 字体（需要 fonts-noto-cjk）")


def strip_c_comments(text):
    def repl(m):
        return m.group(0) if m.group(0).startswith('"') else " "
    return C_COMMENT_OR_STRING.sub(repl, text)


def scan_codepoints(c_roots, text_globs):
    """收集 >= 0x2000 的码点。C 源码只取字符串字面量（注释里的汉字不进字库），
    语言文件与 Lua 脚本取所有引号内文本。"""
    found = set()

    for root in c_roots:
        base = os.path.join(REPO, root)
        for path in glob.glob(os.path.join(base, "**", "*.c"), recursive=True) + \
                    glob.glob(os.path.join(base, "**", "*.h"), recursive=True):
            try:
                with open(path, encoding="utf-8", errors="ignore") as f:
                    text = strip_c_comments(f.read())
            except OSError:
                continue
            for m in STRING_LITERAL.finditer(text):
                for ch in m.group(1):
                    cp = ord(ch)
                    if cp >= CODEPOINT_MIN and not (0xD800 <= cp <= 0xDFFF):
                        found.add(cp)

    for pattern in text_globs:
        for path in glob.glob(os.path.join(REPO, pattern)):
            try:
                with open(path, encoding="utf-8", errors="ignore") as f:
                    text = f.read()
            except OSError:
                continue
            for m in STRING_LITERAL.finditer(text):
                for ch in m.group(1):
                    cp = ord(ch)
                    if cp >= CODEPOINT_MIN and not (0xD800 <= cp <= 0xDFFF):
                        found.add(cp)

    return found


def ref_window_center(font, origin, cell_w, cell_h, ref_char="国"):
    """用参考汉字定窗口中心：所有字形共用同一窗口与基线，标点才能落在正确位置
    （逐字形按自身 bbox 居中会把逗号、句号顶到格子中间）。"""
    canvas = Image.new("L", (cell_w * 3, cell_h * 3), 0)
    ImageDraw.Draw(canvas).text(origin, ref_char, font=font, fill=255)
    bbox = canvas.getbbox()
    if bbox is None:
        return (cell_w + cell_w // 2, cell_h + cell_h // 2)
    x0, y0, x1, y1 = bbox
    return ((x0 + x1) // 2, (y0 + y1) // 2)


def render_glyph(font, ch, origin, center, cell_w, cell_h, wbytes):
    """按共享窗口裁剪出 cell_w x cell_h 的 1-bit 行字节列表"""
    canvas = Image.new("L", (cell_w * 3, cell_h * 3), 0)
    ImageDraw.Draw(canvas).text(origin, ch, font=font, fill=255)

    left = center[0] - cell_w // 2
    top = center[1] - cell_h // 2
    px = canvas.load()
    rows = []
    for yy in range(cell_h):
        for b in range(wbytes):
            v = 0
            for bit in range(8):
                xx = left + b * 8 + bit
                if 0 <= xx < canvas.width and 0 <= top + yy < canvas.height:
                    if px[xx, top + yy] >= THRESHOLD:
                        v |= 1 << bit        # LSB first（与 cjk_font.h 一致）
            rows.append(v)
    return rows


def build_font(codepoints, cell):
    path, face_idx = find_cjk_font()
    font = ImageFont.truetype(path, cell, index=face_idx)
    origin = (cell, cell)
    center = ref_window_center(font, origin, cell, cell)
    wbytes = cell // 8

    cps = sorted(codepoints)
    glyphs = []
    for cp in cps:
        glyphs.append(bytes(render_glyph(font, chr(cp), origin, center, cell, cell, wbytes)))

    index = struct.pack("<%dH" % len(cps), *cps)
    hdr = struct.pack("<IHHIII", MAGIC, cell, wbytes, len(cps), 20, 20 + len(index))
    return hdr + index + b"".join(glyphs), cps


def read_font(path):
    with open(path, "rb") as f:
        blob = f.read()
    magic, height, wbytes, count, index_off, glyphs_off = struct.unpack("<IHHIII", blob[:20])
    if magic != MAGIC:
        raise ValueError("%s: bad magic 0x%08X" % (path, magic))
    index = struct.unpack("<%dH" % count, blob[index_off:index_off + count * 2])
    size = height * wbytes
    glyphs = {cp: blob[glyphs_off + i * size: glyphs_off + (i + 1) * size]
              for i, cp in enumerate(index)}
    return height, wbytes, count, index, glyphs


def make_preview(path, out_png, samples):
    """回读生成的 1-bit 字库逐点阵绘制预览 —— 所见即相机所得"""
    height, wbytes, count, index, glyphs = read_font(path)
    cell_w = wbytes * 8
    img = Image.new("L", (760, 40 + height * 2 + 20), 255)
    d = ImageDraw.Draw(img)
    d.text((8, 4), "%s  %dx%d  %d glyphs (round-trip from the .rbf)" %
           (os.path.basename(path), cell_w, height, count),
           font=ImageFont.load_default(), fill=0)
    x = 8
    y = 32
    for ch in samples:
        cp = ord(ch)
        g = glyphs.get(cp)
        if g is None:
            if cp < CODEPOINT_MIN:
                d.text((x, y), ch, font=ImageFont.load_default(), fill=0)
                x += 8
            else:
                d.rectangle([x, y, x + cell_w - 1, y + height - 1], outline=0)
                x += cell_w
            continue
        for yy in range(height):
            for xx in range(cell_w):
                if g[yy * wbytes + xx // 8] & (1 << (xx % 8)):
                    img.putpixel((x + xx, y + yy), 0)
        x += cell_w
        if x > 740:
            break
    img.save(out_png)


def check_coverage(paths, needed):
    """校验所有需要的码点都在字库里，返回缺失列表"""
    missing = {}
    for p in paths:
        if not os.path.exists(p):
            missing[p] = sorted(needed)
            continue
        _, _, _, index, _ = read_font(p)
        have = set(index)
        missing[p] = sorted(needed - have)
    return missing


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--size", type=int, choices=(16, 24), action="append",
                    help="只生成指定尺寸（可重复）；默认 24 与 16 都生成")
    ap.add_argument("--check", action="store_true",
                    help="只校验源码/语言文件用到的码点是否都在字库里")
    ap.add_argument("--preview", action="store_true", help="输出预览 PNG")
    ap.add_argument("--charset-out", default=None, help="导出字符集清单（调试）")
    args = ap.parse_args()

    sizes = args.size or [24, 16]
    out_paths = {24: os.path.join(OUT_DIR, "CJK.RBF"),
                 16: os.path.join(OUT_DIR, "CJK16.RBF")}

    cps = scan_codepoints(C_ROOTS, TEXT_GLOBS)
    cps |= {ord(c) for c in ALWAYS_INCLUDE}
    cps = {cp for cp in cps if CODEPOINT_MIN <= cp <= 0xFFFD}

    if args.check:
        missing = check_coverage([out_paths[s] for s in (24, 16)], cps)
        bad = False
        for path, miss in missing.items():
            if miss:
                bad = True
                print("缺字 %s: %d 个 -> %s" %
                      (os.path.relpath(path, REPO), len(miss),
                       "".join(chr(c) for c in miss)))
            else:
                print("OK   %s: %d 个码点全部覆盖" % (os.path.relpath(path, REPO), len(cps)))
        sys.exit(1 if bad else 0)

    os.makedirs(OUT_DIR, exist_ok=True)
    for cell in sizes:
        blob, sorted_cps = build_font(cps, cell)
        with open(out_paths[cell], "wb") as f:
            f.write(blob)
        print("字库已生成: %s" % os.path.relpath(out_paths[cell], REPO))
        print("  尺寸: %dx%d  字符数: %d  文件大小: %d 字节 (常驻内存约 %d 字节)" %
              (cell, cell, len(sorted_cps), len(blob), len(blob)))
        if args.preview:
            png = os.path.join(REPO, "zh", "preview-%d.png" % cell)
            samples = "中文菜单：光圈快门ISO，曝光补偿（自动）。音量峰值对焦！"
            make_preview(out_paths[cell], png, samples)
            print("  预览图: %s" % os.path.relpath(png, REPO))

    if args.charset_out:
        with open(args.charset_out, "w", encoding="utf-8") as f:
            f.write("".join(chr(c) for c in sorted(cps)))
        print("字符集清单: %s (%d 个)" % (args.charset_out, len(cps)))


if __name__ == "__main__":
    main()
