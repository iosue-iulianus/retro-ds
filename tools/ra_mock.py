#!/usr/bin/env python3
"""Stand-in for RetroAchievements' server, for testing what the app says
when a game loads (check_games.py's raversion, issue #79):

  python3 tools/ra_mock.py --mode unsupported|warning-only|supported [--port 8099]

then run RetroDS with
  --ra_host=http://127.0.0.1:8099 --ra_username=Test --ra_password=x

Signs in any user and answers achievementsets with one game, whatever the
hash: "unsupported" as the server answered the Duo for Final Fantasy III
(USA) 1.0 on Dec 9, 2026 (a stand-in game 1000000341 titled "Unsupported
Game Version (Final Fantasy VI)" whose only achievements are the server's
two warnings); "warning-only" the same with the game's own title (only the
warning says it); "supported" a set with one real achievement that never
unlocks (Rev 1's case). Every request's r= is printed.
"""
import argparse, json, sys, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ap = argparse.ArgumentParser()
ap.add_argument("--mode", choices=("unsupported", "warning-only", "supported"), required=True)
ap.add_argument("--port", type=int, default=8099, help="0: a free one, which the first line printed says")
a = ap.parse_args()


def ach(i, title, desc, mem="1=1"):
    return {"ID": i, "Title": title, "Description": desc, "Flags": 3, "Points": 0 if i > 101000000 else 5,
            "MemAddr": mem, "Author": "", "BadgeName": "00000", "Created": 0, "Modified": 0}


WARNINGS = [
    ach(101000001, "Warning: Unknown Emulator", "Hardcore unlocks cannot be earned using this emulator."),
    ach(101000002, "Unsupported Game Version", "This version of the game is known to not work with the defined "
        "achievements. See the Supported Game Hashes page for this game to find a compatible version."),
]
if a.mode == "supported":
    GID, TITLE, ACHS = 341, "Final Fantasy VI", [ach(1, "A real one", "never", "0xH000000=1_0xH000000=2")]
elif a.mode == "warning-only":
    GID, TITLE, ACHS = 1000000341, "Final Fantasy VI", WARNINGS
else:
    GID, TITLE, ACHS = 1000000341, "Unsupported Game Version (Final Fantasy VI)", WARNINGS
SET = {"Success": True, "GameId": GID, "Title": TITLE, "ConsoleId": 3, "ImageIconUrl": "", "RichPresenceGameId": GID,
       "RichPresencePatch": "", "Sets": [{"AchievementSetId": 1, "GameId": GID, "Title": None, "Type": "core",
                                         "ImageIconUrl": "", "Achievements": ACHS, "Leaderboards": []}]}


class Handler(BaseHTTPRequestHandler):
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0) or 0)
        body = self.rfile.read(n).decode() if n else urllib.parse.urlsplit(self.path).query
        r = urllib.parse.parse_qs(body).get("r", [""])[0]
        answer = {"Success": True}
        if r == "login2":
            answer = {"Success": True, "User": "Test", "Token": "offline", "Score": 0, "SoftcoreScore": 0, "Messages": 0}
        elif r == "achievementsets":
            answer = SET
        elif r == "startsession":
            answer = {"Success": True, "Unlocks": [], "HardcoreUnlocks": [], "ServerNow": 0}
        elif r == "ping" and GID > 1000000000:
            answer = {"Success": False, "Error": "Unknown game."}
        print("ra_mock: %s" % r, flush=True)
        data = json.dumps(answer).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST

    def log_message(self, *args):
        pass


server = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
print("ra_mock: serving on http://127.0.0.1:%d" % server.server_port, flush=True)
server.serve_forever()
