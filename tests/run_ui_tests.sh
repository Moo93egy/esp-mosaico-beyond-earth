#!/bin/sh
# Runs the LVGL screens on a PC with a simulated finger and writes pictures of them.
#   run_ui_tests.sh [picture directory]
# Needs LVGL 9.5: build the firmware once (it downloads LVGL), or set LVGL_DIR.
set -e
PICS=$(mkdir -p "${1:-/tmp/beyond-earth-mosaico-pics}" && cd "${1:-/tmp/beyond-earth-mosaico-pics}" && pwd)
cd "$(dirname "$0")"
OUT=${TMPDIR:-/tmp}/beyond-earth-mosaico-tests
GAME=../main/game
LVGL=$(cd "${LVGL_DIR:-../managed_components/lvgl__lvgl}" && pwd)
CONF="-DLV_CONF_INCLUDE_SIMPLE -I$PWD -I$LVGL"
mkdir -p "$OUT/lv"
if [ ! -f "$OUT/liblvgl.a" ] || [ lv_conf.h -nt "$OUT/liblvgl.a" ]; then
    echo "building LVGL..."
    rm -f "$OUT/liblvgl.a"
    find "$LVGL/src" -name '*.c' | (cd "$OUT/lv" && xargs -P "$(nproc)" -n 24 gcc -O1 -w $CONF -c)
    ar rcs "$OUT/liblvgl.a" "$OUT"/lv/*.o
fi
gcc -O2 -g -Wall -Wno-format-truncation -fsanitize=address,undefined $CONF -I../main -I$GAME \
    $GAME/*.c ../main/mv_view.c ../main/mv_scene.c ../main/mv_art.c ../main/mv_ui.c test_ui.c \
    "$OUT/liblvgl.a" -lm -o "$OUT/test_ui"
"$OUT/test_ui" "$PICS"
