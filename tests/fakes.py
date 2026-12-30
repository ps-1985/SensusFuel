"""fakes.py - answers in the form the real sources give them (France, Austria, Germany, FuelWatch and OpenStreetMap as they came on
2026-12-26; Queensland as its users describe it, as it cannot be asked without a key)"""
import math
import time

OSM, FR, AT, DE = "overpass-api.de", "data.economie.gouv.fr", "api.e-control.at", "creativecommons.tankerkoenig.de"
IT = "carburanti.mise.gov.it"
WA, QLD = "www.fuelwatch.wa.gov.au", "fppdirectapi-prod.fuelpricesqld.com.au"


def iso(age): return time.strftime("%Y-%m-%dT%H:%M:%S+00:00", time.gmtime(time.time() - age))


def osm(rows):
    """rows: (id, lat, lon, tags)"""
    return {"elements": [{"type": "node", "id": i, "lat": a, "lon": o, "tags": t} for i, a, o, t in rows]}


def france(rows):
    """rows: (id, lat, lon, sp95, sp98, age95, age98); sorted and cut as the server does"""
    def answer(path, q):
        by = q["order_by"]
        r = [x for x in rows if by.startswith("distance") or x[3 if by == "sp95_prix" else 4]]
        r.sort(key=lambda x: (abs(x[1] - 48.85) + abs(x[2] - 2.35)) if by.startswith("distance") else x[3 if by == "sp95_prix" else 4])
        return {"total_count": len(r), "results": [{"id": i, "adresse": "%d Rue X" % i, "ville": "Paris", "geom": {"lon": o, "lat": a}, "sp95_prix": p, "sp95_maj": iso(w) if p else None, "sp98_prix": s, "sp98_maj": iso(z) if s else None} for i, a, o, p, s, w, z in r[:100]]}
    return answer


def france_diesel(rows):
    """rows: (id, lat, lon, price, age); asked for petrol it has nothing"""
    def answer(path, q):
        r = rows if "gazole_prix" in q["where"] and "gazole_prix" in q["select"] else []
        r = sorted(r, key=lambda x: x[3] if q["order_by"] == "gazole_prix" else abs(x[1] - 48.85) + abs(x[2] - 2.35))
        return {"total_count": len(r), "results": [{"id": i, "adresse": "%d Rue X" % i, "ville": "Paris", "geom": {"lon": o, "lat": a}, "gazole_prix": p, "gazole_maj": iso(w)} for i, a, o, p, w in r[:100]]}
    return answer


def wa(p95, p98, diesel=(), brand=()):
    """rows: (name, lat, lon, cents)"""
    def answer(path, q):
        rows = {"2": p95, "6": p98, "4": diesel, "11": brand}[q["Product"]]
        return "\ufeff<rss><channel>" + "".join("<item><title>%s: %s</title><price>%s</price><trading-name>%s</trading-name><location>PERTH</location><address>1 St Georges &amp; Hay</address><latitude>%.8f</latitude><longitude>%.8f</longitude></item>" % (c, n, c, n, a, o) for n, a, o, c in rows) + "</channel></rss>"
    return answer


def qld(sites, prices):
    """sites: (id, name, lat, lon); prices: (site, fuel, tenths of a cent)"""
    def answer(path, q):
        if "GetFullSiteDetails" in path: return {"S": [{"S": i, "A": "1 Road", "N": n, "B": 1, "P": "4000", "Lat": a, "Lng": o} for i, n, a, o in sites]}
        return {"SitePrices": [{"SiteId": s, "FuelId": f, "CollectionMethod": "T", "TransactionDateUtc": iso(3600)[:19], "Price": p} for s, f, p in prices]}
    return answer


def germany(rows, diesel=1.5):
    return {"ok": True, "status": "ok", "stations": [{"id": "x%d" % i, "name": n, "brand": n, "street": "Weg", "houseNumber": "1", "place": "Berlin", "lat": a, "lng": o, "dist": 1, "diesel": diesel, "e5": e5, "e10": e10, "isOpen": up} for i, (n, a, o, e5, e10, up) in enumerate(rows)]}


def italy(rows):
    """rows: (id, brand, name, lat, lon, [(fuel, price, self)], age); as the real one came on 2026-12-30: only a POST, and nothing farther than 10 km"""
    def answer(path, q):
        if "points" not in q or len(q["points"]) != 1: return {"success": False}
        p, r = q["points"][0], min(q["radius"], 10)
        near = [x for x in rows if (((x[3] - p["lat"]) * 111.2) ** 2 + ((x[4] - p["lng"]) * 111.2 * math.cos(math.radians(p["lat"]))) ** 2) ** 0.5 <= r]
        return {"success": True, "center": p, "results": [{"id": i, "name": n, "fuels": [{"id": 1, "price": v, "name": k, "fuelId": 1, "isSelf": s} for k, v, s in fuels], "location": {"lat": a, "lng": o}, "insertDate": iso(age), "address": None, "brand": b, "distance": "1.0"} for i, b, n, a, o, fuels, age in near]}
    return answer


def austria(rows, fuel="SUP"):
    return lambda path, q: [] if q["fuelType"] != fuel else [{"id": i + 1, "name": n, "location": {"address": "Gasse 1", "city": "Wien", "latitude": a, "longitude": o}, "open": up, "prices": [{"fuelType": fuel, "amount": p, "label": "x"}] if p else []} for i, (n, a, o, p, up) in enumerate(rows)]


WA95 = [("Near Dear", -31.9525, 115.8620, 199.9), ("Cheap Far", -31.9900, 115.8900, 179.5), ("Too Far", -32.3000, 115.9000, 150.1)]
WA98 = [("Near Dear", -31.9525, 115.8620, 209.9), ("Only 98", -31.9600, 115.8700, 189.9)]
BRISBANE = [(1, -27.4680, 153.0300, {"amenity": "fuel", "name": "Mystery Fuel"}), (2, -27.4800, 153.0400, {"amenity": "fuel", "name": "Good Fuel", "fuel:octane_95": "yes", "fuel:octane_98": "yes", "fuel:diesel": "yes"}),
            (3, -27.4681, 153.0281, {"amenity": "fuel", "name": "No Premium", "fuel:octane_91": "yes", "fuel:octane_95": "no"}), (4, -27.4680, 153.0282, {"amenity": "fuel", "name": "Depot", "access": "private"})]
WADIESEL = [("Near Dear", -31.9525, 115.8620, 219.9), ("Cheap Far", -31.9900, 115.8900, 198.5)]
WABRAND = [("Near Dear", -31.9525, 115.8620, 229.9), ("Only Brand", -31.9600, 115.8700, 209.9)]
