#!/usr/bin/env python3
"""Generate the four wallpaper placeholders used by the settings prototype.

These are design assets, not final production wallpapers.  They are generated
from code so the prototype stays reproducible and does not depend on downloads.
"""
from __future__ import annotations

import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

ROOT = Path(__file__).resolve().parents[3]
OUT = Path(__file__).resolve().parents[1] / "wallpapers"
W, H = 1600, 960
rng = np.random.default_rng(20261201)


def vertical_gradient(top: tuple[int, int, int], bottom: tuple[int, int, int]) -> Image.Image:
    y = np.linspace(0.0, 1.0, H, dtype=np.float32)[:, None, None]
    top_a = np.array(top, dtype=np.float32)[None, None, :]
    bottom_a = np.array(bottom, dtype=np.float32)[None, None, :]
    arr = top_a + (bottom_a - top_a) * y
    arr = np.broadcast_to(arr, (H, W, 3)).copy()
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB")


def radial_glow(size: tuple[int, int], center: tuple[float, float],
                radius: float, color: tuple[int, int, int],
                strength: float) -> Image.Image:
    w, h = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    cx, cy = center[0] * w, center[1] * h
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    a = np.clip(1.0 - d / (radius * max(w, h)), 0.0, 1.0)
    a = (a ** 2.2) * strength
    layer = np.zeros((h, w, 4), dtype=np.uint8)
    layer[..., 0] = color[0]
    layer[..., 1] = color[1]
    layer[..., 2] = color[2]
    layer[..., 3] = np.clip(a * 255, 0, 255).astype(np.uint8)
    return Image.fromarray(layer, "RGBA")


def add_grain(img: Image.Image, amount: float = 4.0) -> Image.Image:
    arr = np.asarray(img).astype(np.float32)
    noise = rng.normal(0.0, amount, (arr.shape[0], arr.shape[1], 1))
    arr = np.clip(arr + noise, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), "RGB")


def vignette(img: Image.Image, strength: float = 0.28) -> Image.Image:
    w, h = img.size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    nx = (xx - w / 2) / (w / 2)
    ny = (yy - h / 2) / (h / 2)
    r = np.sqrt(nx * nx + ny * ny) / math.sqrt(2)
    mask = np.clip(1.0 - strength * (r ** 2.4), 0.0, 1.0)[..., None]
    arr = np.asarray(img).astype(np.float32) * mask
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB")


def save(img: Image.Image, name: str) -> None:
    img = vignette(add_grain(img))
    path = OUT / name
    img.save(path, quality=90, optimize=True, progressive=True)
    print(f"{path}  {path.stat().st_size // 1024} KB")


def tide() -> Image.Image:
    img = vertical_gradient((3, 9, 17), (8, 36, 50)).convert("RGBA")
    img.alpha_composite(radial_glow((W, H), (0.78, 0.18), 0.62, (31, 180, 210), 0.38))
    img.alpha_composite(radial_glow((W, H), (0.12, 0.72), 0.58, (25, 90, 160), 0.30))

    x = np.linspace(0, 1, W)
    for i, (base, amp, phase, thick, color, alpha) in enumerate([
        (0.38, 0.075, 0.2, 0.095, (18, 113, 148), 120),
        (0.49, 0.060, 1.7, 0.070, (42, 174, 196), 105),
        (0.61, 0.050, 3.1, 0.050, (108, 226, 231), 55),
        (0.72, 0.035, 4.4, 0.030, (210, 250, 252), 30),
    ]):
        cy = base * H + np.sin(x * math.tau * (1.1 + i * 0.18) + phase) * amp * H
        top = cy - thick * H * 0.5
        bottom = cy + thick * H * 0.5
        poly = [(int(xx), int(tt)) for xx, tt in zip(x * W, top)]
        poly += [(int(xx), int(bb)) for xx, bb in zip(x * W, bottom)][::-1]
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ImageDraw.Draw(layer).polygon(poly, fill=color + (alpha,))
        layer = layer.filter(ImageFilter.GaussianBlur(26))
        img.alpha_composite(layer)
    return img.convert("RGB")


def clay() -> Image.Image:
    img = vertical_gradient((247, 239, 227), (205, 170, 143)).convert("RGBA")
    img.alpha_composite(radial_glow((W, H), (0.18, 0.12), 0.75, (255, 250, 238), 0.80))
    img.alpha_composite(radial_glow((W, H), (0.82, 0.78), 0.65, (172, 103, 78), 0.34))
    img.alpha_composite(radial_glow((W, H), (0.60, 0.22), 0.50, (227, 183, 160), 0.30))
    img = img.filter(ImageFilter.GaussianBlur(1.2))
    return ImageEnhance.Contrast(img.convert("RGB")).enhance(0.98)


def moss() -> Image.Image:
    img = vertical_gradient((6, 13, 10), (16, 38, 26)).convert("RGBA")
    img.alpha_composite(radial_glow((W, H), (0.82, 0.12), 0.70, (176, 220, 170), 0.22))
    img.alpha_composite(radial_glow((W, H), (0.16, 0.86), 0.60, (74, 128, 76), 0.22))
    beam = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(beam)
    for i in range(5):
        x0 = -0.25 * W + i * 0.20 * W
        d.polygon([(x0, H), (x0 + 0.11 * W, H), (x0 + 0.62 * W, 0), (x0 + 0.48 * W, 0)],
                  fill=(210, 240, 190, 14 + i * 3))
    beam = beam.filter(ImageFilter.GaussianBlur(48))
    img.alpha_composite(beam)
    return img.convert("RGB")


def rose() -> Image.Image:
    src = Image.open(ROOT / "resources" / "wallpaper.jpg").convert("RGB")
    scale = max(W / src.width, H / src.height)
    src = src.resize((round(src.width * scale), round(src.height * scale)), Image.LANCZOS)
    left = (src.width - W) // 2
    top = (src.height - H) // 2
    return src.crop((left, top, left + W, top + H))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    save(rose(), "blue-rose.jpg")
    save(tide(), "tide.jpg")
    save(clay(), "clay.jpg")
    save(moss(), "moss.jpg")
