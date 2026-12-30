#!/usr/bin/env python3
"""The service against stand-ins for every source.  python tests/test_service.py [part of a name ...]"""
import os
import re
import sys
import time

from fakes import *
from harness import Sources, Unit, check, finish

TESTS = {}
def test(f): TESTS[f.__name__] = f; return f


def start(answers, place, link=False, **sets):
    f = Sources(); f.answer = answers
    u = Unit(f, link=link)
    if place: u.place(place)
    for k, v in sets.items(): u.post("set", key=k, value=v)
    u.post("online", on=1)
    return f, u


def marked(g, what): return next((i for i in g["items"] if i[what]), {"name": None, "price": 0})


@test
def asks_first():
    f = Sources(); f.answer = {OSM: osm(BRISBANE)}
    u = Unit(f); u.place("brisbane")
    for _ in range(8): u.get("state"); time.sleep(0.1)
    check("nothing goes online before the user says yes", not f.asked, f.asked)
    u.post("online", on=1); u.stations(); check("and after it does", f.hosts() == [OSM], f.hosts())
    lat, lon = re.search(r"around:\d+,([-\d.]+),([-\d.]+)", f.asked[0][1]["data"]).groups()
    check("the position is sent rounded to 0.01 degree", (lat, lon) == ("-27.47", "153.03"), (lat, lon))
    u.end()


@test
def perth():
    f, u = start({WA: wa(WA95, WA98)}, "perth, australia")
    g = u.stations()
    check("cheapest and nearest are different stations and marked", marked(g, "cheapest")["name"] == "Cheap Far" and marked(g, "nearest")["name"] == "Near Dear", g["items"])
    check("prices are thousandths, of the right grade", marked(g, "cheapest")["price"] == 1795 and marked(g, "nearest")["price"] == 1999 and marked(g, "nearest")["grade"] == 95, g["items"])
    check("cheaper but outside the radius does not count", all(i["name"] != "Too Far" for i in g["items"]), g["items"])
    check("sorted by price", [i["price"] for i in g["items"]] == [1795, 1899, 1999], g["items"])
    check("only one of each mark", sum(i["cheapest"] for i in g["items"]) == 1 == sum(i["nearest"] for i in g["items"]))
    check("markup in addresses is read", "&" in g["items"][0]["addr"] and "&amp;" not in g["items"][0]["addr"], g["items"][0])
    u.post("set", key="sort", value="near"); g = u.stations(); check("sorted by distance", [i["m"] for i in g["items"]] == sorted(i["m"] for i in g["items"]) and g["items"][0]["nearest"], g["items"])
    u.post("set", key="grade", value="98"); g = u.stations(); check("98 only: another cheapest, and none without 98", marked(g, "cheapest")["name"] == "Only 98" and len(g["items"]) == 2 and all(i["grade"] == 98 for i in g["items"]), g["items"])
    check("a wrong setting is refused", not u.post("set", key="grade", value="91")["ok"])
    n = len(f.asked); [(u.get("state"), time.sleep(0.1)) for _ in range(10)]; check("it is not asked again and again", len(f.asked) == n)
    u.kill(); f.status[WA] = 500; u.start(); g = u.stations(); check("the list outlives a restart", marked(g, "cheapest")["name"] == "Only 98", g)
    u.end()


