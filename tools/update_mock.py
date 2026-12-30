#!/usr/bin/env python3
"""Stand-in for GitHub's latest-release API, for testing RetroDS's updater
offline (docs/TESTING.md, "Updates"):

  python3 tools/update_mock.py --zip RELEASE.zip | --apk APP.apk
                               [--version 9.9.9] [--port 8098]
                               [--update-asset] [--bad-digest] [--slow]
                               [--status 200] [--notes NOTES.md]
                               [--draft] [--prerelease]

then run RetroDS with
  --update-url=http://127.0.0.1:8098/repos/iosue-iulianus/retro-ds/releases/latest

GET /repos/iosue-iulianus/retro-ds/releases/latest answers like GitHub (tag_name,
body, assets with name / size / digest / browser_download_url); the asset
is the zip given (the Linux updater's) or the APK (Android's), served
from /download/<name>; the other platform's asset is listed too, as a
small stand-in. --update-asset (with --apk) lists the same APK a second
time as retrods-vX.Y.Z-updater-android-update.apk, the file the Android updater
prefers (issue #35); every request is printed, so the log shows which of
the two was downloaded. --slow sends it in pieces
over a few seconds (to see the progress bar), --bad-digest gives a wrong
checksum (to both APKs with --update-asset), --status answers the API with that code instead.
--draft and --prerelease set the release's marks, as GitHub does: neither is offered.
"""
import argparse, hashlib, json, os, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ap = argparse.ArgumentParser()
what = ap.add_mutually_exclusive_group(required=True)
what.add_argument("--zip")
what.add_argument("--apk")
ap.add_argument("--version", default="9.9.9")
ap.add_argument("--port", type=int, default=8098, help="0: a free one, which the first line printed says")
ap.add_argument("--update-asset", action="store_true")
ap.add_argument("--bad-digest", action="store_true")
ap.add_argument("--slow", action="store_true")
ap.add_argument("--status", type=int, default=200)
ap.add_argument("--draft", action="store_true")
ap.add_argument("--prerelease", action="store_true")
ap.add_argument("--notes", help="the release notes (markdown) to send, a file: the release's own, say")
args = ap.parse_args()
if args.update_asset and not args.apk:
    ap.error("--update-asset goes with --apk")

data = open(args.zip or args.apk, "rb").read()
zipName = f"retrods-v{args.version}-linux-aarch64.zip"
apkName = f"retrods-v{args.version}-android.apk"
name = zipName if args.zip else apkName
other = apkName if args.zip else zipName
updateName = f"retrods-v{args.version}-updater-android-update.apk"
served = [name] + ([updateName] if args.update_asset else [])
digest = "sha256:" + ("0" * 64 if args.bad_digest else hashlib.sha256(data).hexdigest())
NOTES = f"""## What's new

- **Updates from the game list:** a test release, v{args.version}.
  - Nothing really changed.
- A [link](https://example.com) and `code` in the notes.

## Fixes

- **Everything:** fixed.

## Install / upgrade

Not shown in the app.
"""
if args.notes:
    NOTES = open(args.notes).read()



class H(BaseHTTPRequestHandler):
    def log_message(self, fmt, *a):
        print(self.command, self.path, self.headers.get("User-Agent"), flush=True)

    def reply(self, code, body, ctype="application/json"):
        if isinstance(body, str):
            body = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/repos/iosue-iulianus/retro-ds/releases/latest":
            if args.status != 200:
                return self.reply(args.status, json.dumps({"message": "Not Found"}))
            rel = {
                "tag_name": f"v{args.version}", "name": f"v{args.version}", "draft": args.draft, "prerelease": args.prerelease,
                "body": NOTES,
                "author": {"login": "kyannon", "name": "not an asset"},
                "assets": [
                    {"name": "retrods-cocoon-player.json", "size": 10, "digest": "sha256:" + "1" * 64,
                     "browser_download_url": host + "/download/retrods-cocoon-player.json",
                     "uploader": {"login": "kyannon"}},
                    {"name": name, "size": len(data), "digest": digest, "content_type": "application/octet-stream",
                     "browser_download_url": host + "/download/" + name, "uploader": {"login": "kyannon", "name": "x"}},
                ] + ([
                    {"name": updateName, "size": len(data), "digest": digest, "content_type": "application/octet-stream",
                     "browser_download_url": host + "/download/" + updateName, "uploader": {"login": "kyannon"}},
                ] if args.update_asset else []) + [
                    {"name": other, "size": 5, "digest": "sha256:" + "2" * 64,
                     "browser_download_url": host + "/download/other"},
                ],
            }
            return self.reply(200, json.dumps(rel, indent=1))
        if self.path in ["/download/" + n for n in served]:
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            step = max(1, len(data) // 20)
            for i in range(0, len(data), step):
                self.wfile.write(data[i:i + step])
                self.wfile.flush()
                if args.slow:
                    time.sleep(0.25)
            return
        self.reply(404, "{}")


server = ThreadingHTTPServer(("127.0.0.1", args.port), H)
host = f"http://127.0.0.1:{server.server_port}"
print(f"serving {' and '.join(served)} ({len(data)} bytes) on {host}", flush=True)
server.serve_forever()
