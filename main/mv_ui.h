// Beyond Earth for ESP-Mosaico - LVGL renderer and touch input for the screen model in mv_view.h.
#pragma once
#include "mv_scene.h"
#include "mv_view.h"
#include <stddef.h>

#define MV_W 480
#define MV_H 480

// Called from the LVGL task for every touch that means something. Keep it short: queue it.
typedef void (*mv_ui_input_cb_t)(const mv_input_t *in);

// All of these need the LVGL lock. Texts and the picture are separate: mv_ui_render places the texts, mv_scene_paint
// paints the picture without the lock and mv_ui_scene shows it.
void mv_ui_splash(uint16_t *title);                        // title: MV_SCENE_BYTES are enough, art_title fills it
void mv_ui_splash_changed(void);                           // after painting the title again
void mv_ui_create(uint16_t *scene, mv_ui_input_cb_t cb);   // scene: MV_SCENE_BYTES, 64-byte aligned
uint16_t *mv_ui_scene(uint16_t *scene);                    // show this picture now, returns the one before: it is free
void mv_ui_render(const be_game_t *g, const mv_view_t *v, const mv_nav_t *nav);
void mv_ui_toast(const char *msg);
void mv_ui_tick(void);                                     // hides old toasts
void mv_ui_report(const char *text);                       // NULL closes it
bool mv_ui_report_open(void);
void mv_ui_black(bool on);                                 // black touchable cover while asleep
