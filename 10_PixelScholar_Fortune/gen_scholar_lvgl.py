#!/usr/bin/env python3
"""从参考 PNG 生成 LVGL v9 RGB565+A8 位图 scholar_lvgl.c / .h"""
import os
from PIL import Image

DIR = os.path.dirname(os.path.abspath(__file__))
# 优先使用工程内副本；若无则使用 Cursor 资源路径
SRC_CANDIDATES = [
    os.path.join(DIR, "scholar_source.png"),
    "/Users/siyingchen/.cursor/projects/Users-siyingchen-Documents-Arduino-tmgz/assets/image-1f6ef8ab-ba28-47d0-99b1-c49f7a0a00c9.png",
]
OUT_C = os.path.join(DIR, "scholar_lvgl.c")
OUT_H = os.path.join(DIR, "scholar_lvgl.h")
MAX_W = 200


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def main():
    src = next((p for p in SRC_CANDIDATES if os.path.isfile(p)), None)
    if not src:
        raise SystemExit("scholar_source.png not found")
    im = Image.open(src).convert("RGBA")
    w0, h0 = im.size
    scale = min(1.0, MAX_W / w0)
    nw, nh = max(1, int(w0 * scale)), max(1, int(h0 * scale))
    im = im.resize((nw, nh), Image.Resampling.LANCZOS)

    rgb_plane = bytearray()
    alpha_plane = bytearray()
    for y in range(nh):
        for x in range(nw):
            r, g, b, a = im.getpixel((x, y))
            if r >= 250 and g >= 250 and b >= 250:
                a = 0
            if a < 12:
                a = 0
            c = rgb565(r, g, b)
            rgb_plane.append(c & 0xFF)
            rgb_plane.append((c >> 8) & 0xFF)
            alpha_plane.append(a)

    blob = bytes(rgb_plane) + bytes(alpha_plane)
    stride = nw * 2

    lines = [
        "/* 由 gen_scholar_lvgl.py 生成 — 勿手改 */",
        '#include "scholar_lvgl.h"',
        "#include <lvgl.h>",
        "",
        "static const uint8_t scholar_lvgl_map[] = {",
    ]
    row = []
    for i, b in enumerate(blob):
        row.append("0x%02x" % b)
        if len(row) >= 16:
            lines.append("  " + ", ".join(row) + ",")
            row = []
    if row:
        lines.append("  " + ", ".join(row) + ",")
    lines.append("};")
    lines.append("")
    lines.append("const lv_image_dsc_t scholar_lvgl_dsc = {")
    lines.append("  .header.magic = LV_IMAGE_HEADER_MAGIC,")
    lines.append("  .header.cf = LV_COLOR_FORMAT_RGB565A8,")
    lines.append("  .header.flags = 0,")
    lines.append("  .header.w = %d," % nw)
    lines.append("  .header.h = %d," % nh)
    lines.append("  .header.stride = %d," % stride)
    lines.append("  .data_size = sizeof(scholar_lvgl_map),")
    lines.append("  .data = scholar_lvgl_map,")
    lines.append("  .reserved = NULL,")
    lines.append("  .reserved_2 = NULL,")
    lines.append("};")
    with open(OUT_C, "w") as f:
        f.write("\n".join(lines))

    with open(OUT_H, "w") as f:
        f.write("#pragma once\n#include <lvgl.h>\n\nextern const lv_image_dsc_t scholar_lvgl_dsc;\n")
    print("wrote", OUT_C, nw, "x", nh, "from", src)


if __name__ == "__main__":
    main()
