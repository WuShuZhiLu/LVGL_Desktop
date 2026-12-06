#!/usr/bin/env python3
"""Draw a physical-size comparison for the file manager prototype."""
from PIL import Image, ImageDraw, ImageFont

W, H = 1280, 820
BG = "#0b0d10"
SURFACE = "#14181e"
SURFACE2 = "#1e242d"
TEXT = "#f2f4f7"
DIM = "#9aa3b0"
ACCENT = "#0a84ff"
BORDER = "#2a313b"

noto = "/home/wushuzhilu/workspace/desktop/third_party/lvgl/tests/src/test_files/fonts/noto/NotoSansSC-Regular.ttf"
mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
f_title = ImageFont.truetype(noto, 34)
f_sub = ImageFont.truetype(noto, 17)
f_label = ImageFont.truetype(noto, 20)
f_small = ImageFont.truetype(noto, 15)
f_body = ImageFont.truetype(noto, 14)
f_mono = ImageFont.truetype(mono, 14)
f_mono_sm = ImageFont.truetype(mono, 12)

img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)

d.text((64, 48), "物理尺寸，而不是分辨率", font=f_title, fill=TEXT)
d.text((64, 96), "两块屏的像素宽度都接近 800，但 3.5″ 的物理宽度只有 7″ 的一半左右。",
       font=f_sub, fill=DIM)

# scale: 4 px per mm
S = 4.0
small_w, small_h = 76.2 * S, 45.7 * S      # 3.5in 5:3
pad_w, pad_h = 142.2 * S, 106.7 * S       # 7in 4:3

def rounded(x, y, w, h, r, fill, outline):
    d.rounded_rectangle([x, y, x + w, y + h], radius=r, fill=fill, outline=outline, width=2)

def panel(x, y, w, h, title, spec, body, row, target, note):
    d.text((x, y - 44), title, font=f_label, fill=TEXT)
    d.text((x, y - 20), spec, font=f_body, fill=DIM)
    rounded(x, y, w, h, 10, SURFACE, BORDER)
    # faux window chrome
    d.rectangle([x + 1, y + 1, x + w - 1, y + 26], fill=SURFACE2)
    d.ellipse([x + 10, y + 9, x + 17, y + 16], fill="#ff453a")
    d.ellipse([x + 21, y + 9, x + 28, y + 16], fill="#ff9f0a")
    d.ellipse([x + 32, y + 9, x + 39, y + 16], fill="#30d158")
    # faux rows
    row_h = max(8, min(26, h / 9))
    for i in range(4):
        yy = y + 44 + i * (row_h + 10)
        if yy + row_h > y + h - 12:
            break
        d.rounded_rectangle([x + 14, yy, x + w - 14, yy + row_h], radius=5,
                            fill="#0f1318" if i % 2 == 0 else SURFACE2)
        d.rounded_rectangle([x + 22, yy + row_h * 0.22, x + 22 + row_h * 0.55,
                             yy + row_h * 0.78], radius=3, fill=ACCENT)
        d.rounded_rectangle([x + 22 + row_h * 0.8, yy + row_h * 0.25,
                             x + w - 26, yy + row_h * 0.48], radius=3, fill="#3a4552")
        d.rounded_rectangle([x + 22 + row_h * 0.8, yy + row_h * 0.58,
                             x + w - 70, yy + row_h * 0.74], radius=3, fill="#2a323d")
    # target/row annotations
    ty = y + h + 14
    d.text((x, ty), f"正文 {body}   ·   行高 {row}   ·   主目标 {target}",
           font=f_body, fill=DIM)
    d.text((x, ty + 20), note, font=f_small, fill=DIM)

panel(90, 250, small_w, small_h,
      "3.5″ · 800 × 480", "267 ppi · 触摸 · 手机布局",
      "28px ≈ 2.7mm", "84px ≈ 8.0mm", "72px ≈ 6.9mm",
      "类似手机的整宽列表；预览占满整屏。")

panel(560, 190, pad_w, pad_h,
      "7″ · 800 × 600", "143 ppi · 键鼠 · 桌面布局",
      "16px ≈ 2.8mm", "52px ≈ 9.2mm", "32px ≈ 5.7mm",
      "侧栏 + 表格；预览居中弹窗。")

# physical ruler under both
ruler_y = 720
d.line([90, ruler_y, 90 + 100 * S, ruler_y], fill=BORDER, width=2)
for i in range(0, 101, 10):
    x = 90 + i * S
    d.line([x, ruler_y - 5, x, ruler_y + 5], fill=BORDER, width=1)
d.text((90, ruler_y + 12), "0", font=f_mono_sm, fill=DIM)
d.text((90 + 50 * S - 10, ruler_y + 12), "50mm", font=f_mono_sm, fill=DIM)
d.text((90 + 100 * S - 16, ruler_y + 12), "100mm", font=f_mono_sm, fill=DIM)
d.text((90 + 100 * S + 18, ruler_y - 6), "同一物理比例尺", font=f_body, fill=DIM)
d.text((90, ruler_y + 34), "两块屏的逻辑宽度都接近 800px；这里按毫米对齐，所以 3.5″ 明显更小。",
       font=f_body, fill=DIM)

# note card
d.rounded_rectangle([90, 520, 510, 690], radius=12, fill=SURFACE, outline=BORDER, width=1)
d.text((110, 538), "为什么不能一套尺寸？", font=f_label, fill=TEXT)
notes = [
    "3.5″：如果沿用 16px 正文，",
    "只有 1.5mm 高；72px 按钮",
    "也只有 6.9mm，已接近手指极限。",
    "",
    "7″：同样的 72px 是 12.8mm。",
    "桌面模式要减到 32–48px，",
    "否则信息密度太低。",
]
for i, line in enumerate(notes):
    d.text((110, 572 + i * 15), line, font=f_small, fill=DIM)

img.save("/home/wushuzhilu/workspace/desktop/prototype/filemgr/preview/size-comparison.png")
print("wrote preview/size-comparison.png")
