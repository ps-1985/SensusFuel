#!/usr/bin/env python3
"""The PC build against the real sources, over its own TLS.  python tests/test_live.py [perth paris vienna brisbane milan rome naples] [diesel] [far]"""
import sys

from harness import Unit, check, finish

PLACES = {"perth": ("perth, australia", True), "paris": ("paris, france", True), "vienna": ("vienna, austria", True), "brisbane": ("brisbane", False),
          "milan": ("milan, italy", True), "rome": ("rome, italy", True), "naples": ("naples, italy", True)}
GRADE = "diesel" if "diesel" in sys.argv else "95"
RADIUS = "25" if "far" in sys.argv else "10"
for name in [a for a in sys.argv[1:] if a in PLACES] or PLACES:
    where, priced = PLACES[name]
    u = Unit(); u.place(where); u.post("set", key="grade", value=GRADE); u.post("set", key="radius", value=RADIUS); u.post("online", on=1)
    g = u.stations(seconds=50); s = u.get("state")
    n, c = [next((i for i in g["items"] if i[k]), None) for k in ("nearest", "cheapest")]
    check(name + ": stations from the real source", g["loaded"] and g["priced"] == priced and n is not None, (s["error"], u.log()[-500:]))
    check(name + ": a cheapest only where there are prices", (c is not None) == priced, g["items"][:3])
    for k, i in (("nearest", n), ("cheapest", c)):
        if i: print("      %-8s %s, %d m, %s" % (k, i["name"], i["m"], i["price"] / 1000 if i["price"] else "no price"))
    print("      %d listed, %s" % (len(g["items"]), g["credit"])); u.end()
finish()
