#!/usr/bin/env python3
"""RetroDS Sync's icon in the VMU Pro's apps list (#175): RetroDS's logo
with "SYNC" under it in the logo's styling (the owner, Dec 20, 2026): the
logo's red, its heavy slanted capitals (Barlow Bold, slanted as RETRO is)
and its bar underneath. 76 x 76, as the VMU Pro's packer wants; drawn at 4x
and scaled down.

    python3 tools/vmupro-link/make_icon.py   (writes tools/vmupro-link/icon-sync.bmp)
"""
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LOGO = os.path.join(REPO, "assets", "brand", "retrods-logo.png")
FONT = os.path.join(REPO, "assets", "fonts", "Barlow-700-Bold.ttf")
RED = (224, 13, 29)        # the logo's red (#E00D1D)
GROUND = (24, 25, 31)      # the app's dark ground
K = 4                      # drawn at 4x
S = 76 * K
SLANT = 0.21               # the logo's lean (RETRO's verticals)


def main():
    icon = Image.new("RGBA", (S, S), GROUND + (255,))
    logo = Image.open(LOGO).convert("RGBA")
    w = S - 8 * K
    h = round(logo.height * w / logo.width)
    logo = logo.resize((w, h), Image.LANCZOS)
    top = 9 * K
    icon.alpha_composite(logo, ((S - w) // 2, top))

    # SYNC: drawn upright and large, slanted, then set under the logo
    font = ImageFont.truetype(FONT, 30 * K)
    word = "SYNC"
    box = font.getbbox(word)
    tw, th = box[2] - box[0], box[3] - box[1]
    pad = th
    txt = Image.new("RGBA", (tw + 2 * pad, th + 2 * pad), (0, 0, 0, 0))
    ImageDraw.Draw(txt).text((pad - box[0], pad - box[1]), word, font=font, fill=RED + (255,))
    # (a shear to the right, as the logo's letters lean)
    txt = txt.transform(txt.size, Image.AFFINE, (1, SLANT, -SLANT * txt.height / 2, 0, 1, 0), Image.BICUBIC)
    txt = txt.crop(txt.getbbox())
    want_h = 19 * K
    txt = txt.resize((round(txt.width * want_h / txt.height * 0.92), want_h), Image.LANCZOS)  # (a little narrower, as the logo's capitals)
    y = top + h + 6 * K
    icon.alpha_composite(txt, ((S - txt.width) // 2, y))
    # its bar, as under RETRO: slanted at both ends, the word's width
    by = y + want_h + 3 * K
    bh = 3 * K
    x0, x1 = (S - txt.width) // 2 - 1 * K, (S + txt.width) // 2
    ImageDraw.Draw(icon).polygon([(x0 + bh * SLANT * 3, by), (x1 + bh * SLANT * 3, by), (x1, by + bh), (x0, by + bh)], fill=RED + (255,))

    out = icon.convert("RGB").resize((76, 76), Image.LANCZOS)
    path = os.path.join(HERE, "icon-sync.bmp")
    out.save(path)
    print(path)


if __name__ == "__main__":
    main()
