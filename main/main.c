// Beyond Earth - firmware entry for the ESP-Mosaico (ESP32-S31, 480x480 touch AMOLED).
// Original code, MIT licence. The simulation and the scenes in game/ come from the Cardputer Zero version.
// Core 0 runs the world and the texts (app_main), core 1 paints the living picture (paint_task).
// Input: the whole screen is touch. The AI button on the back is a shortcut: press = pause, hold = sleep.
#include "be_sim.h"
#include "be_art.h"
#include "be_paint.h"
#include "mv_scene.h"
#include "mv_ui.h"
#include "mv_view.h"

#include "bsp/battery.h"
#include "bsp/esp_mosaico.h"
#include "bsp/imu.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "iot_button.h"
#include "iris_ota_support.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "beyond";

static be_game_t s_game;
static mv_nav_t s_nav;
static mv_view_t s_view;

/* ---------------- storage ---------------- */
static nvs_handle_t s_nvs;
static bool s_nvs_ok;
static bool s_save_bad;                          // the last save did not work
// Versions 0.6 kept their world under "world5", 0.5 under "world", and neither can read ours. We read them once and never
// write them, so an older copy of the game that was saved as an idea still finds its own world.
#define WORLD_KEY "world8"
static const char *const k_old_worlds[] = { "world5", "world" };

static bool store_open(void)
{
    if (s_nvs_ok) return true;
    // Other Mosaico apps keep their settings in this partition too, so never erase it: play without saving instead.
    esp_err_t e = nvs_flash_init();
    if (e != ESP_OK || nvs_open("beyond", NVS_READWRITE, &s_nvs) != ESP_OK) {
        ESP_LOGW(TAG, "no storage, the world will not be saved");
        return false;
    }
    s_nvs_ok = true;
    return true;
}

static void store_save(void)
{
    if (!store_open()) return;
    uint8_t *buf = malloc(sizeof(be_game_t));
    if (!buf) { ESP_LOGW(TAG, "save: no memory"); return; }
    size_t n = be_save(&s_game, buf, sizeof(be_game_t));
    esp_err_t e = nvs_set_blob(s_nvs, WORLD_KEY, buf, n);
    if (e == ESP_OK) e = nvs_commit(s_nvs);
    free(buf);
    s_save_bad = e != ESP_OK;
    ESP_LOGI(TAG, "saved %u bytes (%s)", (unsigned)n, esp_err_to_name(e));
}

static bool load_from(const char *key)
{
    size_t n = 0;
    if (nvs_get_blob(s_nvs, key, NULL, &n) != ESP_OK || !n || n > 2 * sizeof(be_game_t)) return false;
    uint8_t *buf = malloc(n);
    if (!buf) return false;
    bool ok = nvs_get_blob(s_nvs, key, buf, &n) == ESP_OK && be_load(&s_game, buf, n);
    free(buf);
    ESP_LOGI(TAG, "world \"%s\", %u bytes: %s", key, (unsigned)n, ok ? "opened" : "not readable");
    return ok;
}
static bool store_load(void)
{
    if (!store_open()) return false;
    nvs_stats_t st;
    if (nvs_get_stats(NULL, &st) == ESP_OK) ESP_LOGI(TAG, "storage: %u of %u entries free", (unsigned)st.free_entries, (unsigned)st.total_entries);
    if (load_from(WORLD_KEY)) return true;
    for (unsigned i = 0; i < sizeof(k_old_worlds) / sizeof(k_old_worlds[0]); i++) if (load_from(k_old_worlds[i])) return true;
    return false;
}

static void settings_load(void)
{
    if (!store_open()) return;
    uint8_t v;
    if (nvs_get_u8(s_nvs, "speed", &v) == ESP_OK) s_nav.speed = v & 3;
    if (s_nav.speed) s_nav.last_speed = s_nav.speed;
    if (nvs_get_u8(s_nvs, "bright", &v) == ESP_OK && v >= 20 && v <= 100) s_nav.bright = v;
    if (nvs_get_u8(s_nvs, "vol", &v) == ESP_OK && v <= 100) s_nav.volume = v;
    if (nvs_get_u8(s_nvs, "asleep", &v) == ESP_OK) s_nav.autosleep = v <= 2 ? v : 1;
    if (nvs_get_u8(s_nvs, "haptic", &v) == ESP_OK) s_nav.haptic = v ? 1 : 0;
    if (nvs_get_u8(s_nvs, "tilt", &v) == ESP_OK && v <= 2) s_nav.tilt = v;
    if (nvs_get_u8(s_nvs, "calm", &v) == ESP_OK) s_nav.calm = v ? 1 : 0;
    uint32_t h;
    if (nvs_get_u32(s_nvs, "help", &h) == ESP_OK) s_nav.help_seen = h;
    size_t n = sizeof(s_nav.runs);
    if (nvs_get_blob(s_nvs, "runs", s_nav.runs, &n) != ESP_OK || n != sizeof(s_nav.runs)) memset(s_nav.runs, 0, sizeof(s_nav.runs));
}

