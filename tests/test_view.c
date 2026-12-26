// Host tests for the touch screens: random touches everywhere, then the paths a player takes.
#include "mv_view.h"
#include "mv_scene.h"
#include "be_art.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static be_game_t g;
static mv_nav_t nav;
static mv_view_t v;
static uint16_t art[ART_OUT_W * ART_OUT_H];

static uint32_t s_ms;
static bool s_quick;                             // paint only some of the pictures
static void look(void)
{
    mv_build(&nav, &g, &v);
    static unsigned n;
    if (v.is_scene && (!s_quick || n++ % 8 == 0)) mv_scene_paint(&g, &v, art, s_ms += 33);
}
static void touch(int kind, int a, int b)
{
    mv_input_t in = { (uint8_t)kind, (uint8_t)v.screen, (int16_t)a, (int16_t)b };
    mv_input(&nav, &g, &in);
    look();
}
static int find(const char *text)
{
    for (int i = 0; i < v.n_rows; i++)
        if (v.rows[i].kind == MV_ROW_ACTION && !strncmp(v.rows[i].text, text, strlen(text))) return i;
    printf("  no row \"%s\" on screen %d\n", text, v.screen);
    fails++;
    return 0;
}
static void tap(const char *text) { int i = find(text); touch(MV_IN_ROW, v.rows[i].act, v.rows[i].arg); }
static void open_screen(int scr, int arg)
{
    nav.depth = 1; nav.scr[1] = (mv_screen_t)scr; nav.arg[1] = (int16_t)arg; nav.sel[1] = -1;
    nav.armed_act = 0;
    look();
}
static bool speaks_buttons(const char *s)
{
    static const char *const bad[] = { "OK:", "OK ", " OK", "UP", "DOWN", "Press OK", "Hold ", "Enter", "Esc", "Arrow", "Left /", "Up /", "any key" };
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) if (strstr(s, bad[i]) && !strstr(s, "Hold it") && !strstr(s, "Hold: sleep") && !strstr(s, "Hold seven") && !strstr(s, "Hold a ") && !strstr(s, "Aerie Hold")) return true;
    return false;
}

static void random_touches(void)
{
    int seen[MV_SCREEN_COUNT] = { 0 };
    be_init(&g, 99); mv_init(&nav); look();
    srand(7);
    s_quick = true;
    for (int i = 0; i < 100000 && fails < 10; i++) {
        int k = rand() % 100;
        if (k < 55 && v.n_rows) { const mv_row_t *r = &v.rows[rand() % v.n_rows]; touch(MV_IN_ROW, r->act, r->arg); }
        else if (k < 72) touch(MV_IN_SCENE, rand() % 260 - 10, rand() % 170 - 7);
        else if (k < 80) touch(MV_IN_CARD, 0, 0);
        else touch(MV_IN_REALM + rand() % (MV_IN_OVERLAY + 2 - MV_IN_REALM), rand() % 6 - 1, 0);
        if (nav.cmd == MV_CMD_NEW) be_init_world(&g, (uint32_t)i, nav.new_opt[0], nav.new_opt[1], nav.new_opt[2]);
        nav.cmd = MV_CMD_NONE;
        if (i % 7 == 0) be_step(&g);
        if (rand() % 150 == 0) { nav.depth = rand() % 2; nav.scr[1] = MV_REALM; nav.arg[1] = (int16_t)(rand() % 4); }   // or it stays among the people for ever
        mv_build(&nav, &g, &v);
        seen[v.screen]++;
        CHECK(v.n_rows <= MV_ROWS);
        CHECK(nav.depth >= 0 && nav.depth < MV_DEPTH - 1);
        CHECK(v.can_back || nav.depth == 0 || v.screen == MV_DECISION || v.screen == MV_GAMEOVER || v.screen == MV_ENDING);
        CHECK(v.focus < 0 || (g.cit[v.focus].used && g.cit[v.focus].city == v.scene_city));
        if (v.screen == MV_DECISION || v.screen == MV_GAMEOVER || v.screen == MV_ENDING) {   // no way back, so there must be something to tap
            int n = 0;
            for (int r = 0; r < v.n_rows; r++) n += v.rows[r].kind == MV_ROW_ACTION;
            CHECK(n > 0);
        }
        for (int r = 0; r < v.n_rows; r++)
            if (speaks_buttons(v.rows[r].hint) || speaks_buttons(v.rows[r].text)) { printf("  button words: %s | %s\n", v.rows[r].text, v.rows[r].hint); fails++; }
        for (int r = 0; r < 4 && (v.is_map || v.is_scene); r++) if (speaks_buttons(v.info[r])) { printf("  button words: %s\n", v.info[r]); fails++; }
    }
    s_quick = false;
    printf("random touches, screens seen:");
    for (int s = 0; s < MV_SCREEN_COUNT; s++) printf(" %d:%d", s, seen[s]);
    printf("\n");
    static const int must[] = { MV_WORLD, MV_TOWN, MV_CITY_MENU, MV_PERSON_MENU, MV_REALM, MV_RIVAL, MV_CHRONICLE, MV_SETTINGS,
                                MV_HELP, MV_CONFIRM_NEW, MV_DECISION, MV_PERSON_DECIDE, MV_RESEARCH, MV_LAWS, MV_BUILD, MV_WORKS, MV_CHART, MV_FAMILIES, MV_DEAL, MV_WAYS, MV_RUNS };
    for (unsigned i = 0; i < sizeof(must) / sizeof(must[0]); i++) CHECK(seen[must[i]] > 0);
}

