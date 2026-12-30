/* fuel.c - the settings, where to look, the stations found there, and which of them is the cheapest and which the nearest.
 *
 * One thread does everything on the internet, one thing after the other, as the unit lets the app reach one host at a
 * time. Nothing goes online before the user has said yes. */
#include "app.h"
#include "platform/platform.h"
#include "net/net.h"

#define SHOWN_MS 10000u                               /* the screen asks at least every few seconds */
#define ANSWER_MAX (3u << 20)
#define MOVED_M 5000                                  /* so far from where it was asked for, the stations are asked for anew */
#define LISTED 60u
#define FILE_MARK 0x46554C33u

static struct { const char *key, *allowed; char value[8]; } g_set[] = {
  { "mode", "fuel charge ", "fuel" }, { "grade", "95 98 diesel ", "95" }, { "radius", "5 10 25 ", "10" }, { "sort", "price near ", "price" }, { "unit", "auto km mi ", "auto" }, 
  { "use", "auto 4 4.5 5 5.5 6 6.5 7 7.5 8 8.5 9 9.5 10 10.5 11 11.5 12 12.5 13 13.5 14 14.5 15 15.5 16 16.5 17 17.5 18 18.5 19 19.5 20 ", "auto" }, { "fill", "10 15 20 25 30 35 40 45 50 55 60 65 70 ", "40" },
};
enum { SET_MODE, SET_GRADE, SET_RADIUS, SET_SORT, SET_UNIT, SET_USE, SET_FILL, SETS };

static int g_online, g_asked, g_car = 1;              /* may it go online; has the user been asked; follow the car */
static int g_lat = NOWHERE, g_lon = NOWHERE;          /* where to look from, millionths of a degree */
static int g_told_lat = NOWHERE, g_told_lon = NOWHERE;      /* where the screen's list was measured from */
static int g_named_lat = NOWHERE, g_named_lon = NOWHERE;
static char g_name[72], g_sub[96], g_cc[3], g_region[60];
static const char *g_server;
static char g_brand[40] = "Agip Eni";                 /* the favourite */
static int g_brand_only;                              /* no others are shown */

static station g_list[STATIONS_MAX], g_new[STATIONS_MAX];
static u32 g_count, g_at, g_stamp = 1, g_tries, g_got_radius;
static int g_from_lat = NOWHERE, g_from_lon, g_got_look;
static const source *g_got;                           /* who the list is from; 0: there is none */
static int g_force, g_busy;
static char g_error[260];
static u32 g_wait_from, g_wait_ms, g_fails, g_shown_at, g_ever_shown, g_gps_seq, g_gps_since, g_keys_at;
static int g_gps_fix;
static struct { char name[8], value[72]; } g_key[8];
static u32 g_keys;

static u32 g_use;                                     /* tenths of a litre for 100 km, as the car says; 0: it does not */

static void again(void);
static int is(u32 set, const char *v) { return st_eq(g_set[set].value, v); }
static int shown(void) { return g_ever_shown && pl_ticks() - g_shown_at < SHOWN_MS; }
static int charge(void) { return is(SET_MODE, "charge"); }
static int look(void) { return charge() ? LOOK_CHARGE : is(SET_GRADE, "diesel") ? LOOK_DIESEL : LOOK_PETROL; }
static int north_america(void) { return st_eq(g_cc, "US") || st_eq(g_cc, "CA") || st_eq(g_cc, "MX"); }
static u32 radius(void) { u32 r = 10; st_parse_u32(g_set[SET_RADIUS].value, &r); return r; }
static void changed(void) { g_stamp++; g_told_lat = g_lat; g_told_lon = g_lon; }
static const char *key_of(const source *s) { u32 i; if (s && s->key) for (i = 0; i < g_keys; i++) if (st_eq(g_key[i].name, s->key) && g_key[i].value[0]) return g_key[i].value; return 0; }

/* who to ask here and now; *lacking: who could give prices if there was a key */
static const source *choose(const source **lacking)
{
  const source *s = charge() ? 0 : source_for(g_cc, g_region);
  if (lacking) *lacking = 0;
  if (!s) return &OSM;
  if (s->key && !key_of(s)) { if (lacking) *lacking = s; return &OSM; }
  return s;
}

/* ---- the disk ---------------------------------------------------------------------- */

static void save(void)
{
  st_buf b;
  char path[340];
  u32 i;
  sb_init(&b);
  sb_fmt(&b, "{\"online\":%s,\"asked\":%s,\"car\":%s", g_online ? "true" : "false", g_asked ? "true" : "false", g_car ? "true" : "false");
  if (!g_car) { sb_fmt(&b, ",\"lat\":%d,\"lon\":%d,\"name\":", g_lat, g_lon); sb_json(&b, g_name); }
  for (i = 0; i < SETS; i++) sb_fmt(&b, ",\"%s\":\"%s\"", g_set[i].key, g_set[i].value);
  sb_fmt(&b, ",\"brand_only\":%s,\"brand\":", g_brand_only ? "true" : "false"); sb_json(&b, g_brand);
  sb_str(&b, "}\n");
  st_fmt(path, sizeof path, "%s\\settings.json", g_data);
  if (b.failed || pl_write_all(path, b.p, b.len)) pl_log("the settings could not be saved");
  sb_free(&b);
}

