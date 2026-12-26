# Beyond Earth for ESP-Mosaico

A living civilization game for Espressif's ESP-Mosaico (ESP32-S31, 480x480 touch AMOLED). Lead a nation from its first
towns to a base on Mars that can live on its own, and zoom from the world map down to one person.

**Author:** MOO ([Moo93Egy](https://github.com/Moo93egy))  
**Co-author:** Claude (Anthropic)

![Beyond Earth](assets/cover.png)

## Screenshots

Rendered on a PC with the game's own code, at the size of the board's screen.

| World map | Town by day | Town by night |
|---|---|---|
| ![World map](docs/screenshots/map.png) | ![Town by day](docs/screenshots/town.png) | ![Town by night](docs/screenshots/town-night.png) |

| A person | Great works | Mars |
|---|---|---|
| ![A person](docs/screenshots/person.png) | ![Great works](docs/screenshots/great-works.png) | ![Mars](docs/screenshots/mars.png) |

| The long winter | A question | Rivals |
|---|---|---|
| ![The long winter](docs/screenshots/winter.png) | ![A question](docs/screenshots/decision.png) | ![Rivals](docs/screenshots/rivals.png) |

## The game

- **World map**: four nations with borders, roads, ships and wars. Night crosses the map and the cities light up.
- **Towns** with day, night and weather, and people who live and work there. Meet them, help them, follow them, give
  them a title or send them to space.
- **Your choices**: aim science, pass laws, order buildings, answer questions that may come back years later.
- **Rivals** with faces and opinions: ask, offer, sign or threaten in 18 ways. They come to you too.
- **Ages**: winter, fever, golden years, trade, war drums and a rising sea change the world for years.
- **Eight ways to win**, and the world goes on after each.
- **Great works**: eight wonders that can each stand only once in the world. Your rivals want them too.
- **Space**: rockets, the Moon, and a colony on Mars.
- **Four eras** with their own words, art and story: Space Age, Age of Dragons, Age of Sail, After the Fall.
- Charts, families, heroes, achievements and a chronicle of your world.

The cities grow by themselves, so you can also just watch. The world is saved on the board. The game needs no account,
no network and no extra module.

## Controls

| Touch | Does |
|---|---|
| A city, the Moon or Mars on the map | picks it; touch it again, or its card, to visit |
| Open sea | lets go of the city; the card shows your realm |
| **Your realm** | goal, ways to win, sciences, great works, laws, treasury, rivals, charts, families, settings |
| A person in a town, the side arrows, or a swipe over the card | meets that person; their card opens their menu |
| Dragging a town, or tilting the board | looks around, the town is wider than the screen |
| The scene above an open menu, or the arrow at the top left | back |
| The arrows at the top right | game speed: pause, slow, normal, fast |
| **?** | help for this screen |

War, attacks, ending an alliance, evacuation and replacing a world older than a year need a second tap.

The AI button on the back pauses; hold it to sleep. POWER cuts the supply at once, so the game saves 15 seconds after
each order, every 2 minutes and on sleep.

If tilting moves the town the wrong way, set **Settings > Tilt to look around** to "reversed".

## Install

The board runs one app at a time. Before installing another one, open Vibe Mode and use **Develop > Save Current Build**
to keep the app that runs now.

To install your own build, put the board in Vibe Mode, connect it by USB and send it the `.irisfw` file with Espressif's
tools, see [esp-mosaico-utils](https://github.com/esp-mosaico/esp-mosaico-utils).

**Do not run `idf.py flash`.** It would replace the board's own bootloader.

## Build from source

Needs ESP-IDF 6.2 (built with v6.2-beta1), and a Python with
`third_party/esp-mosaico-utils/ESP-Iris/components/esp_iris/tools/requirements.txt` installed for the package.

```sh
git clone --recurse-submodules https://github.com/Moo93egy/esp-mosaico-beyond-earth
cd esp-mosaico-beyond-earth
idf.py --preview set-target esp32s31
ESP_IRIS_PYTHON=/path/to/python idf.py build system-update-bundle   # build/beyond_earth-system-update.irisfw
```

Tests on a PC (gcc, no board needed):

```sh
tests/run_host_tests.sh          # rules, older saves, scenes, random touches
tests/run_ui_tests.sh pictures/  # the real LVGL screens, a simulated finger, a picture of each screen
```

## Layout

| Folder | Contents |
|---|---|
| `main/game` | Simulation, eras and scenes, plain C |
| `main/mv_view.c`, `main/mv_scene.c` | Screens, touch navigation, camera and tilt, plain C |
| `main/mv_ui.c` | LVGL renderer and touch input |
| `main/main.c` | Board start-up, clock, saving, sound, vibration, sleep |
| `tests` | PC tests |
| `third_party` | Espressif's board support and tools, as submodules |

Core 0 runs the world and the texts, core 1 paints the scenes, and both share the last step of each picture. The game
logs a `perf:` line every 30 seconds with its speed, core load and free memory.

## Credits and licence

MIT, see `LICENSE`: code, pixel art, texts and sounds are original. There is also a version for the M5Stack Cardputer
Zero in [cardputer-zero-apps](https://github.com/Moo93egy/cardputer-zero-apps). Libraries and fonts keep their own
licences, see `THIRD_PARTY_NOTICES.md`.

This is an independent hobby project. It is not affiliated with Firaxis Games, 2K or their game "Sid Meier's
Civilization: Beyond Earth".