@test
def worth():
    rows = [("Near", -31.9525, 115.8605, 200.0), ("Middle", -31.9700, 115.8605, 185.0), ("Far", -32.0320, 115.8605, 183.0)]
    f, u = start({WA: wa(rows, [])}, None, link=True); u.until(lambda s: u.linked()["gps_want"]); u.gps(-31.9525, 115.8605)
    def cost(i, fill, use): return i["price"] * (fill + i["m"] / 1000 * 1.3 * 2 * use / 100)
    for fill, use in ((40, 8), (10, 8), (70, 4), (10, 20)):
        u.post("set", key="fill", value=fill); u.post("set", key="use", value=use); g = u.stations(); by = {i["name"]: i for i in g["items"]}
        lowest = min(g["items"], key=lambda i: cost(i, fill, use))["name"]
        check("%d L at %d L/100 km: the best value is %s" % (fill, use, lowest), marked(g, "best")["name"] == lowest and all(abs(i["saves"] - (cost(by["Near"], fill, use) - cost(i, fill, use))) <= 3 for i in g["items"]), g["items"])
    u.post("set", key="fill", value=40); u.post("set", key="use", value="auto"); stamp = u.get("state")["stamp"]
    for says, use in ((0, 8), (125, 12.5)):
        u.uses(says); u.until(lambda s: s["car_use"] == says); g = u.stations(); far = marked(g, "cheapest")
        check("from the trip computer: %g" % use, abs(far["saves"] - (cost(marked(g, "nearest"), 40, use) - cost(far, 40, use))) <= 3, far)
    check("and the screen is told", u.get("state")["stamp"] != stamp)
    u.post("set", key="fill", value=40); u.post("set", key="use", value=8); g = u.stations(); check("the cheapest need not be the best value", marked(g, "cheapest")["name"] == "Far" and marked(g, "best")["name"] == "Middle" and marked(g, "base")["name"] == "Near", g["items"])
    check("going to the nearest saves nothing", marked(g, "nearest")["saves"] == 0); check("nonsense is refused", not u.post("set", key="use", value="0")["ok"]); u.end()


@test
def navigate():
    f, u = start({WA: wa([("Near", -31.9525, 115.8605, 200.0), ("Far", -32.0320, 115.8605, 183.0)], [])}, None, link=True); u.until(lambda s: u.linked()["gps_want"]); u.gps(-31.9525, 115.8605)
    i = marked(u.stations(), "cheapest"); check("nothing is sent by itself", u.linked()["nav_seq"] == 0 and u.get("state")["nav"] == "")
    check("only a station of the list", not u.post("go", lat=1000000, lon=1000000)["ok"] and not u.post("go")["ok"] and u.linked()["nav_seq"] == 0)
    check("a station is accepted", u.post("go", lat=i["lat"], lon=i["lon"])["ok"]); l = u.linked()
    check("thousandths of an arcsecond, for the view", (l["nav_lat"], l["nav_lon"]) == (round(-32.0320 * 3600000), round(115.8605 * 3600000)) and l["nav_seq"] and l["nav_seq"] % 2 == 0, l)
    a = u.get("state")["nav"]; u.took(1); b = u.get("state")["nav"]; u.post("go", lat=i["lat"], lon=i["lon"]); u.took(0); c = u.get("state")["nav"]; check("what came of it", (a, b, c) == ("waiting", "sent", "refused"), (a, b, c))
    check("not in the log", "32.03" not in u.log() and "115.8" not in u.log()); u.end()


@test
def paris():
    near = [(i, 48.85 + i * 1e-4, 2.35, 2.2, 2.3, 3600, 3600) for i in range(1, 121)]
    rows = near + [(500, 48.90, 2.38, 1.7, None, 7200, 0), (501, 48.87, 2.35, 1.2, None, 30 * 86400, 0), (502, 48.86, 2.36, None, 1.9, 0, 86400 * 2)]
    f, u = start({FR: france(rows)}, "paris, france")
    g = u.stations()
    c = marked(g, "cheapest"); check("the cheapest is found though 100 others are nearer", c["name"] == "500 Rue X" and c["price"] == 1700, c)
    check("a price of a month ago is not the cheapest", not any(i["cheapest"] for i in g["items"] if i["price"] == 1200))
    check("the age of a price is that of its grade", all(abs(time.time() - i["when"] - 172800) < 100 for i in g["items"] if i["grade"] == 98 and i["price"] == 1900), g["items"][:3])
    check("euro", g["currency"] == "EUR" and g["priced"]); u.end()


