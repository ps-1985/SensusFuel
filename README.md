# Fuel for the Sensus

Finds premium petrol or diesel around the car on the Volvo Sensus head unit (IHU, Windows Embedded Compact 7 with Qt 5.1), and marks **the cheapest** and **the nearest**. It also finds chargers.

**0.2.0-it** adds Italy and, there, a favourite brand; neither has been tried in a car yet. **0.1.4** adds diesel, which has not been tried in a car yet. 0.1.2-beta was tested in a car with software 3.2, where sending a station to the built-in navigation works. Not confirmed yet: whether the average consumption really comes from the car. It is also built for software 3.0, but nobody has tried it there.

> [!CAUTION]
> Unofficial software can damage the head unit; you use this at your own risk. Do not use it while driving.

## New in this fork: Italy, and a favourite brand

A fork of [nis057489/SensusFuel](https://github.com/nis057489/SensusFuel) 0.1.4. These changes are on the branch `italia`. **Not tried in a car yet**, only on a PC and in an ARM emulator.

| Prices in Italy | Only the favourite brand |
|---|---|
| <img src="docs/screenshots/italy.png" alt="The cheapest and the nearest petrol in Milan, of all brands, with the box Only Agip Eni not ticked" width="360"> | <img src="docs/screenshots/only-eni.png" alt="The same with the box ticked: only Agip Eni stations are listed" width="360"> |
| **In the settings** | **Choosing the brand** |
| <img src="docs/screenshots/brand-settings.png" alt="The favourite brand with a button to change it, and the box Show only my favourite brand" width="360"> | <img src="docs/screenshots/brands.png" alt="The list of brands, with how many stations of each are around" width="360"> |

Taken on a PC, with real prices for Milan from Osservaprezzi on 30 December 2026.

**Prices in Italy**, from [Osservaprezzi carburanti](https://carburanti.mise.gov.it/) of the ministry (MIMIT), without a key:

* Petrol, petrol of 98 octane and more, diesel and premium diesel. HVO diesel is left out, as not every car may have it.
* The price is the lower of self-service and served, and the app says which.
* A price below two thirds of what is usual around there is taken for a slip and not shown.
* The service gives no street, and looks no farther than 10 km. For 25 km the app asks seven times, which covers all within 20 km and most of the rest.

**A favourite brand**, in Italy only, where the brands are known:

* Tick **Only Agip Eni** above the list, or **Show only my favourite brand** in Settings. The cheapest, the nearest and the best value are then those of that brand.
* **Settings**, **Favourite brand**, **Change** chooses another: the large ones, and what else there is around.
* It is off as it comes, with Agip Eni as the favourite. The app remembers both.

To install it with Homebrew, add the repository [`ps-1985/lysview`](https://github.com/ps-1985/lysview).

## Screenshots

| Full screen | Half screen |
|---|---|
| <img src="docs/screenshots/full.png" alt="The cheapest and the nearest premium fuel around Perth, and whether the drive is worth it" width="360"> | <img src="docs/screenshots/half.png" alt="The same on the half screen" width="360"> |
| **Diesel** | **Sending a station to the navigation** |
| <img src="docs/screenshots/diesel.png" alt="The cheapest and the nearest diesel, and which of them is premium diesel" width="360"> | <img src="docs/screenshots/navigate.png" alt="The app asks before it sends a destination" width="360"> |
| **Settings** | |
| <img src="docs/screenshots/settings.png" alt="Search radius, consumption, usual fill and keys" width="360"> | |

Taken on a PC, with real prices for Perth from FuelWatch. The consumption of 8.4 L/100 km is made up.

## What it does

* Petrol is premium only: 95 octane (RON) or more, or 98 only. In North America: 91 (AKI) or more. Regular petrol and E10 are never shown as premium.
* **Diesel**: ordinary and premium diesel, whichever is cheaper at a station, and it says which. France, Austria and Germany have one price for diesel. Pumps for lorries on the map do not count.
* **CHEAPEST** is the lowest price within 5, 10 or 25 km. Stations that are closed and prices older than 14 days do not count.
* **NEAREST** is the nearest station that is not known to be closed. Distances are in a straight line, not by road.
* **BEST VALUE** is where a fill costs least once the fuel for the drive there and back is counted. The app says whether the cheapest is worth the drive, and how much it saves against the nearest. You can set your car's consumption and your usual fill (40 L). Until you do, the app asks the trip computer for its average, and assumes 8 L/100 km when it gets none. Reading it from the car is not confirmed to work: Settings shows "From the trip computer" when it does.
* Tap a station to send it to the car's **built-in navigation**. It asks first. CarPlay and Android Auto offer no way in for that.
* Follows the car, or looks around a town you choose

## Where it has prices

| Where | Source | Key | Tried with the real source |
|---|---|---|---|
| France | Prix des carburants | none | yes |
| Austria | E-Control (95 and diesel, the ten nearest stations) | none | yes |
| Italy | [Osservaprezzi carburanti](https://carburanti.mise.gov.it/) of the ministry (MIMIT) | none | yes |
| Western Australia | FuelWatch | none | yes |
| Germany | [Tankerkönig](https://creativecommons.tankerkoenig.de/) (E5 and diesel) | free | no, only against a stand-in |
| Queensland | [Fuel Prices QLD](https://www.fuelpricesqld.com.au/) | free | no, only against a stand-in |
| South Australia | the same system as Queensland's | free | no, only against a stand-in |
| everywhere else | OpenStreetMap | none | yes: stations only, **no prices**, so nothing is called the cheapest |

More about Italy is [above](#new-in-this-fork-italy-and-a-favourite-brand).

On the map only some stations say which octanes they sell. The others are shown as "Premium not confirmed" or "Diesel not confirmed".

**Adding a key** takes one of these. The app tries it at once and says whether it works.

* **On the screen:** tap "Prices here need a free key", or open Settings, and type it.
* **With a USB stick:** save the key, or the whole email it came in, as `fuel-key.txt` on the stick, and plug it in while the app says that it needs one. Any `.txt` with "key" or "token" in its name will do. For several at once, name them:

      qld = your-token
      de = your-key
      sa = your-token

<img src="docs/screenshots/key.png" alt="The page for typing a key, with its keyboard" width="360">

The app keeps the keys in its own folder on the unit, where other homebrew apps can read them too. They are never in its log.

## Privacy

The app asks before it goes online. The services get the area looked in, rounded to about 1 km (FuelWatch, Queensland and South Australia not even that).

## Building

    pip install ziglang
    python build.py all            the service for the PC, and build/pkg for the unit
    python build.py car <XX>       build/car/*.vbf; XX = two capital letters, higher every time (FUEL_PART=<number> for another Gracenote part)
    python tools/preview.py        try it on the PC with real prices (needs PySide6)

Tests: `tests/test_service.py`, `tests/test_screens.py` (PySide6), and with the internet `tests/test_live.py` and `tests/emulate.py`, which runs the unit's own ARM program (unicorn, pefile; `CPU=A9` as on a 3.0, `CPU=A15` as on a 3.2). Another source of prices goes into `core/sources.c`. [docs/technical.md](docs/technical.md) has the rest.

## Licences

Made from [Weather for Sensus](https://github.com/aaayd/SensusWeather) by aaayd, and under the same licence: PolyForm Noncommercial 1.0.0, `LICENSE.md`. All of it: [THIRD-PARTY.md](THIRD-PARTY.md).
Required Notice: Copyright (c) 2026 aaayd (https://github.com/aaayd)