static void settings_save(void)
{
    if (!store_open()) return;
    nvs_set_u8(s_nvs, "speed", (uint8_t)s_nav.speed);
    nvs_set_u8(s_nvs, "bright", (uint8_t)s_nav.bright);
    nvs_set_u8(s_nvs, "vol", (uint8_t)s_nav.volume);
    nvs_set_u8(s_nvs, "asleep", (uint8_t)s_nav.autosleep);
    nvs_set_u8(s_nvs, "haptic", (uint8_t)s_nav.haptic);
    nvs_set_u8(s_nvs, "tilt", (uint8_t)s_nav.tilt);
    nvs_set_u8(s_nvs, "calm", (uint8_t)s_nav.calm);
    nvs_set_u32(s_nvs, "help", s_nav.help_seen);
    nvs_set_blob(s_nvs, "runs", s_nav.runs, sizeof(s_nav.runs));
    nvs_commit(s_nvs);
}

/* ---------------- sound and vibration: short sequences on a task ---------------- */
#define SR 48000                                 // the BSP opens the codec bus at 48 kHz, stereo slots
#define TAP_MS 18
#define TAP_STRENGTH 70
#define RUMBLE_STRENGTH 55                       // a launch and a war shake the board while they sound
typedef struct { uint8_t sfx; bool tap, rumble; } fx_t;
static QueueHandle_t s_fx_q;
static esp_codec_dev_handle_t s_spk;
static bool s_motor_ok;

typedef struct { uint16_t hz, ms; } tone_t;
static const tone_t k_seq_move[]  = { { 880, 18 }, { 0, 0 } };
static const tone_t k_seq_ok[]    = { { 660, 30 }, { 990, 40 }, { 0, 0 } };
static const tone_t k_seq_back[]  = { { 520, 30 }, { 0, 0 } };
static const tone_t k_seq_deny[]  = { { 220, 90 }, { 0, 0 } };
static const tone_t k_seq_event[] = { { 523, 70 }, { 659, 70 }, { 784, 110 }, { 0, 0 } };
static const tone_t k_seq_space[] = { { 392, 80 }, { 523, 80 }, { 784, 80 }, { 1047, 160 }, { 0, 0 } };
static const tone_t k_seq_war[]   = { { 196, 120 }, { 147, 180 }, { 0, 0 } };
static const tone_t k_seq_fanfare[] = { { 523, 90 }, { 523, 60 }, { 659, 90 }, { 784, 120 }, { 0, 40 }, { 659, 80 }, { 1047, 220 }, { 0, 0 } };
static const tone_t k_seq_launch[]  = { { 110, 90 }, { 131, 90 }, { 165, 90 }, { 220, 90 }, { 330, 90 }, { 494, 90 }, { 740, 90 }, { 1109, 160 }, { 0, 0 } };
static const tone_t k_seq_newyear[] = { { 1319, 50 }, { 1568, 70 }, { 0, 0 } };
static const tone_t *const k_seqs[] = { NULL, k_seq_move, k_seq_ok, k_seq_back, k_seq_deny, k_seq_event, k_seq_space, k_seq_war,
                                        k_seq_fanfare, k_seq_launch, k_seq_newyear };