static int allowed(const char *list, const char *v)
{
  char w[12];
  const char *at;
  if (!st_len(v) || st_len(v) > 7 || st_find(v, " ")) return 0;
  st_fmt(w, sizeof w, "%s ", v);
  return (at = st_find(list, w)) != 0 && (at == list || at[-1] == ' ');
}

/* names the place looked from, and finds out which country that is */
static void name_it(int keep_name)
{
  char name[72];
  double km = places_near(g_lat / 1000, g_lon / 1000, name, sizeof name, g_sub, sizeof g_sub, g_cc, g_region, sizeof g_region);
  g_named_lat = g_lat; g_named_lon = g_lon;
  if (keep_name) return;
  if (km < 0) st_copy(g_name, sizeof g_name, "Where the car is");
  else st_fmt(g_name, sizeof g_name, km > 9 ? "Near %s" : "%s", name);
}

static void load(void)
{
  char path[340], *t;
  u32 n = 0, i;
  js_arena a;
  js_node *o;
  st_fmt(path, sizeof path, "%s\\settings.json", g_data);
  t = pl_read_all(path, &n, 65536);
  if (!t) { st_cat(path, sizeof path, ".tmp"); t = pl_read_all(path, &n, 65536); }      /* the power went between the old and the new one */
  if (!t) return;
  if ((o = js_parse(t, n, &a)) != 0) {
    g_online = js_bool(o, "online", 0); g_asked = js_bool(o, "asked", 0); g_car = js_bool(o, "car", 1);
    g_brand_only = js_bool(o, "brand_only", 0);
    if (js_str(o, "brand", "")[0]) st_copy(g_brand, sizeof g_brand, js_str(o, "brand", ""));
    for (i = 0; i < SETS; i++) { const char *v = js_str(o, g_set[i].key, ""); if (allowed(g_set[i].allowed, v)) st_copy(g_set[i].value, sizeof g_set[i].value, v); }
    if (!g_car) {
      int lat = (int)js_real(o, "lat", NOWHERE), lon = (int)js_real(o, "lon", NOWHERE);
      if (lat < -90000000 || lat > 90000000 || lon < -180000000 || lon > 180000000) g_car = 1;
      else { g_lat = lat; g_lon = lon; st_copy(g_name, sizeof g_name, js_str(o, "name", "")); name_it(1); }
    }
    js_free(&a);
  } else pl_log("settings.json cannot be read: starting anew");
  pl_free(t);
}

/* the last list, so that there is something to show at once and in a tunnel. Only this program reads it. */
typedef struct { u32 mark, size, count, at, radius; int lat, lon, look; char source[8]; } head;

static void list_save(void)
{
  char path[340];
  head h;
  st_buf b;
  memset(&h, 0, sizeof h);
  h.mark = FILE_MARK; h.size = sizeof(station); h.count = g_count; h.at = g_at; h.radius = g_got_radius; h.lat = g_from_lat; h.lon = g_from_lon; h.look = g_got_look;
  st_copy(h.source, sizeof h.source, g_got->id);
  sb_init(&b); sb_add(&b, &h, sizeof h); sb_add(&b, g_list, g_count * sizeof(station));
  st_fmt(path, sizeof path, "%s\\stations.dat", g_data);
  if (b.failed || pl_write_all(path, b.p, b.len)) pl_log("the stations cannot be written");
  sb_free(&b);
}

static void list_load(void)
{
  static const struct { const char *cc, *region; } ALL[] = { { "FR", "" }, { "IT", "" }, { "AT", "" }, { "DE", "" }, { "AU", "Western Australia" }, { "AU", "Queensland" }, { "AU", "South Australia" } };
  char path[340];
  u32 n = 0, i;
  head h;
  u8 *t;
  st_fmt(path, sizeof path, "%s\\stations.dat", g_data);
  if (!(t = pl_read_all(path, &n, sizeof h + sizeof g_list))) return;
  if (n >= sizeof h) {
    memcpy(&h, t, sizeof h);
    h.source[7] = 0;
    if (h.mark == FILE_MARK && h.size == sizeof(station) && h.count <= STATIONS_MAX && n == sizeof h + h.count * sizeof(station)) {
      if (st_eq(h.source, OSM.id)) g_got = &OSM;
      for (i = 0; i < sizeof ALL / sizeof ALL[0]; i++) if (st_eq(source_for(ALL[i].cc, ALL[i].region)->id, h.source)) g_got = source_for(ALL[i].cc, ALL[i].region);
      if (g_got) {
        memcpy(g_list, t + sizeof h, h.count * sizeof(station));
        for (i = 0; i < h.count; i++) g_list[i].name[sizeof g_list[i].name - 1] = g_list[i].addr[sizeof g_list[i].addr - 1] = g_list[i].info[sizeof g_list[i].info - 1] = 0;
        g_count = h.count; g_at = h.at; g_got_radius = h.radius; g_from_lat = h.lat; g_from_lon = h.lon; g_got_look = h.look;
      }
    }
  }
  pl_free(t);
}