static void map_and_town(void)
{
    be_init(&g, 5); mv_init(&nav); s_ms = 6000; look();   // morning: people are out
    CHECK(v.is_map && v.help[0] && nav.help_open);                  // the first visit explains the map
    touch(MV_IN_SCENE, 60, 40); CHECK(!v.help[0] && v.sel_city < 0); // that touch only closes the help
    touch(MV_IN_HELP, 0, 0); CHECK(v.help[0]);
    touch(MV_IN_HELP, 0, 0); CHECK(!v.help[0]);
    nav.help_seen = ~0u;
    // every city can be picked by touching its picture, a second touch opens it
    int n = 0;
    for (int i = 0; i < BE_CITIES; i++) {
        if (!g.city[i].used || g.city[i].site != BE_SITE_EARTH) continue;
        n++;
        touch(MV_IN_SCENE, g.city[i].x * 8 + 4, g.city[i].y * 8 + 4);
        CHECK(v.screen == MV_WORLD && v.sel_city == i && v.info[0][0]);
        touch(MV_IN_SCENE, g.city[i].x * 8 + 6, g.city[i].y * 8 + 1);
        CHECK(v.screen == MV_TOWN && v.scene_city == i);
        touch(MV_IN_BACK, 0, 0); CHECK(v.screen == MV_WORLD && v.sel_city == i);
    }
    CHECK(n >= 4);
    int x = 0, y = 0, far = 0;                                      // the emptiest spot lets go of the city
    for (int j = 0; j < ART_H; j++)
        for (int i = 0; i < ART_W; i++) {
            int d = 1 << 30;
            for (int c = 0; c < BE_CITIES; c++) if (g.city[c].used) {
                int dx = g.city[c].x * 8 + 4 - i, dy = g.city[c].y * 8 + 3 - j;
                if (dx * dx + dy * dy < d) d = dx * dx + dy * dy;
            }
            if (d > far) { far = d; x = i; y = j; }
        }
    touch(MV_IN_SCENE, x, y); CHECK(v.sel_city < 0 && v.cur_kind == 1);
    touch(MV_IN_CARD, 0, 0); CHECK(v.screen == MV_REALM && v.tab == 0);
    for (int t = 3; t >= 0; t--) { touch(MV_IN_TAB, t, 0); CHECK(v.screen == MV_REALM && v.tab == t && v.n_rows > 0); }
    touch(MV_IN_BACK, 0, 0); CHECK(v.screen == MV_WORLD);
    touch(MV_IN_REALM, 0, 0); CHECK(v.screen == MV_REALM);
    nav.depth = 0; look();

    // town: swipe through everybody and back to the whole town
    int home = -1;
    for (int i = 0; i < BE_CITIES && home < 0; i++) if (g.city[i].used && g.city[i].owner == BE_PLAYER) home = i;
    open_screen(MV_TOWN, home); CHECK(v.is_scene && v.focus < 0 && v.n_people > 0);
    int people = v.n_people;
    for (int i = 0; i < people; i++) { touch(MV_IN_NEXT, 0, 0); CHECK(v.focus >= 0); }
    touch(MV_IN_NEXT, 0, 0); CHECK(v.focus < 0);
    touch(MV_IN_PREV, 0, 0); CHECK(v.focus >= 0);
    touch(MV_IN_NEXT, 0, 0); CHECK(v.focus < 0);
    // touch somebody in the street, then touch them again for their menu
    int who = -1, px = 0, py = 0;
    for (int i = 0; i < BE_CITIZENS && who < 0; i++) if (mv_person_pos(i, &px, &py)) who = i;
    CHECK(who >= 0);
    touch(MV_IN_SCENE, px, py - 5); CHECK(v.focus >= 0);
    who = v.focus; CHECK(mv_person_pos(who, &px, &py));
    touch(MV_IN_SCENE, px, py - 5); CHECK(v.screen == MV_PERSON_MENU && v.scene_menu && v.focus == who);
    touch(MV_IN_SCENE, 60, 5); CHECK(v.screen == MV_TOWN && v.focus == who);   // outside the sheet closes it
    touch(MV_IN_CARD, 0, 0); CHECK(v.screen == MV_PERSON_MENU);
    touch(MV_IN_BACK, 0, 0);
    touch(MV_IN_SCENE, 0, 0); CHECK(v.focus < 0);
    touch(MV_IN_CARD, 0, 0); CHECK(v.screen == MV_CITY_MENU && v.scene_menu);
}

