#!/usr/bin/env python3
"""把 Celeste 原作草莓 PNG 转成游戏用的 FBI1 .bin 贴图。

用法：
    python3 tools/png_to_fbi1.py

输入（两个都是各自独立下载的原作贴图，来源见同目录的 *_source.txt）：
    tools/strawberry_source.png
      红草莓：Celeste Wiki File:Strawberry.png，原作 16x16，以 160x160
      十倍放大形式存放（每个 10x10 块颜色一致），此处下采样回 16x16。
    tools/strawberry_gold_source.png
      金草莓：Celeste Wiki File:Golden Strawberry.png，原作 18x16。
      按用户要求，源图以 10 倍最近邻放大存放为 180x160（每 10x10 块
      颜色一致，调色板仍为 6 色，无模糊），.bin 同样取 180x160；
      游戏内显示大小由渲染时的缩放控制（宽 36px），与图片文件尺寸无关。
      注意：金草莓不是红草莓改色得来的——尺寸、调色板、像素布局
      都不同，必须分开下载、分开验证，绝不能用程序把红色像素映射
      成金色来冒充。
输出：
    src/assets/strawberry.bin       红草莓（16x16）
    src/assets/strawberry_gold.bin  金草莓（180x160）

FBI1 格式：b"FBI1" + uint32 LE 宽 + uint32 LE 高 + BGRA 像素（小端，
每像素 4 字节 B,G,R,A），与 src/assets.c 的 parse_one() 对应。
"""
import os
import struct
import sys

try:
    from PIL import Image
except ImportError:
    sys.exit("需要 Pillow：pip install pillow")

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def load_native(path, base_w, base_h):
    """读 PNG；若是 base 尺寸的整数倍放大且每块颜色一致，下采样回 base；
    若本身就是 base 尺寸，直接使用；否则报错（绝不猜测缩放）。"""
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    if (w, h) == (base_w, base_h):
        return im
    if w % base_w == 0 and h % base_h == 0 and w // base_w == h // base_h:
        s = w // base_w
        px = im.load()
        # 校验每块确实颜色一致，否则不是干净的整数倍放大
        for by in range(base_h):
            for bx in range(base_w):
                c0 = px[bx * s, by * s]
                for dy in range(s):
                    for dx in range(s):
                        if px[bx * s + dx, by * s + dy] != c0:
                            sys.exit("%s 不是干净的 %d 倍放大" % (path, s))
        out = Image.new("RGBA", (base_w, base_h))
        op = out.load()
        for y in range(base_h):
            for x in range(base_w):
                op[x, y] = px[x * s, y * s]
        return out
    sys.exit("意外的源图尺寸 %s: %dx%d，期望 %dx%d 或其整数倍放大"
             % (path, w, h, base_w, base_h))


def write_fbi1(im, path):
    w, h = im.size
    px = im.load()
    data = bytearray()
    data += b"FBI1"
    data += struct.pack("<II", w, h)
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            data += bytes((b, g, r, a))
    with open(path, "wb") as f:
        f.write(data)
    print("wrote %s (%dx%d, %d bytes)" % (path, w, h, len(data)))


def main():
    red = load_native(os.path.join(HERE, "strawberry_source.png"), 16, 16)
    write_fbi1(red, os.path.join(ROOT, "src", "assets", "strawberry.bin"))
    gold = load_native(os.path.join(HERE, "strawberry_gold_source.png"), 180, 160)
    write_fbi1(gold, os.path.join(ROOT, "src", "assets", "strawberry_gold.bin"))


if __name__ == "__main__":
    main()