static void play(const tone_t *t)
{
    static int16_t buf[2 * 256];
    static const tone_t silence[] = { { 0, 60 }, { 0, 0 } };   // flushes the last tone out of the DMA buffers
    for (int pass = 0; pass < 2; pass++, t = silence) {
        for (; t->ms; t++) {
            int total = SR / 1000 * t->ms;
            float ph = 0, inc = 2.0f * (float)M_PI * t->hz / SR;
            for (int done = 0; done < total;) {
                int n = total - done > 256 ? 256 : total - done;
                for (int i = 0; i < n; i++) {
                    int k = done + i;
                    float env = k < 240 ? k / 240.0f : (total - k < 600 ? (total - k) / 600.0f : 1.0f);
                    buf[2 * i] = buf[2 * i + 1] = (int16_t)(sinf(ph) * 5000.0f * env);
                    ph += inc;
                    if (ph > 6.2831853f) ph -= 6.2831853f;
                }
                if (esp_codec_dev_write(s_spk, buf, n * 4) != ESP_CODEC_DEV_OK) return;
                done += n;
            }
        }
    }
}

static void fx_task(void *arg)
{
    (void)arg;
    fx_t f;
    for (;;) {
        if (xQueueReceive(s_fx_q, &f, portMAX_DELAY) != pdTRUE) continue;
        if (f.tap && s_motor_ok) {
            bsp_motor_set_strength(TAP_STRENGTH);
            vTaskDelay(pdMS_TO_TICKS(TAP_MS));
            bsp_motor_set(false);
        }
        bool rumble = s_motor_ok && f.rumble;
        if (rumble) bsp_motor_set_strength(RUMBLE_STRENGTH);
        if (f.sfx && s_spk) play(k_seqs[f.sfx]);
        else if (rumble) vTaskDelay(pdMS_TO_TICKS(400));
        if (rumble) bsp_motor_set(false);
    }
}

static void fx(int id, bool tap)
{
    fx_t f = { 0, tap && s_nav.haptic, s_nav.haptic && (id == MV_SFX_LAUNCH || id == MV_SFX_WAR) };
    if (s_nav.volume && id > 0 && id < (int)(sizeof(k_seqs) / sizeof(k_seqs[0]))) f.sfx = (uint8_t)id;
    if (s_fx_q && (f.sfx || f.tap || f.rumble)) xQueueSend(s_fx_q, &f, 0);
}

static void fx_init(void)
{
    s_motor_ok = bsp_motor_init() == ESP_OK;
    if (!s_motor_ok) ESP_LOGW(TAG, "no vibration motor");
    esp_codec_dev_handle_t spk = bsp_audio_codec_speaker_init();
    esp_codec_dev_sample_info_t fs = { .bits_per_sample = 16, .channel = 2, .sample_rate = SR };
    if (spk && esp_codec_dev_open(spk, &fs) == ESP_CODEC_DEV_OK) {
        esp_codec_dev_set_out_vol(spk, s_nav.volume);
        s_spk = spk;
    } else {
        ESP_LOGW(TAG, "no audio");
    }
    s_fx_q = xQueueCreate(4, sizeof(fx_t));
    if (s_fx_q) xTaskCreate(fx_task, "fx", 4096, NULL, 5, NULL);
}

/* ---------------- input ---------------- */
// Touches arrive from the LVGL task, the AI button from the button timer. The main loop handles both.
typedef enum { EV_TOUCH, EV_AI_CLICK, EV_AI_HOLD } ev_kind_t;
typedef struct { ev_kind_t kind; mv_input_t in; } ev_t;
static QueueHandle_t s_events;

static atomic_uint s_touch_at;                   // microseconds, 0 = already answered

static void on_touch(const mv_input_t *in)
{
    atomic_store(&s_touch_at, (unsigned)esp_timer_get_time() | 1u);
    ev_t e = { EV_TOUCH, *in };
    xQueueSend(s_events, &e, 0);
}

static void on_ai_button(void *btn, void *kind)
{
    (void)btn;
    ev_t e = { (ev_kind_t)(intptr_t)kind, { 0 } };
    xQueueSend(s_events, &e, 0);
}

static void button_init(void)
{
    button_handle_t btn[1] = { 0 };
    int n = 0;
    if (bsp_iot_button_create(btn, &n, 1) != ESP_OK || !btn[0]) { ESP_LOGW(TAG, "no AI button"); return; }
    iot_button_register_cb(btn[0], BUTTON_SINGLE_CLICK, NULL, on_ai_button, (void *)(intptr_t)EV_AI_CLICK);
    iot_button_register_cb(btn[0], BUTTON_LONG_PRESS_START, NULL, on_ai_button, (void *)(intptr_t)EV_AI_HOLD);
}

