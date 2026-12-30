/* sources.c - who knows the prices where, and what their answers mean.
 *
 * Everything becomes the same list of stations. "95" is unleaded of 95 octane (RON) without E10: E5, SP95, Super; "98" is
 * 98 or more. Regular petrol is never read, so it cannot be shown by mistake. Where nobody publishes prices, OpenStreetMap
 * knows where the stations are, and of some of them whether they have premium.
 *
 * Diesel is asked for on its own, and a list has either petrol or diesel in it, never both: p95 is then ordinary diesel
 * and p98 premium diesel, where the source tells them apart. */
#include "app.h"
#include "platform/platform.h"

const source OSM = { "osm", "OpenStreetMap", "", 0, "overpass-api.de", "", "OpenStreetMap contributors (ODbL)", 0, 1, 0, 43200 };
static const source PRICED[] = {
  { "fr", "Prix des carburants", "FR", 0, "data.economie.gouv.fr", "EUR", "Prix des carburants en France, data.economie.gouv.fr (Licence Ouverte)", 0, 1, 0, 900 },
  { "it", "Osservaprezzi", "IT", 0, "carburanti.mise.gov.it", "EUR", "Osservaprezzi carburanti, MIMIT", 0, 1, 1, 1800 },
  { "at", "E-Control", "AT", 0, "api.e-control.at", "EUR", "Spritpreisrechner, E-Control", 0, 0, 0, 900 },
  { "de", "Tankerkoenig", "DE", 0, "creativecommons.tankerkoenig.de", "EUR", "Tankerkoenig.de, MTS-K (CC BY 4.0)", "de", 0, 0, 600 },
  { "wa", "FuelWatch", "AU", "Western Australia", "www.fuelwatch.wa.gov.au", "AUD", "FuelWatch, Government of Western Australia", 0, 1, 0, 7200 },
  { "qld", "Fuel Prices QLD", "AU", "Queensland", "fppdirectapi-prod.fuelpricesqld.com.au", "AUD", "Queensland fuel price reporting", "qld", 1, 0, 900 },
  { "sa", "SA Fuel Pricing", "AU", "South Australia", "fppdirectapi-prod.safuelpricinginformation.com.au", "AUD", "South Australian fuel pricing information", "sa", 1, 0, 900 },
};

const source *source_for(const char *cc, const char *region)
{
  u32 i;
  if (st_eq(cc, "VA") || st_eq(cc, "SM")) cc = "IT";      /* in the middle of Rome the nearest place is Vatican City */
  for (i = 0; i < sizeof PRICED / sizeof PRICED[0]; i++)
    if (st_eq(PRICED[i].cc, cc) && (!PRICED[i].region || st_eq(PRICED[i].region, region))) return &PRICED[i];
  return 0;
}

/* ---- small things --------------------------------------------------------------------- */

u32 iso_time(const char *s)
{
  static const u8 AT[6] = { 0, 5, 8, 11, 14, 17 };
  u32 v[6] = { 0 }, i, k, y, m, era, yoe, doy, t;
  int off = 0;
  for (i = 0; i < 6; i++) {
    const char *p = s + AT[i];
    for (k = 0; k < (i ? 2u : 4u); k++) { if (!st_isdigit(p[k])) return 0; v[i] = v[i] * 10 + (u32)(p[k] - '0'); }
    if (i < 5 && !p[k]) { if (i == 2) break; return 0; }      /* only a date is fine */
  }
  if (v[0] < 1971 || v[0] > 2100 || v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31) return 0;
  y = v[0] - (v[1] <= 2); m = v[1];
  era = y / 400; yoe = y - era * 400;
  doy = (153u * (m > 2 ? m - 3 : m + 9) + 2u) / 5u + v[2] - 1u;
  t = (era * 146097u + yoe * 365u + yoe / 4u - yoe / 100u + doy - 719468u) * 86400u + v[3] * 3600u + v[4] * 60u + v[5];
  if (st_len(s) >= 19) {
    for (s += 19; *s == '.' || st_isdigit(*s); s++) {}
    if ((*s == '+' || *s == '-') && st_isdigit(s[1]) && st_isdigit(s[2])) off = ((s[1] - '0') * 10 + s[2] - '0') * 3600 * (*s == '-' ? -1 : 1);
    if (off && s[3] == ':' && st_isdigit(s[4]) && st_isdigit(s[5])) off += ((s[4] - '0') * 10 + s[5] - '0') * 60 * (*s == '-' ? -1 : 1);
  }
  return (u32)((int)t - off);
}

