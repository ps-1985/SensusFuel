/* app.h - the fuel service: where the car is, the stations around it, the table of places, the address for the screen */
#pragma once
#include "util/util.h"
#include "link.h"

#define APP_ID "0x000000D6"
#define API_PORT 47146

extern char g_app[300], g_data[300];                  /* the app's folder and the one for its data, without a \ at the end */
extern link_block *g_link;

/* ---- places.c: the table made by tools/make-places.py. Positions in thousandths of a degree. --------- */
void places_init(const char *path);
int places_search(const char *text, st_buf *b, u32 most);              /* adds a JSON array; how many */
/* the nearest place, its country (two letters) and region, and how many km; -1: no table */
double places_near(int lat, int lon, char *name, u32 namecap, char *sub, u32 subcap, char cc[3], char *region, u32 regioncap);
int geo_metres(int lat, int lon, int lat2, int lon2, int *east, int *north);      /* millionths of a degree */
void places_tidy(void);                               /* gives the memory back when nobody has asked for a while */

/* ---- sources.c: who knows the prices where, and what their answers mean ------------------------------- */
#define NOWHERE 999999999                             /* a position that is not known */
#define STATIONS_MAX 600
#define STALE_S (14u * 86400u)                        /* a price older than this does not count as the cheapest */
enum { OPEN_UNKNOWN, OPEN_NOW, CLOSED_NOW };
enum { PREMIUM_UNKNOWN, PREMIUM_YES };                /* whether it has the fuel looked for: premium petrol, or diesel */
enum { LOOK_PETROL, LOOK_CHARGE, LOOK_DIESEL };       /* the numbers are in stations.dat */
typedef struct {
  u32 id;                                             /* the source's own, or made from it; 0: none */
  int lat, lon;                                       /* millionths of a degree */
  u32 p95, p98;                                       /* thousandths of the currency for a litre; 0: not known. Looking for diesel: ordinary and premium diesel */
  u32 w95, w98;                                       /* when each was reported; 0: the source gives only current ones */
  u8 open, premium, branded;                          /* branded: the name is that of a brand */
  char name[52], addr[84], info[44];
} station;
typedef struct { station *s; u32 n; int lat, lon; const char *brand; } stations;      /* lat, lon: the middle; the nearest are kept when there are too many, and in Italy those of the favourite brand; 0: none */

typedef struct {
  const char *id, *name, *cc, *region;                /* where it is for; region 0: the whole country */
  const char *host, *currency, *credit;
  const char *key;                                    /* its name in fuel-keys.txt; 0: needs none */
  u8 has98, brands;                                   /* brands: it says of which brand a station is */
  u32 fresh;                                          /* seconds until it is worth asking again */
} source;
extern const source OSM;
const source *source_for(const char *cc, const char *region);      /* 0: nobody has open prices there */
int source_fetch(const source *s, const char *key, int look, int north_america, u32 radius_km, stations *out, char *err, u32 errcap);      /* 0 ok */
int same_brand(const char *a, const char *b);         /* "AgipEni" is "Agip Eni" */
u32 iso_time(const char *s);                          /* "2026-12-22T06:01:37+00:00" -> seconds since 1970; 0: not a time */

/* ---- fuel.c ------------------------------------------------------------------------------------------ */
int fuel_get(const char *url_host, const char *path, const char *header, st_buf *b, char *err, u32 errcap);      /* for sources.c */
int fuel_post(const char *url_host, const char *path, const char *body, st_buf *b, char *err, u32 errcap);      /* the same, asked with a JSON text */
void fuel_start(const char *test_server);
void fuel_shown(void);                                /* the screen has just asked: somebody is looking */
void fuel_state_json(st_buf *b);
void fuel_stations_json(st_buf *b);
void fuel_brands_json(st_buf *b);                     /* the brands to choose a favourite from */
/* 0: done, else why not */
const char *fuel_set(const char *key, const char *value);
const char *fuel_online(int on);
const char *fuel_brand(const char *name);             /* the favourite brand */
const char *fuel_brand_only(int on);                  /* show no others, where the brands are known */
const char *fuel_place(const char *name, int lat, int lon);      /* thousandths of a degree, as the table has them */
const char *fuel_go(int lat, int lon);                /* one of the stations, millionths of a degree: to the car's navigation */
const char *fuel_follow_car(void);
const char *fuel_refresh(void);
const char *fuel_key(const char *name, const char *value);      /* a key typed on the screen; "" removes it */
const char *fuel_key_page(const char *name);          /* the screen asks for this one: a stick may bring it without a name */

int api_serve(u16 port);
int api_take_over(u16 port);                          /* 1: the service of another version ran, and ends */