static void safety(void)
{
    // a touch meant for a screen that is gone does nothing
    be_init(&g, 5); mv_init(&nav); nav.help_seen = ~0u; look();
    mv_input_t stale = { MV_IN_BACK, MV_REALM, 0, 0 };
    mv_input(&nav, &g, &stale); look(); CHECK(v.screen == MV_WORLD && nav.sfx == MV_SFX_NONE);
    // so does a touch on a row that is no longer there
    open_screen(MV_SETTINGS, 0);
    touch(MV_IN_ROW, 9999, 0); CHECK(v.screen == MV_SETTINGS && nav.sfx == MV_SFX_NONE);
    // declaring war takes two touches, and anything in between calls it off
    open_screen(MV_DEAL, 1 | BE_G_THREAT << 2);
    int before = g.nation[0].war;
    tap("Declare war"); CHECK(g.nation[0].war == before && v.rows[find("Declare war")].armed);
    touch(MV_IN_HELP, 0, 0); touch(MV_IN_HELP, 0, 0); CHECK(!v.rows[find("Declare war")].armed);
    tap("Declare war"); CHECK(g.nation[0].war == before);
    tap("Declare war"); CHECK(g.nation[0].war != before && nav.world_changed);
    // the AI button pauses anywhere and returns to the same speed
    nav.speed = nav.last_speed = 3;
    mv_input_t ai = { MV_IN_PAUSE, 0, 0, 0 };
    mv_input(&nav, &g, &ai); CHECK(nav.speed == 0);
    mv_input(&nav, &g, &ai); CHECK(nav.speed == 3);
    // a young world is replaced at once, an old one only after a second touch
    open_screen(MV_CONFIRM_NEW, 0); tap("Begin"); CHECK(nav.cmd == MV_CMD_NEW);
    nav.cmd = MV_CMD_NONE;
    for (int i = 0; i < 30; i++) { be_step(&g); g.decision = 0; }
    open_screen(MV_CONFIRM_NEW, 0); tap("Begin"); CHECK(nav.cmd == MV_CMD_NONE);
    tap("Begin"); CHECK(nav.cmd == MV_CMD_NEW);
    nav.cmd = MV_CMD_NONE;
}

