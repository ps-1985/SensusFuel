#!/usr/bin/env python3
"""The real screens in front of the real service; pictures in build/look. Needs PySide6.  python tests/test_screens.py"""
import os


from fakes import *
from harness import HERE, Sources, Unit, check, finish
from screenkit import Screen, lacking

out = os.path.join(HERE, "build", "look"); os.makedirs(out, exist_ok=True)
check("nothing the unit's Qt 5.1 lacks", not lacking(), lacking())
f = Sources(); f.answer = {WA: wa(WA95, WA98, WADIESEL, WABRAND), OSM: osm(BRISBANE), AT: austria([("Eins", 48.209, 16.373, 1.623, True), ("Zwei", 48.22, 16.38, 1.7, True)])}
u = Unit(f, link=True); s = Screen(u, True, out)
def sane(name): s.wait(0.2); s.picture(name); check(name + ": nothing outside the screen", not s.narrow(), s.narrow())
def pick(name): i = s.find(name); return [t.property("text") for t in s.items(i) if t.property("text")] if i else []
s.until(lambda: s.find("allow")); sane("ask-half"); s.place(False); sane("ask-full")
s.tap("allow"); check("it waits for the position", s.until(lambda: s.says("Waiting for the car")))
s.tap("find"); s.type("perth"); s.wait(0.5); sane("search"); s.tap("found:0")
check("both cards", s.until(lambda: s.find("cheapest") and s.find("nearest")), s.texts())
c, n = pick("cheapest"), pick("nearest")
check("CHEAPEST is labelled and right", "CHEAPEST" in c and "Cheap Far" in c and "179.5" in c, c); check("NEAREST is labelled and right", "NEAREST" in n and "Near Dear" in n and "199.9" in n, n)
sane("perth-full")
v = pick("verdict"); check("it says that the drive is worth it, and how much", any("worth the drive: saves $6.3" in x for x in v), v)
s.tap("cheapest"); check("a tap asks before it navigates", s.until(lambda: s.find("go:yes")) and s.says("own navigation") and not u.linked()["nav_seq"], s.texts()); sane("navigate")
s.tap("go:no"); s.wait(0.3); check("Cancel sends nothing", not s.find("go:yes") and not u.linked()["nav_seq"])
s.tap("cheapest"); s.wait(0.3); s.tap("go:yes"); s.until(lambda: u.linked()["nav_seq"]); l = u.linked(); check("Navigate sends the cheapest", (l["nav_lat"], l["nav_lon"]) == (round(-31.99 * 3600000), round(115.89 * 3600000)), l)
u.took(1); check("and says that the car took it", s.until(lambda: s.says("Sent to the car")), s.texts())
s.tap("row:1"); s.wait(0.3); s.tap("go:yes"); s.until(lambda: u.linked()["nav_seq"] > l["nav_seq"]); u.took(0); check("or that it did not", s.until(lambda: s.says("did not take it")), s.texts())
s.tap("settings"); s.wait(0.4); check("no average from the car: said so", s.says("does not say") and s.says("8 L/100 km")); u.uses(84); check("the car's own average is shown", s.until(lambda: s.says("From the trip computer") and s.says("8.4 L/100 km")), s.texts()); sane("settings")
for _ in range(6): s.tap("fill:-"); s.wait(0.5)
s.tap("use:+"); s.wait(0.8); st = u.get("state")["settings"]; check("fill and use can be set", (st["fill"], st["use"]) == ("10", "8.5"), st); s.tap("back")
check("a small fill: another one is better value", s.until(lambda: any("another one $" in x for x in pick("verdict")) and any("Only 98" in x for x in pick("verdict"))), pick("verdict")); sane("perth-small")
s.tap("verdict"); check("a tap on it goes there", s.until(lambda: s.find("go:yes")) and s.core.property("chosen") is not None and s.says("Only 98"), s.texts()); s.tap("go:no")
u.post("set", key="fill", value="40"); u.post("set", key="use", value="8");  s.until(lambda: any("worth the drive" in x for x in pick("verdict")))
s.place(True); s.wait(0.4); sane("perth-half"); s.place(False)
s.tap("bar:98 only"); check("98 only", s.until(lambda: "Only 98" in pick("cheapest")), pick("cheapest")); s.tap("bar:Premium 95+")
s.tap("bar:Diesel"); check("diesel", s.until(lambda: "198.5" in pick("cheapest") and "219.9" in pick("nearest")) and s.says("Premium diesel") and not s.says("octane"), s.texts()); sane("diesel-full")
f.status[WA] = f.status[OSM] = 500; s.tap("bar:Premium 95+"); check("nothing of that kind to be had: the choice stays on the screen", s.until(lambda: s.says("No stations yet") and s.find("bar:Diesel")), s.texts()); sane("no-stations-full")
f.status.clear(); s.tap("again"); s.until(lambda: "179.5" in pick("cheapest"))
s.tap("bar:Distance"); s.wait(1.5); check("sorting by distance", u.get("state")["settings"]["sort"] == "near")
s.tap("settings"); s.wait(0.4); sane("settings"); s.tap("back")
u.place("vienna, austria"); check("one card when it is the same station", s.until(lambda: "CHEAPEST AND NEAREST" in pick("cheapest")) and not s.find("nearest"), s.texts()); sane("vienna-full")
f.answer[IT] = italy([(1, "Esso", "Rossi", 45.4650, 9.1900, [("Benzina", 1.7, True)], 3600), (2, "AgipEni", "Verdi", 45.4750, 9.2100, [("Benzina", 1.85, True)], 3600), (3, "AgipEni", "Neri", 45.4900, 9.2100, [("Benzina", 1.8, True)], 3600)])
check("no box for the brand where brands are not known", not s.find("brandonly"))
u.place("milan, italy"); check("Italy, all brands", s.until(lambda: "Esso" in pick("cheapest") and s.says("Only Agip Eni")), s.texts()); sane("milan-full")
s.tap("brandonly"); check("ticked: only the favourite", s.until(lambda: "1.800" in pick("cheapest") and "1.850" in pick("nearest") and not s.says("Esso")) and s.says("only Agip Eni"), s.texts()); sane("milan-eni"); s.place(True); s.wait(0.4); sane("milan-eni-half"); s.place(False)
s.tap("settings"); s.wait(0.4); check("the favourite is in the settings", s.says("Favourite brand: Agip Eni")); sane("settings-brand"); s.tap("brand"); check("the brands", s.until(lambda: s.find("brand:Tamoil"))); sane("brands")
s.tap("brand:Tamoil"); check("another favourite", s.until(lambda: s.says("Favourite brand: Tamoil")), s.texts()); s.tap("back"); check("none of it around: said so", s.until(lambda: s.says("No Tamoil found")), s.texts()); sane("milan-none")
s.tap("brandonly"); check("unticked: all again", s.until(lambda: "Esso" in pick("cheapest")), s.texts())
u.place("brisbane"); check("no prices: said so, and no card says CHEAPEST", s.until(lambda: s.says("free key")) and not s.find("cheapest") and "Mystery Fuel" in pick("nearest") and "Good Fuel" in pick("confirmed"), s.texts()); sane("brisbane-full")
s.tap("bar:Diesel"); check("the nearest with diesel", s.until(lambda: "NEAREST WITH DIESEL" in pick("confirmed")) and s.says("Diesel not confirmed"), s.texts()); sane("brisbane-diesel"); s.tap("bar:Premium 95+"); s.until(lambda: "Good Fuel" in pick("confirmed"))
s.tap("settings"); s.wait(0.4); check("the keys are in the settings", s.says("Free keys for prices") and s.says("Queensland")); s.tap("key:Queensland"); s.wait(0.5); check("how to get a key", s.says("fuelpricesqld.com.au") and s.says("USB stick"), s.texts()); sane("key-full")
f.answer[QLD] = qld([(11, "BP City", -27.470, 153.03)], [(11, 5, 1999)]); f.status[QLD] = 401; s.type("0a1b2c3d-1111-wrong"); check("what is typed is shown", s.says("0a1b2c3d-1111-wrong|"), s.texts()); s.tap("key:save"); check("a wrong key: said so", s.until(lambda: s.says("Not accepted")), s.texts()); sane("key-refused")
s.tap("back"); s.tap("back"); s.wait(0.5); check("also with the stations, and a tap leads to it", s.until(lambda: s.says("key was not accepted")), s.texts()); s.place(True); s.wait(0.4); sane("brisbane-half"); s.tap("key:open"); s.wait(0.5); check("on the half screen too", s.says("Fuel prices in Queensland"), s.texts()); sane("key-half")
del f.status[QLD]; s.type("0a1b2c3d-1111-2222"); s.tap("key:save"); check("a right one: said so", s.until(lambda: s.says("The key works")), s.texts()); sane("key-works"); s.tap("back"); check("and the prices are there", s.until(lambda: s.find("cheapest")), s.texts()); s.place(False); s.tap("settings"); s.wait(0.4); check("saved", s.says("Key saved")); s.tap("back"); s.place(True); s.wait(0.4); sane("brisbane-half")
check("the screen knows its version", s.core.property("version_") in open(os.path.join(HERE, "app.conf")).read() and s.core.property("old_") is False)
s.core.setProperty("version_", "9"); check("an old service after an update: said so", s.until(lambda: s.says("finish the update")) and not s.core.property("st") is None, s.texts())
check("no warnings from the QML", not s.warnings, s.warnings[:6])
finish()