static int micro(double d) { return (int)(d * 1000000 + (d < 0 ? -0.5 : 0.5)); }
static u32 milli(double d) { return d > 0.2 && d < 100 ? (u32)(d * 1000 + 0.5) : 0; }      /* 0 and 999.9 stand for "none" */

/* adds one, or puts it in the place of the farthest */
static station *put(stations *l, const station *s)
{
  u32 i, worst = 0;
  int d, most = -1;
  if (s->lat < -90000000 || s->lat > 90000000 || s->lon < -180000000 || s->lon > 180000000 || (!s->lat && !s->lon)) return 0;
  if (s->id) for (i = 0; i < l->n; i++) if (l->s[i].id == s->id) return &l->s[i];
  if (l->n < STATIONS_MAX) { l->s[l->n] = *s; return &l->s[l->n++]; }
  for (i = 0; i < l->n; i++) if ((d = geo_metres(l->lat, l->lon, l->s[i].lat, l->s[i].lon, 0, 0)) > most) { most = d; worst = i; }
  if (geo_metres(l->lat, l->lon, s->lat, s->lon, 0, 0) >= most) return 0;
  l->s[worst] = *s;
  return &l->s[worst];
}

static void coord(st_buf *b, int v) { sb_real(b, (double)(v < 0 ? (v - 5000) / 10000 : (v + 5000) / 10000) / 100.0, 2); }      /* about 1 km: nobody has to know more */

static void escaped(st_buf *b, const char *s)          /* for a URL */
{
  static const char HEX[] = "0123456789ABCDEF";
  for (; *s; s++) {
    u8 c = (u8)*s;
    char h[4] = { '%', HEX[c >> 4], HEX[c & 15], 0 };
    if ((c >= '0' && c <= '9') || (st_lower((char)c) >= 'a' && st_lower((char)c) <= 'z') || c == '-' || c == '.' || c == '_') sb_add(b, &c, 1); else sb_str(b, h);
  }
}

static js_node *list_of(js_node *n) { return n && n->type == JS_ARR ? n->child : 0; }

/* gets a JSON answer; the caller frees b and a */
static js_node *json(const char *host, st_buf *path, const char *header, st_buf *b, js_arena *a, char *err, u32 errcap)
{
  js_node *o = 0;
  int rc = path->failed ? -1 : fuel_get(host, path->p, header, b, err, errcap);
  sb_free(path);
  if (rc) return 0;
  if (!(o = js_parse(b->p, b->len, a))) { st_copy(err, errcap, "The answer was not complete."); sb_free(b); }
  return o;
}

/* ---- France: 100 stations for each question, so the nearest and the cheapest are asked for one by one ------------- */

static int france(const source *s, int diesel, u32 radius_km, stations *out, char *err, u32 errcap)
{
  const char *ORDER[3] = { 0, diesel ? "gazole_prix" : "sp95_prix", "sp98_prix" };
  u32 k;
  for (k = 0; k < (diesel ? 2u : 3u); k++) {
    st_buf p, q, b;
    js_arena a;
    js_node *o, *r;
    sb_init(&q); sb_init(&p);
    sb_str(&q, "within_distance(geom, geom'POINT("); coord(&q, out->lon); sb_str(&q, " "); coord(&q, out->lat);
    sb_fmt(&q, ")', %ukm) and ", k ? radius_km + 1 : 50);
    if (k) sb_fmt(&q, "%s is not null", ORDER[k]); else sb_str(&q, diesel ? "gazole_prix is not null" : "(sp95_prix is not null or sp98_prix is not null)");
    sb_add(&q, "", 1);
    sb_str(&p, "/api/explore/v2.1/catalog/datasets/prix-des-carburants-en-france-flux-instantane-v2/records?limit=100&select=id,adresse,ville,geom,"); sb_str(&p, diesel ? "gazole_prix,gazole_maj" : "sp95_prix,sp95_maj,sp98_prix,sp98_maj"); sb_str(&p, "&where=");
    if (!q.failed) escaped(&p, q.p);
    sb_free(&q); sb_init(&q);
    if (k) sb_str(&q, ORDER[k]);
    else { sb_str(&q, "distance(geom, geom'POINT("); coord(&q, out->lon); sb_str(&q, " "); coord(&q, out->lat); sb_str(&q, ")')"); }
    sb_add(&q, "", 1);
    sb_str(&p, "&order_by=");
    if (!q.failed) escaped(&p, q.p); else p.failed = 1;
    sb_free(&q);
    if (!(o = json(s->host, &p, 0, &b, &a, err, errcap))) return -1;
    for (r = list_of(js_get(o, "results")); r; r = r->next) {
      station t;
      js_node *g = js_get(r, "geom");
      memset(&t, 0, sizeof t);
      t.id = js_num(r, "id", 0);
      t.lat = micro(js_real(g, "lat", 999)); t.lon = micro(js_real(g, "lon", 999));
      t.p95 = milli(js_real(r, ORDER[1], 0)); t.w95 = iso_time(js_str(r, diesel ? "gazole_maj" : "sp95_maj", ""));
      if (!diesel) { t.p98 = milli(js_real(r, "sp98_prix", 0)); t.w98 = iso_time(js_str(r, "sp98_maj", "")); }
      t.premium = PREMIUM_YES;
      st_copy(t.name, sizeof t.name, js_str(r, "adresse", "")); st_copy(t.addr, sizeof t.addr, js_str(r, "ville", ""));      /* the feed has no names */
      put(out, &t);
    }
    js_free(&a); sb_free(&b);
  }
  return 0;
}