static void colony(void)
{
    be_init(&g, 5); mv_init(&nav); nav.help_seen = ~0u;
    int col = -1;
    for (int i = 0; i < BE_CITIES && col < 0; i++) if (!g.city[i].used) col = i;
    be_city_t *c = &g.city[col];
    memset(c, 0, sizeof(*c));
    c->used = 1; c->site = BE_SITE_MARS; snprintf(c->name, BE_NAME, "Test Base");
    c->lvl[BE_B_HABITAT] = 2; c->lvl[BE_B_OXYGEN] = 1; c->lvl[BE_B_SOLAR] = 1; c->lvl[BE_B_ICE] = 1;
    c->pop = 12; c->o2 = 100; c->water = 60; c->happy = 70; c->health = 80;
    g.mars_city = (uint8_t)(col + 1);
    g.nation[0].gold = 1000; g.nation[0].fuel = 1000; g.nation[0].metal = 1000;
    look();
    touch(MV_IN_SCENE, 227, 30); CHECK(v.sel_city == col && v.cur_kind == 3);   // Mars in the corner of the map
    touch(MV_IN_CARD, 0, 0); CHECK(v.screen == MV_TOWN);
    touch(MV_IN_CARD, 0, 0); CHECK(v.screen == MV_CITY_MENU);
    tap("Priority: Air"); find("Priority: Food");
    open_screen(MV_COLONY, col);
    int o2 = c->o2;
    touch(MV_IN_ROW, v.rows[0].act, v.rows[0].arg); CHECK(c->o2 > o2 && g.nation[0].gold == 970);
    tap("Evacuate"); CHECK(c->used);
    tap("Evacuate"); CHECK(!c->used && g.mars_city == 0 && nav.depth == 0);
    static const int direct[] = { MV_ACHIEVEMENTS, MV_HEROES, MV_CHRONICLE, MV_SETTINGS, MV_HELP };
    for (unsigned k = 0; k < sizeof(direct) / sizeof(direct[0]); k++) { open_screen(direct[k], 0); CHECK(v.screen == direct[k] && v.n_rows > 0 && v.can_back); }
}