@test
def berlin():
    f, u = start({DE: germany([("Shut", 52.525, 13.411, 1.50, 1.4, False), ("Aral", 52.53, 13.42, 1.72, 1.1, True), ("Jet", 52.54, 13.43, 1.69, 1.2, True), ("NoE5", 52.524, 13.41, False, 1.0, True)]), OSM: osm([(9, 52.52, 13.41, {"amenity": "fuel", "name": "Map"})])}, "berlin")
    g = u.stations(); check("without a key: the map, and it says whose key is lacking", g["lacking"] == "Tankerkoenig" and g["key"] == "de" and not g["priced"] and DE not in f.hosts(), g)
    d = os.path.join(u.root, "UH0"); os.mkdir(d); open(os.path.join(d, "fuel-keys.txt"), "w").write("# mine\r\nDE = 00000000-0000-0000-0000-000000000002\r\n")
    g = u.stations(lambda g: g["priced"], 15); check("a key from a stick is taken and used", marked(g, "cheapest")["name"] == "Jet" and marked(g, "nearest")["name"] == "Aral", g["items"])
    check("closed ones get no mark, E10 is never premium", all(i["name"] != "NoE5" for i in g["items"]) and any(i["name"] == "Shut" and i["open"] == 2 for i in g["items"]), g["items"])
    u.post("set", key="grade", value="98"); g = u.stations(); check("98 where it is not told: 95, and said so", g["no98"] and g["items"][0]["grade"] == 95, g)
    check("the key is not in the log", "0000-0000" not in u.log(), u.log()); u.end()


@test
def queensland():
    sites = [(11, "BP City", -27.470, 153.03), (12, "Shell West", -27.48, 153.00), (13, "Out", -27.46, 153.02)]
    f, u = start({QLD: qld(sites, [(11, 2, 1500), (11, 5, 1999), (11, 8, 2099), (12, 8, 1899), (13, 5, 9999), (12, 12, 1400)]), OSM: osm(BRISBANE)}, "brisbane")
    u.stations(); d = os.path.join(u.root, "UH0"); os.mkdir(d); open(os.path.join(d, "fuel-keys.txt"), "w").write("qld=abcdef01-2345\n")
    g = u.stations(lambda g: g["priced"], 15); check("regular and E10 are never taken, sold out is none", [(i["name"], i["price"], i["grade"]) for i in g["items"]] == [("Shell West", 1899, 98), ("BP City", 1999, 95)], g["items"])
    h = [x[2].get("Authorization") for x in f.asked if QLD in x[0]]; check("the token goes in the header", h and set(h) == {"FPDAPI SubscriberToken=abcdef01-2345"}, h)
    check("and only to that server", all("Authorization" not in x[2] for x in f.asked if QLD not in x[0]))
    f.status[QLD] = 401; u.post("refresh"); s = u.until(lambda s: s["error"]); check("a refused key is told, and the old prices stay", "key" in s["error"] and u.get("stations")["priced"], s); u.end()