/* ---------------- the living picture ---------------- */
// The painter works on a copy of the world, so the game and the touches never wait for it.
EXT_RAM_BSS_ATTR static be_game_t s_shot;        // all under s_shot_lock
EXT_RAM_BSS_ATTR static mv_view_t s_shot_view;
static mv_nav_t s_shot_nav;
static SemaphoreHandle_t s_shot_lock;
static TaskHandle_t s_painter;
static atomic_uint s_answer_to;                  // the touch that the newest texts answer, see s_touch_at
static atomic_bool s_paint_on, s_calm, s_texts_new;
static struct { atomic_uint frames, busy_us, worst_us, shown, finish_us, text_us, touch_us, text_stack; } s_perf;

// The last step of a picture (light and size) is cut in strips. The painter and a helper on the other core each take the
// next strip that is left, so a busy core 0 slows the picture down but never blocks it for more than one strip.
static struct { void (*part)(int); atomic_int parts, next, done; TaskHandle_t helper; SemaphoreHandle_t all; } s_share;

static bool share_work(void)                     // true for the one who finished the last strip
{
    bool last = false;
    for (int i; (i = atomic_fetch_add(&s_share.next, 1)) < s_share.parts;) {
        s_share.part(i);
        last = atomic_fetch_add(&s_share.done, 1) + 1 == s_share.parts;
    }
    return last;
}

static void helper_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (share_work()) xSemaphoreGive(s_share.all);
    }
}

static void share_parts(void (*part)(int), int parts)
{
    int64_t t0 = esp_timer_get_time();
    s_share.part = part;
    atomic_store(&s_share.parts, parts);
    atomic_store(&s_share.done, 0);
    atomic_store(&s_share.next, 0);              // from here on both may take strips
    xTaskNotifyGive(s_share.helper);
    if (!share_work()) xSemaphoreTake(s_share.all, portMAX_DELAY);
    atomic_fetch_add(&s_perf.finish_us, (unsigned)(esp_timer_get_time() - t0));
}

static void share_world(void)
{
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    s_shot = s_game;
    s_shot_view = s_view;
    s_shot_nav = s_nav;
    xSemaphoreGive(s_shot_lock);
    atomic_store(&s_texts_new, true);
    atomic_store(&s_calm, s_nav.calm || (s_nav.battery >= 0 && s_nav.battery <= 20 && !s_nav.charging));
    atomic_store(&s_paint_on, s_view.is_map || s_view.is_scene);
    if (s_painter) xTaskNotifyGive(s_painter);
}

// Three pictures: one on the glass, one being painted, and one in between, the newest finished one. The display holds
// LVGL's lock while it sends a picture, so the painter leaves its picture here and goes on, and LVGL's own task
// collects it before it draws. Bit 0 marks a picture that has not been on the glass yet.
#define FRESH 1u
static atomic_uintptr_t s_between;

static uint16_t *leave_picture(uint16_t *done)      // returns a free one
{
    return (uint16_t *)(atomic_exchange(&s_between, (uintptr_t)done | FRESH) & ~(uintptr_t)FRESH);
}

static void collect_picture(lv_timer_t *t)
{
    static uint16_t *shown;
    if (!shown) shown = lv_timer_get_user_data(t);
    if (!(atomic_load(&s_between) & FRESH)) return;
    shown = (uint16_t *)(atomic_exchange(&s_between, (uintptr_t)shown) & ~(uintptr_t)FRESH);
    mv_ui_scene(shown);
    atomic_fetch_add(&s_perf.shown, 1);
}

// LVGL's lock is taken most of the time while pictures move, so the game never waits for it: it leaves the texts, messages
// and the dark screen here, and LVGL's own task shows them.
static struct { char toast[64], report[400]; bool toast_new, report_new, report_on, black; } s_note;    // under s_shot_lock
static bool s_report_on;                         // the game's own copy

static void toast(const char *t)
{
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    snprintf(s_note.toast, sizeof(s_note.toast), "%s", t);
    s_note.toast_new = true;
    xSemaphoreGive(s_shot_lock);
}
static void report(const char *t)                // NULL closes it
{
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    if (t) snprintf(s_note.report, sizeof(s_note.report), "%s", t);
    s_note.report_on = s_report_on = t != NULL;
    s_note.report_new = true;
    xSemaphoreGive(s_shot_lock);
}
static void ui_black(bool on)
{
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    s_note.black = on;
    xSemaphoreGive(s_shot_lock);
}

