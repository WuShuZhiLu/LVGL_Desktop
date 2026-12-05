#!/usr/bin/env python3
"""把 ldesk 导出的 P6 PPM 转成 PNG,方便发图对比。"""
import sys

from PIL import Image


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: ppm2png.py input.ppm output.png", file=sys.stderr)
        return 1
    with Image.open(sys.argv[1]) as image:
        image.save(sys.argv[2])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