/* ---- the keys: typed on the screen, or in a text file on a USB stick; kept in the app's own folder ------------------ */

static const struct { const char *key, *where, *site; } NEEDS[] = {
  { "qld", "Queensland", "www.fuelpricesqld.com.au" }, { "sa", "South Australia", "www.safuelpricinginformation.com.au" }, { "de", "Germany", "creativecommons.tankerkoenig.de" },
};
enum { NEEDS_N = sizeof NEEDS / sizeof NEEDS[0] };
static char g_key_page[8];                            /* whose key the screen is asking for */
static char g_try[8];                                 /* the key that was given last, and what came of it */
static const char *g_try_result = "";

static int key_char(char c) { return st_isdigit(c) || c == '-' || c == '_' || (st_lower(c) >= 'a' && st_lower(c) <= 'z'); }      /* only what a key is made of, as it goes into a request */
static const char *key_here(void) { const source *s = source_for(g_cc, g_region); return s && s->key ? s->key : ""; }

/* 1: it is another one than before */
static int take_key(const char *name, const char *value)
{
  u32 at;
  for (at = 0; at < g_keys && !st_eq(g_key[at].name, name); at++) {}
  if (at == 8 || (at < g_keys && st_eq(g_key[at].value, value))) return 0;
  if (at == g_keys) g_keys++;
  st_copy(g_key[at].name, 8, name); st_copy(g_key[at].value, 72, value);
  return 1;
}

static void keys_save(void)
{
  char path[340];
  u32 i;
  st_buf b;
  sb_init(&b);
  for (i = 0; i < g_keys; i++) if (g_key[i].value[0]) { sb_str(&b, g_key[i].name); sb_str(&b, "="); sb_str(&b, g_key[i].value); sb_str(&b, "\n"); }
  st_fmt(path, sizeof path, "%s\\keys.txt", g_data);
  if (b.failed || pl_write_all(path, b.p ? b.p : "", b.len)) pl_log("the keys cannot be written");
  sb_free(&b);
}

/* a new key: tried at once where it is needed here */
static void try_key(const char *name)
{
  st_copy(g_try, sizeof g_try, name);
  g_try_result = st_eq(name, key_here()) && g_online && !charge() ? "checking" : "saved";
  g_force = 1; again();
}

/* 8-4-4-4-12, the shape most keys have, wherever it stands: also in the middle of an email */
static int uuid(const char *t, u32 n)
{
  u32 i;
  if (n < 36 || (n > 36 && key_char(t[36]))) return 0;
  for (i = 0; i < 36; i++) if (i == 8 || i == 13 || i == 18 || i == 23 ? t[i] != '-' : st_hexval(t[i]) < 0) return 0;
  return 1;
}

/* Lines like "qld = 1234-..."; and when "bare" says whose it is, also a key without a name: a UUID anywhere, or a line that
 * is nothing but a key. */
static u32 read_keys(const char *path, const char *bare)
{
  u32 n = 0, i, j, k, found = 0, named = 0;
  char *t = pl_read_all(path, &n, 65536), value[72];
  if (!t) return 0;
  for (i = j = 0; i < n; i++) if (t[i]) t[j++] = t[i];      /* Notepad's "Unicode" has a 0 after every letter */
  n = j; t[n] = 0;
  for (i = 0; i < n; i++) {
    char name[8] = "";
    while (i < n && !((st_lower(t[i]) >= 'a' && st_lower(t[i]) <= 'z') || t[i] == '\n' || t[i] == '#')) i++;
    for (k = 0; i < n && st_lower(t[i]) >= 'a' && st_lower(t[i]) <= 'z'; i++) if (k < 7) { name[k++] = st_lower(t[i]); name[k] = 0; }
    while (i < n && (t[i] == ' ' || t[i] == '\t')) i++;
    for (j = 0; j < NEEDS_N && !st_eq(NEEDS[j].key, name); j++) {}
    if (i < n && j < NEEDS_N && (t[i] == '=' || t[i] == ':')) {
      for (i++; i < n && (t[i] == ' ' || t[i] == '\t' || t[i] == '"'); i++) {}
      for (k = 0, value[0] = 0; i < n && key_char(t[i]); i++) if (k < 71) { value[k++] = t[i]; value[k] = 0; }
      if (k >= 8) { named++; if (take_key(name, value)) { found++; if (bare) try_key(name); } }
    }
    while (i < n && t[i] != '\n') i++;
  }
  for (i = 0; bare && bare[0] && !named && i < n; i++) {
    if (i && key_char(t[i - 1])) continue;
    for (k = 0; i + k < n && key_char(t[i + k]); k++) {}
    if (!uuid(t + i, n - i)) {
      int digit = 0, first = !i || t[i - 1] == '\n' || (i == 3 && (u8)t[0] == 0xEF), last = i + k == n || t[i + k] == '\r' || t[i + k] == '\n';
      for (j = 0; j < k; j++) digit |= st_isdigit(t[i + j]);
      if (!first || !last || !digit || k < 16 || k > 71) continue;
    }
    memcpy(value, t + i, k); value[k] = 0;
    if (take_key(bare, value)) { found++; try_key(bare); }
    break;
  }
  pl_free(t);
  return found;
}