// The brightness is a command on the same wires as the pictures. Sent from another task it can meet a
// picture on its way, and that picture is lost ("acquire spi bus failed"). So LVGL's task sends it.
static atomic_int s_bright;                      // what the player wants, 20..100

static void show_brightness(bool black)
{
    static int now = -1;
    int want = black ? 0 : atomic_load(&s_bright);
    if (want != now && bsp_display_brightness_set(want) == ESP_OK) now = want;
}

static void show_texts(lv_timer_t *t)            // in LVGL's task
{
    (void)t;
    EXT_RAM_BSS_ATTR static be_game_t g;
    EXT_RAM_BSS_ATTR static mv_view_t v;
    static mv_nav_t nav;
    static char text[sizeof(s_note.report)], msg[sizeof(s_note.toast)];
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);  // held only while something is copied
    bool draw = atomic_exchange(&s_texts_new, false), say = s_note.toast_new, rep = s_note.report_new, rep_on = s_note.report_on, black = s_note.black;
    if (draw) { g = s_shot; v = s_shot_view; nav = s_shot_nav; }
    if (say) memcpy(msg, s_note.toast, sizeof(msg));
    if (rep) memcpy(text, s_note.report, sizeof(text));
    s_note.toast_new = s_note.report_new = false;
    xSemaphoreGive(s_shot_lock);
    int64_t t0 = esp_timer_get_time();
    if (draw) {
        mv_ui_render(&g, &v, &nav);
        unsigned at = atomic_exchange(&s_answer_to, 0), took = at ? (unsigned)esp_timer_get_time() - at : 0;
        if (took > atomic_load(&s_perf.touch_us)) atomic_store(&s_perf.touch_us, took);
    }
    if (say) mv_ui_toast(msg);
    if (rep) mv_ui_report(rep_on ? text : NULL);
    mv_ui_black(black);
    show_brightness(black);
    mv_ui_tick();
    unsigned us = (unsigned)(esp_timer_get_time() - t0);
    if (us > atomic_load(&s_perf.text_us)) atomic_store(&s_perf.text_us, us);
    if (draw) atomic_store(&s_perf.text_stack, (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

static void paint_task(void *arg)
{
    uint16_t *back = arg;
    EXT_RAM_BSS_ATTR static be_game_t g;
    EXT_RAM_BSS_ATTR static mv_view_t v;
    for (;;) {
        if (!atomic_load(&s_paint_on)) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); continue; }
        int64_t t0 = esp_timer_get_time();
        xSemaphoreTake(s_shot_lock, portMAX_DELAY);
        g = s_shot;
        v = s_shot_view;
        xSemaphoreGive(s_shot_lock);
        if (v.is_map || v.is_scene) {
            mv_scene_paint(&g, &v, back, lv_tick_get());
            int64_t t1 = esp_timer_get_time();
            back = leave_picture(back);
            unsigned us = (unsigned)(t1 - t0);
            atomic_fetch_add(&s_perf.frames, 1);
            atomic_fetch_add(&s_perf.busy_us, us);
            if (us > atomic_load(&s_perf.worst_us)) atomic_store(&s_perf.worst_us, us);
        }
        int left = (atomic_load(&s_calm) ? 83 : 33) - (int)((esp_timer_get_time() - t0) / 1000);
        vTaskDelay(pdMS_TO_TICKS(left > 4 ? left : 4));      // always leaves time for the idle task
    }
}

