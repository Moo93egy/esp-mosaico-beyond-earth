// Runs the real LVGL screens on a PC. A simulated finger touches the 480x480 glass by coordinates,
// the test checks where that leads and writes every screen as a PPM picture into the given directory.
#include "be_art.h"
#include "mv_scene.h"
#include "mv_ui.h"
#include "lvgl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static be_game_t g;
static mv_nav_t nav;
static mv_view_t v;
LV_ATTRIBUTE_MEM_ALIGN static uint16_t s_fb[MV_W * MV_H], s_pic[2][MV_SCENE_W * MV_SCENE_H];
static uint16_t *s_back = s_pic[1];
static const char *s_dir;
static uint32_t s_ms = 6000;                     // bright morning
static int s_x, s_y, s_down, s_inputs, s_report_taps;

static uint32_t tick(void) { return s_ms; }
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) { (void)a; (void)px; lv_display_flush_ready(d); }
static void finger(lv_indev_t *i, lv_indev_data_t *d)
{
    (void)i;
    d->point.x = s_x; d->point.y = s_y;
    d->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void on_input(const mv_input_t *in)
{
    s_inputs++;
    if (in->kind == MV_IN_OVERLAY) { s_report_taps++; return; }
    mv_input(&nav, &g, in);
}
static void run(int ms)
{
    for (int t = 0; t < ms; t += 5) { s_ms += 5; lv_timer_handler(); }
}
static void draw(void)
{
    mv_build(&nav, &g, &v);
    mv_ui_render(&g, &v, &nav);
    if (v.is_map || v.is_scene) {                // what the painting task does on the board
        mv_scene_paint(&g, &v, s_back, s_ms);
        s_back = mv_ui_scene(s_back);
    }
    run(40);
}
static void drag(int x0, int y0, int x1, int y1)
{
    s_x = x0; s_y = y0; s_down = 1; run(40);
    for (int i = 1; i <= 8; i++) { s_x = x0 + (x1 - x0) * i / 8; s_y = y0 + (y1 - y0) * i / 8; run(20); }
    s_down = 0; run(500);
    draw();
}
static void touch(int x, int y) { drag(x, y, x, y); }
static void picture(const char *name)
{
    static int n;
    char path[300];
    mv_ui_tick();
    run(40);
    if (!s_dir) return;
    snprintf(path, sizeof(path), "%s/%02d_%s.ppm", s_dir, n++, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); fails++; return; }
    fprintf(f, "P6\n%d %d\n255\n", MV_W, MV_H);
    for (int i = 0; i < MV_W * MV_H; i++) {
        uint16_t c = s_fb[i];
        uint8_t p[3] = { (uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31) };
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}
static void open_screen(int scr, int arg)
{
    nav.depth = 1; nav.scr[1] = (mv_screen_t)scr; nav.arg[1] = (int16_t)arg; nav.sel[1] = -1;
    nav.armed_act = 0;
    draw();
}
// finds the row on the glass by its text, as the player does
static bool row_at(lv_obj_t *o, const char *text, int *x, int *y)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    if (lv_obj_check_type(o, &lv_label_class) && !strncmp(lv_label_get_text(o), text, strlen(text))) {
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        *x = (a.x1 + a.x2) / 2; *y = (a.y1 + a.y2) / 2;
        return true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) if (row_at(lv_obj_get_child(o, (int32_t)i), text, x, y)) return true;
    return false;
}
static void touch_text(const char *text)
{
    int x = 0, y = 0;
    bool found = row_at(lv_screen_active(), text, &x, &y);
    if (!found || y < 0 || y >= MV_H) { printf("  \"%s\" is not on the glass (y %d)\n", text, y); fails++; return; }
    touch(x, y);
}
// touch targets a finger can hit, and nothing cut off at the sides
static void check_sizes(lv_obj_t *o)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && o != lv_screen_active() && (lv_area_get_width(&a) < 56 || lv_area_get_height(&a) < 54)) {
        printf("  small touch target %dx%d at %d,%d on screen %d\n", (int)lv_area_get_width(&a), (int)lv_area_get_height(&a), (int)a.x1, (int)a.y1, v.screen);
        fails++;
    }
    if (a.x1 < 0 || a.x2 >= MV_W) { printf("  off the side: %d..%d on screen %d\n", (int)a.x1, (int)a.x2, v.screen); fails++; }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) check_sizes(lv_obj_get_child(o, (int32_t)i));
}
static void shot(const char *name) { draw(); check_sizes(lv_screen_active()); picture(name); }