typedef struct { char dir[60]; const char *bare; u32 found; } stick;

static void on_file(void *ctx, const char *name, int isdir)
{
  stick *s = ctx;
  char path[300], low[80];
  u32 i, n = st_len(name);
  if (isdir || n < 7 || n >= sizeof low) return;
  for (i = 0; i <= n; i++) low[i] = st_lower(name[i]);
  if (!st_eq(low + n - 4, ".txt")) return;
  for (i = 0; low[i] && !st_starts(low + i, "key") && !st_starts(low + i, "token"); i++) {}
  if (!low[i]) return;
  st_fmt(path, sizeof path, "%s\\%s", s->dir, name);
  s->found += read_keys(path, s->bare);
}

static void on_stick(void *ctx, const char *name, int isdir)
{
  stick *s = ctx;
  if (!isdir || !st_istarts(name, "UH") || st_len(name) > 50) return;
  st_fmt(s->dir, sizeof s->dir, "\\%s", name);
  pl_list(s->dir, on_file, s);
}

static void look_for_keys(void)
{
  stick s;
  memset(&s, 0, sizeof s);
  s.bare = g_key_page[0] ? g_key_page : key_here();
  pl_list("\\", on_stick, &s);
  if (!s.found) return;
  keys_save();
  pl_log("%u keys read from a USB stick", s.found);    /* never the keys: the log may go to somebody */
}

/* ---- the internet -------------------------------------------------------------------- */

static int stopped(void) { return !g_online; }
static int into_buf(void *ctx, const u8 *p, u32 n) { sb_add(ctx, p, n); return ((st_buf *)ctx)->failed; }

static int g_refused;                                 /* the last answer was that the key is wrong */

static int ask(const char *host, const char *path, const char *header, const char *body, st_buf *b, char *err, u32 errcap)
{
  st_buf url;
  st_sink s;
  int rc;
  u32 t = pl_ticks();
  sb_init(&url); sb_init(b);
  if (g_server) { sb_str(&url, g_server); sb_str(&url, "/"); sb_str(&url, host); } else { sb_str(&url, "https://"); sb_str(&url, host); }
  sb_str(&url, path);
  memset(&s, 0, sizeof s);
  s.data = into_buf; s.ctx = b; s.max = ANSWER_MAX; s.header = header; s.body = body;
  http_background(stopped);
  rc = url.failed ? -1 : http_get(url.p, &s, err, errcap);
  if (!rc && (b->failed || !b->len)) { rc = -1; st_copy(err, errcap, "The answer was not complete."); }
  if (!rc) { sb_add(b, "", 1); b->len--; if (b->failed) { rc = -1; st_copy(err, errcap, "Out of memory."); } }      /* terminated */
  sb_free(&url);
  /* in own words: the client's would name the address, which may have a key in it */
  if (s.status >= 400) st_fmt(err, errcap, s.status == 429 ? "%s was asked too often (429)." : s.status == 401 || s.status == 403 ? "%s did not accept the key (%u)." : "%s answered %u.", host, s.status);
  g_refused = s.status == 401 || s.status == 403;
  if (rc) { pl_log("%s: %s", host, err); sb_free(b); }
  else pl_log("%s: %u bytes in %u ms", host, s.got, pl_ticks() - t);
  return rc;
}

int fuel_get(const char *host, const char *path, const char *header, st_buf *b, char *err, u32 errcap) { return ask(host, path, header, 0, b, err, errcap); }
int fuel_post(const char *host, const char *path, const char *body, st_buf *b, char *err, u32 errcap) { return ask(host, path, 0, body, b, err, errcap); }

static void job(void)
{
  static const u32 WAIT[5] = { 10000, 30000, 60000, 120000, 300000 };
  char err[260] = "", key[72] = "", brand[sizeof g_brand];
  const source *s;
  stations out;
  int rc, what, na, prices = 0;
  u32 r;
  pl_lock();
  s = choose(0); what = look(); na = north_america(); r = radius();
  if (key_of(s)) st_copy(key, sizeof key, key_of(s));
  st_copy(brand, sizeof brand, g_brand);
  out.s = g_new; out.n = 0; out.lat = g_lat; out.lon = g_lon; out.brand = brand;
  g_busy = 1; g_force = 0;
  pl_unlock();
  g_refused = 0;
  rc = source_fetch(s, key, what, na, r, &out, err, sizeof err);
  pl_lock();
  if (s->key && st_eq(s->key, g_try) && key_of(s) && st_eq(key, key_of(s))) g_try_result = !rc ? "ok" : g_refused ? "refused" : "failed";      /* unless another was given meanwhile */
  pl_unlock();
  if (rc && s != &OSM && g_online && (g_got != s || g_got_look != what || geo_metres(g_from_lat, g_from_lon, out.lat, out.lon, 0, 0) > MOVED_M)) {      /* no prices, old ones neither: at least where the stations are */
    char err2[260];
    prices = 1;
    permit_release();
    if (!source_fetch(&OSM, 0, what, na, r, &out, err2, sizeof err2)) { rc = 0; s = &OSM; }
  }
  pl_lock();
  g_busy = 0; g_tries++;
  st_copy(g_error, sizeof g_error, err);
  if (rc || prices) { g_wait_from = pl_ticks(); g_wait_ms = WAIT[g_fails > 4 ? 4 : g_fails]; g_fails++; }
  else { g_error[0] = 0; g_fails = 0; g_wait_ms = 0; }
  if (!rc) {
    memcpy(g_list, g_new, out.n * sizeof(station));
    g_count = out.n; g_at = pl_unix(); g_from_lat = out.lat; g_from_lon = out.lon; g_got = s; g_got_look = what; g_got_radius = r;
    list_save();
    pl_log("%u stations from %s", g_count, s->id);
  }
  changed();
  pl_unlock();
}