@test
def keys():
    sites = [(11, "BP City", -27.470, 153.03)]; K = "0a1b2c3d-1111-2222-3333-444455556666"
    f, u = start({QLD: qld(sites, [(11, 5, 1999)]), OSM: osm(BRISBANE)}, "brisbane"); u.stations()
    s = u.get("state"); check("whose key is needed here, and that there is none", s["key_here"] == "qld" and [k["have"] for k in s["keys"]] == [False] * 3, s["keys"])
    check("nonsense is refused", not any(u.post("key", name=n, value=v)["ok"] for n, v in (("xx", K), ("qld", "short"), ("qld", "abc def 12345"), ("qld", "a&b=c12345"))))
    f.status[QLD] = 401; u.post("key", name="qld", value=K); s = u.until(lambda s: s["key_try"]["result"] == "refused"); check("a wrong key: said so", s["key_try"] == {"key": "qld", "result": "refused"}, s["key_try"])
    del f.status[QLD]; u.post("key", name="qld", value=K + "7"); s = u.until(lambda s: s["key_try"]["result"] == "ok"); g = u.stations(lambda g: g["priced"]); check("a right one typed: prices at once", s["key_try"]["result"] == "ok" and g["priced"], (s, g))
    u.post("key", name="sa", value=K); check("one for elsewhere is kept for then", u.get("state")["key_try"] == {"key": "sa", "result": "saved"})
    u.post("key", name="qld", value=""); g = u.stations(lambda g: g["lacking"] and not g["priced"]); check("and it can be taken away", g["lacking"] and not u.get("state")["keys"][0]["have"], g["lacking"])
    d = os.path.join(u.root, "UH0"); os.mkdir(d); open(os.path.join(d, "readme.txt"), "w").write("ffffffff-1111-2222-3333-444455556666")
    open(os.path.join(d, "My Fuel KEY.txt.txt"), "wb").write(("Dear customer,\r\nYour token: %s.\r\nSee https://x.example/a?b=1\r\n" % K).encode("utf-16"))
    g = u.stations(lambda g: g["priced"], 15); h = [x[2].get("Authorization") for x in f.asked if QLD in x[0]]; check("a whole email on a stick will do, also from Notepad", g["priced"] and h[-1].endswith("=" + K), h[-1:])
    check("no key is in the log", "0a1b2c3d" not in u.log() and "ffffffff" not in u.log(), u.log()); u.end()


@test
def update():
    import shutil, subprocess, harness
    f, u = start({WA: wa(WA95, WA98)}, "perth"); u.stations(); old = harness.SVC; new = os.path.join(u.root, "newer.exe")
    b = open(old, "rb").read(); v = u.get("state")["version"].encode(); w = v[:-1] + b"X"; open(new, "wb").write(b.replace(v, w)); shutil.copymode(old, new)
    a = [new, "--root", u.root, "--port", str(u.port), "--server", f.url]; first = u.proc
    same = subprocess.Popen([old] + a[1:]); check("a second one of the same version leaves the first alone", same.wait(10) == 1 and first.poll() is None)
    u.proc = subprocess.Popen(a)
    for _ in range(100):
        time.sleep(0.1)
        try:
            if u.get("state")["version"].encode() == w: break
        except OSError: pass
    check("another version takes over from the one that runs", u.get("state")["version"].encode() == w and first.wait(5) is not None and u.stations()["priced"], u.log()[-300:]); u.end()


@test
def vienna():
    f, u = start({AT: austria([("Nah", 48.209, 16.373, None, True), ("Billig", 48.22, 16.38, 1.623, True), ("Zu", 48.2085, 16.3725, 1.5, False)])}, "vienna, austria")
    g = u.stations(); check("nearest without a price, cheapest with one", marked(g, "nearest")["name"] == "Nah" and marked(g, "nearest")["price"] == 0 and marked(g, "cheapest")["name"] == "Billig" and marked(g, "base")["name"] == "Billig" and "saves" not in marked(g, "nearest"), g["items"]); u.end()


