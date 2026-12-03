#!/usr/bin/env python3
"""RetroDS's clips (Save Clip, scripts/duo-capture.sh) made ready to post,
with ffmpeg.

A clip is both screens stacked with a dark band between them (clip.c,
CLIP_BAND_RGB); the band is found in the clip itself, so any device's
screens work. Formats:

  vertical  1080 x 1920 (Reels, TikTok, Shorts): both screens in the
            middle on black, the RetroDS logo in the middle of the black
            above them
  square    1080 x 1080: both screens on black
  raw       both screens as they are, re-encoded for posting
  top       the top screen alone (on the Duo, the second screen)
  bottom    the bottom screen alone, 4:3 (on the Duo, the game)
  webp      an animated WebP (the README's pictures), 640 wide
  gif       an animated GIF, 480 wide

  tools/social_clip.py CLIP.mp4 [--format vertical,webp] [--start S] [--end S]
                       [--speed X] [--no-logo] [--out DIR]
  tools/social_clip.py --reel A.mp4 B.mp4 ... [--format vertical] [--fade 0.5]
      the clips one after another, cross-faded, in one video

Out: ../showcase/social/ (beside the repo: game footage is never
committed), NAME-FORMAT.EXT. Needs ffmpeg and Pillow.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(REPO, "docs", "media", "retrods-logo-dark.png")
BAND = (0x2A, 0x2A, 0x2E)
BACKGROUND = "0x000000"  # (pure black behind the logo and the screens: the owner, Dec 3, 2026)
VIDEO_FORMATS = ("vertical", "square", "raw", "top", "bottom")
FORMATS = VIDEO_FORMATS + ("webp", "gif")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr[-3000:])
        raise SystemExit("ffmpeg failed: " + " ".join(cmd[:6]) + " ...")
    return r.stdout


def probe(path):
    out = run(["ffprobe", "-v", "error", "-show_streams", "-show_format", "-of", "json", path])
    info = json.loads(out)
    v = next(s for s in info["streams"] if s["codec_type"] == "video")
    num, den = (int(x) for x in v.get("avg_frame_rate", "30/1").split("/"))
    return {
        "w": int(v["width"]),
        "h": int(v["height"]),
        "fps": num / den if den else 30.0,
        "duration": float(info["format"]["duration"]),
        "audio": any(s["codec_type"] == "audio" for s in info["streams"]),
    }


def layout(path, info):
    """The two screens' rectangles (x, y, w, h), found by the band between
    them in a frame a second in; one screen: the whole picture."""
    with tempfile.TemporaryDirectory() as tmp:
        frame = os.path.join(tmp, "f.png")
        at = min(1.0, info["duration"] / 2)
        run(["ffmpeg", "-v", "error", "-ss", str(at), "-i", path, "-frames:v", "1", "-y", frame])
        im = Image.open(frame).convert("RGB")
    w, h = im.size
    px = im.load()

    def band_row(y):
        for x in range(0, w, max(1, w // 64)):
            r, g, b = px[x, y]
            if abs(r - BAND[0]) > 10 or abs(g - BAND[1]) > 10 or abs(b - BAND[2]) > 10:
                return False
        return True

    rows = [y for y in range(h) if band_row(y)]
    if not rows:
        return [(0, 0, w, h)]
    y0, y1 = rows[0], rows[-1] + 1
    top = (0, 0, w, y0)
    bh = h - y1
    bw = min(w, round(bh * 4 / 3) // 2 * 2)  # (the bottom screen: 4:3, centred, as on the Duo)
    bottom = ((w - bw) // 2 // 2 * 2, y1, bw, bh // 2 * 2)
    return [top, bottom]


def even(n):
    return int(n) // 2 * 2


def base_filters(args):
    """trim and speed, before the format's own filters"""
    v, a = [], []
    if args.speed and args.speed != 1:
        v.append("setpts=PTS/%g" % args.speed)
        s = args.speed
        while s > 2:
            a.append("atempo=2")
            s /= 2
        while s < 0.5:
            a.append("atempo=0.5")
            s /= 0.5
        a.append("atempo=%g" % s)
    return v, a


