#!/usr/bin/env python3
"""
Seven Kingdoms: Ancient Adversaries / Ambition
Unicode (UFNT v1) font resource generator for CJK / UTF-8 locales.

Copyright 2026 Seven Kingdoms: Ambition contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 2 of the License, or
(at your option) any later version.

Generates the 6 localized font resource files (FNT_{STD,SAN,MID,SMAL,NEWS,CASA}_<FONTSET>.RES)
in UFNT v1 format using Windows GDI (gdi32.dll) with an open-source CJK TrueType font
such as Noto Sans TC (SIL OFL 1.1), matching the palette indices and drop-shadow styles
of tools/genfont.c and tools/PAL_GREY.RES.

Usage:
    python tools/genfont_unicode.py --face "Noto Sans TC" --fontset ZH_TW \\
        --out-dir data/RESOURCE [--po po/zh_TW.po ...]
"""

import argparse
import ctypes
import os
import re
import struct
import sys
from ctypes import wintypes

TRANSPARENT_CODE = 255
UNICODE_FONT_MAGIC = b"UFNT"
UNICODE_FONT_VERSION = 1

# Palette indices matching tools/PAL_GREY.RES and data/RESOURCE/PAL_STD.RES
IDX_BLACK = 0
IDX_WHITE = 95        # (255, 251, 247)
IDX_GREY_48 = 147     # (48, 48, 48)
IDX_GREY_175 = 155    # (175, 175, 175)

# Style definitions matching OSYS.cpp font initialization and tools/genfont.c:
#   STD_<FS>:  ics=1, italic=0, std_h=15, black
#   SAN_<FS>:  ics=0, italic=0, std_h=14, grey48 + white (+1,+1) shadow
#   MID_<FS>:  ics=1, italic=0, std_h=14, black  + white (+1,+1) shadow
#   SMAL_<FS>: ics=1, italic=0, std_h=14, black
#   NEWS_<FS>: ics=1, italic=0, std_h=14, white  + black (+1,+1) shadow
#   CASA_<FS>: bible(ics=1, italic=1) / bard(ics=0), std_h=21, black + grey175 (-1,-1) shadow
STYLES = {
    "STD":  dict(px=15, std_h=15, y_shift=4, weight=400, fg=IDX_BLACK,   sh=None,        sh_dx=0,  sh_dy=0,  cjk_pad_r=0, min_w=1),
    "SAN":  dict(px=14, std_h=14, y_shift=4, weight=400, fg=IDX_GREY_48, sh=IDX_WHITE,   sh_dx=1,  sh_dy=1,  cjk_pad_r=1, min_w=1),
    "MID":  dict(px=15, std_h=14, y_shift=4, weight=400, fg=IDX_BLACK,   sh=IDX_WHITE,   sh_dx=1,  sh_dy=1,  cjk_pad_r=0, min_w=1),
    "SMAL": dict(px=13, std_h=14, y_shift=3, weight=400, fg=IDX_BLACK,   sh=None,        sh_dx=0,  sh_dy=0,  cjk_pad_r=0, min_w=1),
    "NEWS": dict(px=14, std_h=14, y_shift=4, weight=400, fg=IDX_WHITE,   sh=IDX_BLACK,   sh_dx=1,  sh_dy=1,  cjk_pad_r=0, min_w=1),
    "CASA": dict(px=18, std_h=21, y_shift=5, weight=400, fg=IDX_BLACK,   sh=IDX_GREY_175,sh_dx=-1, sh_dy=-1, cjk_pad_r=1, min_w=2),
}

EXTRA_SYMBOLS = (
    "\u2013\u2014\u2018\u2019\u201C\u201D\u2022\u2025\u2026\u2027"
    "\u00B0\u00B7\u00D7\u00F7\u00B1\u2190\u2191\u2192\u2193"
    "\u25A0\u25A1\u25B2\u25BC\u25CF\u25CB\u2605\u2606"
)


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD),
        ("biWidth", wintypes.LONG),
        ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD),
        ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD),
        ("biXPelsPerMeter", wintypes.LONG),
        ("biYPelsPerMeter", wintypes.LONG),
        ("biClrUsed", wintypes.DWORD),
        ("biClrImportant", wintypes.DWORD),
    ]


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", wintypes.DWORD * 3)]


class SIZE(ctypes.Structure):
    _fields_ = [("cx", wintypes.LONG), ("cy", wintypes.LONG)]


def is_fullwidth_punct(cp):
    return (
        (0x3000 <= cp <= 0x303F)
        or (0xFF01 <= cp <= 0xFF60)
        or cp in (0x2018, 0x2019, 0x201C, 0x201D, 0x2025, 0x2026, 0x2027, 0x2014)
    )