int main(int argc, char **argv)
{
    s_dir = argc > 1 ? argv[1] : NULL;
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(MV_W, MV_H);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_buffers(d, s_fb, NULL, sizeof(s_fb), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, finger);

    art_title(s_pic[0], 5000); mv_ui_splash(s_pic[0]); picture("splash");
    be_init(&g, 5); mv_init(&nav);
    for (int i = 0; i < 160; i++) { be_step(&g); g.decision = 0; }
    g.ach_new = 0;
    mv_ui_create(s_pic[0], on_input);
    shot("help");
    touch(240, 240); CHECK(!nav.help_open);
    shot("map");

    int home = -1;
    for (int i = 0; i < BE_CITIES && home < 0; i++) if (g.city[i].used && g.city[i].owner == BE_PLAYER) home = i;
    int cx = (g.city[home].x * 8 + 4) * 2, cy = (g.city[home].y * 8 + 4) * 2 + 56;
    touch(cx + 20, cy - 15);                     // a finger is never exact
    CHECK(v.sel_city == home); shot("map_city");
    touch(cx, cy); CHECK(v.screen == MV_TOWN);
    if (nav.help_open) touch(240, 240);
    shot("town");
    int before = s_inputs;
    drag(360, 200, 120, 205); CHECK(v.focus < 0 && s_inputs == before);     // dragging the town looks around
    shot("town_dragged");
    drag(330, 420, 200, 420); CHECK(v.focus >= 0 && s_inputs == before + 1);   // a swipe on the card is one step, not also a tap
    shot("person");
    int first = v.focus;
    touch(440, 420); CHECK(v.focus != first);    // arrow
    touch(40, 420); CHECK(v.focus == first);
    drag(200, 420, 330, 420); CHECK(v.focus < 0);   // swiping the card works too
    drag(300, 420, 240, 420); CHECK(v.focus == first);   // a slow short swipe is still a swipe
    drag(300, 150, 305, 280); CHECK(v.focus == first && v.screen == MV_TOWN);   // up and down does nothing
    touch(440, 420);
    touch(240, 420); CHECK(v.screen == MV_PERSON_MENU); shot("person_menu");
    touch(240, 80); CHECK(v.screen == MV_TOWN);  // the scene above the sheet closes it
    drag(200, 420, 330, 420); drag(200, 420, 330, 420); CHECK(v.focus < 0);
    touch(240, 420); CHECK(v.screen == MV_CITY_MENU); shot("city_menu");
    touch(36, 28); touch(36, 28); CHECK(v.screen == MV_WORLD);

    touch(426, 420); CHECK(v.screen == MV_REALM && v.tab == 0); shot("realm_goal");
    touch(180, 84); CHECK(v.tab == 1); shot("realm");
    touch(300, 84); CHECK(v.tab == 2); shot("rivals");
    int8_t tab = (int8_t)v.tab;
    drag(240, 440, 240, 200); CHECK(v.screen == MV_REALM && v.tab == tab);     // dragging scrolls and orders nothing
    touch(410, 84); CHECK(v.tab == 3); shot("more");
    drag(240, 420, 240, 180); touch_text("Settings"); CHECK(v.screen == MV_SETTINGS); shot("settings");
    int vib = nav.haptic; drag(240, 300, 240, 290); touch_text("Vibration"); CHECK(nav.haptic != vib);
    drag(240, 420, 240, 160); picture("settings_scrolled");
    touch(36, 28); CHECK(v.screen == MV_REALM && v.tab == 3);
    touch(372, 28); CHECK(nav.speed == 3);

    open_screen(MV_RIVAL, 1); shot("rival");
    for (int q = 0; q < BE_G_COUNT; q++) {
        static const char *const names[BE_G_COUNT] = { "talk_ask", "talk_offer", "talk_treaties", "talk_war" };
        open_screen(MV_DEAL, 1 | q << 2); shot(names[q]);
    }
    int war = g.nation[0].war;
    touch_text("Declare war"); CHECK(g.nation[0].war == war); shot("confirm_war");
    touch_text("Declare war"); CHECK(g.nation[0].war != war); shot("war");
    open_screen(MV_WAYS, 0); shot("ways_to_win");

    g.nation[0].gold = g.nation[0].metal = 3000;
    open_screen(MV_RESEARCH, 0); shot("science");
    open_screen(MV_LAWS, 0); shot("laws");
    open_screen(MV_BUILD, home); shot("build");
    open_screen(MV_WORKS, MV_ANY_CITY); shot("great_works");
    drag(240, 420, 240, 200); shot("great_works_2");
    open_screen(MV_FAMILIES, 0); shot("families");
    open_screen(MV_CHART, 0); shot("chart_people");
    touch(180, 84); CHECK(v.chart == 2); shot("chart_army");
    s_ms = 92000; nav.depth = 0; draw(); shot("map_night");
    open_screen(MV_TOWN, home); shot("town_night");
    s_ms = 200000;
    nav.battery = 14; nav.has_tilt = true;
    open_screen(MV_TOWN, home); shot("battery_low");
    open_screen(MV_SETTINGS, 0); drag(240, 420, 240, 200); shot("settings_2");
    nav.battery = -1;

    open_screen(MV_CONFIRM_NEW, 0); shot("new_world");
    open_screen(MV_CHRONICLE, 0); shot("chronicle");
    open_screen(MV_ACHIEVEMENTS, 0); shot("achievements");
    open_screen(MV_HELP, 0); shot("how_to_play");
    for (int s = 0; s < MV_SCREEN_COUNT; s++) {
        lv_point_t p;
        lv_text_get_size(&p, mv_help_text(s), &lv_font_montserrat_22, 0, 0, MV_W - 84, LV_TEXT_FLAG_NONE);
        CHECK(p.y <= MV_H - 48 - 24 - 44);
    }

    be_city_t *c = NULL;
    int col = 0;
    for (; col < BE_CITIES && !c; col++) if (!g.city[col].used) { c = &g.city[col]; break; }
    memset(c, 0, sizeof(*c));
    c->used = 1; c->site = BE_SITE_MARS; snprintf(c->name, BE_NAME, "Red Harbour");
    c->lvl[BE_B_HABITAT] = 3; c->lvl[BE_B_OXYGEN] = 2; c->lvl[BE_B_SOLAR] = 2; c->lvl[BE_B_ICE] = 1; c->lvl[BE_B_GREENHOUSE] = 1;
    c->pop = 22; c->o2 = 100; c->water = 60; c->happy = 70; c->health = 80;
    g.mars_city = (uint8_t)(col + 1);
    open_screen(MV_TOWN, col); shot("mars");
    open_screen(MV_COLONY, col); shot("colony");
    for (int i = 0; i < 4000 && !g.decision; i++) be_step(&g);
    CHECK(g.decision);
    nav.depth = 0; shot("decision");
    CHECK(v.screen == MV_DECISION);
    // every question: both answers can be touched without scrolling
    int longest = 0;
    for (int e = 0; e < BE_ERA_COUNT; e++)
        for (int k = 1; k < BE_D_COUNT; k++)
            for (int a = 1; a < (k == BE_D_PLOT ? BE_CHAPTERS : k == BE_D_AGE ? BE_AGE_COUNT : 2); a++) {
                g.era = (uint8_t)e; g.decision = (uint8_t)k; g.d_a = (uint8_t)a; g.d_b = 1;
                if (k == BE_D_ECHO) g.ext.echo[a].kind = BE_E_WEDDING;
                draw();
                int x, y;
                CHECK(v.n_rows == 2 && row_at(lv_screen_active(), v.rows[1].text, &x, &y));
                if (y > longest) longest = y;
                if (y > 446) { printf("  answer at y %d: era %d, question %d, %s\n", y, e, k, v.body); fails++; }
                if (!e && (k == BE_D_AGE || k == BE_D_WEDDING || k == BE_D_FLOOD || k == BE_D_PLOT) && a < 3) { char b[32]; snprintf(b, sizeof(b), "question_%d_%d", k, a); shot(b); }
            }
    printf("lowest answer at y %d\n", longest);
    g.era = 0; g.decision = 0;
    for (int e = 1; e < BE_END_COUNT; e++) {
        g.ext.ended = 1; g.ext2.ending = (uint8_t)e; draw();
        int x, y;
        CHECK(v.screen == MV_ENDING && row_at(lv_screen_active(), "Begin a new world", &x, &y));
        if (y > 456) { printf("  ending %d: button at y %d\n", e, y); fails++; }
        if (e == BE_END_UNION || e == BE_END_STARS) { char b[32]; snprintf(b, sizeof(b), "ending_%d", e); shot(b); }
    }
    g.ext.ended = 2;
    // the ages, on the map and in a town
    for (int a = 1; a < BE_AGE_COUNT; a++) {
        char b[32];
        g.ext4.age = (uint8_t)a; g.ext4.age_left = 90; g.month = 6; if (a == BE_AGE_SEAS) g.ext4.sea = 10;
        nav.depth = 0; s_ms = 6000; snprintf(b, sizeof(b), "age_%d_map", a); shot(b);
        s_ms = 6000; open_screen(MV_TOWN, home); snprintf(b, sizeof(b), "age_%d_town", a); shot(b);
    }
    g.ext4.age = 0; g.ext4.sea = 0;
    g.ext.battle[0] = (be_battle_t){ 1, (uint8_t)home, 1, 3 }; g.ext.burn[home] = 4;
    nav.depth = 0; s_ms = 6000; shot("battle_map"); open_screen(MV_TOWN, home); shot("burning_town");
    g.game_over = 1; nav.depth = 0; shot("game_over"); g.game_over = 0;

    mv_ui_report("While you rested\n12 years 4 months passed.\nPeople +1200\nNew chronicle entries: 31\n\nAda: food 80, health 91");
    run(40); CHECK(mv_ui_report_open()); picture("report");
    before = s_report_taps; s_x = 240; s_y = 200; s_down = 1; run(60); s_down = 0; run(60); CHECK(s_report_taps == before + 1);
    mv_ui_report(NULL);
    mv_ui_black(true); run(40);
    int lit = 0;
    for (int i = 0; i < MV_W * MV_H; i++) lit += s_fb[i] != 0;
    CHECK(lit == 0);                             // asleep: every pixel off
    before = s_report_taps; s_down = 1; run(60); s_down = 0; run(60); CHECK(s_report_taps == before + 1);
    mv_ui_black(false);
    printf(fails ? "%d FAILURES\n" : "touch screen tests passed\n", fails);
    return fails != 0;
}