// One line every 30 s, to compare versions with real numbers.
static void perf_log(int64_t now)
{
    static int64_t last;
    if (now - last < 30000000LL) return;
    unsigned n = atomic_exchange(&s_perf.frames, 0), busy = atomic_exchange(&s_perf.busy_us, 0);
    unsigned shown = atomic_exchange(&s_perf.shown, 0), worst = atomic_exchange(&s_perf.worst_us, 0);
    unsigned finish = atomic_exchange(&s_perf.finish_us, 0);
    static uint32_t idle_was[2];
    int load[2];
    for (int c = 0; c < 2; c++) {                // the run time counter ticks in microseconds
        uint32_t idle = (uint32_t)ulTaskGetIdleRunTimeCounterForCore(c), d = idle - idle_was[c];
        idle_was[c] = idle;
        load[c] = 100 - (int)((uint64_t)d * 100 / (uint64_t)(now - last));
    }
    unsigned text = atomic_exchange(&s_perf.text_us, 0), touch = atomic_exchange(&s_perf.touch_us, 0);
    if (last) ESP_LOGI(TAG, "perf: core 0 %d%%, core 1 %d%%, slowest texts %u us, slowest answer to a touch %u us, LVGL stack left %u", load[0], load[1], text, touch, atomic_load(&s_perf.text_stack));
    if (last && n)
        ESP_LOGI(TAG, "perf: %u.%u pictures/s painted, %u.%u shown, paint %u us (worst %u, light and size %u), stack left %u and %u, internal free %u (min %u, block %u), psram free %u",
                 (unsigned)(n * 1000000ULL / (unsigned)(now - last)), (unsigned)(n * 10000000ULL / (unsigned)(now - last) % 10),
                 (unsigned)(shown * 1000000ULL / (unsigned)(now - last)), (unsigned)(shown * 10000000ULL / (unsigned)(now - last) % 10),
                 busy / n, worst, finish / n, s_painter ? (unsigned)uxTaskGetStackHighWaterMark(s_painter) : 0,
                 s_share.helper ? (unsigned)uxTaskGetStackHighWaterMark(s_share.helper) : 0, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    last = now;
}

/* ---------------- tilt and battery ---------------- */
static void sensors_init(void)
{
    s_nav.has_tilt = bsp_imu_init() == ESP_OK && bsp_imu_start(NULL) == ESP_OK;
    if (!s_nav.has_tilt) ESP_LOGW(TAG, "no tilt sensor");
    mv_scene_tilt_off();
    if (bsp_battery_init() != ESP_OK) ESP_LOGW(TAG, "no battery gauge");
}

static void sensors_poll(int64_t now)
{
    static int64_t tilt_at, battery_at;
    static float lean;
    if (now - tilt_at > 40000) {
        tilt_at = now;
        float x, y, z;
        if (!s_nav.has_tilt || !s_nav.tilt) mv_scene_tilt_off();
        else if (s_view.is_scene && bsp_imu_get_accel(&x, &y, &z) == ESP_OK) {
            // the sensor feels the push from below: with the right side down, x (to the right) turns negative
            float to = s_nav.tilt == 2 ? x : -x;
            lean += (to - lean) * 0.25f;
            mv_scene_tilt(lean);
        }
    }
    if (now - battery_at > 30000000LL || !battery_at) {
        battery_at = now;
        bsp_battery_status_t b;
        int was = s_nav.battery;
        if (bsp_battery_read(&b) == ESP_OK && b.voltage_mv > 2500 && b.state_of_charge <= 100) {
            s_nav.battery = b.state_of_charge;
            s_nav.charging = b.current_ma > 0;
            if (was > 10 && s_nav.battery <= 10 && !s_nav.charging) {
                store_save();
                toast("Battery low, world saved");
            }
        } else s_nav.battery = -1;
    }
}

/* ---------------- sleep and wake report ---------------- */
// Sleep turns every AMOLED pixel off but keeps touch alive, so a tap can wake the board.
static bool s_sleeping;
static int64_t s_last_input;
static uint32_t s_sleep_months, s_sleep_log;
static int32_t s_sleep_pop;

static void go_sleep(void)
{
    if (s_sleeping) return;
    s_sleeping = true;
    s_sleep_months = s_game.months;
    s_sleep_log = s_game.log_total;
    s_sleep_pop = be_nation_pop(&s_game, 0);
    store_save();
    atomic_store(&s_paint_on, false);
    ui_black(true);
    ESP_LOGI(TAG, "sleep");
}

static void wake_up(void)
{
    s_sleeping = false;
    ui_black(false);
    uint32_t months = s_game.months - s_sleep_months;
    if (months == 0) return;
    char txt[400];
    int n = snprintf(txt, sizeof(txt), "While you rested\n%u years %u months passed.\nPeople %+ld\nNew chronicle entries: %u\n",
                     (unsigned)(months / 12), (unsigned)(months % 12),
                     (long)(be_nation_pop(&s_game, 0) - s_sleep_pop), (unsigned)(s_game.log_total - s_sleep_log));
    for (int i = 0; i < BE_CITIZENS && n < (int)sizeof(txt) - 60; i++) {
        const be_citizen_t *c = &s_game.cit[i];
        if (c->used && c->fav)
            n += snprintf(txt + n, sizeof(txt) - n, "\n%s: food %d, health %d", c->first, c->food, c->health);
    }
    if (s_game.decision && n < (int)sizeof(txt) - 40) snprintf(txt + n, sizeof(txt) - n, "\n\nA decision awaits you!");
    report(txt);
    fx(MV_SFX_EVENT, false);
}

/* ---------------- main ---------------- */
static int month_ms(int speed)
{
    switch (speed) {
    case 1: return 2000;
    case 2: return 900;
    case 3: return 250;
    default: return 0;
    }
}

static int64_t s_save_at;                        // 0 = nothing waiting to be saved

static void run_command(void)
{
    switch (s_nav.cmd) {
    case MV_CMD_SAVE:
        store_save();
        toast(s_save_bad ? "Could not save" : "Saved");
        break;
    case MV_CMD_NEW:
        be_init_world(&s_game, esp_random(), s_nav.new_opt[0], s_nav.new_opt[1], s_nav.new_opt[2]);
        store_save();
        toast("A new world is born");
        break;
    case MV_CMD_SLEEP: go_sleep(); break;
    default: break;
    }
    s_nav.cmd = MV_CMD_NONE;
}

static void handle_event(const ev_t *e, int64_t now)
{
    s_last_input = now;
    if (s_sleeping) { wake_up(); xQueueReset(s_events); return; }
    if (e->kind == EV_AI_HOLD) { go_sleep(); return; }
    if (s_report_on) { report(NULL); return; }
    mv_input_t in = e->in;
    if (e->kind == EV_AI_CLICK) in = (mv_input_t){ .kind = MV_IN_PAUSE };
    mv_input(&s_nav, &s_game, &in);
    fx(s_nav.sfx, s_nav.sfx != MV_SFX_NONE);
    if (s_nav.toast[0]) toast(s_nav.toast);
    s_nav.toast[0] = 0;
    if (s_nav.settings_changed) {
        s_nav.settings_changed = false;
        atomic_store(&s_bright, s_nav.bright);
        if (s_spk) esp_codec_dev_set_out_vol(s_spk, s_nav.volume);
        settings_save();
    }
    if (s_nav.world_changed) {                   // POWER cuts the supply without warning: save soon after each order
        s_nav.world_changed = false;
        if (!s_save_at) s_save_at = now + 15000000LL;
    }
    run_command();
}

void app_main(void)
{
    ESP_LOGI(TAG, "Beyond Earth starting, game state %u bytes", (unsigned)sizeof(be_game_t));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    store_open();
    iris_ota_support_start();                    // Vibe Mode can find, check and replace the app; also marks it healthy
    if (!bsp_display_start()) { ESP_LOGE(TAG, "display failed"); return; }
    uint16_t *scene = heap_caps_aligned_calloc(64, 1, MV_SCENE_BYTES, MALLOC_CAP_SPIRAM);
    uint16_t *scene2 = heap_caps_aligned_calloc(64, 1, MV_SCENE_BYTES, MALLOC_CAP_SPIRAM);
    s_shot_lock = xSemaphoreCreateMutex();
    s_events = xQueueCreate(16, sizeof(ev_t));
    uint16_t *scene3 = heap_caps_aligned_calloc(64, 1, MV_SCENE_BYTES, MALLOC_CAP_SPIRAM);
    if (!scene || !scene2 || !scene3 || !s_shot_lock || !s_events) { ESP_LOGE(TAG, "no memory"); return; }

    mv_init(&s_nav);
    settings_load();
    art_title(scene, 0);
    atomic_store(&s_bright, s_nav.bright);
    if (bsp_display_lock(-1)) { mv_ui_splash(scene); show_brightness(false); bsp_display_unlock(); }

    int64_t t0 = esp_timer_get_time();
    if (!store_load()) {
        be_init(&s_game, esp_random());
        s_nav.depth = 1;                         // first run: choose the era, map and rivals
        s_nav.scr[1] = MV_CONFIRM_NEW;
        ESP_LOGI(TAG, "new world");
    } else {
        ESP_LOGI(TAG, "world loaded: %d", s_game.year);
    }
    fx_init();
    button_init();
    sensors_init();
    while (esp_timer_get_time() - t0 < 2500000) {    // the Earth turns while we get ready
        art_title(scene2, (uint32_t)((esp_timer_get_time() - t0) / 1000));
        if (bsp_display_lock(200)) {
            memcpy(scene, scene2, (size_t)TITLE_W * TITLE_H * 2);
            mv_ui_splash_changed();
            bsp_display_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (bsp_display_lock(-1)) {
        mv_ui_create(scene, on_touch);
        mv_build(&s_nav, &s_game, &s_view);
        mv_ui_render(&s_game, &s_view, &s_nav);
        atomic_store(&s_between, (uintptr_t)scene3);
        lv_timer_create(collect_picture, 5, scene);
        lv_timer_create(show_texts, 10, NULL);
        bsp_display_unlock();
    }
    share_world();
    s_share.all = xSemaphoreCreateBinary();
    if (s_share.all && xTaskCreatePinnedToCore(helper_task, "paint2", 3072, NULL, 1, &s_share.helper, 0) == pdPASS) p_share = share_parts;
    else ESP_LOGW(TAG, "painting on one core");
    if (xTaskCreatePinnedToCore(paint_task, "paint", 10240, scene2, 1, &s_painter, 1) != pdPASS) ESP_LOGE(TAG, "no painter");
    ESP_LOGI(TAG, "free heap %u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));

    int64_t last_month = esp_timer_get_time(), last_ui = 0, last_save = last_month;
    s_last_input = last_month;
    uint8_t last_decision = 0;
    uint16_t last_log = s_game.log_total;
    bool dirty = true;

    for (;;) {
        int64_t now = esp_timer_get_time();
        ev_t e;
        bool touched = false;                    // the answer to a finger goes out at once
        for (TickType_t wait = pdMS_TO_TICKS(20); xQueueReceive(s_events, &e, wait) == pdTRUE; wait = 0) {
            now = esp_timer_get_time();
            handle_event(&e, now);
            touched = true;
            last_log = s_game.log_total;
            dirty = true;
        }

        // the world clock (slow while the screen sleeps, stopped on a pending decision)
        bool ending = s_game.game_over || s_game.ext.ended == 1;
        int ms = ending ? 0 : month_ms(s_sleeping ? (s_nav.speed ? 1 : 0) : s_nav.help_open ? 0 : s_nav.speed);
        if (ms && now - last_month >= (int64_t)ms * 1000) {
            last_month = now;
            be_step(&s_game);
            if (s_game.ext.ended == 1 && !s_sleeping) fx(MV_SFX_FANFARE, false);
            dirty = true;
            if (!s_sleeping && s_game.log_total != last_log) {
                const be_log_t *l = be_log_get(&s_game, 0);
                if (l && l->kind == BE_LOG_SPACE) fx(MV_SFX_SPACE, false);
                else if (l && l->kind == BE_LOG_WAR) fx(MV_SFX_WAR, false);
            } else if (!s_sleeping && s_game.month == 0) {
                fx(MV_SFX_NEWYEAR, false);
            }
            last_log = s_game.log_total;
        }
        if (mv_check_run(&s_nav, &s_game)) { s_nav.settings_changed = false; settings_save(); store_save(); }
        if (s_game.ach_new) {
            if (!s_sleeping) {
                char t[48];
                snprintf(t, sizeof(t), "Achievement: %s", be_ach_name(s_game.ach_new - 1));
                be_era_text(s_game.era, t, sizeof(t));
                toast(t);
                fx(MV_SFX_FANFARE, false);
            }
            s_game.ach_new = 0;
        }
        if (s_game.decision != last_decision) {
            last_decision = s_game.decision;
            if (s_game.decision && !s_sleeping) fx(MV_SFX_EVENT, false);
        }

        // the texts change with the world and twice a second; the picture moves by itself in paint_task
        if (!s_sleeping && (dirty || now - last_ui > 500000) && (touched || now - last_ui > 40000)) {
            mv_build(&s_nav, &s_game, &s_view);
            if (touched) atomic_store(&s_answer_to, atomic_exchange(&s_touch_at, 0));
            share_world();
            dirty = false;
            last_ui = now;
        }
        if ((s_save_at && now > s_save_at) || now - last_save > 120000000LL) {
            s_save_at = 0;
            last_save = now;
            store_save();
        }
        if (!s_sleeping && s_nav.autosleep && !s_report_on && now - s_last_input > (s_nav.autosleep == 2 ? 300000000LL : 60000000LL)) go_sleep();
        if (!s_sleeping) { sensors_poll(now); perf_log(now); }
    }
}