def format_graph(fmt, info, screens, logo):
    """filter_complex for one format: [0:v] (and [1:v], the logo) to [v];
    the size it makes"""
    W, H = info["w"], info["h"]
    if fmt in ("vertical", "square"):
        # (the screens in the middle of the canvas, the logo in the middle of
        # the black above them: the owner, Dec 3, 2026; square has no logo: it
        # would leave the screens half the size)
        cw, ch = (1080, 1920) if fmt == "vertical" else (1080, 1080)
        margin = 60
        logo_w = logo_h = 0
        if logo and fmt == "vertical":
            lw, lh = Image.open(logo).size
            logo_w = 640
            logo_h = round(logo_w * lh / lw)
        room_h = ch - 2 * margin - (2 * (logo_h + margin) if logo_h else 0)
        k = min((cw if fmt == "vertical" else cw - 2 * margin) / W, room_h / H)
        vw, vh = even(W * k), even(H * k)
        y_video = (ch - vh) // 2
        top = (y_video - logo_h) // 2
        g = "color=c=%s:s=%dx%d:r=%g[bg];[0:v]scale=%d:%d:flags=lanczos[s];[bg][s]overlay=(W-w)/2:%d:shortest=1" % (
            BACKGROUND, cw, ch, info["fps"], vw, vh, y_video)
        if logo_h:
            g += "[c];[1:v]scale=%d:-1:flags=lanczos[l];[c][l]overlay=(W-w)/2:%d[v]" % (logo_w, top)
        else:
            g += "[v]"
        return g, (cw, ch)
    if fmt == "raw":
        return "[0:v]null[v]", (W, H)
    if fmt in ("top", "bottom"):
        if len(screens) < 2:
            raise SystemExit("social_clip: one screen in this clip: no %s to cut out" % fmt)
        x, y, w, h = screens[0 if fmt == "top" else 1]
        return "[0:v]crop=%d:%d:%d:%d[v]" % (even(w), even(h), x, y), (even(w), even(h))
    raise ValueError(fmt)


def name_for(path, fmt, ext, out):
    base = os.path.splitext(os.path.basename(path))[0]
    return os.path.join(out, "%s-%s.%s" % (base, fmt, ext))