/* ---- Italy: the ministry's own search, which has to be asked with a POST and never looks farther than 10 km ----------- */

/* What the brands call their fuels. 2: better petrol (98 to 102), or premium diesel; 1: the ordinary one; 0: another fuel.
 * HVO is left out: not every diesel car may have it. */
static int italian(const char *name, int diesel)
{
  static const char *const DIESEL[] = { "blue diesel", "blu diesel", "supreme diesel", "hi-q diesel", "excellium diesel", "diesel shell v power", "v-power diesel", "dieselmax", "s-diesel", "gp diesel",
                                        "gasolio speciale", "gasolio premium", "gasolio oro", "gasolio plus", "gasolio ecoplus", "gasolio prestazionale", "gasolio energy" };
  static const char *const PETROL[] = { "benzina ", "blue super", "hiq perform", "v-power", "verde speciale", "f101", "f-101" };
  char low[48];
  u32 i;
  for (i = 0; name[i] && i + 1 < sizeof low; i++) low[i] = st_lower(name[i]);
  low[i] = 0;
  if (st_eq(low, diesel ? "gasolio" : "benzina")) return 1;
  if (st_find(low, "hvo") || (!diesel && st_find(low, "diesel"))) return 0;
  if (diesel) { for (i = 0; i < sizeof DIESEL / sizeof DIESEL[0]; i++) if (st_starts(low, DIESEL[i])) return 2; }
  else for (i = 0; i < sizeof PETROL / sizeof PETROL[0]; i++) if (st_starts(low, PETROL[i])) return 2;
  return 0;
}

int same_brand(const char *a, const char *b)
{
  for (;; a++, b++) {
    while (*a && !((u8)*a >= 0x80 || st_isdigit(*a) || (st_lower(*a) >= 'a' && st_lower(*a) <= 'z'))) a++;
    while (*b && !((u8)*b >= 0x80 || st_isdigit(*b) || (st_lower(*b) >= 'a' && st_lower(*b) <= 'z'))) b++;
    if (st_lower(*a) != st_lower(*b)) return 0;
    if (!*a) return 1;
  }
}

/* the search writes "AgipEni" and "PetrolGamma": a space before a capital that follows a small letter */
static void spaced(char *out, u32 cap, const char *s)
{
  u32 n = 0;
  for (; *s && n + 2 < cap; s++) {
    if (n && *s >= 'A' && *s <= 'Z' && s[-1] >= 'a' && s[-1] <= 'z') out[n++] = ' ';
    out[n++] = *s;
  }
  out[n] = 0;
}

static u32 lowest(const station *s) { return !s->p95 || (s->p98 && s->p98 < s->p95) ? s->p98 : s->p95; }

/* Rome has more than 600 within 10 km. When the list is full, the dearest one that is not near goes, not the farthest:
 * so neither the nearest nor the cheapest is lost, and none of the favourite brand goes at all. An old price counts as dear. "far" has the metres to each. */