/* the list there is has to do with what is wanted now */
static int fits(void) { return g_got && g_got_look == look() && g_lat != NOWHERE && geo_metres(g_from_lat, g_from_lon, g_lat, g_lon, 0, 0) < 60000; }

static int due(void)
{
  u32 age = pl_unix() - g_at;
  if (g_force) return 1;
  if (g_wait_ms && pl_ticks() - g_wait_from < g_wait_ms) return 0;
  if (!fits() || (int)age < -600) return 1;           /* none, or the clock has been put back */
  if (g_got != choose(0)) return 1;                   /* another country, or a key has come */
  if (geo_metres(g_from_lat, g_from_lon, g_lat, g_lon, 0, 0) > MOVED_M) return 1;
  if ((st_eq(g_got->id, "fr") || st_eq(g_got->id, "it")) && g_got_radius != radius()) return 1;
  return age >= g_got->fresh;
}

/* ---- where the car is, from the view ------------------------------------------------------ */

static void follow_car(void)
{
  int want = g_car && shown() && g_online, lat, lon;
  u32 seq;
  if (want != (int)LINK_LOAD(g_link->gps_want)) { LINK_STORE(g_link->gps_want, (unsigned)want); if (want) { g_gps_since = pl_ticks(); g_gps_fix = 0; } }
  if (!want) return;
  seq = LINK_LOAD(g_link->gps_seq);
  if (!seq || (seq & 1) || seq == g_gps_seq) return;
  lat = g_link->gps_lat; lon = g_link->gps_lon;
  if (LINK_LOAD(g_link->gps_seq) != seq) return;      /* written meanwhile: the next time */
  g_gps_seq = seq;
  if ((!lat && !lon) || lat < -324000000 || lat > 324000000 || lon < -648000000 || lon > 648000000) return;      /* no position yet */
  if (!g_gps_fix) pl_log("the unit gives a position");      /* not which: the log may go to somebody */
  g_gps_fix = 1;
  g_lat = lat / 36 * 10; g_lon = lon / 36 * 10;       /* thousandths of an arcsecond -> millionths of a degree */
  if (g_named_lat == NOWHERE || geo_metres(g_named_lat, g_named_lon, g_lat, g_lon, 0, 0) > 2000) name_it(0);
  if (g_told_lat == NOWHERE || geo_metres(g_told_lat, g_told_lon, g_lat, g_lon, 0, 0) > 100) changed();
}

/* ---- the thread ---------------------------------------------------------------------------- */

static void follow_use(void) { u32 u = LINK_LOAD(g_link->car_use); if (u != g_use) { g_use = u; if (is(SET_USE, "auto")) changed(); } }

static void worker(void *arg)
{
  (void)arg;
  for (;; pl_sleep(150)) {
    int go;
    const source *lacking;
    pl_lock();
    follow_car(); follow_use();
    choose(&lacking);
    if ((lacking || g_key_page[0] || (g_error[0] && key_here()[0])) && shown() && (!g_keys_at || pl_ticks() - g_keys_at > 5000u)) { g_keys_at = pl_ticks() | 1u; look_for_keys(); }
    go = g_online && shown() && g_lat != NOWHERE && permit_view() && due();
    pl_unlock();
    if (go) { job(); permit_release(); }               /* after every job, as Homebrew does: the next one registers its host anew */
    else places_tidy();
  }
}

void fuel_start(const char *test_server)
{
  char path[340];
  g_server = test_server;
  if (test_server) http_allow_plain(1);
  load();
  list_load();
  st_fmt(path, sizeof path, "%s\\keys.txt", g_data);
  read_keys(path, 0);
  if (g_online) pl_log("going online is allowed: %x", (u32)pl_allow_out(1));
  pl_thread(worker, 0);
}

void fuel_shown(void) { g_shown_at = pl_ticks(); g_ever_shown = 1; }

/* ---- what the screen asks for ------------------------------------------------------------------- */

static void again(void) { g_wait_ms = 0; g_fails = 0; g_error[0] = 0; changed(); }

