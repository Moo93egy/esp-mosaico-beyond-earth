// Beyond Earth for ESP-Mosaico - LVGL renderer and touch input. Original code, MIT licence.
// 480x480 AMOLED, 314 ppi (12.5 px per mm) with rounded corners: text stays out of the corners,
// and everything that can be touched is at least 56 px (4.5 mm) in both directions.
#include "mv_ui.h"
#include "be_art.h"
#include "mv_art.h"

#include "lvgl.h"
#include <stdio.h>
#include <string.h>

#define HEAD_H   56
#define SCENE_Y  HEAD_H
#define PANEL_Y  (SCENE_Y + MV_SCENE_H + 4)      // 364
#define PANEL_H  100
#define SIDE     20                              // the bottom row keeps clear of the round corners
#define SWIPE    40                              // 3 mm
#define TAB_H    56
#define PAD      14                              // list side margin
#define ROW_W    (MV_W - 2 * PAD)
#define SHEET_MAX 330                            // tallest menu over the town scene
#define STILL    12                              // 1 mm: a finger that moved less wants to tap
#define CHART_X  14
#define CHART_Y  (HEAD_H + TAB_H + 4)
#define CHART_W  452
#define CHART_H  190

#define BG      0x0b1020
#define PANEL   0x161d33
#define PRESSED 0x2c3c6b
#define LINE    0x33415f

#define F_TITLE (&lv_font_montserrat_24)
#define F_TEXT  (&lv_font_montserrat_22)
#define F_VAL   (&lv_font_montserrat_20)
#define F_HINT  (&lv_font_montserrat_18)

static const uint32_t k_col[] = {
    0xe8e6df, 0x6fd08c, 0xff6b5e, 0xf2c14e, 0x98a1b5, 0x7cc7ff,
    0x4cc9f0, 0xef476f, 0x8ac926, 0xb388eb,
};
static lv_color_t col(int c) { return lv_color_hex(k_col[c < 0 || c > 9 ? 0 : c]); }

static mv_ui_input_cb_t s_cb;
static mv_screen_t s_screen;                     // screen on the glass now
static uint16_t *s_scene;                        // the picture on the glass, MV_SCENE_W x MV_SCENE_H
static bool s_town;                              // it is a town: dragging looks around
#define ICON 21                                  // 7x7 art pixels at 3x
LV_ATTRIBUTE_MEM_ALIGN static uint16_t s_icon_px[3][ICON * ICON];

static lv_obj_t *s_back, *s_title, *s_sub, *s_speed, *s_speed_lbl, *s_help_btn;
static lv_obj_t *s_canvas, *s_icon[3], *s_stat_val[3], *s_stat_rank[3];
static lv_obj_t *s_card, *s_info[4], *s_realm, *s_prev, *s_next;
static lv_obj_t *s_tabs, *s_tab[4];
static lv_obj_t *s_list, *s_body;
static lv_obj_t *s_chart, *s_chart_top, *s_chart_from, *s_chart_to, *s_title_pic;
LV_ATTRIBUTE_MEM_ALIGN static ART_BIG uint16_t s_chart_px[CHART_W * CHART_H];
static lv_obj_t *s_toast, *s_toast_lbl, *s_pop, *s_pop_lbl, *s_report, *s_report_lbl, *s_black;
static uint32_t s_toast_until;

typedef struct { lv_obj_t *bg, *txt, *val, *bar, *hint, *icon; int16_t act, arg; } row_ui_t;
static row_ui_t s_row[MV_ROWS];
static int s_rows_made;
static int16_t s_down_act, s_down_arg;           // what was under the finger when it came down
static lv_point_t s_down_pt;

#define PIC_MAX 200                              // the picture over a question, as high as the answers allow
#define PIC_MIN 100
#define MENU_ICON 32
static lv_obj_t *s_pic, *s_face;
LV_ATTRIBUTE_MEM_ALIGN static ART_BIG uint16_t s_pic_px[ROW_W * PIC_MAX];
LV_ATTRIBUTE_MEM_ALIGN static ART_BIG uint16_t s_face_px[BE_NATIONS][MV_FACE_W * MV_FACE_H];
LV_ATTRIBUTE_MEM_ALIGN static ART_BIG uint8_t s_menu_px[MV_I_COUNT][MENU_ICON * MENU_ICON];
static lv_image_dsc_t s_face_img[BE_NATIONS], s_menu_img[MV_I_COUNT];

static int32_t s_scroll[MV_DEPTH];               // list position of each open screen
static int s_scroll_key[MV_DEPTH];
static int s_cur_depth = -1, s_cur_key = -1;