@test
def italy_():
    B, G = "Benzina", "Gasolio"
    rows = [(1, "Esso", "Rossi", 45.4650, 9.1900, [(B, 2.049, False), (B, 1.839, True), (G, 2.3, False), (G, 2.099, True), ("Supreme Diesel", 2.299, True), ("GPL", 0.7, False)], 3600),
            (2, "PompeBianche", "Bianchi", 45.4700, 9.2000, [(B, 1.779, False), ("HVO", 1.5, True), ("Metano", 1.4, False)], 3600),
            (3, "Agip Eni", "Verdi", 45.4750, 9.2100, [("Blue Super", 1.999, True), ("Blue Diesel", 2.05, True), ("HVOlution", 1.6, True), ("Diesel HVO", 1.6, True)], 3600),
            (4, "Q8", "Vecchio", 45.4660, 9.1950, [(B, 1.5, True), (G, 1.6, True)], 30 * 86400),
            (6, "Tamoil", "Sbaglio", 45.4800, 9.2200, [(B, 1.0, True)], 3600),
            (5, "IP", "Lontano", 45.4642, 9.4100, [(B, 1.700, True)], 3600)]
    f, u = start({IT: italy(rows)}, "milan, italy"); g = u.stations(); by = {i["name"]: i for i in g["items"]}
    check("Italy has prices, in euro", g["priced"] and g["currency"] == "EUR" and IT in f.hosts() and OSM not in f.hosts(), g)
    check("the lower of self-service and served, and which it is", by["Esso"]["price"] == 1839 and by["Esso"]["addr"] == "Self-service, Rossi" and by["Bianchi"]["price"] == 1779 and by["Bianchi"]["addr"] == "Served", g["items"])
    check("cheapest and nearest, not the one with an old price", marked(g, "cheapest")["name"] == "Bianchi" and marked(g, "nearest")["name"] == "Esso", g["items"])
    check("a price that cannot be is not shown", by["Tamoil"]["price"] == 0 and not by["Tamoil"]["cheapest"], by["Tamoil"])
    sent = f.asked[-1][1]; check("the position is rounded, one question for 10 km", len(f.asked) == 1 and all(round(v, 2) == v for v in sent["points"][0].values()), f.asked)
    u.post("set", key="grade", value="98"); g = u.stations(lambda g: [i["name"] for i in g["items"]] == ["Agip Eni"]); check("98 only", [(i["name"], i["price"], i["grade"]) for i in g["items"]] == [("Agip Eni", 1999, 98)] and not g["no98"], g["items"])
    u.post("set", key="grade", value="diesel"); g = u.stations(lambda g: g["loaded"] and g["diesel"])
    check("diesel: ordinary or premium, never HVO, gas or petrol", sorted((i["name"], i["price"], i["grade"]) for i in g["items"]) == [("Agip Eni", 2050, 2), ("Esso", 2099, 1), ("Q8", 1600, 1)], g["items"])
    u.post("set", key="grade", value="95"); u.stations(lambda g: g["loaded"] and not g["diesel"]); n = len(f.asked); u.post("set", key="radius", value="25")
    g = u.stations(lambda g: marked(g, "cheapest")["name"] == "IP"); check("25 km: seven questions, and one 17 km away is found", marked(g, "cheapest")["name"] == "IP" and len(f.asked) == n + 7, (len(f.asked) - n, g["items"]))
    u.kill(); f.status[IT] = 500; u.start(); g = u.stations(); check("the list outlives a restart", g["priced"] and marked(g, "cheapest")["name"] == "IP", g); u.end()


