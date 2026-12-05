#!/usr/bin/env python3
"""从 512x512 原图生成应用图标的多档尺寸(预制,运行时不再缩放原图)。

原图放在 resources/icons/<app>.png,输出到 apps/<app>/resources/icons/<N>.png,
N 为边长像素。缩放采用面积平均,颜色按 alpha 加权,透明边缘不发黑。
仅依赖 Python 标准库。

用法:
  gen_app_icons.py [原图目录] [应用目录] [--sizes 48,64,80]
"""
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_SIZES = (48, 64, 80, 96, 128, 160, 192, 256)


def decode(path):
    """解码非隔行扫描的 RGB/RGBA PNG,返回 (w, h, 每行字节列表)。"""
    data = path.read_bytes()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError(f'{path}: 不是 PNG')
    pos, idat, header = 8, b'', None
    while pos < len(data):
        length, kind = struct.unpack('>II', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == 0x49484452:
            header = struct.unpack('>IIBBBBB', body)
        elif kind == 0x49444154:
            idat += body
        pos += length + 12
    w, h, depth, color, _, _, interlace = header
    if depth != 8 or color not in (2, 6) or interlace != 0:
        raise ValueError(f'{path}: 仅支持 8 位非隔行 RGB/RGBA')
    bpp = 4 if color == 6 else 3
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        filt = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if filt == 1:
                line[x] = (line[x] + a) & 255
            elif filt == 2:
                line[x] = (line[x] + b) & 255
            elif filt == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif filt == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else
                                      b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, bpp, rows


def resize(w, h, bpp, rows, size):
    """面积平均缩小/放大到 size x size:输出像素覆盖源图对应区域做加权平均。"""
    out = bytearray(size * size * bpp)
    step_x, step_y = w / size, h / size
    for oy in range(size):
        sy0, sy1 = oy * step_y, (oy + 1) * step_y
        iy0, iy1 = int(sy0), min(int(sy1), h - 1)
        for ox in range(size):
            sx0, sx1 = ox * step_x, (ox + 1) * step_x
            ix0, ix1 = int(sx0), min(int(sx1), w - 1)
            total = 0.0
            alpha = 0.0
            color = [0.0] * (bpp - 1)
            for iy in range(iy0, iy1 + 1):
                wy = (min(iy + 1, sy1) - max(iy, sy0)) * 255
                line = rows[iy]
                for ix in range(ix0, ix1 + 1):
                    weight = (min(ix + 1, sx1) - max(ix, sx0)) * wy
                    base = ix * bpp
                    a = line[base + 3] if bpp == 4 else 255
                    total += weight
                    alpha += a * weight
                    for c in range(bpp - 1):
                        color[c] += line[base + c] * a * weight
            base = (oy * size + ox) * bpp
            for c in range(bpp - 1):
                out[base + c] = int(color[c] / alpha + 0.5) if alpha else 0
            out[base + bpp - 1] = int(alpha / total + 0.5)
    return out


def encode(path, size, bpp, buf):
    """写出 PNG,逐行在 None/Sub/Up/Paeth 中选非零字节最少的滤波器。"""
    stride = size * bpp
    raw, prev = bytearray(), bytearray(stride)
    for y in range(size):
        line = buf[y * stride:(y + 1) * stride]
        best, best_cost = None, None
        for filt in (0, 1, 2, 4):
            enc = bytearray(stride)
            for x in range(stride):
                a = line[x - bpp] if x >= bpp else 0
                b = prev[x]
                c = prev[x - bpp] if x >= bpp else 0
                if filt == 0:
                    value = line[x]
                elif filt == 1:
                    value = (line[x] - a) & 255
                elif filt == 2:
                    value = (line[x] - b) & 255
                else:
                    pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                    value = (line[x] - (a if pa <= pb and pa <= pc else
                                        b if pb <= pc else c)) & 255
                enc[x] = value
            cost = sum(1 for value in enc if value)
            if best_cost is None or cost < best_cost:
                best, best_cost = (filt, enc), cost
        raw += bytes([best[0]]) + bytes(best[1])
        prev = line

    def chunk(kind, body):
        return (struct.pack('>II', len(body), kind) + body +
                struct.pack('>I', zlib.crc32(struct.pack('>I', kind) + body) & 0xffffffff))

    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(0x49484452, struct.pack('>IIBBBBB', size, size, 8,
                                         6 if bpp == 4 else 2, 0, 0, 0))
    png += chunk(0x49444154, zlib.compress(bytes(raw), 9))
    png += chunk(0x49454e44, b'')
    path.write_bytes(png)


def main(argv):
    positional, sizes = [], DEFAULT_SIZES
    it = iter(argv)
    for arg in it:
        if arg == '--sizes':
            sizes = tuple(int(part) for part in next(it).split(','))
        else:
            positional.append(arg)
    src_dir = Path(positional[0]) if positional else ROOT / 'resources' / 'icons'
    apps_dir = Path(positional[1]) if len(positional) > 1 else ROOT / 'apps'
    masters = sorted(src_dir.glob('*.png'))
    if not masters:
        print(f'{src_dir} 下没有原图', file=sys.stderr)
        return 1
    for master in masters:
        out_dir = apps_dir / master.stem / 'resources' / 'icons'
        out_dir.mkdir(parents=True, exist_ok=True)
        w, h, bpp, rows = decode(master)
        for size in sizes:
            encode(out_dir / f'{size}.png', size, bpp,
                   resize(w, h, bpp, rows, size))
            print(f'{out_dir / f"{size}.png"}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
