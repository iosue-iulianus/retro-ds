#!/usr/bin/env python3
"""A made-up Super Nintendo ROM for the tests: a game RetroDS doesn't know
(no module, no logo steps, on no list of dumps), written here byte by byte,
with nothing of any real game in it. It turns the screen on with one plain
colour and stays there: enough for the core to run and for a picture to
tell its screen from the other.

    tools/test_rom.py OUT.sfc [--title NAME] [--colour RRGGBB]

The suite makes one for a run, in the run's own folder (a case's
"test_rom": its file's name; "test_logo": a made-up logo for it too, the
player's "own" or a "scraped" one, or a "blank" one of RetroDS's; "test_patch": a made-up patch beside a
real game's ROM; look.run's options of those names).
"""
import argparse
import os
import zlib


def make(title="RETRODS TEST GAME", colour=(0x20, 0x60, 0xC0)):
    """the ROM's bytes: 32 KB, LoROM, its header at $7FC0"""
    r, g, b = (c >> 3 for c in colour)
    bgr = r | g << 5 | b << 10
    code = bytes([
        0x78,                    # sei
        0x18, 0xFB,              # clc, xce: native mode
        0xE2, 0x20,              # sep #$20: an 8-bit A
        0x9C, 0x21, 0x21,        # stz $2121: colour 0, the backdrop
        0xA9, bgr & 0xFF,        # lda #low
        0x8D, 0x22, 0x21,        # sta $2122
        0xA9, bgr >> 8,          # lda #high
        0x8D, 0x22, 0x21,        # sta $2122
        0x9C, 0x2C, 0x21,        # stz $212C: no layers, the backdrop alone
        0xA9, 0x0F,              # lda #$0F
        0x8D, 0x00, 0x21,        # sta $2100: the screen on, full brightness
        0x80, 0xFE,              # bra to itself
    ])
    rom = bytearray(0x8000)
    rom[0:len(code)] = code
    rom[0x7FC0:0x7FD5] = title.upper().encode("ascii")[:21].ljust(21)
    rom[0x7FD5] = 0x20           # LoROM
    rom[0x7FD6] = 0x00           # a ROM alone
    rom[0x7FD7] = 0x05           # 32 KB
    rom[0x7FD8] = 0x00           # no save RAM
    rom[0x7FD9] = 0x01           # USA
    rom[0x7FDA] = 0x00           # no licensee
    for at in range(0x7FE4, 0x8000, 2):
        rom[at:at + 2] = (0x8000 + len(code) - 2).to_bytes(2, "little")   # every interrupt: the loop
    rom[0x7FFC:0x7FFE] = (0x8000).to_bytes(2, "little")                   # reset
    rom[0x7FDC:0x7FE0] = b"\xFF\xFF\x00\x00"
    total = sum(rom) & 0xFFFF
    rom[0x7FDE:0x7FE0] = total.to_bytes(2, "little")
    rom[0x7FDC:0x7FDE] = (total ^ 0xFFFF).to_bytes(2, "little")
    return bytes(rom)


def write(path, **kw):
    with open(path, "wb") as f:
        f.write(make(**kw))
    return path


def code(**kw):
    """the ROM's game code, as RetroDS has it: its CRC32"""
    return "%08X" % zlib.crc32(make(**kw))


def patch(path, kind="title"):
    """a made-up patch (.ips) for a LoROM game's ROM: "title" changes one
    harmless byte, the last of its header's title, so the game plays the same
    and is a changed copy; "stops" has it do nothing from power-on (a branch
    to itself at $8000, where these games start): no title screen, so
    no logo can be made from it"""
    at, new = {"title": (0x7FD4, b"\x21"), "stops": (0x0000, b"\x80\xFE")}[kind]
    with open(path, "wb") as f:
        f.write(b"PATCH" + at.to_bytes(3, "big") + len(new).to_bytes(2, "big") + new + b"EOF")
    return path


def logo(path, text="STARLIGHT COURIER"):
    """a made-up logo for it, as a player's own or a scraper's would be: a
    wide PNG, clear round the lettering (a star, the name in two colours)"""
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "fonts", "Barlow-700-Bold.ttf"), 120)
    words = text.split(" ")
    w = sum(int(font.getlength(x)) for x in words) + 60 * (len(words) - 1) + 240
    img = Image.new("RGBA", (w, 220), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    star = [(80, 10), (104, 86), (180, 110), (104, 134), (80, 210), (56, 134), (-20, 110), (56, 86)]
    d.polygon([(x + 30, y) for x, y in star], fill=(255, 208, 64, 255))
    x = 240
    for i, word in enumerate(words):
        d.text((x, 40), word, font=font, fill=(255, 255, 255, 255) if i % 2 == 0 else (255, 120, 64, 255), stroke_width=4, stroke_fill=(32, 48, 128, 255))
        x += int(font.getlength(word)) + 60
    img.save(path)
    return path


def blank_logo(path):
    """a logo with nothing to see, as RetroDS before #208 kept one when a title didn't come up: all black"""
    from PIL import Image
    Image.new("RGBA", (208, 96), (0, 0, 0, 255)).save(path)
    return path


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--title", default="RETRODS TEST GAME")
    ap.add_argument("--colour", default="2060C0")
    a = ap.parse_args()
    c = bytes.fromhex(a.colour)
    write(a.out, title=a.title, colour=(c[0], c[1], c[2]))
    print(a.out)