static void put_cheap(stations *l, const station *s, int *far, u32 now)
{
  u32 i, worst = STATIONS_MAX, most = 0, v;
  int d = geo_metres(l->lat, l->lon, s->lat, s->lon, 0, 0);
  if (l->n < STATIONS_MAX) { i = l->n; if (put(l, s) && l->n > i) far[i] = d; return; }
  for (i = 0; i < l->n; i++) if (l->s[i].id == s->id) return;
  for (i = 0; i <= l->n; i++) {
    const station *t = i < l->n ? &l->s[i] : s;
    int m = i < l->n ? far[i] : d;
    if (m < 5000 || (l->brand && t->branded && same_brand(l->brand, t->name))) continue;
    v = lowest(t) + (now > t->w95 && now - t->w95 > STALE_S ? 100000u : 0);
    if (v >= most) { most = v; worst = i; }
  }
  if (worst < l->n) { l->s[worst] = *s; far[worst] = d; }      /* else it is the new one itself */
}

/* Some stations report 1.000 or a slip of the finger. In the whole country (2026-12-30) those were below 0.6 of what is usual
 * and the lowest real ones above 0.7: what is below two thirds of the middle price counts as not known. */
static void drop_slips(stations *l)
{
  static u32 v[STATIONS_MAX];
  u32 i, j, n = 0, least;
  for (i = 0; i < l->n; i++) {
    u32 p = lowest(&l->s[i]);
    for (j = n++; j && p < v[j - 1]; j--) v[j] = v[j - 1];
    v[j] = p;
  }
  if (n < 3) return;
  least = v[n / 2] * 2 / 3;
  for (i = 0; i < n; i++) { if (l->s[i].p95 < least) l->s[i].p95 = 0; if (l->s[i].p98 < least) l->s[i].p98 = 0; }
}

static int italy(const source *s, int diesel, u32 radius_km, stations *out, char *err, u32 errcap)
{
  /* Within 25 km: around the middle, and around six places 17.3 km from it. That is all within 20 km and most of the rest.
   * Hundredths of a degree at 42 degrees north; Italy is from 35 to 47, which changes little. */
  static const signed char NORTH[7] = { 0, 16, 8, -8, -16, -8, 8 }, EAST[7] = { 0, 0, 18, 18, 0, -18, -18 };
  static int far[STATIONS_MAX];
  const u32 now = pl_unix();
  u32 k;
  for (k = 0; k < (radius_km > 10 ? 7u : 1u); k++) {
    st_buf q, b;
    js_arena a;
    js_node *o = 0, *r, *f;
    int rc;
    sb_init(&q);
    sb_str(&q, "{\"points\":[{\"lat\":"); coord(&q, out->lat + NORTH[k] * 10000); sb_str(&q, ",\"lng\":"); coord(&q, out->lon + EAST[k] * 10000); sb_str(&q, "}],\"radius\":10}"); sb_add(&q, "", 1);
    rc = q.failed ? -1 : fuel_post(s->host, "/ospzApi/search/zone", q.p, &b, err, errcap);
    sb_free(&q);
    if (rc) return -1;
    if (!(o = js_parse(b.p, b.len, &a))) { st_copy(err, errcap, "The answer was not complete."); sb_free(&b); return -1; }
    if (!js_bool(o, "success", 0)) { st_copy(err, errcap, "The price service could not answer."); js_free(&a); sb_free(&b); return -1; }
    for (r = list_of(js_get(o, "results")); r; r = r->next) {
      station t;
      int self[3] = { 0, 0, 0 }, kind;
      js_node *g = js_get(r, "location");
      const char *brand = js_str(r, "brand", ""), *name = js_str(r, "name", "");
      memset(&t, 0, sizeof t);
      t.id = js_num(r, "id", 0);
      t.lat = micro(js_real(g, "lat", 999)); t.lon = micro(js_real(g, "lng", 999));
      for (f = list_of(js_get(r, "fuels")); f; f = f->next) {      /* each fuel up to twice: self-service and served */
        u32 price = milli(js_real(f, "price", 0)), *to;
        if (!price || !(kind = italian(js_str(f, "name", ""), diesel))) continue;
        to = kind == 2 ? &t.p98 : &t.p95;
        if (!*to || price < *to || (price == *to && js_bool(f, "isSelf", 0))) { *to = price; self[kind] = js_bool(f, "isSelf", 0); }
      }
      if (!t.p95 && !t.p98) continue;
      t.w95 = t.w98 = iso_time(js_str(r, "insertDate", ""));
      t.premium = PREMIUM_YES;
      t.branded = brand[0] && !same_brand(brand, "Pompe Bianche") && !same_brand(brand, "Bandiera non selezionata");
      if (!t.branded && name[0]) { brand = name; name = ""; }      /* "white pumps": without a brand */
      if (t.branded) spaced(t.name, sizeof t.name, brand); else st_copy(t.name, sizeof t.name, brand[0] ? brand : "Fuel station");
      /* the search leaves the address out. Which of the two ways the price is for matters more: served costs up to 30 cents more */
      if (!t.p98 || !t.p95 || self[1] == self[2]) st_copy(t.addr, sizeof t.addr, self[t.p95 ? 1 : 2] ? "Self-service" : "Served");
      if (name[0]) { if (t.addr[0]) st_cat(t.addr, sizeof t.addr, ", "); st_cat(t.addr, sizeof t.addr, name); }      /* last, as the screen cuts long ones off */
      put_cheap(out, &t, far, now);
    }
    js_free(&a); sb_free(&b);
  }
  drop_slips(out);
  return 0;
}

