// Beyond Earth for ESP-Mosaico - screen model and touch navigation. Pure C (no LVGL), host-testable.
// There is no cursor: the player touches the thing itself.
// World map -> Town (people) -> menu sheet over the scene; Your realm -> goal, space, rivals.
#pragma once
#include "be_sim.h"

#define MV_ROWS  48
#define MV_DEPTH 10
#define MV_ANY_CITY 0xFF    // Great works opened from the realm: the largest city that has none

typedef enum {
    MV_WORLD = 0, MV_TOWN, MV_CITY_MENU, MV_PERSON_MENU, MV_REALM, MV_RIVAL, MV_CHRONICLE,
    MV_SETTINGS, MV_HELP, MV_CONFIRM_NEW, MV_DECISION, MV_GAMEOVER, MV_ACHIEVEMENTS, MV_PERSON_DECIDE,
    MV_COLONY, MV_SETTLERS, MV_HEROES,
    MV_RESEARCH, MV_LAWS, MV_BUILD, MV_WORKS, MV_CHART, MV_FAMILIES, MV_RUNS, MV_ENDING,
    MV_DEAL, MV_WAYS,
    MV_SCREEN_COUNT
} mv_screen_t;

typedef enum { MV_C_TEXT = 0, MV_C_GOOD, MV_C_BAD, MV_C_ACCENT, MV_C_DIM, MV_C_SPACE,
               MV_C_N0, MV_C_N1, MV_C_N2, MV_C_N3 } mv_color_t;

typedef enum { MV_ROW_STAT = 0, MV_ROW_ACTION, MV_ROW_HEAD, MV_ROW_INFO } mv_row_kind_t;

typedef enum { MV_I_NONE = 0, MV_I_COIN, MV_I_GIFT, MV_I_SCROLL, MV_I_SWORDS, MV_I_ROCKET, MV_I_BOOK, MV_I_TEMPLE, MV_I_CUP, MV_I_CHART, MV_I_HOUSE,
               MV_I_PERSON, MV_I_STAR, MV_I_SCALES, MV_I_SPEED, MV_I_GEAR, MV_I_LIST, MV_I_COUNT,
               MV_I_FACE = 32 } mv_icon_t;      // MV_I_FACE + n: the ruler of nation n, larger

typedef struct {
    char text[64];
    char value[20];
    int8_t bar;          // -1 none, else 0..100
    uint8_t kind;        // mv_row_kind_t; only MV_ROW_ACTION rows can be tapped
    uint8_t color;       // mv_color_t for the text
    uint8_t vcolor;      // mv_color_t for the value / bar
    uint8_t icon;        // mv_icon_t, a small picture at the left
    bool armed;          // tapped once, waits for the confirming tap
    int16_t act, arg;    // what a tap does
    char hint[96];       // second line of the row
} mv_row_t;

typedef struct {
    mv_screen_t screen;
    int depth, arg;      // place in the screen stack, so the UI can keep scroll positions
    char title[48];
    char body[220];      // optional wrapped paragraph above the rows
    mv_row_t rows[MV_ROWS];
    int n_rows;
    bool can_back;       // show the back button
    int tab;             // Your realm and Charts: open tab 0..3, else -1
    int chart;           // be_hist_t + 1 when a chart is shown
    // world map and town scene extras
    bool is_map;
    bool is_scene;       // living town view
    bool scene_menu;     // menu sheet drawn over the town scene
    char help[360];      // help popup text, empty = closed
    int scene_city;
    int focus;           // citizen shown in the town, -1 = whole town
    int n_people;        // people we can meet in this town
    int sel_city;        // city or colony picked on the map, -1 = none (our realm)
    int cur_kind;        // 0 city, 1 none, 2 moon, 3 mars
    char info[4][64];    // card lines under the map or scene
    uint8_t info_color[4];
} mv_view_t;

typedef enum { MV_CMD_NONE = 0, MV_CMD_SAVE, MV_CMD_NEW, MV_CMD_SLEEP } mv_cmd_t;