const char *fuel_online(int on)
{
  int r = pl_allow_out(on);
  pl_lock();
  g_online = on; g_asked = 1;
  again(); save();
  pl_unlock();
  pl_log("going online: %s (%x)", on ? "allowed" : "no longer allowed", (u32)r);
  return 0;                                           /* without the rule it is tried all the same: the permit of the view may do */
}

const char *fuel_set(const char *key, const char *value)
{
  u32 i;
  int was;
  for (i = 0; i < SETS; i++) {
    if (!st_eq(key, g_set[i].key)) continue;
    if (!allowed(g_set[i].allowed, value)) return "There is no such choice.";
    pl_lock(); was = look(); st_copy(g_set[i].value, sizeof g_set[i].value, value); save(); if (look() != was) again(); else changed(); pl_unlock();
    return 0;
  }
  return "There is no such setting.";
}

/* "" takes it away */
const char *fuel_key(const char *name, const char *value)
{
  u32 i;
  for (i = 0; i < NEEDS_N && !st_eq(NEEDS[i].key, name); i++) {}
  if (i == NEEDS_N) return "There is no such key.";
  for (i = 0; value[i]; i++) if (!key_char(value[i])) return "A key has only letters, digits and dashes.";
  if ((i && i < 8) || i > 71) return "That key is not complete.";
  pl_lock();
  take_key(name, value);
  keys_save();
  if (i) try_key(name); else { g_try[0] = 0; g_try_result = ""; again(); }
  pl_unlock();
  pl_log("a key was %s on the screen", i ? "typed" : "removed");
  return 0;
}

const char *fuel_key_page(const char *name) { pl_lock(); st_copy(g_key_page, sizeof g_key_page, name); g_keys_at = 0; if (name[0]) { g_try[0] = 0; g_try_result = ""; } pl_unlock(); return 0; }

const char *fuel_place(const char *name, int lat, int lon)
{
  if (!name[0] || lat < -90000 || lat > 90000 || lon < -180000 || lon > 180000) return "That is not a place.";
  pl_lock();
  g_car = 0; g_lat = lat * 1000; g_lon = lon * 1000;
  st_copy(g_name, sizeof g_name, name);
  name_it(1); again(); save();
  pl_unlock();
  return 0;
}

const char *fuel_follow_car(void)
{
  pl_lock();
  if (!g_car) { g_car = 1; g_lat = g_lon = g_named_lat = NOWHERE; g_name[0] = g_sub[0] = g_cc[0] = g_region[0] = 0; g_gps_seq = 0; g_gps_since = pl_ticks(); again(); save(); }
  pl_unlock();
  return 0;
}

/* for the view, which passes it on to the unit: see unit.cpp */
const char *fuel_go(int lat, int lon)
{
  u32 i, seq;
  const char *e = "That station is no longer in the list.";
  pl_lock();
  for (i = 0; i < g_count; i++) if (g_list[i].lat == lat && g_list[i].lon == lon) break;
  if (i < g_count) {
    seq = g_link->nav_seq | 1;
    LINK_STORE(g_link->nav_seq, seq);                  /* odd: being written */
    g_link->nav_lat = (int)(lat * 3.6 + (lat < 0 ? -0.5 : 0.5)); g_link->nav_lon = (int)(lon * 3.6 + (lon < 0 ? -0.5 : 0.5));
    LINK_STORE(g_link->nav_seq, seq + 1);
    e = 0;
  }
  pl_unlock();
  return e;
}

const char *fuel_refresh(void) { if (!g_online) return "The app may not go online."; pl_lock(); g_force = 1; g_wait_ms = 0; pl_unlock(); return 0; }

/* ---- the favourite brand ------------------------------------------------------------------------ */

static const char *const BRANDS[] = { "Agip Eni", "Api-Ip", "Q8", "Esso", "Tamoil", "Shell", "Europam", "Retitalia" };      /* Italy's largest: to be chosen also where none is near */

static int brands_here(void) { const source *s = charge() ? 0 : source_for(g_cc, g_region); return s && s->brands; }

const char *fuel_brand(const char *name)
{
  u32 i;
  for (i = 0; name[i]; i++) if ((u8)name[i] < ' ') return "That is not a brand.";
  if (!i || i >= sizeof g_brand || same_brand(name, "")) return "That is not a brand.";
  pl_lock();
  if (!same_brand(name, g_brand) && brands_here() && g_online) { g_force = 1; again(); }      /* some of it may have been left out of a full list */
  st_copy(g_brand, sizeof g_brand, name);
  save(); changed();
  pl_unlock();
  return 0;
}

const char *fuel_brand_only(int on) { pl_lock(); g_brand_only = on; save(); changed(); pl_unlock(); return 0; }

