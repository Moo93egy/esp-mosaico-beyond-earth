#!/bin/sh
# Runs the game, save, scene and touch screen tests on a PC (gcc). No device needed.
set -e
cd "$(dirname "$0")"
OUT=${TMPDIR:-/tmp}/beyond-earth-mosaico-tests
GAME=../main/game
SIM="$GAME/be_sim.c $GAME/be_rival.c $GAME/be_age.c $GAME/be_era.c"
ART="$GAME/be_art.c $GAME/be_paint.c $GAME/be_scene.c $GAME/be_world.c $GAME/be_town.c $GAME/be_colony.c $GAME/be_title.c"
CC="gcc -O1 -g -Wall -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=undefined"
mkdir -p "$OUT"
# The four parts do not depend on each other, so they run at the same time; each one's output is printed whole.
sim() { $CC -I$GAME $SIM test_sim.c -o "$OUT/test_sim" && "$OUT/test_sim"; }
save() { $CC -I$GAME $SIM test_save.c -o "$OUT/test_save" && "$OUT/test_save" worlds-v4.bin worlds-v5.bin worlds-v7.bin; }    # worlds of 0.5, of 0.6 and of the Sticky version
art() { $CC -O2 -I../main -I$GAME $SIM $ART ../main/mv_view.c test_art.c -lm -o "$OUT/test_art" && "$OUT/test_art"; }
view() { $CC -O2 -I../main -I$GAME $SIM $ART ../main/mv_view.c ../main/mv_scene.c ../main/mv_art.c test_view.c -lm -o "$OUT/test_view" && "$OUT/test_view"; }
for t in sim save art view; do
    ( if $t; then echo ok > "$OUT/$t.result"; else echo failed > "$OUT/$t.result"; fi ) > "$OUT/$t.log" 2>&1 &
done
wait
bad=0
for t in sim save art view; do
    cat "$OUT/$t.log"
    [ "$(cat "$OUT/$t.result")" = ok ] || { echo "$t tests FAILED"; bad=1; }
done
exit $bad