/* ---------------- helpers ---------------- */
static void set_text(lv_obj_t *l, const char *t)
{
    const char *cur = lv_label_get_text(l);
    if (!cur || strcmp(cur, t)) lv_label_set_text(l, t);
}
static void show(lv_obj_t *o, bool on)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != on) return;
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *f, uint32_t color, int x, int y, int w)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);
    if (w > 0) lv_obj_set_width(l, w);
    lv_label_set_text(l, "");
    return l;
}
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
static void border(lv_obj_t *o, int w, uint32_t c)
{
    lv_obj_set_style_border_width(o, w, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(c), 0);
}
static void send(int kind, int a, int b)
{
    mv_input_t in = { (uint8_t)kind, (uint8_t)s_screen, (int16_t)a, (int16_t)b };
    if (s_cb) s_cb(&in);
}

/* ---------------- touch ---------------- */
static void on_button(lv_event_t *e)             // user data: kind, or kind | tab << 8
{
    int u = (int)(intptr_t)lv_event_get_user_data(e);
    send(u & 0xff, u >> 8, 0);
}
// Taps on the scene and its card, drags in a town, swipes on the card (user data: what a tap means). LVGL's own gesture detector starts over
// whenever two reads see the same point, so a slow swipe would count as a tap. Compare where the finger came and went.
static void on_scene(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_t *dev = lv_indev_active();
    if (!dev) return;
    lv_indev_get_point(dev, &p);
    static int last_x;
    static bool moving;
    int kind = (int)(intptr_t)lv_event_get_user_data(e);
    int dx = p.x - s_down_pt.x, dy = p.y - s_down_pt.y;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        s_down_pt = p;
        last_x = p.x;
        moving = false;
        return;
    case LV_EVENT_PRESSING:                      // a town follows the finger
        if (kind != MV_IN_SCENE || !s_town) return;
        if (!moving && LV_ABS(dx) < STILL) return;
        moving = true;
        if (p.x != last_x) mv_scene_drag(p.x - last_x);
        last_x = p.x;
        return;
    default: break;
    }
    if (moving) return;
    if (kind == MV_IN_CARD && LV_ABS(dx) >= SWIPE && LV_ABS(dx) > LV_ABS(dy)) send(dx < 0 ? MV_IN_NEXT : MV_IN_PREV, 0, 0);
    else if (LV_ABS(dx) >= SWIPE || LV_ABS(dy) >= SWIPE) return;     // neither a tap nor a sideways swipe
    else send(kind, s_down_pt.x / MV_SCENE_SCALE, (s_down_pt.y - SCENE_Y) / MV_SCENE_SCALE);
}
static void on_row(lv_event_t *e)
{
    const row_ui_t *r = lv_event_get_user_data(e);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_down_act = r->act;
        s_down_arg = r->arg;
    } else {
        send(MV_IN_ROW, s_down_act, s_down_arg); // the order that was there on touch, even if the row changed since
    }
}
static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius, int user)
{
    lv_obj_t *o = box(parent, x, y, w, h, bg, radius);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(PRESSED), LV_STATE_PRESSED);
    if (user >= 0) lv_obj_add_event_cb(o, on_button, LV_EVENT_PRESSED, (void *)(intptr_t)user);    // no swipe starts here: answer at once
    return o;
}
static lv_obj_t *button_text(lv_obj_t *b, const lv_font_t *f, uint32_t color, const char *t)
{
    lv_obj_t *l = label(b, f, color, 0, 0, 0);
    lv_label_set_text(l, t);
    lv_obj_center(l);
    return l;
}

/* ---------------- create ---------------- */
static void touch_area(lv_obj_t *o, int tap_kind)
{
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, on_scene, LV_EVENT_PRESSED, (void *)(intptr_t)tap_kind);
    lv_obj_add_event_cb(o, on_scene, LV_EVENT_PRESSING, (void *)(intptr_t)tap_kind);
    lv_obj_add_event_cb(o, on_scene, LV_EVENT_CLICKED, (void *)(intptr_t)tap_kind);
}