/* ---- Austria: the ten nearest, the five cheapest of them with their price ------------------------------------------- */

static int austria(const source *s, int diesel, stations *out, char *err, u32 errcap)
{
  st_buf p, b;
  js_arena a;
  js_node *o, *r, *l;
  const char *fuel = diesel ? "DIE" : "SUP";
  sb_init(&p);
  sb_fmt(&p, "/sprit/1.0/search/gas-stations/by-address?fuelType=%s", fuel); sb_str(&p, "&includeClosed=true&latitude="); coord(&p, out->lat); sb_str(&p, "&longitude="); coord(&p, out->lon); 
  if (!(o = json(s->host, &p, 0, &b, &a, err, errcap))) return -1;
  for (r = list_of(o); r; r = r->next) {
    station t;
    memset(&t, 0, sizeof t);
    l = js_get(r, "location");
    t.id = js_num(r, "id", 0);
    t.lat = micro(js_real(l, "latitude", 999)); t.lon = micro(js_real(l, "longitude", 999));
    if (list_of(js_get(r, "prices")) && st_eq(js_str(list_of(js_get(r, "prices")), "fuelType", ""), fuel)) t.p95 = milli(js_real(list_of(js_get(r, "prices")), "amount", 0));
    t.open = js_bool(r, "open", 0) ? OPEN_NOW : CLOSED_NOW;
    t.premium = t.p95 ? PREMIUM_YES : PREMIUM_UNKNOWN;
    st_copy(t.name, sizeof t.name, js_str(r, "name", ""));
    st_fmt(t.addr, sizeof t.addr, "%s, %s", js_str(l, "address", ""), js_str(l, "city", ""));
    put(out, &t);
  }
  js_free(&a); sb_free(&b);
  return 0;
}

/* ---- Germany -------------------------------------------------------------------------------------------------------- */

static int germany(const source *s, const char *key, int diesel, stations *out, char *err, u32 errcap)
{
  st_buf p, b;
  js_arena a;
  js_node *o, *r;
  u32 n = 0;
  sb_init(&p);
  sb_str(&p, "/json/list.php?rad=25&sort=dist&type=all&lat="); coord(&p, out->lat); sb_str(&p, "&lng="); coord(&p, out->lon); sb_str(&p, "&apikey="); sb_str(&p, key);
  if (!(o = json(s->host, &p, 0, &b, &a, err, errcap))) return -1;
  if (!js_bool(o, "ok", 0)) { st_fmt(err, errcap, "The price service refused: %s", js_str(o, "message", "no reason given")); js_free(&a); sb_free(&b); return -1; }
  for (r = list_of(js_get(o, "stations")); r; r = r->next) {
    station t;
    memset(&t, 0, sizeof t);
    t.id = ++n;                                       /* its own are too long, and it names none twice */
    t.lat = micro(js_real(r, "lat", 999)); t.lon = micro(js_real(r, "lng", 999));
    if (!(t.p95 = milli(js_real(r, diesel ? "diesel" : "e5", 0)))) continue;
    t.open = js_bool(r, "isOpen", 0) ? OPEN_NOW : CLOSED_NOW;
    t.premium = PREMIUM_YES;
    st_copy(t.name, sizeof t.name, js_str(r, "brand", "")[0] ? js_str(r, "brand", "") : js_str(r, "name", ""));
    st_fmt(t.addr, sizeof t.addr, "%s %s, %s", js_str(r, "street", ""), js_str(r, "houseNumber", ""), js_str(r, "place", ""));
    put(out, &t);
  }
  js_free(&a); sb_free(&b);
  return 0;
}

