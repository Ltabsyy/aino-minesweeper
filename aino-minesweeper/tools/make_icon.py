"""生成 aino 扫雷的多尺寸 Windows 图标（蓝底白色水雷）。"""

from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "aino_minesweeper.ico"
SIZE = 1024


def rounded_mask(size: int, radius: int) -> Image.Image:
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    return mask


def render() -> Image.Image:
    n = SIZE
    canvas = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    gradient = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    draw = ImageDraw.Draw(gradient)
    for y in range(n):
        t = y / (n - 1)
        color = (
            round(74 + (24 - 74) * t),
            round(155 + (94 - 155) * t),
            round(255 + (214 - 255) * t),
            255,
        )
        draw.line((0, y, n, y), fill=color)
    canvas.paste(gradient, (0, 0), rounded_mask(n, 210))

    draw = ImageDraw.Draw(canvas)
    # 顶部柔光
    glow = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((-n * 0.25, -n * 0.60, n * 1.25, n * 0.55), fill=(255, 255, 255, 36))
    canvas = Image.alpha_composite(canvas, glow)
    draw = ImageDraw.Draw(canvas)

    cx = cy = n / 2
    r = n * 0.26
    # 八根引信
    for i in range(8):
        import math

        a = i * math.pi / 4
        x0, y0 = cx + math.cos(a) * r * 0.62, cy + math.sin(a) * r * 0.62
        x1, y1 = cx + math.cos(a) * r * 1.32, cy + math.sin(a) * r * 1.32
        draw.line((x0, y0, x1, y1), fill=(255, 255, 255, 255), width=round(n * 0.026))
    # 雷体
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255, 255))
    # 高光
    draw.ellipse(
        (cx - r * 0.52, cy - r * 0.54, cx - r * 0.06, cy - r * 0.08),
        fill=(255, 255, 255, 255),
    )
    draw.ellipse(
        (cx - r * 0.44, cy - r * 0.46, cx - r * 0.20, cy - r * 0.22),
        fill=(30, 99, 216, 200),
    )
    return canvas


def main() -> None:
    OUT.parent.mkdir(parents=True, exist_ok=True)
    master = render()
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    master.save(OUT, format="ICO", sizes=[(s, s) for s in sizes])
    # 窗口图标在 Windows 上使用 exe 旁的同名 ICO；同时留一份 PNG 便于文档。
    master.resize((256, 256), Image.LANCZOS).save(ROOT / "assets" / "aino_minesweeper.png")
    print(OUT)


if __name__ == "__main__":
    main()