def collect_charset(po_paths, include_big5_l1=True):
    cps = set()
    # Direct-index ASCII printable + Latin-1 supplement (U+0021..U+00FF)
    for cp in range(0x21, 0x7F):
        cps.add(cp)
    for cp in range(0xA0, 0x100):
        cps.add(cp)
    # CJK punctuation & brackets (U+3001..U+301F; skip U+3000 ideographic space and tall vertical kana repeat marks)
    for cp in range(0x3001, 0x3020):
        cps.add(cp)
    # Fullwidth ASCII & punctuation
    for cp in range(0xFF01, 0xFF61):
        cps.add(cp)
    # Common typographic symbols
    for ch in EXTRA_SYMBOLS:
        cps.add(ord(ch))
    # Big5 Level 1 common Traditional Chinese + Big5 symbols (5,805 chars)
    if include_big5_l1:
        for hi in range(0xA1, 0xC7):
            for lo in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
                if hi == 0xC6 and lo > 0x7E:
                    continue
                try:
                    s = bytes([hi, lo]).decode("big5")
                    if len(s) == 1 and ord(s) >= 0x21:
                        cps.add(ord(s))
                except UnicodeDecodeError:
                    pass
    # All characters from supplied PO files
    for po_path in po_paths:
        with open(po_path, encoding="utf-8") as f:
            for line in f:
                if line.startswith("#"):
                    continue
                for m in re.findall(r'"((?:[^"\\]|\\.)*)"', line):
                    for ch in m:
                        if ord(ch) >= 0x21:
                            cps.add(ord(ch))
    # Exclude control/non-printable Latin-1 gap and ideographic space U+3000 (empty glyph)
    cps.discard(0x7F)
    cps.discard(0xAD)  # soft hyphen
    cps.discard(0x3000)
    return sorted(cps)


class GdiRenderer:
    def __init__(self, face, px, weight):
        self.gdi32 = ctypes.windll.gdi32
        self.px = px
        self.cw = px * 2 + 8
        self.ch = px + 10
        self.ox = 2
        self.oy = 2

        self.hdc = self.gdi32.CreateCompatibleDC(0)
        bmi = BITMAPINFO()
        bmi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
        bmi.bmiHeader.biWidth = self.cw
        bmi.bmiHeader.biHeight = -self.ch
        bmi.bmiHeader.biPlanes = 1
        bmi.bmiHeader.biBitCount = 32
        self.bits = ctypes.c_void_p()
        self.hbmp = self.gdi32.CreateDIBSection(
            self.hdc, ctypes.byref(bmi), 0, ctypes.byref(self.bits), 0, 0
        )
        self.old_bmp = self.gdi32.SelectObject(self.hdc, self.hbmp)
        # NONANTIALIASED_QUALITY (3) produces crisp 1-bit pixel strokes at 13..18px
        self.hfont = self.gdi32.CreateFontW(
            -px, 0, 0, 0, weight, 0, 0, 0, 1, 0, 0, 3, 0, face
        )
        self.old_font = self.gdi32.SelectObject(self.hdc, self.hfont)
        self.gdi32.SetBkMode(self.hdc, 1)  # TRANSPARENT
        self.gdi32.SetTextColor(self.hdc, 0x000000)
        self.buf_size = self.cw * self.ch * 4
        self.buf = (ctypes.c_ubyte * self.buf_size).from_address(self.bits.value)

    def close(self):
        self.gdi32.SelectObject(self.hdc, self.old_font)
        self.gdi32.DeleteObject(self.hfont)
        self.gdi32.SelectObject(self.hdc, self.old_bmp)
        self.gdi32.DeleteObject(self.hbmp)
        self.gdi32.DeleteDC(self.hdc)

    def render_glyph(self, cp, style):
        ch = chr(cp)
        ctypes.memset(self.bits.value, 255, self.buf_size)
        sz = SIZE()
        self.gdi32.GetTextExtentPoint32W(self.hdc, ch, len(ch), ctypes.byref(sz))
        adv_w = sz.cx
        self.gdi32.TextOutW(self.hdc, self.ox, self.oy, ch, len(ch))
        self.gdi32.GdiFlush()

        cw, ch_h = self.cw, self.ch
        raw = bytes(self.buf)
        # Extract 1-bit ink mask (B channel < 128)
        fg_pts = []
        for y in range(ch_h):
            row_off = y * cw * 4
            for x in range(cw):
                if raw[row_off + x * 4] < 128:
                    fg_pts.append((x, y))

        if not fg_pts:
            # Blank glyph (e.g. NBSP U+00A0): store transparent 1px tall placeholder
            w = max(style["min_w"], min(adv_w, self.px))
            return 0, w, 1, bytes([TRANSPARENT_CODE] * w)

        fg_idx = style["fg"]
        sh_idx = style["sh"]
        sh_dx = style["sh_dx"]
        sh_dy = style["sh_dy"]

        # Compute bounding box including shadow
        xs = [x for x, _ in fg_pts]
        ys = [y for _, y in fg_pts]
        if sh_idx is not None:
            xs.extend(x + sh_dx for x, _ in fg_pts)
            ys.extend(y + sh_dy for _, y in fg_pts)

        x1 = max(0, min(xs))
        x2 = min(cw - 1, max(xs))
        y1 = max(0, min(ys))
        y2 = min(ch_h - 1, max(ys))

        if is_fullwidth_punct(cp):
            fx1 = min(x1, self.ox)
            fx2 = max(x2, self.ox + max(adv_w - 2, x2 - self.ox))
            x1, x2 = max(0, fx1), min(cw - 1, fx2)
        elif cp >= 0x100 and style["cjk_pad_r"] > 0:
            x2 = min(cw - 1, x2 + style["cjk_pad_r"])

        gw = x2 - x1 + 1
        if gw < style["min_w"]:
            gw = style["min_w"]
        gh = y2 - y1 + 1

        pixels = bytearray([TRANSPARENT_CODE] * (gw * gh))
        if sh_idx is not None:
            for x, y in fg_pts:
                sx = x + sh_dx - x1
                sy = y + sh_dy - y1
                if 0 <= sx < gw and 0 <= sy < gh:
                    pixels[sy * gw + sx] = sh_idx
        for x, y in fg_pts:
            gx = x - x1
            gy = y - y1
            if 0 <= gx < gw and 0 <= gy < gh:
                pixels[gy * gw + gx] = fg_idx

        # Offset relative to top of cell; remove excess internal leading via y_shift so glyphs center in std_h
        offset_y = y1 - self.oy - style["y_shift"]
        if sh_dy < 0:
            offset_y += -sh_dy
        if offset_y < 0:
            offset_y = 0

        return offset_y, gw, gh, bytes(pixels)