/* ---- Western Australia: a feed for each grade, the whole state in it ---------------------------------------------------- */

static void tag(const char *from, const char *end, const char *name, char *out, u32 cap)
{
  char open[40];
  const char *p;
  u32 n = 0;
  st_fmt(open, sizeof open, "<%s>", name);
  p = st_find(from, open);
  if (p && p < end) for (p += st_len(open); p < end && *p != '<' && n + 1 < cap; p++) {
    if (st_starts(p, "&amp;")) { out[n++] = '&'; p += 4; }
    else if (st_starts(p, "&apos;")) { out[n++] = '\''; p += 5; }
    else if (st_starts(p, "&#39;")) { out[n++] = '\''; p += 4; }
    else out[n++] = *p;
  }
  out[n] = 0;
}

static int west_australia(const source *s, int diesel, stations *out, char *err, u32 errcap)
{
  /* 2: premium 95, 6: 98; 4: diesel, 11: what the brands sell as premium diesel. Hundreds of stations have only the latter. */
  static const char *const PATH[4] = { "/fuelwatch/fuelWatchRSS?Product=2", "/fuelwatch/fuelWatchRSS?Product=6", "/fuelwatch/fuelWatchRSS?Product=4", "/fuelwatch/fuelWatchRSS?Product=11" };
  int k;
  for (k = 0; k < 2; k++) {
    st_buf b;
    const char *p, *end;
    char v[60], la[60];
    if (fuel_get(s->host, PATH[k + (diesel ? 2 : 0)], 0, &b, err, errcap)) return -1;
    if (!st_find(b.p, "</rss>")) { st_copy(err, errcap, "The answer was not complete."); sb_free(&b); return -1; }
    for (p = st_find(b.p, "<item>"); p; p = st_find(end, "<item>")) {
      station t, *at;
      u32 price;
      const char *c;
      if (!(end = st_find(p, "</item>"))) break;
      memset(&t, 0, sizeof t);
      tag(p, end, "latitude", la, sizeof la); tag(p, end, "longitude", v, sizeof v);
      if (!la[0] || !v[0]) continue;
      t.lat = micro(st_atof(la)); t.lon = micro(st_atof(v));
      tag(p, end, "price", v, sizeof v); price = milli(st_atof(v) / 100);
      tag(p, end, "trading-name", t.name, sizeof t.name);
      tag(p, end, "address", t.addr, sizeof t.addr); tag(p, end, "location", v, sizeof v);
      st_cat(t.addr, sizeof t.addr, ", "); st_cat(t.addr, sizeof t.addr, v);
      for (t.id = 2166136261u, c = t.name; *c; c++) t.id = (t.id ^ (u8)*c) * 16777619u;      /* the two feeds have only the name in common */
      for (c = t.addr; *c; c++) t.id = (t.id ^ (u8)*c) * 16777619u;
      t.id |= 1; t.premium = PREMIUM_YES;
      if (!price) continue;
      if ((at = put(out, &t)) != 0) { if (k) at->p98 = price; else at->p95 = price; }
    }
    sb_free(&b);
  }
  return 0;
}

/* ---- Queensland and South Australia: one list of the stations, one of the prices --------------------------------------- */

