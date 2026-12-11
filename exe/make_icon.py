# Draws exe/app.ico: blue rounded square with a white "download into a tray" glyph.
import sys
from PIL import Image, ImageDraw

def draw(size):
    s = 4  # supersample
    W = size * s
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    grad = Image.new("RGBA", (W, W))
    gd = ImageDraw.Draw(grad)
    top, bot = (37, 99, 235), (14, 40, 110)
    for y in range(W):
        t = y / (W - 1)
        gd.line([(0, y), (W, y)], fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,))
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, W - 1], radius=int(W * 0.22), fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    white, orange = (255, 255, 255, 255), (251, 146, 60, 255)
    lw = max(int(W * 0.085), 1)
    cx = W / 2
    # arrow
    d.rectangle([cx - lw / 2, W * 0.18, cx + lw / 2, W * 0.56], fill=white)
    d.polygon([(cx - W * 0.2, W * 0.44), (cx + W * 0.2, W * 0.44), (cx, W * 0.66)], fill=white)
    # tray
    y0, y1, x0, x1 = W * 0.62, W * 0.80, W * 0.2, W * 0.8
    d.line([(x0, y0), (x0, y1), (x1, y1), (x1, y0)], fill=orange, width=lw, joint="curve")
    return img.resize((size, size), Image.LANCZOS)

out = sys.argv[1]
sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = [draw(n) for n in sizes]
imgs[-1].save(out, format="ICO", sizes=[(n, n) for n in sizes], append_images=imgs[:-1])
imgs[-1].save(out.replace(".ico", "_preview.png"))
