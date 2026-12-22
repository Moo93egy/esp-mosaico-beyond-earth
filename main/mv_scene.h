// Beyond Earth for ESP-Mosaico - the living picture: camera, tilt and faces. Needs no LVGL.
#pragma once
#include "mv_view.h"

#define MV_SCENE_W 480
#define MV_SCENE_H 304
#define MV_SCENE_SCALE 2       // screen pixels for one art pixel
#define MV_SCENE_BYTES ((size_t)MV_SCENE_W * MV_SCENE_H * 2)

// Paints the map or town of v into out (MV_SCENE_W x MV_SCENE_H). Slow: call it from one task only, without the LVGL lock.
void mv_scene_paint(const be_game_t *g, const mv_view_t *v, uint16_t *out, uint32_t ms);

// How the player looks around in a town, which is wider than the screen. Safe from any task.
void mv_scene_drag(int dx);              // the finger moved this many screen pixels to the right
void mv_scene_tilt(float lean);          // -1..1, positive = right side down
void mv_scene_tilt_off(void);            // no tilt: the camera glides by itself until the first drag