static void create_header(lv_obj_t *scr)
{
    s_back = button(scr, 8, 0, 64, HEAD_H, BG, 16, MV_IN_BACK);
    button_text(s_back, F_TITLE, k_col[MV_C_SPACE], LV_SYMBOL_LEFT);
    s_title = label(scr, F_TITLE, k_col[MV_C_ACCENT], 76, 4, 256);
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(s_title, 28);
    s_sub = label(scr, F_HINT, k_col[MV_C_DIM], 76, 32, 256);
    lv_label_set_long_mode(s_sub, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(s_sub, 22);
    lv_label_set_recolor(s_sub, true);
    s_speed = button(scr, 336, 0, 72, HEAD_H, BG, 16, MV_IN_SPEED);
    s_speed_lbl = button_text(s_speed, F_HINT, k_col[MV_C_ACCENT], "");
    s_help_btn = button(scr, 408, 0, 60, HEAD_H, BG, 16, MV_IN_HELP);
    button_text(s_help_btn, F_TITLE, k_col[MV_C_SPACE], "?");
    for (int k = 0; k < 3; k++) {                // your number and rank beside each icon, map only
        s_icon[k] = lv_canvas_create(scr);
        lv_canvas_set_buffer(s_icon[k], s_icon_px[k], ICON, ICON, LV_COLOR_FORMAT_RGB565);
        lv_obj_set_pos(s_icon[k], 24 + k * 105, 32);
        s_stat_val[k] = label(scr, F_HINT, k_col[MV_C_TEXT], 24 + k * 105 + 20, 31, 0);
        s_stat_rank[k] = label(scr, F_HINT, k_col[MV_C_DIM], 0, 31, 0);
    }
}

static void create_scene(lv_obj_t *scr)
{
    s_canvas = lv_canvas_create(scr);
    lv_canvas_set_buffer(s_canvas, s_scene, MV_SCENE_W, MV_SCENE_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_canvas, 0, SCENE_Y);
    touch_area(s_canvas, MV_IN_SCENE);

    s_card = button(scr, 0, PANEL_Y, 100, PANEL_H, PANEL, 40, -1);
    border(s_card, 1, LINE);
    touch_area(s_card, MV_IN_CARD);
    for (int i = 0; i < 4; i++) {
        s_info[i] = label(s_card, i ? F_HINT : F_VAL, k_col[0], 0, i ? 7 + i * 22 : 4, 100);
        lv_label_set_long_mode(s_info[i], i == 3 ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(s_info[i], i ? 22 : 24);
        lv_obj_set_style_text_align(s_info[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    s_realm = button(scr, MV_W - SIDE - 84, PANEL_Y, 84, PANEL_H, PANEL, 40, MV_IN_REALM);
    border(s_realm, 2, k_col[MV_C_N0]);
    lv_obj_t *l = button_text(s_realm, F_HINT, k_col[MV_C_N0], "Your\nrealm");
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    s_prev = button(scr, SIDE, PANEL_Y, 58, PANEL_H, PANEL, 28, MV_IN_PREV);
    button_text(s_prev, F_TITLE, k_col[MV_C_SPACE], LV_SYMBOL_LEFT);
    s_next = button(scr, MV_W - SIDE - 58, PANEL_Y, 58, PANEL_H, PANEL, 28, MV_IN_NEXT);
    button_text(s_next, F_TITLE, k_col[MV_C_SPACE], LV_SYMBOL_RIGHT);
}

static void image(lv_image_dsc_t *d, lv_color_format_t cf, int w, int h, const void *px)
{
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = cf;
    d->header.w = (uint16_t)w;
    d->header.h = (uint16_t)h;
    d->header.stride = (uint16_t)(cf == LV_COLOR_FORMAT_A8 ? w : w * 2);
    d->data_size = (uint32_t)(d->header.stride * h);
    d->data = px;
}
static void create_pictures(void)
{
    for (int i = 1; i < MV_I_COUNT; i++) {
        mv_art_icon(s_menu_px[i], MENU_ICON, i);
        image(&s_menu_img[i], LV_COLOR_FORMAT_A8, MENU_ICON, MENU_ICON, s_menu_px[i]);
    }
    for (int n = 0; n < BE_NATIONS; n++) image(&s_face_img[n], LV_COLOR_FORMAT_RGB565, MV_FACE_W, MV_FACE_H, s_face_px[n]);
    s_pic = lv_canvas_create(s_list);
    lv_obj_set_pos(s_pic, PAD, 4);
    lv_obj_set_style_radius(s_pic, 16, 0);
    lv_obj_set_style_clip_corner(s_pic, true, 0);
    s_face = lv_image_create(s_list);
    lv_obj_set_pos(s_face, PAD + 6, 10);
}

static void create_list(lv_obj_t *scr)
{
    s_tabs = box(scr, 0, HEAD_H, MV_W, TAB_H, BG, 0);
    for (int i = 0; i < 4; i++) {
        s_tab[i] = button(s_tabs, PAD + i * 114, 0, 110, TAB_H - 2, PANEL, 16, MV_IN_TAB | i << 8);
        button_text(s_tab[i], F_VAL, k_col[MV_C_TEXT], "");
    }
    s_list = box(scr, 0, HEAD_H, MV_W, MV_H - HEAD_H, BG, 0);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(s_list, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_list, col(MV_C_DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(s_list, 4, LV_PART_SCROLLBAR);
    s_body = label(s_list, F_TEXT, k_col[0], PAD + 14, 8, ROW_W - 28);
    lv_label_set_long_mode(s_body, LV_LABEL_LONG_MODE_WRAP);
    create_pictures();

    s_chart = lv_canvas_create(scr);
    lv_canvas_set_buffer(s_chart, s_chart_px, CHART_W, CHART_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_chart, CHART_X, CHART_Y);
    s_chart_top = label(s_chart, F_HINT, k_col[MV_C_DIM], 6, 4, 0);
    s_chart_from = label(s_chart, F_HINT, k_col[MV_C_DIM], 6, CHART_H - 26, 0);
    s_chart_to = label(s_chart, F_HINT, k_col[MV_C_DIM], 0, 0, 0);
}

static lv_obj_t *popup(lv_obj_t *scr, lv_obj_t **text, int kind)
{
    lv_obj_t *o = button(scr, 16, 24, MV_W - 32, MV_H - 48, 0x101830, 56, kind);
    lv_obj_set_style_bg_color(o, lv_color_hex(0x101830), LV_STATE_PRESSED);
    border(o, 2, k_col[MV_C_SPACE]);
    *text = label(o, F_VAL, k_col[0], 26, 24, MV_W - 32 - 52);
    lv_label_set_long_mode(*text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t *f = label(o, F_HINT, k_col[MV_C_DIM], 0, 0, 0);
    lv_label_set_text(f, "Tap to close");
    lv_obj_align(f, LV_ALIGN_BOTTOM_MID, 0, -14);
    show(o, false);
    return o;
}

void mv_ui_create(uint16_t *scene, mv_ui_input_cb_t cb)
{
    s_scene = scene;
    s_cb = cb;
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    s_rows_made = 0;
    s_title_pic = NULL;
    s_cur_depth = s_cur_key = -1;
    lv_obj_set_style_bg_color(scr, lv_color_hex(BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    create_scene(scr);
    create_list(scr);
    create_header(scr);

    s_toast = box(scr, 40, 290, 400, 60, 0x202a48, 20);
    border(s_toast, 2, k_col[MV_C_ACCENT]);
    s_toast_lbl = label(s_toast, F_VAL, k_col[0], 0, 0, 380);
    lv_obj_set_style_text_align(s_toast_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_toast_lbl);
    show(s_toast, false);
    s_pop = popup(scr, &s_pop_lbl, MV_IN_HELP);
    lv_obj_set_style_text_font(s_pop_lbl, F_TEXT, 0);
    s_report = popup(scr, &s_report_lbl, MV_IN_OVERLAY);
    s_black = button(scr, 0, 0, MV_W, MV_H, 0x000000, 0, MV_IN_OVERLAY);
    lv_obj_set_style_bg_color(s_black, lv_color_black(), LV_STATE_PRESSED);
    show(s_black, false);
}

void mv_ui_splash(uint16_t *title)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x050812), 0);    // the night sky of the picture
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    s_title_pic = lv_canvas_create(scr);
    lv_canvas_set_buffer(s_title_pic, title, TITLE_W, TITLE_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(s_title_pic, 0, 44);
    lv_obj_t *t = label(scr, &lv_font_montserrat_32, k_col[MV_C_ACCENT], 0, 324, MV_W);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(t, "BEYOND EARTH");
    lv_obj_t *s = label(scr, F_VAL, k_col[MV_C_DIM], 0, 372, MV_W);
    lv_obj_set_style_text_align(s, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s, "From one family to a world on Mars");
}
void mv_ui_splash_changed(void) { if (s_title_pic) lv_obj_invalidate(s_title_pic); }

/* ---------------- render ---------------- */
static void render_header(const be_game_t *g, const mv_view_t *v, const mv_nav_t *nav)
{
    static const char *const sp[4] = { LV_SYMBOL_PAUSE, LV_SYMBOL_PLAY, LV_SYMBOL_PLAY LV_SYMBOL_PLAY,
                                       LV_SYMBOL_PLAY LV_SYMBOL_PLAY LV_SYMBOL_PLAY };
    char b[96];
    int n = snprintf(b, sizeof(b), "%s %d", be_month_name(g->month), g->year);
    bool low = nav->battery >= 0 && nav->battery <= 20 && !nav->charging;
    if (v->is_scene && !low) n += snprintf(b + n, sizeof(b) - n, "  %s", art_daytime_name(g, v->scene_city, lv_tick_get()));
    if (g->nation[0].war) n += snprintf(b + n, sizeof(b) - n, "  #ff6b5e WAR#");
    if (v->is_map && g->ext4.age && !low) {
        const char *age = be_age_name(g->era, g->ext4.age);
        n += snprintf(b + n, sizeof(b) - n, "  #f2c14e %s#", strncmp(age, "The ", 4) ? age : age + 4);
    }
    if (low) snprintf(b + n, sizeof(b) - n, "  #ff6b5e " LV_SYMBOL_BATTERY_1 " %d%%#", nav->battery);
    set_text(s_sub, b);
    set_text(s_speed_lbl, sp[nav->speed & 3]);
    show(s_back, v->can_back);
    show(s_title, !v->is_map);
    set_text(s_title, v->is_map ? "" : v->title);
    int x = v->is_map ? 48 : v->can_back ? 76 : 44;   // the map has its numbers on the second line
    lv_obj_set_pos(s_sub, x, v->is_map ? 6 : 32);
    lv_obj_set_width(s_sub, 334 - x);
    lv_obj_set_width(s_title, 334 - x);
    lv_obj_set_x(s_title, x);
    for (int k = 0; k < 3; k++) {
        show(s_icon[k], v->is_map);
        show(s_stat_val[k], v->is_map);
        show(s_stat_rank[k], v->is_map);
    }
}

static void render_stats(const be_game_t *g)
{
    static uint16_t strip[STAT_W * STAT_H];
    static bool drawn;
    if (!drawn) {
        drawn = true;
        art_stats(strip, g);
        for (int k = 0; k < 3; k++) {
            for (int y = 0; y < ICON; y++)
                for (int x = 0; x < ICON; x++) s_icon_px[k][y * ICON + x] = strip[(y / 3 + 1) * STAT_W + k * STAT_CELL + x / 3];
            lv_obj_invalidate(s_icon[k]);
        }
    }
    int alive = 0;
    for (int n = 0; n < BE_NATIONS; n++) alive += g->nation[n].alive;
    for (int k = 0; k < 3; k++) {
        int32_t val;
        int rank = art_stat_rank(g, k, &val);
        char b[16];
        art_fmt_num(b, sizeof(b), val);
        set_text(s_stat_val[k], b);
        snprintf(b, sizeof(b), "#%d", rank);
        set_text(s_stat_rank[k], b);
        lv_obj_set_style_text_color(s_stat_rank[k], col(rank == 1 ? MV_C_GOOD : rank == alive ? MV_C_BAD : MV_C_ACCENT), 0);
        lv_obj_update_layout(s_stat_val[k]);
        lv_obj_set_x(s_stat_rank[k], lv_obj_get_x(s_stat_val[k]) + lv_obj_get_width(s_stat_val[k]) + 5);
    }
}

static void render_scene(const be_game_t *g, const mv_view_t *v)
{
    s_town = v->is_scene && !v->scene_menu;
    if (v->is_map) render_stats(g);

    bool arrows = v->is_scene && v->n_people > 0;
    int x = arrows ? SIDE + 64 : SIDE, w = MV_W - 2 * x - (v->is_map ? 90 : 0);
    lv_obj_set_pos(s_card, x, PANEL_Y);
    lv_obj_set_width(s_card, w);
    for (int i = 0; i < 4; i++) {
        int in = v->is_map ? 14 : 8;
        lv_obj_set_x(s_info[i], in);
        lv_obj_set_width(s_info[i], w - 2 * in - 2);
        set_text(s_info[i], v->info[i]);
        lv_obj_set_style_text_color(s_info[i], col(v->info_color[i]), 0);
    }
    show(s_realm, v->is_map);
    show(s_prev, arrows && !v->scene_menu);
    show(s_next, arrows && !v->scene_menu);
}

static void render_chart(const be_game_t *g, int what)
{
    static uint32_t drawn;                       // the lines move once a year
    static int drawn_what = -1;
    uint32_t key = (uint32_t)g->year << 16 | (uint32_t)g->ext3.hist_n << 8 | g->ext3.hist_step;
    if (key == drawn && what == drawn_what) return;
    drawn = key;
    drawn_what = what;
    char b[24];
    int32_t top = art_chart(s_chart_px, CHART_W, CHART_H, g, what);
    lv_obj_invalidate(s_chart);
    art_fmt_num(b, sizeof(b), top);
    set_text(s_chart_top, b);
    snprintf(b, sizeof(b), "%d", g->ext3.hist_year0);
    set_text(s_chart_from, b);
    snprintf(b, sizeof(b), "%d", g->ext3.hist_year0 + (g->ext3.hist_n ? g->ext3.hist_n - 1 : 0) * g->ext3.hist_step);
    set_text(s_chart_to, b);
    lv_obj_align(s_chart_to, LV_ALIGN_BOTTOM_RIGHT, -6, -4);
}

static row_ui_t *row_ui(int i)
{
    row_ui_t *r = &s_row[i];
    if (i < s_rows_made) return r;
    s_rows_made = i + 1;
    r->bg = button(s_list, PAD, 0, ROW_W, 60, PANEL, 16, -1);
    lv_obj_add_event_cb(r->bg, on_row, LV_EVENT_PRESSED, r);
    lv_obj_add_event_cb(r->bg, on_row, LV_EVENT_CLICKED, r);
    r->txt = label(r->bg, F_TEXT, k_col[0], 14, 0, 100);
    lv_label_set_long_mode(r->txt, LV_LABEL_LONG_MODE_WRAP);
    r->val = label(r->bg, F_VAL, k_col[MV_C_DIM], 0, 0, 0);
    r->hint = label(r->bg, F_HINT, k_col[MV_C_DIM], 14, 0, ROW_W - 28);
    lv_label_set_long_mode(r->hint, LV_LABEL_LONG_MODE_WRAP);
    r->bar = lv_bar_create(r->bg);
    lv_obj_remove_flag(r->bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(r->bar, 150, 14);
    lv_obj_set_style_bg_color(r->bar, lv_color_hex(0x2a3350), 0);
    lv_obj_set_style_bg_opa(r->bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(r->bar, 6, 0);
    lv_obj_set_style_radius(r->bar, 6, LV_PART_INDICATOR);
    lv_bar_set_range(r->bar, 0, 100);
    r->icon = lv_image_create(r->bg);
    return r;
}

static int text_h(const char *t, const lv_font_t *f, int w)
{
    lv_point_t p;
    lv_text_get_size(&p, t, f, 0, 0, w, LV_TEXT_FLAG_NONE);
    return p.y;
}
static int text_w(const char *t, const lv_font_t *f)
{
    lv_point_t p;
    lv_text_get_size(&p, t, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
}

// returns the height of the row
static int render_row(row_ui_t *u, const mv_row_t *r, int y)
{
    bool face = r->icon >= MV_I_FACE;
    int left = 14 + (face ? MV_FACE_W + 12 : r->icon ? MENU_ICON + 12 : 0);
    bool tap = r->kind == MV_ROW_ACTION, head = r->kind == MV_ROW_HEAD;
    const lv_font_t *f = head ? F_HINT : F_TEXT;
    int pad = tap ? 12 : 5;
    u->act = r->act;
    u->arg = r->arg;
    show(u->bg, true);
    if (tap) lv_obj_add_flag(u->bg, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(u->bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(u->bg, tap ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    border(u->bg, r->armed ? 3 : 0, k_col[MV_C_BAD]);

    int right = ROW_W - 14;
    show(u->val, r->value[0] != 0);
    if (r->value[0]) {
        set_text(u->val, r->value);
        int w = text_w(r->value, F_VAL);
        right -= w;
        lv_obj_set_pos(u->val, right, pad + 1);
        lv_obj_set_style_text_color(u->val, col(r->vcolor ? r->vcolor : tap ? MV_C_SPACE : MV_C_TEXT), 0);
        right -= 12;
    }
    bool under = r->bar >= 0 && r->hint[0];      // a bar with a hint gets a line of its own
    show(u->bar, r->bar >= 0);
    if (r->bar >= 0 && !under) {
        right = ROW_W - 14 - 60 - 150;           // bars line up under each other
        lv_obj_set_pos(u->bar, right, pad + 6);
        lv_obj_set_width(u->bar, 150);
        right -= 12;
    }
    if (r->bar >= 0) {
        lv_bar_set_value(u->bar, r->bar, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(u->bar, col(r->vcolor ? r->vcolor : r->color == MV_C_GOOD ? MV_C_GOOD : MV_C_SPACE), LV_PART_INDICATOR);
    }
    show(u->icon, r->icon != 0);
    if (r->icon) {
        const lv_image_dsc_t *img = face ? &s_face_img[r->icon & 3] : &s_menu_img[r->icon < MV_I_COUNT ? r->icon : 0];
        if (lv_image_get_src(u->icon) != img) lv_image_set_src(u->icon, img);
        lv_obj_set_style_image_recolor(u->icon, col(r->color == MV_C_TEXT ? MV_C_ACCENT : r->color), 0);
        lv_obj_set_style_image_recolor_opa(u->icon, face ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    }
    set_text(u->txt, r->text);
    lv_obj_set_style_text_font(u->txt, f, 0);
    lv_obj_set_style_text_color(u->txt, col(r->color), 0);
    lv_obj_set_width(u->txt, right - left);
    lv_obj_set_pos(u->txt, left, pad);
    int h = pad + text_h(r->text, f, right - left);
    if (under) {
        lv_obj_set_pos(u->bar, left, h + 6);
        lv_obj_set_width(u->bar, ROW_W - 14 - left);
        h += 6 + 14 + 3;
    }
    show(u->hint, r->hint[0] != 0);
    if (r->hint[0]) {
        set_text(u->hint, r->hint);
        lv_obj_set_style_text_color(u->hint, col(r->armed ? MV_C_BAD : MV_C_DIM), 0);
        lv_obj_set_pos(u->hint, left, h + 3);
        lv_obj_set_width(u->hint, ROW_W - 14 - left);
        h += 3 + text_h(r->hint, F_HINT, ROW_W - 14 - left);
    }
    h += pad;
    if (face && h < MV_FACE_H + 20) h = MV_FACE_H + 20;
    int top = 0;
    if (tap && h < 60) { top = (60 - h) / 2; h = 60; }
    if (r->icon) lv_obj_set_pos(u->icon, 14, (h - (face ? MV_FACE_H : MENU_ICON)) / 2 - top);
    lv_obj_set_style_pad_top(u->bg, top, 0);
    if (r->armed) lv_obj_set_style_pad_top(u->bg, top - 3, 0);   // the border must not move the text
    lv_obj_set_style_pad_left(u->bg, r->armed ? -3 : 0, 0);
    lv_obj_set_y(u->bg, y);
    lv_obj_set_height(u->bg, h);
    return h;
}

// the faces belong to their rulers: painted again only when one of them has an heir
static void render_faces(const be_game_t *g)
{
    static uint32_t drawn[BE_NATIONS];
    for (int n = 1; n < BE_NATIONS; n++) {
        const be_nation_t *N = &g->nation[n];
        uint32_t key = 2166136261u ^ (uint32_t)(N->leader_trait | g->era << 4 | (N->leader_age > 52) << 8);
        for (const char *c = N->leader; *c; c++) key = (key ^ (uint8_t)*c) * 16777619u;
        if (key == drawn[n]) continue;
        drawn[n] = key;
        mv_art_ruler(s_face_px[n], g, n);
        lv_obj_invalidate(s_list);
    }
}
static void render_picture(const be_game_t *g, int pic, int h)
{
    static int drawn = -1;
    int key = pic << 16 | h << 4 | g->era;
    if (key == drawn) return;
    drawn = key;
    mv_art(s_pic_px, ROW_W, h, pic, g->era);
    lv_canvas_set_buffer(s_pic, s_pic_px, ROW_W, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_invalidate(s_pic);
}

static int render_rows(const mv_view_t *v, int y)
{
    for (int i = 0; i < v->n_rows; i++) {
        const mv_row_t *r = &v->rows[i];
        if (r->kind == MV_ROW_HEAD && i) y += 6;
        y += render_row(row_ui(i), r, y) + (r->kind == MV_ROW_ACTION ? 8 : r->kind == MV_ROW_INFO ? 4 : 0);
    }
    return y;
}

static void render_list(const be_game_t *g, const mv_view_t *v)
{
    int y = 10, pic = v->screen == MV_DECISION ? mv_art_decision(g) : v->screen == MV_ENDING ? mv_art_ending(g->era, g->ext2.ending) :
                      v->screen == MV_GAMEOVER ? mv_art_ending(g->era, 0) : MV_PIC_NONE;
    bool asks = v->screen == MV_DECISION && !pic && g->d_a > 0 && g->d_a < BE_NATIONS;      // a ruler speaks for themselves
    bool face = v->screen == MV_RIVAL || v->screen == MV_DEAL || asks;
    const lv_image_dsc_t *who = &s_face_img[(asks ? g->d_a : v->arg) & 3];
    render_faces(g);
    show(s_face, face);
    if (face && lv_image_get_src(s_face) != who) lv_image_set_src(s_face, who);
    int left = face ? MV_FACE_W + 8 : 0, body = v->body[0] ? text_h(v->body, F_TEXT, ROW_W - 28 - left) + 14 : 0;
    if (face && body < MV_FACE_H + 14) body = MV_FACE_H + 14;
    show(s_pic, pic != MV_PIC_NONE);
    if (pic) {                                   // the picture takes what the words and the answers leave
        int h = MV_H - HEAD_H - 4 - body - render_rows(v, 0) - 24;
        h = h > PIC_MAX ? PIC_MAX : h < PIC_MIN ? PIC_MIN : h;
        render_picture(g, pic, h);
        y += h + 2;
    }
    show(s_body, v->body[0] != 0);
    if (v->body[0]) {
        set_text(s_body, v->body);
        lv_obj_set_pos(s_body, PAD + 14 + left, y);
        lv_obj_set_width(s_body, ROW_W - 28 - left);
    }
    y = render_rows(v, y + body);
    for (int i = v->n_rows; i < s_rows_made; i++) show(s_row[i].bg, false);

    int top = v->chart ? CHART_Y + CHART_H : HEAD_H + (v->tab >= 0 ? TAB_H : 0), h = MV_H - top;
    if (v->scene_menu) {                         // a sheet from the bottom: the town stays in view
        h = y + 24;
        if (h > SHEET_MAX) h = SHEET_MAX;
        top = MV_H - h;
    }
    lv_obj_set_pos(s_list, 0, top);
    lv_obj_set_height(s_list, h);
    lv_obj_set_style_radius(s_list, v->scene_menu ? 28 : 0, 0);
    lv_obj_set_style_pad_bottom(s_list, v->scene_menu ? 24 : pic ? 14 : 44, 0);   // lets the last row scroll clear of the round corners

    int depth = v->depth < 0 ? 0 : v->depth >= MV_DEPTH ? MV_DEPTH - 1 : v->depth;
    int key = (int)v->screen << 16 | (v->arg & 0xffff);
    if (depth != s_cur_depth || key != s_cur_key) {
        bool back = depth < s_cur_depth && s_scroll_key[depth] == key;
        lv_obj_update_layout(s_list);
        lv_obj_scroll_to_y(s_list, back ? s_scroll[depth] : 0, LV_ANIM_OFF);
        s_cur_depth = depth;
        s_cur_key = s_scroll_key[depth] = key;
    }
    s_scroll[depth] = lv_obj_get_scroll_y(s_list);
}

uint16_t *mv_ui_scene(uint16_t *scene)
{
    uint16_t *was = s_scene;
    s_scene = scene;
    lv_canvas_set_buffer(s_canvas, s_scene, MV_SCENE_W, MV_SCENE_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_invalidate(s_canvas);
    return was;
}

void mv_ui_render(const be_game_t *g, const mv_view_t *v, const mv_nav_t *nav)
{
    static const char *const tabs[2][4] = { { "Goal", "Realm", "Rivals", "More" }, { "People", "Army", "Science", "Cities" } };
    bool scene = v->is_map || v->is_scene, list = !scene || v->scene_menu;
    s_screen = v->screen;
    render_header(g, v, nav);
    show(s_canvas, scene);
    show(s_card, scene && !v->scene_menu);
    if (scene) render_scene(g, v);
    else { show(s_realm, false); show(s_prev, false); show(s_next, false); }
    show(s_tabs, v->tab >= 0);
    for (int i = 0; i < 4 && v->tab >= 0; i++) {
        border(s_tab[i], i == v->tab ? 2 : 0, k_col[MV_C_ACCENT]);
        set_text(lv_obj_get_child(s_tab[i], 0), tabs[v->chart != 0][i]);
        lv_obj_set_style_text_color(lv_obj_get_child(s_tab[i], 0), col(i == v->tab ? MV_C_ACCENT : MV_C_DIM), 0);
    }
    show(s_chart, v->chart != 0);
    if (v->chart) render_chart(g, v->chart - 1);
    show(s_list, list);
    if (list) render_list(g, v);
    else { s_cur_depth = v->depth; s_cur_key = -1; }
    show(s_pop, v->help[0] != 0);
    if (v->help[0]) set_text(s_pop_lbl, v->help);
}

void mv_ui_toast(const char *msg)
{
    if (!msg || !msg[0]) return;
    lv_label_set_text(s_toast_lbl, msg);
    show(s_toast, true);
    s_toast_until = lv_tick_get() + 2000;
}
void mv_ui_tick(void)
{
    if (s_toast && !lv_obj_has_flag(s_toast, LV_OBJ_FLAG_HIDDEN) && (int32_t)(lv_tick_get() - s_toast_until) >= 0) show(s_toast, false);
}
void mv_ui_report(const char *text)
{
    if (text) lv_label_set_text(s_report_lbl, text);
    show(s_report, text != NULL);
}
bool mv_ui_report_open(void) { return s_report && !lv_obj_has_flag(s_report, LV_OBJ_FLAG_HIDDEN); }
void mv_ui_black(bool on) { show(s_black, on); }