static int queensland(const source *s, const char *key, int diesel, stations *out, char *err, u32 errcap)
{
  static struct { const source *of; int lat, lon; u32 at, n; station s[STATIONS_MAX]; } *kept;      /* the stations hardly change */
  char header[120];
  u32 state = st_eq(s->id, "sa") ? 4 : 3, i;
  const u32 plain = diesel ? 3 : 5, better = diesel ? 14 : 8;      /* 5: premium unleaded 95, 8: premium unleaded 98; 3: diesel, 14: premium diesel */
  st_buf p, b;
  js_arena a;
  js_node *o, *r;
  st_fmt(header, sizeof header, "Authorization: FPDAPI SubscriberToken=%s", key);
  if (!kept && !(kept = pl_alloc(sizeof *kept))) return -1;
  if (kept->of != s || pl_unix() - kept->at > 86400u || geo_metres(kept->lat, kept->lon, out->lat, out->lon, 0, 0) > 10000) {
    stations l = { kept->s, 0, out->lat, out->lon };
    kept->of = 0;
    sb_init(&p); sb_fmt(&p, "/Subscriber/GetFullSiteDetails?countryId=21&geoRegionLevel=3&geoRegionId=%u", state);
    if (!(o = json(s->host, &p, header, &b, &a, err, errcap))) return -1;
    for (r = list_of(js_get(o, "S")); r; r = r->next) {
      station t;
      memset(&t, 0, sizeof t);
      t.id = js_num(r, "S", 0);
      t.lat = micro(js_real(r, "Lat", 999)); t.lon = micro(js_real(r, "Lng", 999));
      st_copy(t.name, sizeof t.name, js_str(r, "N", "")); st_copy(t.addr, sizeof t.addr, js_str(r, "A", ""));
      if (t.id) put(&l, &t);
    }
    js_free(&a); sb_free(&b);
    if (!l.n) { st_copy(err, errcap, "The price service listed no stations."); return -1; }
    kept->of = s; kept->lat = out->lat; kept->lon = out->lon; kept->at = pl_unix(); kept->n = l.n;
  }
  sb_init(&p); sb_fmt(&p, "/Price/GetSitesPrices?countryId=21&geoRegionLevel=3&geoRegionId=%u", state);
  if (!(o = json(s->host, &p, header, &b, &a, err, errcap))) return -1;
  for (i = 0; i < kept->n; i++) { kept->s[i].p95 = kept->s[i].p98 = kept->s[i].w95 = kept->s[i].w98 = 0; }
  for (r = list_of(js_get(o, "SitePrices")); r; r = r->next) {
    u32 fuel = js_num(r, "FuelId", 0), id = js_num(r, "SiteId", 0), price, w;
    if (fuel != plain && fuel != better) continue;
    price = milli(js_real(r, "Price", 0) / 1000);     /* tenths of a cent; 9999: sold out */
    if (price >= 9000) continue;
    for (i = 0; i < kept->n && kept->s[i].id != id; i++) {}
    if (i == kept->n || !price) continue;
    w = iso_time(js_str(r, "TransactionDateUtc", ""));
    if (fuel == plain) { kept->s[i].p95 = price; kept->s[i].w95 = w; }
    else { kept->s[i].p98 = price; kept->s[i].w98 = w; }
    kept->s[i].premium = PREMIUM_YES;
  }
  js_free(&a); sb_free(&b);
  for (i = 0; i < kept->n; i++) if (kept->s[i].p95 || kept->s[i].p98) put(out, &kept->s[i]);
  return 0;
}

/* ---- the whole world, without prices ------------------------------------------------------------------------------------ */

static int yes(js_node *tags, const char *key) { const char *v = js_str(tags, key, "no"); return !st_eq(v, "no") && v[0]; }

static void plug(station *t, js_node *tags, const char *key, const char *name)
{
  char k[60];
  if (!yes(tags, key)) return;
  if (t->info[0]) st_cat(t->info, sizeof t->info, ", ");
  st_cat(t->info, sizeof t->info, name);
  st_fmt(k, sizeof k, "%s:output", key);
  if (js_str(tags, k, "")[0] && st_len(js_str(tags, k, "")) < 10) { st_cat(t->info, sizeof t->info, " "); st_cat(t->info, sizeof t->info, js_str(tags, k, "")); }
}