@test
def brand():
    B = "Benzina"
    rows = [(1, "Esso", "Rossi", 45.4650, 9.1900, [(B, 1.7, True)], 3600), (2, "AgipEni", "Verdi", 45.4750, 9.2100, [(B, 1.85, True)], 3600), (3, "Agip Eni", "Neri", 45.4900, 9.2100, [(B, 1.8, True)], 3600),
            (4, "PompeBianche", "ENI", 45.4660, 9.1950, [(B, 1.75, True)], 3600), (5, "PetrolGamma", "Blu", 45.4670, 9.1950, [(B, 1.76, True)], 3600)]
    f, u = start({IT: italy(rows), OSM: osm(BRISBANE), WA: wa(WA95, WA98)}, "milan, italy"); g = u.stations(); s = u.get("state")
    check("as it comes: all brands, and Agip Eni is the favourite", len(g["items"]) == 5 and not g["one_brand"] and (s["brand"], s["brand_only"], s["brands_here"]) == ("Agip Eni", False, True), s)
    check("names with spaces", {"Agip Eni", "Petrol Gamma"} <= {i["name"] for i in g["items"]}, g["items"])
    n = len(f.asked); u.post("brandonly", on=1); g = u.stations(lambda g: g["one_brand"]); names = [i["addr"][14:] for i in g["items"]]
    check("only the favourite, however it is written, and none that is only called so", names == ["Neri", "Verdi"], g["items"])
    check("cheapest, nearest and savings are among those", marked(g, "cheapest")["price"] == 1800 and marked(g, "nearest")["price"] == 1850 == marked(g, "base")["price"], g["items"])
    check("that asks for nothing new", len(f.asked) == n)
    b = u.get("brands")["brands"]; check("brands to choose from: the large ones, then those around", b[0] == {"name": "Agip Eni", "n": 2} and {"name": "Tamoil", "n": 0} in b and b[-1] == {"name": "Petrol Gamma", "n": 1} and all(x["name"] != "ENI" for x in b), b)
    u.post("brand", name="Tamoil"); g = u.stations(lambda g: g["one_brand"] and not g["items"]); check("a brand that is not around: nothing", g["one_brand"] and not g["items"], g["items"])
    check("nonsense is refused", not any(u.post("brand", name=v)["ok"] for v in ("", " - ", "x" * 60, "a\nb")) and u.get("state")["brand"] == "Tamoil")
    u.post("brand", name="Petrol Gamma"); u.kill(); u.start(); s = u.get("state"); g = u.stations(); check("both are kept", (s["brand"], s["brand_only"]) == ("Petrol Gamma", True) and [i["name"] for i in g["items"]] == ["Petrol Gamma"], (s, g["items"]))
    u.place("perth, australia"); g = u.stations(lambda g: g["currency"] == "AUD"); check("elsewhere it does nothing", len(g["items"]) == 3 and not g["one_brand"] and not u.get("state")["brands_here"], g["items"])
    many = [(i, "Esso", "N%d" % i, 45.46 + 0.08 * (i / 900), 9.19, [(B, 1.6, True)], 3600) for i in range(1, 901)] + [(1000 + i, "AgipEni", "E%d" % i, 45.545, 9.19 + i / 1000, [(B, 1.9, True)], 3600) for i in range(20)]
    f.answer[IT] = italy(many); u.post("brand", name="Agip Eni"); u.place("milan, italy"); g = u.stations(lambda g: g["one_brand"] and len(g["items"]) > 2); check("a full list keeps every one of the favourite, though dear and far", len(g["items"]) == 20, len(g["items"])); u.end()


@test
def rome():
    many = [(i, "Esso", "N%d" % i, 41.90 + 0.08 * (i / 900), 12.49, [("Benzina", 1.9 + (i % 50) / 1000, True)], 3600) for i in range(1, 901)]
    many[870] = (871, "Q8", "Best", *many[870][3:5], [("Benzina", 1.7, True)], 3600)
    many[890] = (891, "Q8", "Old", *many[890][3:5], [("Benzina", 1.5, True)], 40 * 86400)
    f, u = start({IT: italy(many)}, "vatican city"); g = u.stations()
    check("in the Vatican too, and the cheapest is kept when there are more than fit", g["priced"] and marked(g, "cheapest")["addr"] == "Self-service, Best" and marked(g, "cheapest")["price"] == 1700, marked(g, "cheapest"))
    check("and the nearest", marked(g, "nearest")["name"] == "Esso" and marked(g, "nearest")["m"] == min(i["m"] for i in g["items"]), marked(g, "nearest"))
    f.answer[IT] = {"success": False}; u.post("refresh"); s = u.until(lambda s: s["error"]); check("no success: the old list stays", "could not answer" in s["error"] and u.get("stations")["priced"], s); u.end()


