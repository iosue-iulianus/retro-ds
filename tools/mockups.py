#!/usr/bin/env python3
"""mockups: the same scenario drawn with each option, side by side, from
the real code at the Duo's sizes, for the owner to pick from before a
build.

    tools/mockups.py NAME GAME STATE [SCRIPT] --vary key=a,b,c [--vary key2=x,y] [--env KEY=a,b]
    tools/mockups.py smw-collection smw harness-all-exits-overworld \\
        --vary smw_backdrop=pattern,sea,black --vary smw_panels=black,cream

GAME, STATE and SCRIPT are look's (scripts/look.sh). Each --vary is a
setting as retrods.cfg has it and the values to try; with several, every
combination is drawn. --env varies an environment variable the same way (a
look that isn't a setting yet: add the code path behind a variable, show
the options, and make it a setting once one is picked). --save FILE as
look's.

Out, in ../ui-mockups/NAME/ (beside the repo: game pictures are never
committed): one picture per option (both screens as held, named by its
values) and NAME.png, all of them on one page with the values under each.
The script's last SHOT is the one shown (or the default picture); with
--shots every SHOT is, a row an option, a column a shot (a scene that
changes: the same moments under each option).
"""
import argparse
import itertools
import os
import sys
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402
import look   # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("game")
    ap.add_argument("state", nargs="?", default="fresh")
    ap.add_argument("script", nargs="?", default="")
    ap.add_argument("--vary", action="append", default=[], metavar="key=a,b,c")
    ap.add_argument("--env", action="append", default=[], metavar="KEY=a,b")
    ap.add_argument("--save")
    ap.add_argument("--fill-games", type=int, default=0, help="placeholder games in the list (look.run's fill_games)")
    ap.add_argument("--set", action="append", default=[], metavar="key=value", help="a setting for every option")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(games.REPO), "ui-mockups"))
    ap.add_argument("--cols", type=int)
    ap.add_argument("--shots", action="store_true", help="every SHOT of the script: a row an option, a column a shot")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1), help="options drawn side by side (default: the cores less one)")
    a = ap.parse_args()
    axes = [("set", v.split("=", 1)[0], v.split("=", 1)[1].split(",")) for v in a.vary]
    axes += [("env", v.split("=", 1)[0], v.split("=", 1)[1].split(",")) for v in a.env]
    if not axes:
        sys.exit("mockups: nothing to vary (--vary key=a,b or --env KEY=a,b)")
    out = os.path.join(a.out, a.name)
    os.makedirs(out, exist_ok=True)

    def draw(combo):
        settings = dict(x.split("=", 1) for x in a.set)
        settings.update({ax[1]: v for ax, v in zip(axes, combo) if ax[0] == "set"})
        env = {ax[1]: v for ax, v in zip(axes, combo) if ax[0] == "env"}
        label = ", ".join("%s = %s" % (ax[1], v) for ax, v in zip(axes, combo))
        fname = "-".join(v.replace("/", "_") or "none" for v in combo)
        r = look.run(a.game, a.state, a.script, out=os.path.join(out, ".work-" + fname), settings=settings, save=a.save, env_extra=env,
                     fill_games=a.fill_games)
        if not r["windows"]:
            return label, None, "mockups: no picture for %s (see %s/retrods.log)" % (label, r["out"])
        if a.shots:
            pics = [(shot, look.held(win, 0.5)) for shot, win in r["windows"].items()]
            for shot, pic in pics:
                pic.save(os.path.join(out, "%s-%s.png" % (fname, shot)))
            return label, pics, os.path.join(out, fname + "-*.png")
        win = list(r["windows"].values())[-1]
        pic = look.held(win, 0.5)
        pic.save(os.path.join(out, fname + ".png"))
        return label, pic, os.path.join(out, fname + ".png")

    # (each option its own run of the app, side by side; the page keeps their order)
    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        drawn = list(pool.map(draw, itertools.product(*[ax[2] for ax in axes])))
    for label, pic, said in drawn:
        if pic is None:
            sys.exit(said)
        print(said)
    sheet = os.path.join(a.out, a.name + ".png")
    if a.shots:
        # a row an option (its letter and values above it), a column a shot (its name under each)
        n = max(len(pics) for _, pics, _ in drawn)
        w, h = drawn[0][1][0][1].size
        k = min(1.0, 400 / w)
        tw, th = round(w * k), round(h * k)
        page = Image.new("RGB", (n * (tw + 12) + 12, len(drawn) * (th + 56) + 12), (24, 24, 28))
        d = ImageDraw.Draw(page)
        for i, (label, pics, _) in enumerate(drawn):
            y = 12 + i * (th + 56)
            d.text((14, y + 4), "%s.  %s" % (chr(ord("A") + i), label), fill=(255, 255, 255))
            for j, (shot, pic) in enumerate(pics):
                x = 12 + j * (tw + 12)
                page.paste(pic.resize((tw, th), Image.LANCZOS), (x, y + 22))
                d.text((x + 2, y + 22 + th + 4), os.path.basename(shot), fill=(200, 200, 200))
        page.save(sheet)
        print(sheet)
        import shutil
        for f in os.listdir(out):
            if f.startswith(".work-"):
                shutil.rmtree(os.path.join(out, f), ignore_errors=True)
        return 0
    tiles = [(label, pic) for label, pic, _ in drawn]
    cols = a.cols or (len(axes[-1][2]) if len(axes) > 1 else min(len(tiles), 4))
    w, h = tiles[0][1].size
    k = min(1.0, 640 / w)
    tw, th = round(w * k), round(h * k)
    rows = (len(tiles) + cols - 1) // cols
    page = Image.new("RGB", (cols * (tw + 12) + 12, rows * (th + 34) + 12), (24, 24, 28))
    d = ImageDraw.Draw(page)
    for i, (label, pic) in enumerate(tiles):
        x, y = 12 + (i % cols) * (tw + 12), 12 + (i // cols) * (th + 34)
        page.paste(pic.resize((tw, th), Image.LANCZOS), (x, y))
        d.text((x + 2, y + th + 6), "%s.  %s" % (chr(ord("A") + i) if len(tiles) <= 26 else str(i + 1), label), fill=(255, 255, 255))
    page.save(sheet)
    print(sheet)
    import shutil
    for f in os.listdir(out):
        if f.startswith(".work-"):
            shutil.rmtree(os.path.join(out, f), ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
