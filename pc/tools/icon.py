"""syncmedia's cover and icons: the crescent, the horizon, and the name in Helvetica Bold.
Needs Pillow, and Helvetica-Bold.ttf installed in Windows. Only pictures of the letters ship, not the font."""
import glob, os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONT = next(f for d in (r'C:\Windows\Fonts', os.path.expandvars(r'%LOCALAPPDATA%\Microsoft\Windows\Fonts')) for f in glob.glob(d + r'\Helvetica-Bold*.ttf') if 'Oblique' not in f)
SKY = Image.open('public/backdrops/dusk.jpg').convert('RGB')  # 2560x1440: moon at 1224,393, horizon at 1065
UP = 4


def word(text, width, tracking=-0.046):
    """The word as a mask exactly `width` wide, its ink cut tight, set closer than the font's own spacing."""
    size = 400
    font = ImageFont.truetype(FONT, size)
    x, places = 0.0, []
    for i, ch in enumerate(text):
        places.append(x)
        nxt = text[i + 1:i + 2]
        x += (font.getlength(ch + nxt) - font.getlength(nxt)) if nxt else font.getlength(ch)
        x += tracking * size
    im = Image.new('L', (int(x) + size, size * 2))
    d = ImageDraw.Draw(im)
    for ch, at in zip(text, places):
        glyph = Image.new('L', im.size); ImageDraw.Draw(glyph).text((at + 60, 200), ch, font=font, fill=255)
        im = Image.composite(Image.new('L', im.size, 255), im, glyph)
    box = im.getbbox()
    asc = font.getbbox('x', anchor='ls')  # the x-height sits on the baseline, so lines up by eye
    base = 200 + font.getmetrics()[0] - box[1]
    im = im.crop(box)
    k = width / im.width
    return im.resize((round(width), round(im.height * k)), Image.LANCZOS), base * k, -asc[1] * k


def picture(w, h, moon_y, moon_d, horizon):
    """The sky cut so that the moon and the horizon land where they are wanted (shares of the height)."""
    scale = min((horizon - moon_y) * h / (1065 - 393), 1e9)
    scale = max(scale, moon_d * w / 262 if moon_d else 0)
    sky = SKY.resize((round(2560 * scale), round(1440 * scale)), Image.LANCZOS)
    left, top = round(1224 * scale - w / 2), round(1065 * scale - horizon * h)
    out = Image.new('RGB', (w, h), (2, 2, 8))
    out.paste(sky, (-left, -top))
    if top < 0:  # more night above than the photograph has
        row = out.crop((0, -top, w, -top + 2)).resize((w, -top)); out.paste(row, (0, 0))
    end = -top + sky.height
    if end < h:
        row = out.crop((0, end - 3, w, end - 1)).resize((w, h - end)).filter(ImageFilter.GaussianBlur(6)); out.paste(row, (0, end))
    return out


def ground(im, horizon, depth=1.0):
    """Calm dark earth for the name to stand on."""
    w, h = im.size
    ramp = Image.new('L', (1, h))
    for y in range(h):
        t = min(1, max(0, (y / h - horizon - 0.012) / 0.07)); ramp.putpixel((0, y), round(255 * depth * t * t * (3 - 2 * t)))
    return Image.composite(Image.new('RGB', im.size, (4, 5, 11)), im, ramp.resize(im.size))


def put(im, mask, x, y, color=(255, 255, 255)):
    layer = Image.new('L', im.size); layer.paste(mask, (round(x), round(y)))
    return Image.composite(Image.new('RGB', im.size, color), im, layer)


def rounded(im, share=0.225):
    m = Image.new('L', (im.width * 2, im.height * 2)); ImageDraw.Draw(m).rounded_rectangle((0, 0, m.width - 1, m.height - 1), share * m.width, fill=255)
    out = im.convert('RGBA'); out.putalpha(m.resize(im.size, Image.LANCZOS)); return out


def cover(w=600, h=800):
    W, H = w * UP, h * UP
    im = ground(picture(W, H, 0.27, 0.23, 0.715), 0.715)
    m, base, xh = word('syncmedia', W * 0.76)
    return put(im, m, (W - m.width) / 2, H * 0.868 - base).resize((w, h), Image.LANCZOS)


def icon(s=1024):
    S = s * 2
    im = ground(picture(S, S, 0.215, 0, 0.64), 0.64)
    m, base, xh = word('syncmedia', S * 0.80)
    return rounded(put(im, m, (S - m.width) / 2, S * 0.85 - base)).resize((s, s), Image.LANCZOS)


def small(s):
    """Nine letters cannot be read at this size: the first one, large."""
    S = 1024
    im = picture(S, S, -0.9, 0, 0.80)
    im = Image.blend(im, Image.new('RGB', im.size, (6, 12, 26)), 0.34)
    m, base, xh = word('s', S * 0.56)
    return rounded(put(im, m, (S - m.width) / 2, (S - m.height) / 2)).resize((s, s), Image.LANCZOS)


if __name__ == '__main__':
    cover().save('build/cover.png')
    big = icon(); big.save('build/icon.png')
    sizes = {n: (small(n) if n <= 48 else big.resize((n, n), Image.LANCZOS)) for n in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)}
    sizes[256].save('build/icon.ico', sizes=[(n, n) for n in sizes], append_images=[sizes[n] for n in sizes if n != 256])
    if '--sheet' in sys.argv:
        sheet = Image.new('RGB', (1560, 900), '#7d828c'); sheet.paste(cover(), (30, 50))
        # As Moonlight shows it beside its neighbours, and the icon on light and dark.
        sheet.paste(cover().resize((210, 280), Image.LANCZOS), (660, 50)); sheet.paste(big.resize((512, 512), Image.LANCZOS), (900, 50), big.resize((512, 512), Image.LANCZOS))
        ImageDraw.Draw(sheet).rectangle((660, 600, 1530, 730), fill='#1c1d21'); ImageDraw.Draw(sheet).rectangle((660, 740, 1530, 870), fill='#f1f1f3')
        for y in (665, 805):
            x = 680
            for n in (128, 96, 64, 48, 40, 32, 24, 20, 16): sheet.paste(sizes[n], (x, y - n // 2), sizes[n]); x += n + 26
        sheet.save(sys.argv[-1])
