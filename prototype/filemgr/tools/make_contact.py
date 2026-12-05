#!/usr/bin/env python3
"""Compose the captured screens into review contact sheets."""
from PIL import Image, ImageDraw, ImageFont

ROOT = "/home/wushuzhilu/workspace/desktop/prototype/filemgr"
FONT = "/home/wushuzhilu/workspace/desktop/third_party/lvgl/tests/src/test_files/fonts/noto/NotoSansSC-Regular.ttf"
MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
f_label = ImageFont.truetype(FONT, 24)
f_num = ImageFont.truetype(MONO, 13)
f_note = ImageFont.truetype(FONT, 15)


def sheet(items, out, cols=2, gap=28, pad=34, label_h=54):
    imgs = [Image.open(f"{ROOT}/preview/{name}.png").convert("RGB") for name, _, _ in items]
    w = max(i.width for i in imgs)
    h = max(i.height for i in imgs)
    rows = (len(items) + cols - 1) // cols
    W = pad * 2 + cols * w + (cols - 1) * gap
    H = pad * 2 + rows * (h + label_h) + (rows - 1) * gap
    canvas = Image.new("RGB", (W, H), "#07090c")
    d = ImageDraw.Draw(canvas)
    for idx, ((name, title, note), img) in enumerate(zip(items, imgs)):
        col = idx % cols
        row = idx // cols
        x = pad + col * (w + gap)
        y = pad + row * (h + label_h + gap)
        d.text((x, y), f"{idx + 1:02d}", font=f_num, fill="#5f6b7a")
        d.text((x + 30, y - 4), title, font=f_label, fill="#eef2f7")
        d.text((x + 30 + d.textlength(title, font=f_label) + 14, y + 3), note, font=f_note, fill="#8b95a3")
        canvas.paste(img, (x, y + label_h - 8))
        d.rectangle([x, y + label_h - 8, x + img.width - 1, y + label_h - 8 + img.height - 1],
                    outline="#232a33", width=1)
    canvas.save(f"{ROOT}/preview/{out}")
    print("wrote", out)


sheet([
    ("small-list-zh-dark", "列表", "默认只固定 /home · 4.5 行 · FAB 新建"),
    ("small-places-bottom-zh-dark", "位置 · 普通模式", "只有 /home 和系统根目录"),
    ("small-create-menu-zh-dark", "新建", "一个入口：新建文件夹 / 新建文件"),
    ("small-newfile-zh-dark", "新建文件", "不自动补后缀，写了什么就是什么"),
    ("small-preview-zh-dark", "预览", "3.5″ 整屏预览 · 底部属性"),
    ("small-rootconfirm-zh-dark", "Root 确认", "系统目录风险提示"),
], "small-flow.png")

sheet([
    ("pad-list-zh-dark", "7″ 触摸 · 列表", "侧栏 + 表格 · 52px 行高"),
    ("desk-list-zh-dark", "7″ 键鼠 · 列表", "按钮贴右 · 右上角 hover 才显示 −/×"),
    ("desk-preview-zh-dark", "7″ 键鼠 · 预览", "居中弹窗 · 上一个/下一个"),
    ("desk-newfile-zh-dark", "7″ 键鼠 · 新建文件", "硬件键盘 · 不显示屏幕键盘"),
], "desk-flow.png")