def generate_font(face, style_name, style, codepoints, out_path):
    renderer = GdiRenderer(face, style["px"], style["weight"])
    try:
        glyphs = []
        max_w = 0
        max_h = style["std_h"]
        for cp in codepoints:
            oy, w, h, px = renderer.render_glyph(cp, style)
            assert 0 <= oy <= 127, (style_name, hex(cp), oy)
            assert 1 <= w <= 255 and 1 <= h <= 255, (style_name, hex(cp), w, h)
            glyphs.append((cp, oy, w, h, px))
            if w > max_w:
                max_w = w
            if oy + h > max_h:
                max_h = oy + h
    finally:
        renderer.close()

    # Build UFNT v1 binary
    code_table = bytearray()
    info_table = bytearray()
    bitmap_data = bytearray()
    for cp, oy, w, h, px in glyphs:
        boff = len(bitmap_data)
        code_table += struct.pack("<I", cp)
        info_table += struct.pack("<bBBI", oy, w, h, boff)
        bitmap_data += struct.pack("<hh", w, h)
        bitmap_data += px

    header = struct.pack(
        "<4sHHHHI",
        UNICODE_FONT_MAGIC,
        UNICODE_FONT_VERSION,
        max_w,
        max_h,
        style["std_h"],
        len(glyphs),
    )

    with open(out_path, "wb") as f:
        f.write(header)
        f.write(code_table)
        f.write(info_table)
        f.write(bitmap_data)

    t_w = next(w for cp, _, w, _, _ in glyphs if cp == ord("t"))
    print(
        f"  {os.path.basename(out_path):20s}: {len(glyphs)} glyphs, "
        f"max=({max_w}x{max_h}), std_h={style['std_h']}, 't'_w={t_w}, "
        f"size={os.path.getsize(out_path) / 1024:.1f} KB"
    )


def main():
    parser = argparse.ArgumentParser(description="Generate UFNT v1 Unicode fonts for 7kaa/7k-ambition")
    parser.add_argument("--face", default="Noto Sans TC", help="Installed TrueType font face name")
    parser.add_argument("--fontset", default="ZH_TW", help="Fontset suffix (e.g. ZH_TW -> FNT_STD_ZH_TW.RES)")
    parser.add_argument("--out-dir", required=True, help="Output directory (e.g. data/RESOURCE)")
    parser.add_argument("--po", action="append", default=[], help="PO file(s) whose characters must be included")
    parser.add_argument("--no-big5", action="store_true", help="Do not include Big5 Level 1 common charset")
    args = parser.parse_args()

    codepoints = collect_charset(args.po, include_big5_l1=not args.no_big5)
    print(f"Generating fontset '{args.fontset}' using '{args.face}' ({len(codepoints)} glyphs)...")
    os.makedirs(args.out_dir, exist_ok=True)
    for style_name, style in STYLES.items():
        out_path = os.path.join(args.out_dir, f"FNT_{style_name}_{args.fontset}.RES")
        generate_font(args.face, style_name, style, codepoints, out_path)


if __name__ == "__main__":
    main()