static void desk(void)
{
    be_init(&g, 5); mv_init(&nav); nav.help_seen = ~0u;
    be_nation_t *P = &g.nation[0];
    int home = -1;
    for (int i = 0; i < BE_CITIES && home < 0; i++) if (g.city[i].used && g.city[i].owner == BE_PLAYER) home = i;
    P->gold = P->metal = 5000;
    // sciences: pick an aim, tap it again to let it go
    be_step(&g); g.decision = 0; s_ms = 6000;
    open_screen(MV_REALM, 0); tap(g.research >= 0 ? "Study" : "Science"); CHECK(v.screen == MV_RESEARCH);
    int far = -1;
    for (int t = 0; t < BE_T_COUNT; t++) if (!be_has_tech(&g, t) && !be_tech_available(&g, t)) far = t;
    tap(be_tech_name(far)); CHECK(g.ext2.research_goal == far + 1 && nav.world_changed);
    tap(be_tech_name(far)); CHECK(g.ext2.research_goal == 0);
    // laws
    open_screen(MV_LAWS, 0);
    int laws = be_law_count(&g);
    tap(be_law_name(0)); CHECK(be_law_count(&g) != laws);
    tap(be_law_name(0)); CHECK(be_law_count(&g) == laws);
    // a building, paid at once
    open_screen(MV_CITY_MENU, home); CHECK(v.scene_menu);
    tap("Build"); CHECK(v.screen == MV_BUILD);
    int lvl = g.city[home].lvl[BE_B_FARM], gold = P->gold;
    tap(be_building_name(BE_B_FARM)); CHECK(g.city[home].lvl[BE_B_FARM] == lvl + 1 && P->gold < gold);
    // a great work, from the realm
    g.techs = (1u << BE_T_COUNT) - 1;
    open_screen(MV_REALM, 0); tap("Great works"); CHECK(v.screen == MV_WORKS);
    tap(be_wonder_name(g.era, 0)); CHECK(g.ext2.work[0] == 1);
    int done = g.ext2.work_done[0];
    tap("Hire more"); CHECK(g.ext2.work_done[0] > done);
    for (int i = 0; i < 60 && g.ext2.work[0]; i++) { P->gold = P->metal = 5000; be_step(&g); g.decision = 0; }
    CHECK(be_wonder_owner(&g, 0) >= 0); look();
    for (int i = 0; i < v.n_rows; i++) if (!strcmp(v.rows[i].text, be_wonder_name(g.era, 0))) CHECK(v.rows[i].kind == MV_ROW_INFO);
    // soldiers, pacts and alliances; ending an alliance takes two taps
    open_screen(MV_REALM, 1); int army = P->army; tap("Recruit"); CHECK(P->army > army);
    P->war = 0; P->pact = 0; P->ally = 0; g.nation[1].war = g.nation[1].pact = g.nation[1].ally = 0; g.nation[1].rel[0] = 90;
    open_screen(MV_RIVAL, 1); tap("Treaties"); CHECK(v.screen == MV_DEAL);
    tap("Trade pact"); CHECK(P->pact & 2);
    tap("Form an alliance"); CHECK(P->ally & 2);
    tap("End the alliance"); CHECK(P->ally & 2);
    tap("End the alliance"); CHECK(!(P->ally & 2));
    // charts: a tab for each
    open_screen(MV_REALM, 3); tap("Charts"); CHECK(v.screen == MV_CHART && v.chart == 1 && v.tab == 0);
    for (int t = 3; t >= 0; t--) { touch(MV_IN_TAB, t, 0); CHECK(v.screen == MV_CHART && v.chart == t + 1); }
    touch(MV_IN_BACK, 0, 0); tap("Families"); CHECK(v.screen == MV_FAMILIES && v.n_rows > 0);
    // settings
    nav.has_tilt = true; nav.battery = 15;
    open_screen(MV_SETTINGS, 0); tap("Tilt"); CHECK(nav.tilt == 2); tap("Tilt"); tap("Tilt"); CHECK(nav.tilt == 1);
    tap("Movement"); CHECK(nav.calm == 1);
}

// An ending is shown once, goes into the best runs once, and the world goes on. A fallen realm leads to a new world.
static void endings(void)
{
    be_init(&g, 5); mv_init(&nav); nav.help_seen = ~0u; look();
    for (int i = 0; i < 30; i++) { be_step(&g); g.decision = 0; }
    g.ext.ended = 1; g.ext2.ending = BE_END_WONDERS; g.ext2.won = 1 << (BE_END_WONDERS - 1);
    CHECK(mv_check_run(&nav, &g) && !mv_check_run(&nav, &g) && nav.runs[0].score && !nav.runs[1].score);
    look(); CHECK(v.screen == MV_ENDING && v.body[0] && !v.can_back);
    tap("Keep playing"); CHECK(v.screen == MV_WORLD && g.ext.ended == 2 && !mv_check_run(&nav, &g));
    open_screen(MV_REALM, 0); tap("Ways to win"); CHECK(v.screen == MV_WAYS && v.n_rows == BE_END_COUNT - 1);
    open_screen(MV_REALM, 3); tap("Best runs"); CHECK(v.screen == MV_RUNS && v.n_rows == 1);
    g.techs = (1u << BE_T_COUNT) - 1; g.achievements |= BE_ACH_ALL_TECH | BE_ACH_INDEPENDENT;
    g.nation[0].gold = g.nation[0].metal = g.nation[0].fuel = g.nation[0].science = 100000;
    open_screen(MV_WAYS, 0);
    int ship = -1;
    for (int i = 0; i < v.n_rows; i++) if (v.rows[i].kind == MV_ROW_ACTION) ship = i;
    CHECK(ship >= 0); if (ship >= 0) touch(MV_IN_ROW, v.rows[ship].act, v.rows[ship].arg);
    CHECK(g.ext4.ship == 1);
    nav.depth = 0; g.game_over = 1; look(); CHECK(v.screen == MV_GAMEOVER);
    tap("Begin a new world"); CHECK(v.screen == MV_CONFIRM_NEW && v.can_back);
    tap("Begin"); CHECK(nav.cmd == MV_CMD_NEW);
    nav.cmd = MV_CMD_NONE;
}

