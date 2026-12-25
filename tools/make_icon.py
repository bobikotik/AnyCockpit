"""Draws assets/anycockpit.ico: a joystick in the style of the hologram. Needs Pillow. A second argument is a PNG to look at."""
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFilter

N = 1024
LINE, FILL, BACK = (255, 150, 50, 255), (120, 58, 14, 255), (24, 20, 26, 255)


def draw(width):
    """width: of the lines; larger for the small sizes, or the outline would vanish."""
    image = Image.new("RGBA", (N, N))
    d = ImageDraw.Draw(image)
    d.rounded_rectangle((16, 16, N - 16, N - 16), 200, fill=BACK)
    lines = Image.new("RGBA", (N, N))
    g = ImageDraw.Draw(lines)

    def shape(points, fill=FILL):
        d.polygon(points, fill=fill)
        g.line(points + points[:2], fill=LINE, width=width, joint="curve")

    shape([(250, 730), (774, 730), (880, 830), (820, 900), (204, 900), (144, 830)])  # base
    shape([(380, 660), (644, 660), (690, 730), (334, 730)])  # boot
    shape([(440, 660), (420, 400), (604, 400), (590, 660)])  # handle
    shape([(390, 400), (350, 290), (420, 150), (610, 130), (690, 230), (640, 400)])  # head
    shape([(350, 300), (270, 340), (290, 440), (400, 420)], (190, 40, 20, 255))  # trigger
    d.ellipse((470, 200, 590, 320), fill=(60, 210, 110, 255))
    glow = lines.filter(ImageFilter.GaussianBlur(22))
    mask = Image.new("L", (N, N))
    ImageDraw.Draw(mask).rounded_rectangle((16, 16, N - 16, N - 16), 200, fill=255)
    image.paste(Image.alpha_composite(image, glow), (0, 0), mask)
    return Image.alpha_composite(image, lines)


sizes = (256, 128, 64, 48, 32, 24, 16)
pictures = [draw(24 if s >= 64 else 44).resize((s, s), Image.LANCZOS) for s in sizes]
out = pathlib.Path(__file__).resolve().parent.parent / "assets/anycockpit.ico"
pictures[0].save(out, sizes=[(s, s) for s in sizes], append_images=pictures[1:])
if len(sys.argv) > 1:
    sheet = Image.new("RGBA", (sum(sizes) + 80, 256), (90, 100, 115, 255))
    x = 0
    for p in pictures:
        sheet.alpha_composite(p, (x, 0))
        x += p.width + 10
    sheet.save(sys.argv[1])
