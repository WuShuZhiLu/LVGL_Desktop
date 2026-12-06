#!/usr/bin/env python3
"""把图片转成 ldesk/LVGL 可直接加载的 BGRA raw。

用法:
  img2raw.py input.png output.raw [WxH]

输出格式:
  magic  : 'LRAW' (4 bytes)
  width  : uint32 LE
  height : uint32 LE
  format : uint32 LE (4 = ARGB8888)
  pixels : BGRA, 逐行
"""
import struct
import sys

from PIL import Image, ImageOps


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print("usage: img2raw.py input.png output.raw [WxH]", file=sys.stderr)
        return 1

    src, dst = sys.argv[1], sys.argv[2]
    with Image.open(src) as image:
        image = image.convert("RGBA")
        if len(sys.argv) == 4:
            width, height = (int(part) for part in sys.argv[3].split("x"))
            image = ImageOps.fit(image, (width, height), method=Image.Resampling.LANCZOS)
        width, height = image.size
        rgba = image.tobytes()

    bgra = bytearray(len(rgba))
    for i in range(0, len(rgba), 4):
        r, g, b, a = rgba[i:i + 4]
        bgra[i] = b
        bgra[i + 1] = g
        bgra[i + 2] = r
        bgra[i + 3] = a

    with open(dst, "wb") as out:
        out.write(b"LRAW")
        out.write(struct.pack("<III", width, height, 4))
        out.write(bgra)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
