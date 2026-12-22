// Beyond Earth for ESP-Mosaico - the living picture: camera, tilt and faces. Original code, MIT licence.
#include "mv_scene.h"
#include "be_art.h"
#include <stdatomic.h>

#define CAM_END  (ART_TOWN_W - ART_W)    // the camera moves between 0 and this
#define FACE_X   (MV_SCENE_W - ART_FACE * 2 - 14)
#define FACE_Y   10
#define TILT_FULL 0.34f                  // leaning by 20 degrees shows the end of the town
#define TILT_REST 0.05f                  // a hand is never quite still

static atomic_int s_drag;                // screen pixels not yet used
static atomic_int s_lean = ATOMIC_VAR_INIT(0);   // 1/1000, NO_TILT = off
#define NO_TILT 100000

void mv_scene_drag(int dx) { atomic_fetch_add(&s_drag, dx); }
void mv_scene_tilt(float lean) { atomic_store(&s_lean, (int)(lean * 1000)); }
void mv_scene_tilt_off(void) { atomic_store(&s_lean, NO_TILT); }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static int s_city = -1, s_focus = -1, s_focus_x = -1;
static float s_cam, s_home;              // left edge of the view; where it rests when the board is level
static bool s_free, s_dragged;           // the player looks around although a person is chosen; has dragged in this town
static uint32_t s_at;

static void person(int citizen, int x, int y)
{
    if (citizen == s_focus) s_focus_x = x;
    mv_person_drawn(citizen, x, y);
}

static int camera(const mv_view_t *v, uint32_t ms)
{
    uint32_t dt = ms - s_at;
    int drag = atomic_exchange(&s_drag, 0), lean = atomic_load(&s_lean);
    s_at = ms;
    bool jump = v->scene_city != s_city || dt > 1500;
    if (v->scene_city != s_city) { s_home = CAM_END / 2.0f; s_dragged = false; drag = 0; }
    s_city = v->scene_city;

    float off = 0;
    if (lean != NO_TILT) {
        float l = (float)lean / 1000;
        l = l > TILT_REST ? l - TILT_REST : l < -TILT_REST ? l + TILT_REST : 0;
        off = l * CAM_END / 2 / (TILT_FULL - TILT_REST);
    }
    if (drag) {
        if (v->focus >= 0) s_free = true;
        s_dragged = true;
        s_cam = clampf(s_cam - (float)drag / MV_SCENE_SCALE, 0, CAM_END);     // the picture sticks to the finger
        s_home = s_cam - off;
        return (int)(s_cam + 0.5f);
    }
    float to;
    if (v->focus >= 0 && !s_free) to = (float)(s_focus_x - ART_W / 2);
    else if (lean == NO_TILT && !s_dragged) {                                 // a slow walk through the town
        int t = (int)(ms % 64000) - 32000;
        to = (float)CAM_END * (float)(t < 0 ? -t : t) / 32000.0f;
    } else to = s_home + off;
    to = clampf(to, 0, CAM_END);
    s_cam = jump ? to : s_cam + (to - s_cam) * (dt > 300 ? 1.0f : (float)dt / 300.0f);
    return (int)(s_cam + 0.5f);
}

static void town(uint16_t *out, const be_game_t *g, const mv_view_t *v, uint32_t ms, int cam)
{
    mv_people_begin(v->scene_city, cam);
    art_town(out, g, v->scene_city, v->focus, ms, cam);
    mv_people_end();
}

void mv_scene_paint(const be_game_t *g, const mv_view_t *v, uint16_t *out, uint32_t ms)
{
    if (v->is_map) {
        s_city = -1;
        art_world(out, g, v->cur_kind == 0 ? v->sel_city : -1, v->cur_kind, ms);
        return;
    }
    art_person_hook = person;
    if (v->focus != s_focus) {
        if (v->focus < 0 && v->scene_city == s_city) s_home = s_cam;          // stay where the last person was
        s_focus = v->focus;
        s_focus_x = -1;
        s_free = false;
    }
    if (s_focus >= 0 && s_focus_x < 0) {                                      // find them first
        s_focus_x = ART_TOWN_W / 2;
        town(out, g, v, ms, 0);
    }
    town(out, g, v, ms, camera(v, ms));
    if (v->focus < 0) return;
    static uint16_t face[ART_FACE * ART_FACE];
    art_face(face, g, v->focus, ms);
    for (int y = 0; y < ART_FACE * 2; y++) {
        uint16_t *d = out + (FACE_Y + y) * MV_SCENE_W + FACE_X;
        const uint16_t *s = face + y / 2 * ART_FACE;
        for (int x = 0; x < ART_FACE * 2; x++) d[x] = s[x / 2];
    }
}
