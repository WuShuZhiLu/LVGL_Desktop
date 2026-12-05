#!/usr/bin/env python3
"""Physical-size comparison for the terminal prototype."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
PREVIEW = ROOT / "preview"
OUT = PREVIEW / "size-comparison.png"

BG = "#07090c"
SURFACE = "#101419"
TEXT = "#eef2f7"
DIM = "#8b95a3"
ACCENT = "#0a84ff"

noto = "/home/wushuzhilu/workspace/desktop/third_party/lvgl/tests/src/test_files/fonts/noto/NotoSansSC-Regular.ttf"
mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
f_title = ImageFont.truetype(noto, 34)
f_sub = ImageFont.truetype(noto, 16)
f_label = ImageFont.truetype(noto, 18)
f_small = ImageFont.truetype(noto, 12)

W, H = 1360, 1040
img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)

d.text((56, 42), "同一套终端，三种物理尺寸", font=f_title, fill=TEXT)
d.text((56, 88), "3.5″ 与 7″ 的像素宽度都接近 800，但物理宽度差一倍；字号和触控目标按毫米而不是按分辨率决定。",
       font=f_sub, fill=DIM)

S = 4.0  # px per mm


def panel(path, x, y, w_mm, h_mm, title, spec, note):
    w, h = int(w_mm * S), int(h_mm * S)
    d.text((x, y - 36), title, font=f_label, fill=TEXT)
    d.text((x, y - 16), spec, font=f_small, fill=DIM)
    d.rounded_rectangle([x - 5, y - 5, x + w + 5, y + h + 5], radius=12,
                        fill="#040608", outline="#252c35", width=1)
    shot = Image.open(PREVIEW / path).convert("RGB").resize((w, h), Image.LANCZOS)
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius=7, fill=255)
    img.paste(shot, (x, y), mask)
    d.text((x, y + h + 14), note, font=f_small, fill=DIM)


panel("small-dark-zh.png", 56, 160, 76.2, 45.7,
      "3.5″ · 800 × 480 · 触摸",
      "267 ppi · 28 px 标题 / 20 px 等宽",
      "手机布局：抽屉式标签、64 px 输入行、200 px 屏幕键盘")
panel("pad-touch-zh.png", 470, 160, 142.2, 106.7,
      "7″ · 800 × 600 · 触摸",
      "143 ppi · 16 px / 14 px",
      "桌面布局：标签常驻、52 px 输入行、210 px 屏幕键盘")
panel("wide-dark-zh.png", 56, 620, 150.9, 94.3,
      "7″ · 1280 × 800 · 键鼠",
      "216 ppi · 28 px 标题 / 20 px 等宽",
      "宽屏布局：20 px 输出、56 px 输入行、右上角悬停 −/×")

# small annotation for the hover controls
d.rounded_rectangle([1110, 160, 1304, 272], radius=12, fill=SURFACE, outline="#232a33")
d.text((1126, 176), "输入方式决定目标", font=f_label, fill=TEXT)
d.text((1126, 206), "触摸：隐藏 −/×", font=f_small, fill=DIM)
d.text((1126, 226), "指针：右上角出现", font=f_small, fill=DIM)
d.text((1126, 246), "      − / ×", font=f_small, fill=ACCENT)

OUT.parent.mkdir(parents=True, exist_ok=True)
img.save(OUT)
print(OUT)