@test
def world():
    f, u = start({OSM: osm(BRISBANE)}, "brisbane")
    g = u.stations(); names = [i["name"] for i in g["items"]]
    check("no prices: nothing is called the cheapest", not g["priced"] and not any(i["cheapest"] for i in g["items"]), g)
    check("private ones and those without premium are left out", names == ["Mystery Fuel", "Good Fuel"], names)
    check("the nearest, and the nearest with premium", marked(g, "nearest")["name"] == "Mystery Fuel" and marked(g, "sure")["name"] == "Good Fuel" and not marked(g, "nearest")["premium"], g["items"])
    f.answer[OSM] = osm([(1, 41.88, -87.63, {"amenity": "fuel", "name": "US", "fuel:octane_91": "yes"})]); u.place("chicago"); g = u.stations(lambda g: g["loaded"] and g["aki"])
    check("in North America 91 is premium", marked(g, "sure")["name"] == "US", g)
    f.answer[OSM] = osm([(5, 41.881, -87.63, {"amenity": "charging_station", "operator": "Volt", "socket:type2_combo": "2", "socket:type2_combo:output": "130 kW"})]); u.post("set", key="mode", value="charge")
    g = u.stations(lambda g: g["loaded"] and g["items"] and g["items"][0]["name"] == "Volt"); check("chargers with their plugs", marked(g, "nearest")["info"] == "CCS 130 kW" and "charging_station" in f.asked[-1][1]["data"], g["items"]); u.end()


@test
def diesel():
    f, u = start({WA: wa(WA95, WA98, WADIESEL, WABRAND), OSM: osm(BRISBANE)}, "perth, australia"); u.stations()
    def rows(g): return [(i["name"], i["price"], i["grade"]) for i in g["items"]]
    ready = lambda g: g["loaded"] and g["diesel"]
    check("petrol does not ask for diesel", all(x[1].get("Product") in ("2", "6") for x in f.asked), f.asked)
    u.post("set", key="grade", value="diesel"); g = u.stations(ready); check("diesel and premium diesel, the lower of the two, and no petrol", rows(g) == [("Cheap Far", 1985, 1), ("Only Brand", 2099, 2), ("Near Dear", 2199, 1)], g["items"])
    check("cheapest and nearest diesel", marked(g, "cheapest")["name"] == "Cheap Far" and marked(g, "nearest")["name"] == "Near Dear" and not g["no98"], g["items"])
    u.kill(); f.status[WA] = 500; u.start(); g = u.stations(ready); check("the diesel list outlives a restart as diesel", rows(g)[0] == ("Cheap Far", 1985, 1), g)
    u.post("set", key="grade", value="95"); g = u.stations(lambda g: g["loaded"] and not g["diesel"]); check("back to petrol while the source is down: never a diesel price, the map instead", not g["priced"] and all(not i["price"] for i in g["items"]), g)
    f.status[WA] = 200; u.post("refresh"); g = u.stations(lambda g: g["priced"]); check("then petrol prices again", marked(g, "cheapest")["price"] == 1795, g["items"])
    f.answer[FR] = france_diesel([(1, 48.851, 2.35, 1.95, 60), (2, 48.86, 2.36, 1.80, 60)]); u.post("set", key="grade", value="diesel"); u.place("paris, france")
    g = u.stations(lambda g: g["priced"] and g["currency"] == "EUR"); check("France", rows(g) == [("2 Rue X", 1800, 1), ("1 Rue X", 1950, 1)] and marked(g, "nearest")["name"] == "1 Rue X", g["items"])
    f.answer[AT] = austria([("Nah", 48.209, 16.373, 1.9, True), ("Billig", 48.22, 16.38, 1.8, True)], "DIE"); u.place("vienna, austria")
    g = u.stations(lambda g: g["priced"] and g["items"] and g["items"][0]["name"] == "Billig"); check("Austria", rows(g) == [("Billig", 1800, 1), ("Nah", 1900, 1)], g["items"])
    u.place("brisbane"); g = u.stations(lambda g: g["loaded"] and not g["priced"] and g["lacking"]); check("on the map: the nearest that says it sells diesel", marked(g, "sure")["name"] == "Good Fuel" and not marked(g, "sure")["info"], g["items"])
    f.answer[QLD] = qld([(11, "BP City", -27.470, 153.03), (12, "Shell West", -27.48, 153.00), (13, "Out", -27.46, 153.02)], [(11, 5, 1500), (11, 3, 2099), (11, 14, 2199), (12, 14, 1999), (13, 3, 9999)])
    u.post("key", name="qld", value="abcdef01-2345"); g = u.stations(lambda g: g["priced"]); check("Queensland", rows(g) == [("Shell West", 1999, 2), ("BP City", 2099, 1)], g["items"])
    f.answer[DE] = germany([("Aral", 52.53, 13.42, 1.72, 1.1, True)], 1.61); u.post("key", name="de", value="abcdef01-2345"); u.place("berlin"); g = u.stations(lambda g: g["priced"] and g["currency"] == "EUR"); check("Germany", rows(g) == [("Aral", 1610, 1)], g["items"])
    f.answer[OSM] = osm([(1, 41.88, -87.63, {"amenity": "fuel", "name": "None", "fuel:diesel": "no"}), (2, 41.882, -87.63, {"amenity": "fuel", "name": "Trucks", "fuel:HGV_diesel": "yes"}), (3, 41.89, -87.63, {"amenity": "fuel", "name": "Cars", "fuel:diesel": "yes"})])
    u.place("chicago"); g = u.stations(lambda g: g["loaded"] and g["aki"]); check("one without diesel is left out, one for lorries is not confirmed", [(i["name"], i["premium"]) for i in g["items"]] == [("Trucks", False), ("Cars", True)], g["items"]); u.end()


