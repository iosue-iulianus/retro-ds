"""A Link to the Past: Retranslation Redux's checks (tools/check_games.py runs
them), in a file of their own so that a change here runs their own cases,
not every game's (tools/regress_changed.py, #215).

  rr-writes  every slot's select (1 to 24: 21 to 24 the bottles) writes only
             what its own list allows; a write off it refused, nothing
             written
"""
import re

from check_lib import harness, report


def alttprr_writes(rom, data, out):
    lines = ["load %s/host-dark-world-bottles.state" % data, "alttp on", "wait 2"]
    lines += ["alttp select %d" % i for i in range(1, 25)]
    lines += ["wait 2", "alttp offlist"]
    text = harness(rom, out, lines, "rr-writes")
    sel = re.findall(r"alttp select (\d+): (\d+) byte\(s\) written(.*)", text)
    refused = [i for i, n, rest in sel if "REFUSED" in rest]
    wrote = [i for i, n, rest in sel if int(n) > 0]
    bottles = [i for i in wrote if int(i) >= 21]
    report("rr-writes", len(sel) == 24 and not refused and len(wrote) >= 10 and len(bottles) == 2,
           "alttp select 1-24: %d selected (bottles %s), %d refused%s" % (len(wrote), ",".join(bottles) or "none", len(refused),
                                                                        " (" + ",".join(refused) + ")" if refused else ""))
    m = re.search(r"alttp offlist: (\S+); \$7E0010 (\S+), \$7E0202 (\S+)", text)
    report("rr-writes", bool(m) and m.groups() == ("refused", "unchanged", "unchanged"),
           "alttp offlist: " + (" ".join(m.groups()) if m else "no output"))


CHECKS = {
    "rr-writes": ("alttprr", alttprr_writes),
}
