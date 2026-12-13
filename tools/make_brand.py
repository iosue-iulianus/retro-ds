#!/usr/bin/env python3
"""Embeds RetroDS's branding images in src/brand_data.c.

    tools/make_brand.py FUTURA_BOLD_ITALIC.otf   everything (button prompts in Futura)
    tools/make_brand.py --logo-only              only the logos, in the existing file
    tools/make_brand.py --shoulders BARLOW_BOLD_ITALIC.ttf
                                                 only the shoulder keys, in the existing file

The logo is a picture, assets/brand/retrods-logo.png (transparent; made from
assets/brand/source/ by tools/logo_transparent.py), not drawn here; for the
light theme, assets/brand/retrods-logo-light.png (the same with its white
edges black). The
button prompts are drawn in Futura Bold Italic, which isn't part of the
repository (a commercial font): without it, --logo-only replaces the logo in
src/brand_data.c and leaves the other images as they are.

L1, R1, L2 and R2 are drawn in Barlow Bold Italic since Dec 13, 2026 (the
owner, #123: Barlow instead of Futura, all four italic), with --shoulders: Barlow-BoldItalic.ttf is the
Barlow Project's (SIL OFL, as assets/fonts' Barlow), from
https://github.com/google/fonts/raw/main/ofl/barlow/Barlow-BoldItalic.ttf .

Menu and other UI text isn't here: the app draws it in Barlow (assets/fonts,
embedded by tools/embed_fonts.py).

Needs Pillow.
"""
import io
import os
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WHITE = (255, 255, 255, 255)
NAVY = (16, 32, 96, 255)  # #102060


def sized(path, cap):
    """Font at the size whose capital H is `cap` px tall."""
    f = ImageFont.truetype(path, 1000)
    b = f.getbbox("H")
    return ImageFont.truetype(path, round(1000 * cap / (b[3] - b[1])))


def button(futura, letter, size=96):
    """White disc with a navy letter, drawn 4x and scaled down for smooth edges."""
    k = 4
    s = size * k
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse((0, 0, s - 1, s - 1), fill=WHITE)
    font = sized(futura, s * 0.5)
    b = font.getbbox(letter)
    d.text(((s - (b[0] + b[2])) / 2, (s - (b[1] + b[3])) / 2), letter, font=font, fill=NAVY)
    return img.resize((size, size), Image.LANCZOS)


def pill(futura, text, w=100, h=64):
    """Shoulder-button prompt (L1 / R1; L / R): white rounded box, navy lettering; 4x then scaled."""
    k = 4
    img = Image.new("RGBA", (w * k, h * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((0, 0, w * k - 1, h * k - 1), radius=24 * k, fill=WHITE)
    font = sized(futura, 34 * k)
    b = font.getbbox("H")
    tw = d.textlength(text, font=font)
    d.text(((w * k - tw) / 2, (h * k - (b[1] + b[3])) / 2), text, font=font, fill=NAVY)
    return img.resize((w, h), Image.LANCZOS)


def star(d, cx, cy, r, fill):
    """Five-pointed star, point up."""
    import math
    pts = []
    for i in range(10):
        a = -math.pi / 2 + i * math.pi / 5
        rr = r if i % 2 == 0 else r * 0.4
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=fill)


def flag(kind, w=60, h=40):
    """Small region flag for the game list: drawn 4x, rounded corners, a thin
    dark edge so the white parts read on any tile colour."""
    k = 4
    W, H = w * k, h * k
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if kind == "us":
        red, white, blue = (178, 34, 52, 255), (255, 255, 255, 255), (60, 59, 110, 255)
        for i in range(13):
            d.rectangle((0, i * H / 13, W, (i + 1) * H / 13), fill=red if i % 2 == 0 else white)
        cw, ch = W * 0.42, H * 7 / 13
        d.rectangle((0, 0, cw, ch), fill=blue)
        for row in range(5):
            for col in range(6 if row % 2 == 0 else 5):
                x = cw * (col + (1.0 if row % 2 == 0 else 1.5)) / 7
                y = ch * (row + 1) / 6
                star(d, x, y, H * 0.035, white)
    elif kind == "eu":
        import math
        d.rectangle((0, 0, W, H), fill=(0, 51, 153, 255))
        for i in range(12):
            a = i * math.pi / 6
            star(d, W / 2 + H / 3 * math.sin(a), H / 2 - H / 3 * math.cos(a), H * 0.075, (255, 204, 0, 255))
    elif kind == "fr":
        for i, c in enumerate(((0, 85, 164, 255), (255, 255, 255, 255), (239, 65, 53, 255))):
            d.rectangle((i * W / 3, 0, (i + 1) * W / 3, H), fill=c)
    elif kind == "de":
        for i, c in enumerate(((0, 0, 0, 255), (221, 0, 0, 255), (255, 206, 0, 255))):
            d.rectangle((0, i * H / 3, W, (i + 1) * H / 3), fill=c)
    elif kind == "jp":
        d.rectangle((0, 0, W, H), fill=(255, 255, 255, 255))
        r = H * 3 / 10
        d.ellipse((W / 2 - r, H / 2 - r, W / 2 + r, H / 2 + r), fill=(188, 0, 45, 255))
    # rounded corners and edge
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, W - 1, H - 1), radius=5 * k, fill=255)
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    out.paste(img, (0, 0), mask)
    ImageDraw.Draw(out).rounded_rectangle((0, 0, W - 1, H - 1), radius=5 * k, outline=(20, 20, 36, 255), width=2 * k)
    return out.resize((w, h), Image.LANCZOS)