def make_video(path, fmt, args, out):
    info = probe(path)
    screens = layout(path, info)
    use_logo = fmt == "vertical" and not args.no_logo and os.path.exists(LOGO)
    graph, _ = format_graph(fmt, info, screens, LOGO if use_logo else None)
    pre_v, pre_a = base_filters(args)
    if pre_v:
        graph = "[0:v]%s[p];" % ",".join(pre_v) + graph.replace("[0:v]", "[p]", 1)
    cmd = ["ffmpeg", "-v", "error", "-y"]
    if args.start:
        cmd += ["-ss", str(args.start)]
    if args.end:
        cmd += ["-to", str(args.end)]
    cmd += ["-i", path]
    if use_logo:
        cmd += ["-i", LOGO]
    cmd += ["-filter_complex", graph, "-map", "[v]"]
    if info["audio"]:
        cmd += ["-map", "0:a"]
        if pre_a:
            cmd += ["-af", ",".join(pre_a)]
        cmd += ["-c:a", "aac", "-b:a", "192k"]
    cmd += ["-c:v", "libx264", "-preset", "slow", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart"]
    dest = name_for(path, fmt, "mp4", out)
    run(cmd + [dest])
    return dest


def make_animation(path, fmt, args, out):
    info = probe(path)
    width = 640 if fmt == "webp" else 480
    fps = min(20 if fmt == "webp" else 15, round(info["fps"]))
    pre_v, _ = base_filters(args)
    chain = ",".join(pre_v + ["fps=%d" % fps, "scale=%d:-2:flags=lanczos" % width])
    cmd = ["ffmpeg", "-v", "error", "-y"]
    if args.start:
        cmd += ["-ss", str(args.start)]
    if args.end:
        cmd += ["-to", str(args.end)]
    cmd += ["-i", path]
    dest = name_for(path, fmt, fmt, out)
    if fmt == "webp":
        run(cmd + ["-vf", chain, "-c:v", "libwebp_anim", "-lossless", "0", "-q:v", "70", "-loop", "0", "-an", dest])
    else:
        run(cmd + ["-filter_complex", "[0:v]%s,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4" % chain,
                   "-loop", "0", "-an", dest])
    return dest


def make_reel(paths, fmt, args, out):
    """each clip in the format, then one after another, cross-faded"""
    with tempfile.TemporaryDirectory() as tmp:
        parts = []
        for i, p in enumerate(paths):
            sub = argparse.Namespace(**vars(args))
            part = make_video(p, fmt, sub, tmp)
            dest = os.path.join(tmp, "part%02d.mp4" % i)
            os.rename(part, dest)
            parts.append(dest)
        infos = [probe(p) for p in parts]
        audio = all(i["audio"] for i in infos)
        fade = max(0.0, args.fade)
        cmd = ["ffmpeg", "-v", "error", "-y"]
        for p in parts:
            cmd += ["-i", p]
        if len(parts) == 1:
            g, vl, al = "[0:v]null[v]", "[v]", "[0:a]"
        else:
            g, t, vin, ain = [], 0.0, "[0:v]", "[0:a]"
            for i in range(1, len(parts)):
                t += infos[i - 1]["duration"] - fade
                g.append("%s[%d:v]xfade=transition=fade:duration=%g:offset=%g[v%d]" % (vin, i, fade, t, i))
                vin = "[v%d]" % i
                if audio:
                    g.append("%s[%d:a]acrossfade=d=%g[a%d]" % (ain, i, fade, i))
                    ain = "[a%d]" % i
            g, vl, al = ";".join(g), vin, ain
        cmd += ["-filter_complex", g, "-map", vl]
        if audio:
            cmd += ["-map", al, "-c:a", "aac", "-b:a", "192k"]
        cmd += ["-c:v", "libx264", "-preset", "slow", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart"]
        base = os.path.splitext(os.path.basename(paths[0]))[0]
        dest = os.path.join(out, "reel-%s-%d-clips-%s.mp4" % (base, len(paths), fmt))
        run(cmd + [dest])
    return dest


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("clips", nargs="+")
    ap.add_argument("--format", default="vertical", help="comma separated: " + ", ".join(FORMATS))
    ap.add_argument("--start", type=float, help="from this second of the clip")
    ap.add_argument("--end", type=float, help="to this second of the clip")
    ap.add_argument("--speed", type=float, default=1.0, help="faster (2) or slower (0.5)")
    ap.add_argument("--no-logo", action="store_true", help="vertical without the logo")
    ap.add_argument("--reel", action="store_true", help="the clips one after another in one video")
    ap.add_argument("--fade", type=float, default=0.5, help="the reel's cross-fade, seconds")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(REPO), "showcase", "social"))
    args = ap.parse_args()
    fmts = [f.strip() for f in args.format.split(",") if f.strip()]
    for f in fmts:
        if f not in FORMATS:
            raise SystemExit("social_clip: no format %s (%s)" % (f, ", ".join(FORMATS)))
    os.makedirs(args.out, exist_ok=True)
    if args.reel:
        for f in fmts:
            if f not in VIDEO_FORMATS:
                raise SystemExit("social_clip: a reel is a video: " + ", ".join(VIDEO_FORMATS))
            print(make_reel(args.clips, f, args, args.out))
        return
    for clip in args.clips:
        for f in fmts:
            print((make_animation if f in ("webp", "gif") else make_video)(clip, f, args, args.out))


if __name__ == "__main__":
    main()