/* the large ones first, then what else there is around, the most frequent first; "n": how many are in the list */
void fuel_brands_json(st_buf *b)
{
  static struct { const char *name; u32 n; } l[STATIONS_MAX + sizeof BRANDS / sizeof BRANDS[0]];
  const u32 fixed = sizeof BRANDS / sizeof BRANDS[0];
  u32 i, j, n;
  pl_lock();
  for (n = 0; n < fixed; n++) { l[n].name = BRANDS[n]; l[n].n = 0; }
  for (i = 0; g_got && g_got->brands && i < g_count; i++) {
    if (!g_list[i].branded) continue;
    for (j = 0; j < n && !same_brand(l[j].name, g_list[i].name); j++) {}
    if (j == n) { l[n].name = g_list[i].name; l[n++].n = 0; }
    l[j].n++;
  }
  for (i = fixed + 1; i < n; i++) {
    const char *name = l[i].name;
    u32 c = l[i].n;
    for (j = i; j > fixed && l[j - 1].n < c; j--) l[j] = l[j - 1];
    l[j].name = name; l[j].n = c;
  }
  sb_str(b, "{\"brands\":[");
  for (i = 0; i < n && i < 40; i++) { sb_str(b, i ? ",{\"name\":" : "{\"name\":"); sb_json(b, l[i].name); sb_fmt(b, ",\"n\":%u}", l[i].n); }
  sb_str(b, "]}");
  pl_unlock();
}

/* ---- the answers ------------------------------------------------------------------------------- */

void fuel_state_json(st_buf *b)
{
  u32 i;
  pl_lock();
  sb_fmt(b, "{\"version\":\"%s\",\"now\":%u,\"online\":%s,\"asked\":%s,\"busy\":%s,\"error\":", ST_VERSION, pl_unix(), g_online ? "true" : "false", g_asked ? "true" : "false", g_busy ? "true" : "false");
  sb_json(b, g_error);
  sb_fmt(b, ",\"tries\":%u,\"stamp\":%u,\"settings\":{", g_tries, g_stamp);
  for (i = 0; i < SETS; i++) sb_fmt(b, "%s\"%s\":\"%s\"", i ? "," : "", g_set[i].key, g_set[i].value);
  sb_fmt(b, "},\"brands_here\":%s,\"brand_only\":%s,\"brand\":", brands_here() ? "true" : "false", g_brand_only ? "true" : "false"); sb_json(b, g_brand);
  sb_fmt(b, ",\"miles\":%s", LINK_LOAD(g_link->units_known) && g_link->speed == 1 ? "true" : "false");
  i = LINK_LOAD(g_link->nav_seq);
  sb_fmt(b, ",\"nav\":\"%s\"", !i ? "" : LINK_LOAD(g_link->nav_done) != i ? "waiting" : g_link->nav_ok ? "sent" : "refused");
  sb_fmt(b, ",\"car_use\":%u", g_use);
  sb_fmt(b, ",\"key_here\":\"%s\",\"key_try\":{\"key\":\"%s\",\"result\":\"%s\"},\"keys\":[", key_here(), g_try, g_try_result);
  for (i = 0; i < NEEDS_N; i++) {
    u32 k;
    for (k = 0; k < g_keys && !(st_eq(g_key[k].name, NEEDS[i].key) && g_key[k].value[0]); k++) {}
    sb_fmt(b, "%s{\"key\":\"%s\",\"where\":\"%s\",\"site\":\"%s\",\"have\":%s}", i ? "," : "", NEEDS[i].key, NEEDS[i].where, NEEDS[i].site, k < g_keys ? "true" : "false");
  }
  sb_str(b, "]");
  sb_fmt(b, ",\"car\":%s,\"known\":%s,\"gps\":\"%s\",\"name\":", g_car ? "true" : "false", g_lat != NOWHERE ? "true" : "false",
         !g_car ? "off" : g_gps_fix ? "ok" : LINK_LOAD(g_link->gps_state) == GPS_MISSING ? "missing" : pl_ticks() - g_gps_since > 30000u ? "none" : "waiting");
  sb_json(b, g_name); sb_str(b, ",\"sub\":"); sb_json(b, g_sub); sb_str(b, "}");
  pl_unlock();
}

#define ROAD 1.3                                       /* a road is about this much longer than the straight line */

typedef struct { const station *s; int m, east, north; u32 price, grade, when; } ranked;

/* what a fill there costs in all, in thousandths of the currency: the fuel for the tank, and what is burnt going there and back */
static double uses(void) { return is(SET_USE, "auto") ? g_use ? g_use / 10.0 : 8 : st_atof(g_set[SET_USE].value); }

static double fill_cost(const ranked *r)
{
  double litres = st_atof(g_set[SET_FILL].value), km = r->m / 1000.0 * ROAD * 2;
  return r->price * (litres + km * uses() / 100);
}

static int before(const ranked *a, const ranked *b, int by_price)
{
  if (by_price && a->price != b->price) return a->price && (!b->price || a->price < b->price);
  return a->m < b->m;
}

/* The stations with the chosen fuel. "nearest" is the nearest one that is not known to be closed. "cheapest" is the lowest
 * price within the radius, the nearer one of two that ask the same; not one that is closed or whose price is weeks old.
 * "best" is the one where a fill costs least with the drive counted; "saves" is how much less than at the nearest with a
 * price ("base"), below 0 when it costs more. */