static int world(const source *s, int look, int north_america, stations *out, char *err, u32 errcap)
{
  static const u32 REACH[3] = { 12000, 40000, 100000 };      /* farther only where there is nothing */
  const int charge = look == LOOK_CHARGE;
  u32 k;
  for (k = 0; k < 3 && !out->n; k++) {
    st_buf p, q, b;
    js_arena a;
    js_node *o, *r;
    sb_init(&q);
    sb_fmt(&q, "[out:json][timeout:25];nwr[amenity=%s](around:%u,", charge ? "charging_station" : "fuel", REACH[k]);
    coord(&q, out->lat); sb_str(&q, ","); coord(&q, out->lon); sb_str(&q, ");out center tags;"); sb_add(&q, "", 1);
    sb_init(&p); sb_str(&p, "/api/interpreter?data=");
    if (!q.failed) escaped(&p, q.p); else p.failed = 1;
    sb_free(&q);
    if (!(o = json(s->host, &p, 0, &b, &a, err, errcap))) return -1;
    if (js_str(o, "remark", "")[0]) { st_copy(err, errcap, "The map service was too busy to answer."); js_free(&a); sb_free(&b); return -1; }
    for (r = list_of(js_get(o, "elements")); r; r = r->next) {
      station t;
      js_node *g = js_get(r, "tags"), *c = js_get(r, "center"), *n;
      const char *access = js_str(g, "access", "");
      int said = 0;
      if (!g || st_eq(access, "private") || st_eq(access, "no")) continue;
      memset(&t, 0, sizeof t);
      if (!c) c = r;
      t.lat = micro(js_real(c, "lat", 999)); t.lon = micro(js_real(c, "lon", 999));
      st_copy(t.name, sizeof t.name, js_str(g, "name", js_str(g, "brand", js_str(g, "operator", charge ? "Charging station" : "Fuel station"))));
      st_fmt(t.addr, sizeof t.addr, "%s%s%s", js_str(g, "addr:housenumber", ""), js_get(g, "addr:housenumber") ? " " : "", js_str(g, "addr:street", ""));
      if (js_str(g, "addr:suburb", js_str(g, "addr:city", ""))[0]) { if (t.addr[0]) st_cat(t.addr, sizeof t.addr, ", "); st_cat(t.addr, sizeof t.addr, js_str(g, "addr:suburb", js_str(g, "addr:city", ""))); }
      if (st_eq(js_str(g, "opening_hours", ""), "24/7")) t.open = OPEN_NOW;
      if (charge) {
        plug(&t, g, "socket:type2_combo", "CCS"); plug(&t, g, "socket:type1_combo", "CCS1"); plug(&t, g, "socket:chademo", "CHAdeMO");
        plug(&t, g, "socket:type2", "Type 2"); plug(&t, g, "socket:type2_cable", "Type 2"); plug(&t, g, "socket:type1", "Type 1"); plug(&t, g, "socket:nacs", "NACS"); plug(&t, g, "socket:tesla_supercharger", "Tesla");
      } else if (look == LOOK_DIESEL) {
        /* not fuel:HGV_diesel: the nozzles for lorries do not fit a car */
        if (yes(g, "fuel:diesel") || yes(g, "fuel:GTL_diesel")) t.premium = PREMIUM_YES;
        else if (st_eq(js_str(g, "fuel:diesel", ""), "no")) continue;
      } else {
        /* octane is counted in two ways: 91 is premium in North America and regular elsewhere */
        for (n = g->child; n; n = n->next) {
          u32 octane;
          if (!n->key || !st_starts(n->key, "fuel:octane_") || !st_parse_u32(n->key + 12, &octane) || n->type != JS_STR) continue;
          said = 1;
          if (octane >= (north_america ? 91u : 95u) && !st_eq(n->str, "no")) { t.premium = PREMIUM_YES; if (octane >= 98 && !north_america) t.info[0] = '9', t.info[1] = '8'; }
        }
        if (said && t.premium != PREMIUM_YES && (st_eq(js_str(g, "fuel:octane_95", ""), "no") || (north_america && st_eq(js_str(g, "fuel:octane_91", ""), "no")))) continue;      /* it says that it has none */
      }
      put(out, &t);
    }
    js_free(&a); sb_free(&b);
  }
  return 0;
}

int source_fetch(const source *s, const char *key, int look, int north_america, u32 radius_km, stations *out, char *err, u32 errcap)
{
  const int diesel = look == LOOK_DIESEL;
  out->n = 0;
  if (s == &OSM) return world(s, look, north_america, out, err, errcap);
  if (st_eq(s->id, "fr")) return france(s, diesel, radius_km, out, err, errcap);
  if (st_eq(s->id, "it")) return italy(s, diesel, radius_km, out, err, errcap);
  if (st_eq(s->id, "at")) return austria(s, diesel, out, err, errcap);
  if (st_eq(s->id, "de")) return germany(s, key, diesel, out, err, errcap);
  if (st_eq(s->id, "wa")) return west_australia(s, diesel, out, err, errcap);
  return queensland(s, key, diesel, out, err, errcap);
}
