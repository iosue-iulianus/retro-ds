#!/usr/bin/env python3
"""Stand-in for RetroAchievements' server, for testing what the app says
when a game loads (check_games.py's raversion, issue #79, and radisc, #298):

  python3 tools/ra_mock.py --mode unsupported|warning-only|supported [--port 8099]
  python3 tools/ra_mock.py --mode discs [--known HASH,HASH]

then run RetroDS with
  --ra_host=http://127.0.0.1:8099 --ra_username=Test --ra_password=x

Signs in any user and answers achievementsets with one game, whatever the
hash: "unsupported" as the server answered the Duo for Final Fantasy III
(USA) 1.0 on Dec 9, 2026 (a stand-in game 1000000341 titled "Unsupported
Game Version (Final Fantasy VI)" whose only achievements are the server's
two warnings); "warning-only" the same with the game's own title (only the
warning says it); "supported" a set with one real achievement that never
unlocks (Rev 1's case). "discs": a game known by the hashes given and no
others, whose achievements read what tools/dc_disc.py's program keeps in the
console's memory: one for its turns, one for disc 2's header read. Every
request's r= is printed, with the hash (m=) and the achievement (a=) it names.
"""
import argparse, json, sys, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ap = argparse.ArgumentParser()
ap.add_argument("--mode", choices=("unsupported", "warning-only", "supported", "discs"), required=True)
ap.add_argument("--known", default="", help="discs: the hashes the game is known by")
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
CONSOLE = 3
if a.mode == "discs":
    # (0x8C020000 is address 0x20000 here: the program's turns at +8, the header it read at +0x100)
    CONSOLE = 40
    GID, TITLE, ACHS = 777, "A Two Disc Test", [ach(1, "It runs", "The program has gone round in 100 frames", "0xX020008>d0xX020008.100."),
                                                ach(2, "The second disc", "Disc 2's header was read", "0xH02012b=50"),
                                                ach(3, "Never", "Still to come", "0xH000000=1_0xH000000=2")]
elif a.mode == "supported":
    GID, TITLE, ACHS = 341, "Final Fantasy VI", [ach(1, "A real one", "never", "0xH000000=1_0xH000000=2")]
elif a.mode == "warning-only":
    GID, TITLE, ACHS = 1000000341, "Final Fantasy VI", WARNINGS
else:
    GID, TITLE, ACHS = 1000000341, "Unsupported Game Version (Final Fantasy VI)", WARNINGS
SET = {"Success": True, "GameId": GID, "Title": TITLE, "ConsoleId": CONSOLE, "ImageIconUrl": "", "RichPresenceGameId": GID,
       "RichPresencePatch": "", "Sets": [{"AchievementSetId": 1, "GameId": GID, "Title": None, "Type": "core",
                                         "ImageIconUrl": "", "Achievements": ACHS, "Leaderboards": []}]}


class Handler(BaseHTTPRequestHandler):
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0) or 0)
        body = self.rfile.read(n).decode() if n else urllib.parse.urlsplit(self.path).query
        q = {k: v[0] for k, v in urllib.parse.parse_qs(body).items()}
        r, status = q.get("r", ""), 200
        known = a.mode != "discs" or q.get("m", "") in a.known.split(",")
        answer = {"Success": True}
        if r == "login2":
            answer = {"Success": True, "User": "Test", "Token": "offline", "Score": 0, "SoftcoreScore": 0, "Messages": 0}
        elif r == "achievementsets":
            answer = SET
            if not known:   # (as the server says it)
                status, answer = 404, {"Success": False, "Status": 404, "Code": "not_found", "Error": "Unknown game."}
        elif r == "gameid":
            answer = {"Success": True, "GameID": GID if known else 0}
        elif r == "awardachievement":
            answer = {"Success": True, "Score": 0, "SoftcoreScore": 5, "AchievementID": int(q.get("a", 0)), "AchievementsRemaining": 1}
        elif r == "startsession":
            answer = {"Success": True, "Unlocks": [], "HardcoreUnlocks": [], "ServerNow": 0}
        elif r == "ping" and GID > 1000000000:
            answer = {"Success": False, "Error": "Unknown game."}
        print("ra_mock: " + " ".join([r] + ["%s=%s" % (k, q[k]) for k in "ma" if k in q and r != "ping"]), flush=True)
        data = json.dumps(answer).encode()
        self.send_response(status)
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