// The camera: who is chosen is in view, tilting and dragging move the town, and a person can be touched where they are.
static void looking_around(void)
{
    be_init(&g, 5); mv_init(&nav); nav.help_seen = ~0u; s_ms = 6000;
    int home = -1, x, y;
    for (int i = 0; i < BE_CITIES && home < 0; i++) if (g.city[i].used && g.city[i].owner == BE_PLAYER) home = i;
    open_screen(MV_TOWN, home);
    for (int i = 0; i < v.n_people; i++) {
        touch(MV_IN_NEXT, 0, 0);
        for (int k = 0; k < 24; k++) { s_ms += 40; look(); }
        CHECK(mv_person_pos(v.focus, &x, &y));
    }
    touch(MV_IN_NEXT, 0, 0); CHECK(v.focus < 0);
    static int left[BE_CITIZENS];
    int moved = 0;
    mv_scene_tilt(-1);
    for (int k = 0; k < 24; k++) { s_ms += 40; look(); }
    for (int i = 0; i < BE_CITIZENS; i++) left[i] = mv_person_pos(i, &x, &y) ? x : -1;
    mv_scene_tilt(1);
    for (int k = 0; k < 24; k++) { s_ms += 40; look(); }
    for (int i = 0; i < BE_CITIZENS; i++) if (left[i] > 0 && mv_person_pos(i, &x, &y)) moved += x < left[i] - 40;
    CHECK(moved > 0);                                               // right side down shows the right end
    mv_scene_tilt(0);
    for (int k = 0; k < 24; k++) { s_ms += 40; look(); }
}

static void eras(void)
{
    be_init(&g, 11); mv_init(&nav); nav.help_seen = ~0u;
    open_screen(MV_CONFIRM_NEW, 0);
    tap("Era: Space Age"); tap("Map: ");
    find("Era: Age of Dragons"); tap("Begin"); CHECK(nav.cmd == MV_CMD_NEW);
    be_init_world(&g, 11, nav.new_opt[0], nav.new_opt[1], nav.new_opt[2]);
    CHECK(g.era == BE_ERA_DRAGONS && g.map_kind == BE_MAPK_ISLANDS);
    for (int t = 0; t < 4; t++) {
        open_screen(MV_REALM, t);
        for (int r = 0; r < v.n_rows; r++) CHECK(!strstr(v.rows[r].text, "Rocket") && !strstr(v.rows[r].hint, "rocket") && !strstr(v.rows[r].text, "Mars"));
    }
}

int main(void)
{
    mv_scene_tilt(0);
    for (int s = 0; s < MV_SCREEN_COUNT; s++) CHECK(!speaks_buttons(mv_help_text(s)) && strlen(mv_help_text(s)) < sizeof(v.help));
    random_touches();
    map_and_town();
    safety();
    colony();
    desk();
    endings();
    looking_around();
    eras();
    printf(fails ? "%d FAILURES\n" : "touch view tests passed\n", fails);
    return fails != 0;
}
