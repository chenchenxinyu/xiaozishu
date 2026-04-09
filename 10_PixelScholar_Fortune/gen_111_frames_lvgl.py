#!/usr/bin/env python3
"""
从 111/*.svg（内嵌 base64 PNG）生成 LVGL v9 RGB565+A8，输出 mascot_111_lvgl.c / .h
运行：python3 gen_111_frames_lvgl.py  （需在 10_PixelScholar_Fortune 目录，或改 DIR111）
"""
import base64
import os
import re
from pathlib import Path

DIR10 = Path(__file__).resolve().parent
DIR111 = DIR10.parent / "111"
OUT_C = DIR10 / "mascot_111_lvgl.c"
OUT_H = DIR10 / "mascot_111_lvgl.h"
MAX_W = 160


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def png_from_svg(path: Path) -> bytes:
    t = path.read_text(encoding="utf-8", errors="ignore")
    m = re.search(r"data:image/png;base64,([A-Za-z0-9+/=\s]+)", t)
    if not m:
        raise SystemExit(f"no embedded png: {path}")
    b64 = re.sub(r"\s+", "", m.group(1))
    return base64.b64decode(b64)


def main():
    try:
        from PIL import Image
    except ImportError:
        raise SystemExit("pip install Pillow")

    svgs = sorted(DIR111.glob("*.svg"))
    if len(svgs) != 4:
        print("warning: expected 4 svg, got", len(svgs), svgs)

    h_body = ['#pragma once', '#include <lvgl.h>', '']
    c_lines = [
        "/* 由 gen_111_frames_lvgl.py 从 111/*.svg 生成 — 勿手改 */",
        '#include "mascot_111_lvgl.h"',
        "#include <lvgl.h>",
        "",
    ]

    for idx, svg in enumerate(svgs):
        from io import BytesIO

        png_bytes = png_from_svg(svg)
        im = Image.open(BytesIO(png_bytes)).convert("RGBA")
        w0, h0 = im.size
        sc = min(1.0, MAX_W / w0)
        nw, nh = max(1, int(w0 * sc)), max(1, int(h0 * sc))
        im = im.resize((nw, nh), Image.Resampling.LANCZOS)

        rgb_plane = bytearray()
        alpha_plane = bytearray()
        for y in range(nh):
            for x in range(nw):
                r, g, b, a = im.getpixel((x, y))
                if r >= 248 and g >= 248 and b >= 248:
                    a = 0
                if a < 10:
                    a = 0
                c = rgb565(r, g, b)
                rgb_plane.append(c & 0xFF)
                rgb_plane.append((c >> 8) & 0xFF)
                alpha_plane.append(a)

        blob = bytes(rgb_plane) + bytes(alpha_plane)
        stride = nw * 2
        sym = f"mascot_111_map_{idx}"

        c_lines.append(f"static const uint8_t {sym}[] = {{")
        row = []
        for i, b in enumerate(blob):
            row.append("0x%02x" % b)
            if len(row) >= 16:
                c_lines.append("  " + ", ".join(row) + ",")
                row = []
        if row:
            c_lines.append("  " + ", ".join(row) + ",")
        c_lines.append("};")
        c_lines.append("")
        c_lines.append(f"const lv_image_dsc_t mascot_111_frame_{idx} = {{")
        c_lines.append("  .header.magic = LV_IMAGE_HEADER_MAGIC,")
        c_lines.append("  .header.cf = LV_COLOR_FORMAT_RGB565A8,")
        c_lines.append("  .header.flags = 0,")
        c_lines.append(f"  .header.w = {nw},")
        c_lines.append(f"  .header.h = {nh},")
        c_lines.append(f"  .header.stride = {stride},")
        c_lines.append(f"  .data_size = sizeof({sym}),")
        c_lines.append(f"  .data = {sym},")
        c_lines.append("  .reserved = NULL,")
        c_lines.append("  .reserved_2 = NULL,")
        c_lines.append("};")
        c_lines.append("")

        h_body.append(f"extern const lv_image_dsc_t mascot_111_frame_{idx};")

        print(svg.name, "->", nw, "x", nh, "bytes", len(blob))

    n = len(svgs)
    h_body.append("")
    h_body.append(f"#define MASCOT_111_FRAME_COUNT {n}")
    h_body.append("")

    OUT_C.write_text("\n".join(c_lines), encoding="utf-8")
    OUT_H.write_text("\n".join(h_body), encoding="utf-8")
    print("wrote", OUT_C, OUT_H)


if __name__ == "__main__":
    main()