typedef enum { MV_SFX_NONE = 0, MV_SFX_MOVE, MV_SFX_OK, MV_SFX_BACK, MV_SFX_DENY, MV_SFX_EVENT,
               MV_SFX_SPACE, MV_SFX_WAR, MV_SFX_FANFARE, MV_SFX_LAUNCH, MV_SFX_NEWYEAR } mv_sfx_t;

// What the player touched. The UI fills this in from what is on the glass at that moment.
typedef enum {
    MV_IN_ROW = 0,       // a = act, b = arg of the row
    MV_IN_SCENE,         // a, b = position in scene art pixels (ART_W x ART_H)
    MV_IN_CARD,          // the info card under the map or scene
    MV_IN_REALM,         // the Your realm button
    MV_IN_PREV, MV_IN_NEXT,   // arrows or a swipe: previous / next person in a town
    MV_IN_BACK,
    MV_IN_TAB,           // a = tab
    MV_IN_SPEED,         // next game speed
    MV_IN_PAUSE,         // AI button: pause, or go on at the speed used before
    MV_IN_HELP,          // open, or close when open
    MV_IN_OVERLAY,       // the black sleep screen or the wake report; the app handles it
} mv_input_kind_t;

typedef struct {
    uint8_t kind;        // mv_input_kind_t
    uint8_t screen;      // mv_screen_t shown when it was touched
    int16_t a, b;
} mv_input_t;

// best runs, kept with the settings, not with the world
#define MV_RUNS_KEPT 5
typedef struct {
    uint32_t score;
    uint16_t year;
    uint8_t era;
    uint8_t won;         // bit n - 1: ending n of be_end_t; 0 = the realm fell
} mv_run_t;

typedef struct {
    mv_screen_t scr[MV_DEPTH];
    int16_t arg[MV_DEPTH];
    int16_t sel[MV_DEPTH];   // map: picked city, town: picked person, -1 = none
    int depth;           // index of the top screen
    // settings mirrored here so the views can show and change them
    int speed;           // 0 paused, 1..3
    int last_speed;      // speed to return to after a pause
    int bright, volume, autosleep, haptic;   // autosleep: 0 off, 1 after 1 minute, 2 after 5
    int tilt;            // look around a town by tilting: 0 off, 1 on, 2 the other way round
    int calm;            // fewer pictures a second
    // what the board tells
    bool has_tilt, charging;
    int battery;         // percent, -1 unknown
    // outputs for the app after an input
    mv_cmd_t cmd;
    mv_sfx_t sfx;
    char toast[48];
    bool settings_changed;
    bool world_changed;  // the player changed the world: save soon, POWER cuts the supply at once
    bool help_open;      // help popup is showing (the clock waits)
    uint8_t new_opt[3];  // New world setup: era, map, rivals
    int16_t armed_act, armed_arg;   // drastic action waiting for its second tap, act 0 = none
    uint32_t help_seen;  // screens whose help was shown once (saved with the settings)
    mv_run_t runs[MV_RUNS_KEPT];
} mv_nav_t;

void mv_init(mv_nav_t *nav);
const char *mv_help_text(int screen);
int mv_residents(const be_game_t *g, int city, int16_t *out, int max);
void mv_build(mv_nav_t *nav, const be_game_t *g, mv_view_t *v);
void mv_input(mv_nav_t *nav, be_game_t *g, const mv_input_t *in);
bool mv_check_run(mv_nav_t *nav, be_game_t *g);          // puts a finished run into the list once; true if the list changed
int mv_run_rank(const mv_nav_t *nav, uint32_t score);    // place in the list, 1 = best, 0 = not in it

// People drawn in the town scene, so a tap can find them. x, y: feet, in scene art pixels.
void mv_people_begin(int city, int cam);            // before drawing a town, cam = left edge of the view
void mv_person_drawn(int citizen, int x, int y);    // place in the whole town
void mv_people_end(void);                           // from now on taps look at this picture
bool mv_person_pos(int citizen, int *x, int *y);    // place in the view, false if not in it