void fuel_stations_json(st_buf *b)
{
  static ranked r[STATIONS_MAX];
  const source *lacking = 0;
  int only98 = is(SET_GRADE, "98"), diesel = look() == LOOK_DIESEL, priced, no98, by_price;
  u32 i, j, n = 0, within, now = pl_unix(), out = 0;
  int one_brand, near = -1, cheap = -1, sure = -1, base = -1, best = -1;
  pl_lock();
  choose(&lacking);
  priced = fits() && g_got != &OSM;
  one_brand = g_brand_only && priced && g_got->brands;      /* never where the brands are not known: nothing would be left */
  no98 = only98 && priced && !g_got->has98;           /* this source does not tell 98: 95 is shown, and said so */
  if (no98 || north_america()) only98 = 0;
  within = radius() * 1000;
  by_price = priced && is(SET_SORT, "price");
  for (i = 0; fits() && i < g_count; i++) {
    const station *s = &g_list[i];
    ranked k;
    if (one_brand && !(s->branded && same_brand(s->name, g_brand))) continue;
    k.s = s; k.grade = 95; k.when = s->w95;
    k.price = s->p95;
    if (only98 || (s->p98 && (!k.price || s->p98 < k.price))) { k.price = s->p98; k.grade = 98; k.when = s->w98; }
    if (diesel) k.grade = k.grade == 98 ? 2 : 1;       /* for the screen: premium diesel, diesel */
    if (priced && only98 && !k.price) continue;
    k.m = geo_metres(g_lat, g_lon, s->lat, s->lon, &k.east, &k.north);
    for (j = n++; j && before(&k, &r[j - 1], by_price); j--) r[j] = r[j - 1];
    r[j] = k;
  }
  for (i = 0; i < n; i++) {
    const station *s = r[i].s;
    int known = s->premium == PREMIUM_YES && (!only98 || priced || s->info[0] == '9');
    if (s->open == CLOSED_NOW) continue;
    if (near < 0 || r[i].m < r[near].m) near = (int)i;
    if (!priced && !charge() && known && (sure < 0 || r[i].m < r[sure].m)) sure = (int)i;
    if (!r[i].price || (r[i].when && now > r[i].when && now - r[i].when > STALE_S)) continue;
    if (base < 0 || r[i].m < r[base].m) base = (int)i;
    if ((u32)r[i].m > within) continue;
    if (best < 0 || fill_cost(&r[i]) < fill_cost(&r[best])) best = (int)i;
    if (cheap < 0 || r[i].price < r[cheap].price || (r[i].price == r[cheap].price && r[i].m < r[cheap].m)) cheap = (int)i;
  }
  sb_fmt(b, "{\"stamp\":%u,\"at\":%u,\"loaded\":%s,\"priced\":%s,\"no98\":%s,\"one_brand\":%s,\"diesel\":%s,\"aki\":%s,\"currency\":\"%s\",\"credit\":", g_stamp, g_at, fits() ? "true" : "false", priced ? "true" : "false", no98 ? "true" : "false", one_brand ? "true" : "false", diesel ? "true" : "false", north_america() ? "true" : "false", g_got ? g_got->currency : "");
  sb_json(b, g_got ? g_got->credit : "");
  sb_str(b, ",\"lacking\":"); sb_json(b, lacking ? lacking->name : "");
  sb_str(b, ",\"key\":"); sb_json(b, lacking ? lacking->key : "");
  sb_str(b, ",\"items\":[");
  for (i = 0; i < n; i++) {
    const station *s = r[i].s;
    int marked = (int)i == near || (int)i == cheap || (int)i == sure || (int)i == base || (int)i == best;
    if (!marked && ((u32)r[i].m > within || out >= LISTED)) continue;
    sb_str(b, out++ ? ",{\"name\":" : "{\"name\":"); sb_json(b, s->name);
    sb_str(b, ",\"addr\":"); sb_json(b, s->addr);
    sb_str(b, ",\"info\":"); sb_json(b, charge() ? s->info : "");
    sb_fmt(b, ",\"lat\":%d,\"lon\":%d", s->lat, s->lon);
    sb_fmt(b, ",\"m\":%d,\"east\":%d,\"north\":%d,\"price\":%u,\"grade\":%u,\"when\":%u", r[i].m, r[i].east, r[i].north, r[i].price, r[i].grade, r[i].when);
    sb_fmt(b, ",\"open\":%u,\"premium\":%s", (u32)s->open, s->premium == PREMIUM_YES && (!only98 || priced || s->info[0] == '9') ? "true" : "false");
    if (base >= 0 && r[i].price) { double d = fill_cost(&r[base]) - fill_cost(&r[i]); sb_fmt(b, ",\"saves\":%d", (int)(d + (d < 0 ? -0.5 : 0.5))); }
    sb_fmt(b, ",\"base\":%s,\"best\":%s", (int)i == base ? "true" : "false", (int)i == best ? "true" : "false");
    sb_fmt(b, ",\"nearest\":%s,\"cheapest\":%s,\"sure\":%s}", (int)i == near ? "true" : "false", (int)i == cheap ? "true" : "false", (int)i == sure ? "true" : "false");
  }
  sb_str(b, "]}");
  pl_unlock();
}
