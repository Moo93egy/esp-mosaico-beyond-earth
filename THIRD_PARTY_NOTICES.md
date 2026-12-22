# Third-party notices

The game's own code, pixel art, texts and sounds are under the MIT licence (`LICENSE`). None of the parts below are
copied into this repository, except the DejaVu font. The build downloads the rest, or finds it in `third_party`.

| Component | Licence | Use |
|---|---|---|
| ESP-IDF | Apache 2.0 and others | system software |
| esp-mosaico-bsp and the Espressif components it uses | mostly Apache 2.0; codec and JPEG components under Espressif's own MIT-style licences | board support |
| Bosch BMM150 driver | BSD 3-Clause | part of the board support |
| ESP-Iris (in esp-mosaico-utils) | Apache 2.0 | USB management for Vibe Mode |
| Recovery component and host tools (in esp-mosaico-utils) | no licence stated yet by their maintainers, see `LICENSES.md` there | return to Vibe Mode, packaging |
| LVGL 9.5 | MIT | user interface |
| Montserrat and Font Awesome glyphs, as shipped in LVGL | SIL OFL 1.1 | text and symbols |
| TinyUSB | MIT | USB |
| FreeType, libpng, zlib, QOI | their own permissive licences | components of the board support's display adapter |
| DejaVu Sans (`assets/font.ttf`) | see `assets/font-LICENSE.txt` | name and description in Vibe Mode's list |