def scale_h(img, h):
    return img.resize((round(img.width * h / img.height), h), Image.LANCZOS)


def png_bytes(img):
    buf = io.BytesIO()
    img.save(buf, "PNG", optimize=True)
    return buf.getvalue()


LOGO = os.path.join(ROOT, "assets", "brand", "retrods-logo.png")
LOGO_LIGHT = os.path.join(ROOT, "assets", "brand", "retrods-logo-light.png")
OUT = os.path.join(ROOT, "src", "brand_data.c")


def c_array(name, data):
    lines = [f"static const unsigned char {name}_png[{len(data)}] = {{"]
    for i in range(0, len(data), 20):
        lines.append("\t" + ", ".join(str(b) for b in data[i:i + 20]) + ",")
    lines.append("};")
    return lines


def logo_image(path=LOGO):
    # in-app images are sized for ~2x their on-screen size on a 1024x768 screen
    return scale_h(Image.open(path).convert("RGBA"), 192)


def replace_logo():
    """Only the logos' arrays in the existing src/brand_data.c (the light
    one added after the last image, and to the table, if it isn't there)."""
    with open(OUT) as f:
        text = f.read()
    for name, path in (("logo", LOGO), ("logo_light", LOGO_LIGHT)):
        img = logo_image(path)
        arr = "\n".join(c_array(name, png_bytes(img))) + "\n"
        head = f"static const unsigned char {name}_png["
        if head in text:
            start = text.index(head)
            end = text.index("};\n", start) + 3
            text = text[:start] + arr + text[end:]
        else:
            table = text.index("const BrandImage brandImages")
            text = text[:table] + arr + "\n" + text[table:]
            close = text.index("};", text.index("const BrandImage brandImages"))
            text = text[:close] + f"\t[BRAND_{name.upper()}] = {{ {name}_png, sizeof({name}_png) }},\n" + text[close:]
        print(f"{name}: {img.width}x{img.height}")
    with open(OUT, "w") as f:
        f.write(text)


def replace_shoulders(font):
    """Only the shoulder keys' arrays in the existing src/brand_data.c, the
    size L1 / R1 were: L1 R1 L2 R2 in Barlow Bold Italic (the owner, Dec 13,
    2026, #123: all four italic, from a mockup of italic and upright); the
    ones not there yet added after the last image, and to the table."""
    with open(OUT) as f:
        text = f.read()
    for label in ("L1", "R1", "L2", "R2"):
        name = f"btn_{label.lower()}"
        img = pill(font, label)
        arr = "\n".join(c_array(name, png_bytes(img))) + "\n"
        head = f"static const unsigned char {name}_png["
        if head in text:
            start = text.index(head)
            end = text.index("};\n", start) + 3
            text = text[:start] + arr + text[end:]
        else:
            table = text.index("const BrandImage brandImages")
            text = text[:table] + arr + "\n" + text[table:]
            close = text.index("};", text.index("const BrandImage brandImages"))
            text = text[:close] + f"\t[BRAND_{name.upper()}] = {{ {name}_png, sizeof({name}_png) }},\n" + text[close:]
        print(f"{name}: {img.width}x{img.height}")
    with open(OUT, "w") as f:
        f.write(text)


def main():
    if sys.argv[1:] == ["--logo-only"]:
        replace_logo()
        return
    if len(sys.argv) == 3 and sys.argv[1] == "--shoulders":
        replace_shoulders(sys.argv[2])
        return
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    futura = sys.argv[1]
    images = {
        "logo": logo_image(),
        "btn_a": button(futura, "A"),
        "btn_b": button(futura, "B"),
        "btn_l1": pill(futura, "L1"),
        "btn_r1": pill(futura, "R1"),
        "flag_us": flag("us"),
        "flag_eu": flag("eu"),
        "flag_jp": flag("jp"),
        "flag_fr": flag("fr"),
        "flag_de": flag("de"),
        "btn_l": button(futura, "L"),
        "btn_r": button(futura, "R"),
        "pill_l": pill(futura, "L"),
        "pill_r": pill(futura, "R"),
        "logo_light": logo_image(LOGO_LIGHT),
    }
    lines = ["/* Generated by tools/make_brand.py - do not edit. */", '#include "brand.h"', ""]
    for name, img in images.items():
        lines += c_array(name, png_bytes(img))
    lines.append("")
    lines.append("const BrandImage brandImages[BRAND_COUNT] = {")
    for name in images:
        lines.append(f"\t[BRAND_{name.upper()}] = {{ {name}_png, sizeof({name}_png) }},")
    lines.append("};")
    lines.append("")
    with open(OUT, "w") as f:
        f.write("\n".join(lines) + "\n")
    for name, img in images.items():
        print(f"{name}: {img.width}x{img.height}")


if __name__ == "__main__":
    main()