@test
def trouble():
    f, u = start({WA: wa(WA95, WA98), OSM: osm([(1, -31.95, 115.86, {"amenity": "fuel", "name": "Map"})])}, None); f.status[WA] = 503
    u.place("perth, australia"); g = u.stations(); s = u.get("state"); check("prices fail: the map instead, and the reason", not g["priced"] and marked(g, "nearest")["name"] == "Map" and "503" in s["error"], (g, s))
    f.status[WA] = 200; u.post("refresh"); g = u.stations(lambda g: g["priced"]); check("and prices once they are back", g["priced"] and u.get("state")["error"] == "", g)
    f.answer[WA] = "<rss><item>"; u.post("refresh"); s = u.until(lambda s: s["error"]); check("half an answer is not taken", "complete" in s["error"] and marked(u.get("stations"), "cheapest")["name"] == "Cheap Far", s); u.end()


@test
def driving():
    f, u = start({WA: wa(WA95, WA98)}, None, link=True)
    s = u.until(lambda s: u.linked()["gps_want"]); check("it waits for the car's position", s["car"] and not s["known"] and s["gps"] == "waiting" and not f.asked, s)
    u.gps(-31.9525, 115.8605); g = u.stations(); m = marked(g, "nearest")["m"]; check("distance in metres", 130 < m < 155, m)
    check("the place has a name", "Perth" in u.get("state")["name"], u.get("state"))
    n = len(f.asked); u.gps(-31.9905, 115.8905); g = u.stations(lambda g: marked(g, "nearest")["name"] == "Cheap Far"); check("driving on changes the nearest", marked(g, "nearest")["name"] == "Cheap Far" and marked(g, "nearest")["m"] < 100, g["items"])
    u.until(lambda s: len(f.asked) > n); check("and after 5 km they are asked for anew", len(f.asked) > n)
    check("the position is not in the log", "31.9" not in u.log() and "115.8" not in u.log(), u.log())
    u.units(1, 1, 1); s = u.until(lambda s: s["miles"]); check("miles as in the car", s["miles"], s); u.end()


want = sys.argv[1:]
for name, f in TESTS.items():
    if not want or any(w in name for w in want): f()
finish()
