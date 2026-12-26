// Beyond Earth for ESP-Mosaico - screens and touch navigation. Original code, MIT licence.
// The screens began as those of the button-driven AI Passport version; here there is no cursor.
#include "mv_view.h"
#include "be_art.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum {
    A_NONE = 0, A_OPEN, A_BACK, A_FOCUS, A_ATTACK, A_DEAL, A_HELP, A_FOLLOW, A_TITLE,
    A_SPACE, A_PERSON, A_COLONY, A_DECIDE, A_SPEED, A_BRIGHT, A_VOLUME, A_ASLEEP, A_HAPTIC, A_SAVE, A_NEW_YES, A_SLEEP, A_NEWOPT,
    A_STUDY, A_LAW, A_BUILD, A_WORK, A_RUSH, A_RECRUIT, A_SHIP, A_TILT, A_CALM,
    A_KEEP, A_ENDNEW,
};
#define OPEN(scr, param) (((scr) << 8) | ((param) & 0xFF))

/* ------------------------------------------------------------------ */
static mv_row_t *row(mv_view_t *v, int kind, const char *fmt, ...)
{
    if (v->n_rows >= MV_ROWS) return &v->rows[MV_ROWS - 1];
    mv_row_t *r = &v->rows[v->n_rows++];
    memset(r, 0, sizeof(*r));
    r->bar = -1;
    r->kind = (uint8_t)kind;
    r->color = kind == MV_ROW_HEAD ? MV_C_ACCENT : MV_C_TEXT;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->text, sizeof(r->text), fmt, ap);
    va_end(ap);
    return r;
}
static mv_row_t *stat(mv_view_t *v, const char *label, const char *fmt, ...)
{
    mv_row_t *r = row(v, MV_ROW_STAT, "%s", label);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->value, sizeof(r->value), fmt, ap);
    va_end(ap);
    return r;
}
static mv_row_t *bar(mv_view_t *v, const char *label, int pct, int good)
{
    mv_row_t *r = row(v, MV_ROW_STAT, "%s", label);
    r->bar = (int8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
    r->vcolor = good ? (pct >= 50 ? MV_C_GOOD : pct >= 25 ? MV_C_ACCENT : MV_C_BAD) : MV_C_SPACE;
    snprintf(r->value, sizeof(r->value), "%d", pct);
    return r;
}
static mv_row_t *act(mv_view_t *v, int a, int arg, const char *fmt, ...)
{
    mv_row_t *r = row(v, MV_ROW_ACTION, "%s", "");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->text, sizeof(r->text), fmt, ap);
    va_end(ap);
    r->act = (int16_t)a;
    r->arg = (int16_t)arg;
    return r;
}
static mv_row_t *info_row(mv_view_t *v, const char *text)
{
    return row(v, MV_ROW_INFO, "%s", text);
}
static mv_row_t *with(mv_row_t *r, int icon) { r->icon = (uint8_t)icon; return r; }
static int ncolor(int n) { return MV_C_N0 + (n & 3); }

static void player_flows(const be_game_t *g, int32_t *f, int32_t *gd, int32_t *s, int32_t *m)
{
    *f = *gd = *s = *m = 0;
    for (int i = 0; i < BE_CITIES; i++) {
        if (!g->city[i].used || g->city[i].owner != BE_PLAYER) continue;
        int32_t a, b, c, d;
        be_city_flows(g, i, &a, &b, &c, &d);
        *f += a; *gd += b; *s += c; *m += d;
    }
    *gd -= g->nation[0].army / 25;
}

/* ------------------------------------------------------------------ */
/* world                                                               */
/* ------------------------------------------------------------------ */
static void build_world(const be_game_t *g, mv_view_t *v)
{
    int it = v->sel_city;
    v->is_map = true;
    snprintf(v->title, sizeof(v->title), "World");
    for (int i = 0; i < 4; i++) { v->info[i][0] = 0; v->info_color[i] = MV_C_TEXT; }
    if (it < 0) {
        const be_nation_t *P = &g->nation[0];
        v->cur_kind = 1;
        snprintf(v->info[0], 48, "%s", P->name);
        v->info_color[0] = MV_C_N0;
        char goal[40];
        int pct;
        be_goal(g, goal, sizeof(goal), &pct);
        snprintf(v->info[1], 48, "%.32s %d%%", goal, pct);
        v->info_color[1] = MV_C_ACCENT;
        int32_t sv[3];
        art_stat_values(g, 0, sv);
        char pop[12];
        if (sv[0] >= 10000) snprintf(pop, sizeof(pop), "%ldk", (long)(sv[0] / 1000 % 100000));
        else snprintf(pop, sizeof(pop), "%ld", (long)(sv[0] % 100000));
        snprintf(v->info[2], 48, "Pop %s  Army %ld  Food %ld", pop, (long)(sv[1] % 1000000), (long)(P->food % 1000000));
        (void)P;
        v->info_color[2] = MV_C_DIM;
        bool urgent;
        snprintf(v->info[3], 48, "%s", be_advice(g, &urgent));
        v->info_color[3] = urgent ? MV_C_BAD : MV_C_SPACE;
        return;
    } else {
        const be_city_t *c = &g->city[it];
        if (c->site == BE_SITE_EARTH) {
            v->cur_kind = 0;
        } else {
            v->cur_kind = c->site == BE_SITE_MOON ? 2 : 3;
        }
        snprintf(v->info[0], 48, "%s", c->name);
        v->info_color[0] = ncolor(c->owner);
        if (c->site == BE_SITE_EARTH)
            if (c->owner == BE_PLAYER) snprintf(v->info[1], 48, "Your %s city - %s", be_focus_name(c->focus), be_terrain_name(be_terrain(g, c->x, c->y)));
            else if ((g->nation[0].war >> c->owner) & 1) {
                snprintf(v->info[1], 48, "%s - at WAR with you", g->nation[c->owner].name);
                v->info_color[1] = MV_C_BAD;
            }
            else snprintf(v->info[1], 48, "%s - %s", g->nation[c->owner].name, be_terrain_name(be_terrain(g, c->x, c->y)));
        else
            snprintf(v->info[1], 48, "Colony on %s", be_site_name(c->site));
        snprintf(v->info[2], 48, "Pop %ld  Mood %d  Families %d", (long)c->pop, c->happy, be_city_families(g, it));
        v->info_color[2] = MV_C_DIM;
    }
    const be_log_t *l = be_log_get(g, 0);
    if (l) {
        snprintf(v->info[3], sizeof(v->info[3]), "%s", l->text);
        v->info_color[3] = l->kind == BE_LOG_BAD || l->kind == BE_LOG_WAR ? MV_C_BAD :
                           l->kind == BE_LOG_GOOD ? MV_C_GOOD : l->kind == BE_LOG_SPACE ? MV_C_SPACE : MV_C_ACCENT;
    }
}


/* ------------------------------------------------------------------ */
/* living town                                                         */
/* ------------------------------------------------------------------ */
int mv_residents(const be_game_t *g, int city, int16_t *out, int max)
{
    int k = 0;
    // followed people first, then everyone else
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < BE_CITIZENS && k < max; i++)
            if (g->cit[i].used && g->cit[i].city == city && (g->cit[i].fav ? 0 : 1) == pass) out[k++] = (int16_t)i;
    return k;
}

static void town_info(const be_game_t *g, mv_view_t *v, int ci, int n)
{
    const be_city_t *c = &g->city[ci];
    for (int i = 0; i < 4; i++) { v->info[i][0] = 0; v->info_color[i] = MV_C_TEXT; }
    if (v->focus < 0) {
        snprintf(v->info[0], 48, "%s", c->name);
        v->info_color[0] = ncolor(c->owner);
        if (c->site == BE_SITE_EARTH) {
            if (c->owner == BE_PLAYER) snprintf(v->info[1], 48, "%s city - %ld people", be_focus_name(c->focus), (long)c->pop);
            else snprintf(v->info[1], 48, "%s - %ld people", g->nation[c->owner].name, (long)c->pop);
            int32_t f;
            be_city_flows(g, ci, &f, NULL, NULL, NULL);
            snprintf(v->info[2], 48, "Food %+ld   Mood %d   Health %d", (long)f, c->happy, c->health);
            v->info_color[2] = f < 0 || c->happy < 30 ? MV_C_BAD : MV_C_DIM;
        } else {
            snprintf(v->info[1], 48, "Colony on %s - %ld colonists", be_site_name(c->site), (long)c->pop);
            int mo = be_colony_months_of_o2(g, ci);
            if (mo >= 99) snprintf(v->info[2], 48, "Air steady   Food %d   Power %+d", c->cfood, c->power);
            else snprintf(v->info[2], 48, "Air for %d months!   Food %d", mo, c->cfood);
            v->info_color[2] = mo < 6 ? MV_C_BAD : MV_C_DIM;
        }
        snprintf(v->info[3], 48, n ? "Tap the arrows to meet %d people" : "Tap here to choose its work", n);
        v->info_color[3] = MV_C_SPACE;
        for (int i = 0; i < g->log_count && i < 8; i++) {
            const be_log_t *l = be_log_get(g, i);
            if (strstr(l->text, c->name)) {
                snprintf(v->info[3], sizeof(v->info[3]), "%s", l->text);
                v->info_color[3] = l->kind == BE_LOG_BAD || l->kind == BE_LOG_WAR ? MV_C_BAD : MV_C_ACCENT;
                break;
            }
        }
    } else {
        const be_citizen_t *p = &g->cit[v->focus];
        snprintf(v->info[0], 48, "%s%s %s, %d", p->fav ? "* " : "", p->first, g->fam[p->family].name, p->age);
        v->info_color[0] = p->fav ? MV_C_ACCENT : MV_C_TEXT;
        if (p->title) snprintf(v->info[1], 48, "%s - %s", be_title_name(p->title), be_activity(g, v->focus));
        else snprintf(v->info[1], 48, "%s - %s", p->age < 16 ? "Child" : be_role_name(p->role), be_activity(g, v->focus));
        v->info_color[1] = MV_C_SPACE;
        int16_t res[BE_CITIZENS];
        int at = 0;
        mv_residents(g, ci, res, BE_CITIZENS);
        while (at < n - 1 && res[at] != v->focus) at++;
        snprintf(v->info[2], 48, "%s - person %d of %d", be_trait_name(p, v->focus), at + 1, n);
        v->info_color[2] = MV_C_DIM;
        int worst = p->food < p->health ? p->food : p->health;
        if (p->mood < worst) worst = p->mood;
        snprintf(v->info[3], 48, "Food %d   Health %d   Mood %d", p->food, p->health, p->mood);
        v->info_color[3] = worst < 25 ? MV_C_BAD : worst < 50 ? MV_C_ACCENT : MV_C_GOOD;
    }
}

static void build_town(const be_game_t *g, mv_view_t *v, int ci)
{
    int16_t res[BE_CITIZENS];
    int n = mv_residents(g, ci, res, BE_CITIZENS);
    // the person can move away or die while we look at them
    if (v->focus >= 0 && (!g->cit[v->focus].used || g->cit[v->focus].city != ci)) v->focus = -1;
    v->n_people = n;
    v->is_scene = true;
    v->scene_city = ci;
    snprintf(v->title, sizeof(v->title), "%s", g->city[ci].name);
    town_info(g, v, ci, n);
}

/* ------------------------------------------------------------------ */
/* short menus under the scene                                         */
/* ------------------------------------------------------------------ */

static void build_city_menu(const be_game_t *g, mv_view_t *v, int ci)
{
    const be_city_t *c = &g->city[ci];
    v->is_scene = v->scene_menu = true;
    v->scene_city = ci;
    v->focus = -1;
    snprintf(v->title, sizeof(v->title), "%s", c->name);
    mv_row_t *r;
    if (c->owner == BE_PLAYER && c->site == BE_SITE_EARTH) {
        r = act(v, A_FOCUS, ci, "Work on: %s", be_focus_name(c->focus));
        snprintf(r->value, sizeof(r->value), "change");
        r->color = MV_C_ACCENT;
        snprintf(r->hint, sizeof(r->hint), "%s", be_focus_desc(c->focus));
        r = act(v, A_OPEN, OPEN(MV_BUILD, ci), "Build");
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "Choose a building yourself and pay for it now");
        int w = be_city_wonder(g, ci);
        bool here = g->ext2.work[0] && g->ext2.work_city[0] == ci;
        r = act(v, A_OPEN, OPEN(MV_WORKS, ci), "%s", w >= 0 ? be_wonder_name(g->era, w) : "Great work");
        if (here) snprintf(r->value, sizeof(r->value), "%d%% >", g->ext2.work_done[0] * 100 / BE_WORK_MONTHS);
        else snprintf(r->value, sizeof(r->value), ">");
        if (w >= 0) r->color = MV_C_ACCENT;
        if (w >= 0) snprintf(r->hint, sizeof(r->hint), "%s", be_wonder_desc(w));
        else snprintf(r->hint, sizeof(r->hint), here ? "Under construction here" : "One of eight wonders. The first nation to finish it keeps it");
    } else if (c->owner == BE_PLAYER) {
        r = act(v, A_COLONY, BE_C_PRIORITY, "Priority: %s", be_colony_prio_name(g, ci));
        snprintf(r->value, sizeof(r->value), "change");
        r->color = MV_C_ACCENT;
        snprintf(r->hint, sizeof(r->hint), "%s", be_colony_prio_desc(g, ci));
        int mo = be_colony_months_of_o2(g, ci);
        r = act(v, A_OPEN, OPEN(MV_COLONY, ci), "Colony orders");
        snprintf(r->value, sizeof(r->value), ">");
        if (mo < 6) r->color = MV_C_BAD;
        snprintf(r->hint, sizeof(r->hint), "Supplies, rush build, settlers, ship home, evacuate");
        int e, b, n = be_settlers(g, ci, &e, &b);
        r = act(v, A_OPEN, OPEN(MV_SETTLERS, ci), "Settlers");
        snprintf(r->value, sizeof(r->value), "%d >", n);
        snprintf(r->hint, sizeof(r->hint), "%d from Earth, %d born here, of %ld colonists", e, b, (long)c->pop);
    } else {
        r = act(v, A_OPEN, OPEN(MV_RIVAL, c->owner), "%s", g->nation[c->owner].name);
        r->color = ncolor(c->owner);
        snprintf(r->value, sizeof(r->value), ">");
        if (c->site == BE_SITE_EARTH) {
            int32_t f;
            be_city_flows(g, ci, &f, NULL, NULL, NULL);
            snprintf(r->hint, sizeof(r->hint), "Pop %ld  Food %+ld  Defenders %ld", (long)c->pop, (long)f, (long)be_city_garrison(g, ci));
        }
        if (c->site == BE_SITE_EARTH) {
            r = stat(v, "Win chance", "%d%%", be_attack_odds(g, ci));
            int o = be_attack_odds(g, ci);
            r->vcolor = o >= 60 ? MV_C_GOOD : o >= 40 ? MV_C_ACCENT : MV_C_BAD;
        }
        if ((g->nation[0].war >> c->owner) & 1 && c->site == BE_SITE_EARTH) {
            r = act(v, A_ATTACK, ci, "Attack this city!");
            r->color = MV_C_BAD;
            snprintf(r->hint, sizeof(r->hint), "Our strength %d vs theirs %d. Costs %ld gold",
                     be_military_strength(g, 0), be_military_strength(g, c->owner), (long)be_attack_cost(g));
        }
    }
}

static void build_person_menu(const be_game_t *g, mv_view_t *v, int i)
{
    const be_citizen_t *p = &g->cit[i];
    v->is_scene = v->scene_menu = true;
    v->scene_city = p->city;
    v->focus = i;
    snprintf(v->title, sizeof(v->title), "%s", p->first);
    bool mine = g->city[p->city].owner == BE_PLAYER;
    mv_row_t *r;
    if (mine) {
        r = act(v, A_HELP, i, "Help %s", p->first);
        snprintf(r->value, sizeof(r->value), "15g 10f");
        snprintf(r->hint, sizeof(r->hint), "Food %d  Health %d  Mood %d", p->food, p->health, p->mood);
    }
    if (mine) {
        r = act(v, A_OPEN, OPEN(MV_PERSON_DECIDE, i), "Decide for %s", p->first);
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "Job, school, wedding, a title, a move to space");
    }
    r = act(v, A_FOLLOW, i, p->fav ? "Stop following" : "Follow %s", p->first);
    snprintf(r->hint, sizeof(r->hint), "Followed people come first in their town");
}

static void build_person_decide(const be_game_t *g, mv_view_t *v, int i)
{
    const be_citizen_t *p = &g->cit[i];
    snprintf(v->title, sizeof(v->title), "%s %s", p->first, g->fam[p->family].name);
    snprintf(v->body, sizeof(v->body), "%d, %s in %s. Skill %d, mood %d.%s%s", p->age,
             p->age < 16 ? "child" : be_role_name(p->role), g->city[p->city].name, p->skill, p->mood,
             (p->flags & BE_CF_MARRIED) ? " Married." : "", (p->flags & BE_CF_SCHOOLED) ? " Schooled." : "");
    mv_row_t *r;
    const char *why;
    int t = be_title_for(g, i);
    if (t && p->title != t) {
        r = act(v, A_TITLE, t, "Make %s", be_title_name(t));
        static const char *const what[5] = { "", "Governor: more gold and a happier city", "General: the army fights better",
                                             "Chief Scientist: faster research", "Commander: safer crewed flights" };
        snprintf(r->hint, sizeof(r->hint), "%s. Replaces the current one.", what[t]);
    }
    static const char *const cost[BE_P_COUNT] = { "20 sci", "30 gold", "20 gold", "40 fuel", "25 gold" };
    for (int k = 0; k < BE_P_COUNT; k++) {
        bool can = be_person_can(g, i, k, &why);
        if (!can && (k == BE_P_EMIGRATE || k == BE_P_RETRAIN)) continue;   // hide what makes no sense here
        switch (k) {
        case BE_P_RETRAIN: r = act(v, A_PERSON, k, "Retrain as %s", be_role_name(be_retrain_role(g, i)));
            snprintf(r->hint, sizeof(r->hint), "The job %s needs. Skill drops at first.", g->city[p->city].name); break;
        case BE_P_ACADEMY: r = act(v, A_PERSON, k, "Go to academy");
            snprintf(r->hint, sizeof(r->hint), can ? "Skill +25, once in a life" : "%s", why); break;
        case BE_P_WEDDING: r = act(v, A_PERSON, k, "Wedding");
            snprintf(r->hint, sizeof(r->hint), can ? "Mood up, the %s family grows" : "%s", can ? g->fam[p->family].name : why); break;
        case BE_P_EMIGRATE: r = act(v, A_PERSON, k, "Move to space");
            snprintf(r->hint, sizeof(r->hint), "Moves to %s as a colonist", g->city[be_person_colony(g, i)].name); break;
        default: r = act(v, A_PERSON, k, "Reward them");
            snprintf(r->hint, sizeof(r->hint), "Mood +30, their family gets richer"); break;
        }
        snprintf(r->value, sizeof(r->value), "%s", cost[k]);
        if (!can) r->color = MV_C_DIM;
    }
}

/* ------------------------------------------------------------------ */
/* colonies                                                            */
/* ------------------------------------------------------------------ */
static void build_colony(const be_game_t *g, mv_view_t *v, int ci)
{
    const be_city_t *c = &g->city[ci];
    int cap = c->lvl[BE_B_HABITAT] * 20, mo = be_colony_months_of_o2(g, ci);
    snprintf(v->title, sizeof(v->title), "%s", c->name);
    char air[24];
    if (mo >= 99) snprintf(air, sizeof(air), "steady"); else snprintf(air, sizeof(air), "%d months", mo);
    snprintf(v->body, sizeof(v->body), "%ld / %d colonists. Air %s.\nFood %d  Water %d  Power %+d  Mood %d\nSelf-sufficient %d months.",
             (long)c->pop, cap, air, c->cfood, c->water, c->power, c->happy, c->selfsuff);
    static const char *const label[BE_C_COUNT] = { "", "Send supplies", "Rush build", "Settler flight", "Ship goods home", "Evacuate all" };
    for (int k = BE_C_SUPPLY; k < BE_C_COUNT; k++) {
        const char *why;
        bool can = be_colony_can(g, ci, k, &why);
        int32_t cg, cf;
        be_colony_cost(g, ci, k, &cg, &cf);
        mv_row_t *r = act(v, A_COLONY, k, "%s", label[k]);
        if (cg && cf) snprintf(r->value, sizeof(r->value), "%ldg %ldf", (long)cg, (long)cf);
        else if (cg) snprintf(r->value, sizeof(r->value), "%ld gold", (long)cg);
        else if (cf) snprintf(r->value, sizeof(r->value), "%ld fuel", (long)cf);
        else snprintf(r->value, sizeof(r->value), "mood -15");
        int b = be_colony_next_build(g, ci);
        switch (k) {
        case BE_C_SUPPLY:
            snprintf(r->hint, sizeof(r->hint), "Air and food +%d, water +30 right away", 40 + (int)c->pop * 3);
            if (mo < 6) r->color = MV_C_GOOD;
            break;
        case BE_C_RUSH: snprintf(r->hint, sizeof(r->hint), "Build the next %s now", b >= 0 ? be_building_name(b) : "module"); break;
        case BE_C_SETTLERS: snprintf(r->hint, sizeof(r->hint), "3 more colonists, one you can follow"); break;
        case BE_C_SHIP: snprintf(r->hint, sizeof(r->hint), c->site == BE_SITE_MOON ? "Metal and fuel for Earth" : "Science for Earth"); break;
        default: snprintf(r->hint, sizeof(r->hint), "Everyone comes home, the colony is lost");
            r->color = MV_C_BAD; break;
        }
        if (!can) { r->color = MV_C_DIM; snprintf(r->hint, sizeof(r->hint), "%s", why); }
    }
}

static int hero_score(const be_game_t *g, int i)
{
    const be_citizen_t *p = &g->cit[i];
    if (!p->used || g->city[p->city].owner != BE_PLAYER) return -1;
    return p->skill + p->age / 2 + (p->title ? 40 : 0) + (p->fav ? 30 : 0) + ((p->flags & BE_CF_SPACEBORN) ? 40 : 0) +
           ((p->flags & BE_CF_SETTLER) ? 25 : 0) + ((p->flags & BE_CF_SCHOOLED) ? 10 : 0);
}

static void build_heroes(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Heroes of the realm");
    bool used[BE_CITIZENS] = {0};
    for (int k = 0; k < 12; k++) {
        int best = -1, bs = -1;
        for (int i = 0; i < BE_CITIZENS; i++) { int sc = used[i] ? -1 : hero_score(g, i); if (sc > bs) { bs = sc; best = i; } }
        if (best < 0) break;
        used[best] = true;
        const be_citizen_t *p = &g->cit[best];
        const be_city_t *c = &g->city[p->city];
        mv_row_t *r = act(v, A_OPEN, OPEN(MV_PERSON_MENU, best), "%s%s %s", p->fav ? "* " : "", p->first, g->fam[p->family].name);
        snprintf(r->value, sizeof(r->value), "%s", p->title ? be_title_name(p->title) : p->age < 16 ? "Child" :
                 c->site == BE_SITE_EARTH ? be_role_name(p->role) : be_colony_job(p->role));
        r->vcolor = p->title ? MV_C_ACCENT : MV_C_DIM;
        if (p->flags & BE_CF_SPACEBORN) r->color = MV_C_SPACE;
        snprintf(r->hint, sizeof(r->hint), "%d, %s %s. Skill %d.%s%s%s", p->age,
                 (p->flags & BE_CF_SPACEBORN) ? "born in" : (p->flags & BE_CF_SETTLER) ? "settler of" : "of", c->name, p->skill,
                 (p->flags & BE_CF_MARRIED) ? " Married." : "", (p->flags & BE_CF_SCHOOLED) ? " Schooled." : "",
                 p->title ? " Holds a title." : "");
    }
}

static void build_settlers(const be_game_t *g, mv_view_t *v, int ci)
{
    const be_city_t *c = &g->city[ci];
    int e, b, n = be_settlers(g, ci, &e, &b);
    int jobs[BE_R_COUNT] = {0};
    for (int i = 0; i < BE_CITIZENS; i++)
        if (g->cit[i].used && g->cit[i].city == ci && g->cit[i].age >= 16 && g->cit[i].role < BE_R_COUNT) jobs[g->cit[i].role]++;
    snprintf(v->title, sizeof(v->title), "Settlers of %s", c->name);
    char jl[96] = "";
    for (int r = 0; r < BE_R_COUNT; r++)
        if (jobs[r]) { size_t l = strlen(jl); snprintf(jl + l, sizeof(jl) - l, "%s%d %s", l ? ", " : "", jobs[r], be_colony_job(r)); }
    snprintf(v->body, sizeof(v->body), "We know %d of %ld colonists: %d from Earth, %d born here.%s%s",
             n, (long)c->pop, e, b, jl[0] ? "\n" : "", jl);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < BE_CITIZENS && v->n_rows < MV_ROWS - 1; i++) {
            const be_citizen_t *p = &g->cit[i];
            if (!p->used || p->city != ci || (p->fav ? 0 : 1) != pass) continue;
            mv_row_t *r = act(v, A_OPEN, OPEN(MV_PERSON_MENU, i), "%s%s %s", p->fav ? "* " : "", p->first, g->fam[p->family].name);
            snprintf(r->value, sizeof(r->value), "%s", p->age < 16 ? "Child" : be_colony_job(p->role));
            int worst = p->health < p->mood ? p->health : p->mood;
            r->vcolor = worst < 30 ? MV_C_BAD : worst < 55 ? MV_C_ACCENT : MV_C_GOOD;
            if (p->flags & BE_CF_SPACEBORN) r->color = MV_C_SPACE;
            snprintf(r->hint, sizeof(r->hint), "%d, %s. Health %d, mood %d. %s", p->age,
                     (p->flags & BE_CF_SPACEBORN) ? "born here" : "from Earth", p->health, p->mood, be_activity(g, i));
        }
    if (!n) row(v, MV_ROW_HEAD, "No one we know yet. Send a settler flight.");
}

/* ------------------------------------------------------------------ */
/* the ruler's desk: science, laws, buildings, great works, charts     */
/* ------------------------------------------------------------------ */
static void build_research(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Science  %d/%d", __builtin_popcount(g->techs), BE_T_COUNT);
    int32_t f, gd, sci, m;
    player_flows(g, &f, &gd, &sci, &m);
    if (g->research >= 0)
        snprintf(v->body, sizeof(v->body), "Now: %s, %d%%, about %ld months left.\nAim: %s.", be_tech_name(g->research), be_research_progress_pct(g),
                 (long)((be_tech_cost(g->research) - g->nation[0].science + (sci > 0 ? sci : 1) - 1) / (sci > 0 ? sci : 1)),
                 g->ext2.research_goal ? be_tech_name(g->ext2.research_goal - 1) : "the road to Mars");
    else snprintf(v->body, sizeof(v->body), g->techs == (1u << BE_T_COUNT) - 1 ? "Every science is known." : "Our scholars wait for a new subject.");
    for (int pass = 0; pass < 3; pass++)          // ready to study, further away, known
        for (int t = 0; t < BE_T_COUNT; t++) {
            int p = be_has_tech(g, t) ? 2 : be_tech_available(g, t) ? 0 : 1;
            if (p != pass) continue;
            bool now = g->research == t, aim = g->ext2.research_goal == t + 1;
            mv_row_t *r = p == 2 ? info_row(v, be_tech_name(t)) : act(v, A_STUDY, t, "%s", be_tech_name(t));
            if (p == 2) snprintf(r->value, sizeof(r->value), "known");
            else if (now) snprintf(r->value, sizeof(r->value), "%d%%", be_research_progress_pct(g));
            else if (p == 0) snprintf(r->value, sizeof(r->value), "%d", be_tech_cost(t));
            else snprintf(r->value, sizeof(r->value), "%d steps", be_goal_steps(g, t));
            r->color = p == 2 ? MV_C_GOOD : aim ? MV_C_ACCENT : p == 0 ? MV_C_TEXT : MV_C_DIM;
            r->vcolor = now ? MV_C_SPACE : MV_C_DIM;
            int w = -1;
            for (int k = 0; k < BE_W_COUNT; k++) if (be_wonder_tech(k) == t) w = k;
            if (w >= 0) snprintf(r->hint, sizeof(r->hint), "%s. Opens the %s", be_tech_desc(t), be_wonder_name(g->era, w));
            else snprintf(r->hint, sizeof(r->hint), "%s", be_tech_desc(t));
        }
}

static void build_laws(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Laws  %d/%d", be_law_count(g), BE_MAX_LAWS);
    for (int l = 0; l < BE_L_COUNT; l++) {
        bool on = be_has_law(g, l);
        mv_row_t *r = act(v, A_LAW, l, "%s", be_law_name(l));
        snprintf(r->value, sizeof(r->value), on ? "in force" : "");
        r->vcolor = MV_C_GOOD;
        r->color = on ? MV_C_GOOD : MV_C_TEXT;
        snprintf(r->hint, sizeof(r->hint), "%s.%s", be_law_desc(l), on ? " Tap to repeal it" : "");
    }
}

static void build_build(const be_game_t *g, mv_view_t *v, int ci)
{
    const be_city_t *c = &g->city[ci];
    snprintf(v->title, sizeof(v->title), "Build in %s", c->name);
    const be_nation_t *P = &g->nation[0];
    snprintf(v->body, sizeof(v->body), "Treasury: %ld gold, %ld metal", (long)P->gold, (long)P->metal);
    for (int b = 0; b < BE_B_COUNT; b++) {
        if (!be_building_allowed(g, ci, b)) continue;
        int32_t cg, cm;
        be_building_cost(g, ci, b, &cg, &cm);
        bool top = c->lvl[b] >= 9;
        mv_row_t *r = act(v, A_BUILD, b, "%s  %d", be_building_name(b), c->lvl[b]);
        if (top) snprintf(r->value, sizeof(r->value), "full");
        else snprintf(r->value, sizeof(r->value), "%ldg %ldm", (long)cg, (long)cm);
        if (top || P->gold < cg || P->metal < cm) r->color = MV_C_DIM;
        snprintf(r->hint, sizeof(r->hint), "%s for each level", be_building_desc(b));
    }
}

static int works_city(const be_game_t *g, int arg)
{
    if (arg != MV_ANY_CITY) return arg;
    int best = -1;
    for (int i = 0; i < BE_CITIES; i++) {
        const be_city_t *c = &g->city[i];
        if (!c->used || c->owner != BE_PLAYER || c->site != BE_SITE_EARTH || be_city_wonder(g, i) >= 0) continue;
        if (best < 0 || c->pop > g->city[best].pop) best = i;
    }
    return best;
}
static void build_works(const be_game_t *g, mv_view_t *v, int arg)
{
    int ci = works_city(g, arg);
    snprintf(v->title, sizeof(v->title), "Great works");
    if (g->ext2.work[0]) {
        int32_t cg, cm;
        be_wonder_cost(g, g->ext2.work[0] - 1, &cg, &cm);
        snprintf(v->body, sizeof(v->body), "%s in %s: %d of %d months.\nEach month: %ld gold, %ld metal.", be_wonder_name(g->era, g->ext2.work[0] - 1),
                 g->city[g->ext2.work_city[0]].name, g->ext2.work_done[0], BE_WORK_MONTHS, (long)(cg / BE_WORK_MONTHS), (long)(cm / BE_WORK_MONTHS));
        mv_row_t *r = act(v, A_RUSH, 0, "Hire more builders");
        snprintf(r->value, sizeof(r->value), "%ld gold", (long)be_rush_cost(g));
        r->color = g->nation[0].gold >= be_rush_cost(g) ? MV_C_GOOD : MV_C_DIM;
        snprintf(r->hint, sizeof(r->hint), "Five months of work at once. Another nation may finish first");
    } else snprintf(v->body, sizeof(v->body), "Each can stand only once in the world.%s%s", ci >= 0 ? " Building site: " : "", ci >= 0 ? g->city[ci].name : "");
    for (int w = 0; w < BE_W_COUNT; w++) {
        const char *why = "";
        bool can = ci >= 0 && be_wonder_can(g, ci, w, &why);
        int o = be_wonder_owner(g, w);
        mv_row_t *r = o >= 0 || ci < 0 ? info_row(v, be_wonder_name(g->era, w)) : act(v, A_WORK, w, "%s", be_wonder_name(g->era, w));
        int32_t cg, cm;
        be_wonder_cost(g, w, &cg, &cm);
        if (o >= 0) { snprintf(r->value, sizeof(r->value), "%s", g->city[g->ext2.wonder_city[w] - 1].name); r->vcolor = ncolor(o); r->color = ncolor(o); }
        else {
            int rival = 0;
            for (int n = 1; n < BE_NATIONS; n++) if (g->ext2.work[n] == w + 1) rival = n;
            snprintf(r->value, sizeof(r->value), "%ldg %ldm", (long)cg, (long)cm);
            r->color = can ? MV_C_TEXT : MV_C_DIM;
            if (rival) { snprintf(r->value, sizeof(r->value), "rival %d%%", g->ext2.work_done[rival] * 100 / BE_WORK_MONTHS); r->vcolor = MV_C_BAD; }
        }
        if (o >= 0) snprintf(r->hint, sizeof(r->hint), "%s. %s, since %d", be_wonder_desc(w), g->nation[o].name, g->ext2.wonder_year[w]);
        else if (!be_has_tech(g, be_wonder_tech(w))) snprintf(r->hint, sizeof(r->hint), "%s. Needs %s", be_wonder_desc(w), be_tech_name(be_wonder_tech(w)));
        else snprintf(r->hint, sizeof(r->hint), "%s", be_wonder_desc(w));
    }
}

static void build_chart(const be_game_t *g, mv_view_t *v, int what)
{
    static const char *const names[BE_H_COUNT] = { "People", "Army strength", "Science a month", "Cities" };
    what &= 3;
    v->chart = what + 1;
    v->tab = what;                                    // one tab for each chart
    snprintf(v->title, sizeof(v->title), "%s", names[what]);
    if (g->ext3.hist_n < 2) info_row(v, "The first lines appear after two years.")->color = MV_C_DIM;
    for (int n = 0; n < BE_NATIONS; n++) {
        mv_row_t *r = row(v, MV_ROW_STAT, "%s", g->nation[n].name);
        r->color = ncolor(n);
        if (g->nation[n].alive) art_fmt_num(r->value, sizeof(r->value), be_hist(g, n, what, g->ext3.hist_n - 1));
        else snprintf(r->value, sizeof(r->value), "fallen");
    }
}

static void build_families(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Families");
    bool done[BE_FAMILIES] = { false };
    for (int k = 0; k < 40; k++) {
        int best = -1;
        for (int i = 0; i < BE_FAMILIES; i++) {
            const be_family_t *f = &g->fam[i];
            if (!f->used || done[i] || g->city[f->city].owner != BE_PLAYER) continue;
            if (best < 0 || f->wealth > g->fam[best].wealth) best = i;
        }
        if (best < 0) break;
        done[best] = true;
        const be_family_t *f = &g->fam[best];
        int who = -1;
        for (int i = 0; i < BE_CITIZENS; i++)
            if (g->cit[i].used && g->cit[i].family == best && (who < 0 || g->cit[i].age > g->cit[who].age)) who = i;
        mv_row_t *r = who >= 0 ? act(v, A_OPEN, OPEN(MV_PERSON_MENU, who), "%s", f->name) : info_row(v, f->name);
        snprintf(r->value, sizeof(r->value), "%d people", f->members);
        if (f->feud) r->color = MV_C_BAD;
        char head[32] = "";
        if (who >= 0) snprintf(head, sizeof(head), " %s, %d, leads them.", g->cit[who].first, g->cit[who].age);
        snprintf(r->hint, sizeof(r->hint), "%s, wealth %d, generation %d.%s%s%s", g->city[f->city].name, f->wealth, f->gen,
                        f->feud ? " Feud: " : "", f->feud ? g->fam[f->feud - 1].name : "", f->feud ? "" : head);
    }
}

/* ------------------------------------------------------------------ */
/* your realm                                                          */
/* ------------------------------------------------------------------ */
static const char *rival_state(const be_game_t *g, int n)
{
    const be_nation_t *P = &g->nation[0];
    if ((P->war >> n) & 1) return "WAR";
    if (be_is_vassal(g, n)) return "obeys us";
    if ((P->ally >> n) & 1) return "ally";
    if ((P->pact >> n) & 1) return "pact";
    int r = g->nation[n].rel[0];
    return r >= 15 ? "friendly" : r <= -30 ? "hostile" : "wary";
}

static void build_realm(const mv_nav_t *nav, const be_game_t *g, mv_view_t *v, int tab)
{
    tab &= 3;
    v->tab = tab;
    snprintf(v->title, sizeof(v->title), "Your realm");
    mv_row_t *r;
    const be_nation_t *P = &g->nation[0];

    if (tab == 0) {
        char goal[48];
        int pct, st = be_goal(g, goal, sizeof(goal), &pct);
        r = row(v, MV_ROW_STAT, "%s", goal);
        r->color = MV_C_TEXT;
        r = bar(v, "Goal", pct, 0);
        snprintf(r->text, sizeof(r->text), "Goal %d of 5", st < 5 ? st + 1 : 5);
        bool urgent;
        const char *adv = be_advice(g, &urgent);
        if (strncmp(adv, "Space is ready", 14)) {          // the GO row below already says that
            r = row(v, MV_ROW_STAT, "%s", adv);
            r->color = urgent ? MV_C_BAD : MV_C_SPACE;
        }
        char lab[40], hint[96];
        bool ready = be_space_next(g, lab, sizeof(lab), hint, sizeof(hint));
        r = with(act(v, A_SPACE, 0, "%s", lab), MV_I_ROCKET);
        r->color = ready ? MV_C_GOOD : MV_C_DIM;
        snprintf(r->value, sizeof(r->value), ready ? "GO" : "");
        r->vcolor = MV_C_GOOD;
        snprintf(r->hint, sizeof(r->hint), "%s", hint);
        r = with(act(v, A_OPEN, OPEN(MV_RESEARCH, 0), "%s%s", g->research >= 0 ? "Study: " : "Science", g->research >= 0 ? be_tech_name(g->research) : ""), MV_I_BOOK);
        if (g->research >= 0) snprintf(r->value, sizeof(r->value), "%d%% >", be_research_progress_pct(g));
        else snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "Choose what your scholars learn. %d of %d sciences known", __builtin_popcount(g->techs), BE_T_COUNT);
        r = with(act(v, A_OPEN, OPEN(MV_WORKS, MV_ANY_CITY), "Great works"), MV_I_TEMPLE);
        if (g->ext2.work[0]) snprintf(r->value, sizeof(r->value), "%d%% >", g->ext2.work_done[0] * 100 / BE_WORK_MONTHS);
        else snprintf(r->value, sizeof(r->value), ">");
        int mine = 0, all = 0;
        for (int w = 0; w < BE_W_COUNT; w++) { mine += be_has_wonder(g, 0, w); all += g->ext2.wonder_city[w] != 0; }
        snprintf(r->hint, sizeof(r->hint), "Eight wonders of the world: %d stand, %d are ours", all, mine);
        with(act(v, A_OPEN, OPEN(MV_WAYS, 0), "Ways to win"), MV_I_CUP);
        r = &v->rows[v->n_rows - 1];
        snprintf(r->value, sizeof(r->value), "%d/%d >", __builtin_popcount(g->ext2.won), BE_END_COUNT - 1);
        snprintf(r->hint, sizeof(r->hint), "Eight endings. After each one your world goes on");
        if (g->ext4.age) {
            r = info_row(v, be_age_name(g->era, g->ext4.age));
            snprintf(r->hint, sizeof(r->hint), "%s. %d more years", be_age_desc(g->ext4.age), (g->ext4.age_left + 11) / 12);
        }
    } else if (tab == 1) {
        int32_t f, gd, s, m;
        player_flows(g, &f, &gd, &s, &m);
        r = stat(v, "Gold", "%ld (%+ld)", (long)P->gold, (long)gd);
        r = stat(v, "Food", "%ld (%+ld)", (long)P->food, (long)f);
        r->vcolor = f < 0 ? MV_C_BAD : MV_C_TEXT;
        stat(v, "Metal / fuel", "%ld / %ld", (long)P->metal, (long)P->fuel);
        stat(v, "People", "%ld", (long)be_nation_pop(g, 0));
        stat(v, "Army strength", "%d", be_military_strength(g, 0));
        r = with(act(v, A_OPEN, OPEN(MV_LAWS, 0), "Laws"), MV_I_SCALES);
        snprintf(r->value, sizeof(r->value), "%d/%d >", be_law_count(g), BE_MAX_LAWS);
        snprintf(r->hint, sizeof(r->hint), "Up to three laws shape the whole realm");
        r = with(act(v, A_RECRUIT, 0, "Recruit 60 soldiers"), MV_I_SWORDS);
        snprintf(r->value, sizeof(r->value), "%ldg 10m", (long)be_recruit_gold(g));
        snprintf(r->hint, sizeof(r->hint), "Every 25 soldiers cost 1 gold a month");
        row(v, MV_ROW_HEAD, "Your cities");
        for (int i = 0; i < BE_CITIES; i++) {
            const be_city_t *c = &g->city[i];
            if (!c->used || c->owner != BE_PLAYER) continue;
            r = act(v, A_OPEN, OPEN(MV_TOWN, i), "%s", c->name);
            snprintf(r->value, sizeof(r->value), "%s", c->site == BE_SITE_EARTH ? be_focus_name(c->focus) : be_site_name(c->site));
            r->vcolor = MV_C_SPACE;
            snprintf(r->hint, sizeof(r->hint), "%ld people, mood %d, health %d", (long)c->pop, c->happy, c->health);
        }
    } else if (tab == 2) {
        for (int n = 1; n < BE_NATIONS; n++) {
            const be_nation_t *N = &g->nation[n];
            if (!N->alive) continue;
            r = with(act(v, A_OPEN, OPEN(MV_RIVAL, n), "%s", N->name), MV_I_FACE + n);
            r->color = ncolor(n);
            snprintf(r->value, sizeof(r->value), "%s", rival_state(g, n));
            r->vcolor = (P->war >> n) & 1 ? MV_C_BAD : MV_C_DIM;
            static const char *const sp[4] = { "No space flights yet", "Has satellites", "Lives on the Moon", "Lives on Mars" };
            snprintf(r->hint, sizeof(r->hint), "%s %s, %d. Opinion of us %d. %s", be_leader_title(g->era, N->leader_trait), N->leader, N->leader_age, N->rel[0], sp[N->space_stage & 3]);
        }
        if (!v->n_rows) {
            r = info_row(v, "No rival nation is left");
            snprintf(r->hint, sizeof(r->hint), "But a fallen people does not forget. One day its banner may fly again");
        }
    } else {
        r = with(act(v, A_OPEN, OPEN(MV_CHART, 0), "Charts"), MV_I_CHART);
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "People, army, science and cities of every nation over time");
        r = with(act(v, A_OPEN, OPEN(MV_FAMILIES, 0), "Families"), MV_I_HOUSE);
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "The great houses of your realm: wealth, heirs and feuds");
        r = with(act(v, A_OPEN, OPEN(MV_HEROES, 0), "Heroes"), MV_I_PERSON);
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "Your most remarkable people and their stories");
        r = with(act(v, A_OPEN, OPEN(MV_ACHIEVEMENTS, 0), "Achievements"), MV_I_STAR);
        snprintf(r->value, sizeof(r->value), "%d/%d >", be_ach_total(g), BE_ACH_COUNT);
        r = with(act(v, A_OPEN, OPEN(MV_CHRONICLE, 0), "Chronicle"), MV_I_LIST);
        snprintf(r->value, sizeof(r->value), ">");
        static const char *const spd[4] = { "paused", "slow", "normal", "fast" };
        r = with(act(v, A_OPEN, OPEN(MV_RUNS, 0), "Best runs"), MV_I_CUP);
        snprintf(r->value, sizeof(r->value), ">");
        snprintf(r->hint, sizeof(r->hint), "Your five highest scores");
        r = with(act(v, A_SPEED, 0, "Speed"), MV_I_SPEED);
        snprintf(r->value, sizeof(r->value), "%s", spd[nav->speed & 3]);
        r = with(act(v, A_OPEN, OPEN(MV_SETTINGS, 0), "Settings"), MV_I_GEAR);
        snprintf(r->value, sizeof(r->value), ">");
        stat(v, "Score", "%d", be_score(g));
        r = stat(v, be_era_name(g->era), "%s", be_map_kind_name(g->map_kind));
        r->vcolor = MV_C_SPACE;
        if (g->plot_step < BE_CHAPTERS) stat(v, "Story", "%d of %d", g->plot_step, BE_CHAPTERS);
        else stat(v, "Story", "told");
        int t = be_tale_current(g);
        r = stat(v, "Tales", "%d of %d", g->ext2.tale_n, BE_TALES_PER_WORLD);
        if (t >= 0 && g->ext2.tale_step) snprintf(r->value, sizeof(r->value), "%d of %d, part %d", g->ext2.tale_n, BE_TALES_PER_WORLD, g->ext2.tale_step + 1);
    }
}

static const struct { const char *name, *hint; uint8_t icon; } k_group[BE_G_COUNT] = {
    { "Ask for help", "Gold, food, a loan or their teachers", MV_I_COIN },
    { "Offer something", "A gift, food, science or a wedding", MV_I_GIFT },
    { "Treaties", "Trade, alliance, a joint flight, help in war", MV_I_SCROLL },
    { "War and peace", "Demands, spies, war, or make them obey", MV_I_SWORDS },
};

static void build_rival(const be_game_t *g, mv_view_t *v, int n)
{
    const be_nation_t *T = &g->nation[n], *P = &g->nation[0];
    snprintf(v->title, sizeof(v->title), "%s", T->name);
    bool war = (P->war >> n) & 1;
    int32_t th[3], us[3];
    art_stat_values(g, n, th);
    art_stat_values(g, 0, us);
    char *b = v->body;
    size_t m = sizeof(v->body), k = 0;
#define ADD(...) do { if (k < m) k += (size_t)snprintf(b + k, m - k, __VA_ARGS__); } while (0)
    ADD("%s %s, %d. %s. Opinion of us %d.\nPeople %ld (ours %ld), army %ld (ours %ld)\n", be_leader_title(g->era, T->leader_trait), T->leader, T->leader_age,
        war ? "At WAR with us" : be_is_vassal(g, n) ? "Obeys us" : (P->ally >> n) & 1 ? "Our ally" : (P->pact >> n) & 1 ? "Trade partner" : "At peace", T->rel[0],
        (long)th[0], (long)us[0], (long)th[1], (long)us[1]);
    if (g->ext4.debt[n]) ADD("We owe them %d gold. ", g->ext4.debt[n]);
    if (be_is_wed(g, n)) ADD("Our houses are one family. ");
    for (int o = 1; o < BE_NATIONS; o++) if (o != n && (T->war >> o) & 1 && g->nation[o].alive) { ADD("At war with the %s.", g->nation[o].name); break; }
#undef ADD
    mv_row_t *r;
    for (int q = 0; q < BE_G_COUNT; q++) {
        int can = 0;
        for (int d = 0; d < BE_X_DEALS; d++) {
            be_deal_info_t o;
            if (be_deal_group(d) != q) continue;
            be_deal_info(g, n, d, &o);
            can += o.here && o.can;
        }
        r = with(act(v, A_OPEN, OPEN(MV_DEAL, n | q << 2), "%s", k_group[q].name), k_group[q].icon);
        snprintf(r->value, sizeof(r->value), can ? "%d >" : ">", can);
        snprintf(r->hint, sizeof(r->hint), "%s", k_group[q].hint);
    }
    row(v, MV_ROW_HEAD, "Their cities");
    for (int ci = 0; ci < BE_CITIES; ci++) {
        const be_city_t *c = &g->city[ci];
        if (!c->used || c->owner != n || c->site != BE_SITE_EARTH) continue;
        int odds = be_attack_odds(g, ci);
        r = act(v, A_OPEN, OPEN(MV_CITY_MENU, ci), "%s", c->name);
        r->color = ncolor(n);
        snprintf(r->value, sizeof(r->value), "win %d%%", odds);
        r->vcolor = odds >= 60 ? MV_C_GOOD : odds >= 40 ? MV_C_ACCENT : MV_C_BAD;
        int32_t f;
        be_city_flows(g, ci, &f, NULL, NULL, NULL);
        snprintf(r->hint, sizeof(r->hint), "%ld people, food %+ld, %ld defenders. Tap to look or attack",
                 (long)c->pop, (long)f, (long)be_city_garrison(g, ci));
    }
}

// one group of deals; arg = nation | be_deal_group_t << 2
static void build_deal(const be_game_t *g, mv_view_t *v, int arg)
{
    int n = arg & 3, q = arg >> 2 & 3;
    const be_nation_t *T = &g->nation[n];
    snprintf(v->title, sizeof(v->title), "%s", k_group[q].name);
    int op = T->rel[0];
    const char *say = (g->nation[0].war >> n) & 1 ? "What is there to say while our soldiers die?" :
        be_is_vassal(g, n) ? "What does our ruler wish?" :
        (g->nation[0].ally >> n) & 1 ? "Speak, friend. Our door is always open." :
        op >= 40 ? "It is good to see you. What do you need?" :
        op >= 10 ? "We are listening. Be fair, and we will be fair." :
        op >= -20 ? "Say what you want, and be quick about it." :
        op >= -50 ? "You have some courage to come here." : "Leave, before I call the guards.";
    snprintf(v->body, sizeof(v->body), "%s", say);
    for (int d = 0; d < BE_X_DEALS; d++) {
        be_deal_info_t o;
        if (be_deal_group(d) != q) continue;
        be_deal_info(g, n, d, &o);
        if (!o.here) continue;
        mv_row_t *r = act(v, A_DEAL, n | d << 2, "%s", o.name);
        snprintf(r->value, sizeof(r->value), "%s", o.value);
        snprintf(r->hint, sizeof(r->hint), "%s", o.hint);
        r->color = !o.can ? MV_C_DIM : o.drastic ? MV_C_BAD : MV_C_TEXT;
    }
}

static void build_ways(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Ways to win");
    for (int e = 1; e < BE_END_COUNT; e++) {
        char p[24];
        int pct = be_end_progress(g, e, p, sizeof(p));
        bool ship = e == BE_END_STARS && g->ext4.ship < BE_SHIP_PARTS && (g->achievements & BE_ACH_ALL_TECH) && (g->achievements & BE_ACH_INDEPENDENT);
        mv_row_t *r = ship ? act(v, A_SHIP, 0, "%s", be_end_name(g->era, e)) : row(v, MV_ROW_INFO, "%s", be_end_name(g->era, e));
        r->bar = (int8_t)pct;
        r->color = be_end_done(g, e) ? MV_C_GOOD : MV_C_TEXT;
        snprintf(r->value, sizeof(r->value), "%s", p);
        const char *why = "";
        bool can = ship && be_ship_can(g, &why);
        snprintf(r->hint, sizeof(r->hint), "%s", !ship ? be_end_how(e) : can ? "Tap to build the next part of the star ship" : why);
        if (can) r->vcolor = MV_C_GOOD;
    }
}

static void build_chronicle(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Chronicle");
    for (int i = 0; i < g->log_count && v->n_rows < MV_ROWS; i++) {
        const be_log_t *l = be_log_get(g, i);
        mv_row_t *r = info_row(v, l->text);
        snprintf(r->value, sizeof(r->value), "%s %d", be_month_name(l->month), l->year);
        r->vcolor = MV_C_DIM;
        r->color = l->kind == BE_LOG_BAD ? MV_C_BAD : l->kind == BE_LOG_WAR ? MV_C_BAD :
                   l->kind == BE_LOG_GOOD ? MV_C_GOOD : l->kind == BE_LOG_SPACE ? MV_C_SPACE :
                   l->kind == BE_LOG_FAMILY ? MV_C_ACCENT : MV_C_TEXT;
    }
}

static void build_achievements(const be_game_t *g, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Achievements %d/%d", be_ach_total(g), BE_ACH_COUNT);
    for (int pass = 0; pass < 2; pass++)          // earned first
        for (int i = 0; i < BE_ACH_COUNT; i++) {
            bool got = be_has_ach(g, i);
            if (got != (pass == 0)) continue;
            mv_row_t *r = info_row(v, be_ach_name(i));
            r->color = got ? MV_C_GOOD : MV_C_DIM;
            snprintf(r->value, sizeof(r->value), got ? "\xEF\x80\x8C" : "");   // LV_SYMBOL_OK
            r->vcolor = MV_C_GOOD;
            snprintf(r->hint, sizeof(r->hint), "%s", be_ach_desc(i));
        }
}

static void build_settings(const mv_nav_t *nav, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Settings");
    mv_row_t *r = act(v, A_BRIGHT, 0, "Brightness"); snprintf(r->value, sizeof(r->value), "%d%%", nav->bright);
    snprintf(r->hint, sizeof(r->hint), "Tap a row to change it");
    r = act(v, A_VOLUME, 0, "Sound"); snprintf(r->value, sizeof(r->value), nav->volume ? "%d%%" : "off", nav->volume);
    r = act(v, A_HAPTIC, 0, "Vibration"); snprintf(r->value, sizeof(r->value), nav->haptic ? "on" : "off");
    r = act(v, A_ASLEEP, 0, "Auto sleep"); snprintf(r->value, sizeof(r->value), nav->autosleep == 2 ? "5 min" : nav->autosleep ? "1 min" : "off");
    snprintf(r->hint, sizeof(r->hint), "The world keeps living slowly while the screen sleeps");
    if (nav->has_tilt) {
        r = act(v, A_TILT, 0, "Tilt to look around");
        snprintf(r->value, sizeof(r->value), nav->tilt == 2 ? "reversed" : nav->tilt ? "on" : "off");
        snprintf(r->hint, sizeof(r->hint), "Lean the board left or right in a town. You can also drag the picture");
    }
    r = act(v, A_CALM, 0, "Movement");
    snprintf(r->value, sizeof(r->value), nav->calm ? "calm" : "smooth");
    snprintf(r->hint, sizeof(r->hint), nav->calm ? "Fewer pictures a second: the battery lasts longer" : "Up to 30 pictures a second");
    if (nav->battery >= 0) {
        r = stat(v, "Battery", nav->charging ? "%d%%, charging" : "%d%%", nav->battery);
        r->vcolor = nav->battery <= 20 && !nav->charging ? MV_C_BAD : MV_C_GOOD;
    }
    r = act(v, A_SLEEP, 0, "Sleep now");
    snprintf(r->hint, sizeof(r->hint), "Tap the screen or press the AI button to wake");
    r = act(v, A_SAVE, 0, "Save now");
    snprintf(r->hint, sizeof(r->hint), "It also saves itself after every order and every 2 minutes");
    r = act(v, A_OPEN, OPEN(MV_HELP, 0), "How to play"); snprintf(r->value, sizeof(r->value), ">");
    r = act(v, A_OPEN, OPEN(MV_CONFIRM_NEW, 0), "New world"); r->color = MV_C_BAD;
}

static void build_help(mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "How to play");
    static const char *const parts[][2] = {
        { "The map", "Tap a city to pick it. Tap it again, or its card, to visit. Tap open sea for your realm." },
        { "Towns", "Tilt or drag to look around. Tap a person or an arrow to meet them, the card for orders." },
        { "Cities", "Choose what each city works on. It builds by itself, or you choose a building and pay for it." },
        { "People", "Help them, follow them, give a title, or decide their future." },
        { "Your realm", "The goal, the space button, sciences, great works, laws, your cities and your rivals." },
        { "Time", "The arrows at the top right change the speed. The AI button on the back pauses." },
        { "AI button", "Press: pause or go on. Hold: sleep. Press again to wake." },
        { "The goal", "A Mars base that lives on its own, or one of seven other endings. See Ways to win in Your realm." },
    };
    for (unsigned i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        mv_row_t *r = info_row(v, parts[i][0]);
        r->color = MV_C_ACCENT;
        snprintf(r->hint, sizeof(r->hint), "%s", parts[i][1]);
    }
}

/* ------------------------------------------------------------------ */
/* best runs and endings                                               */
/* ------------------------------------------------------------------ */
bool mv_check_run(mv_nav_t *nav, be_game_t *g)
{
    uint8_t won = (uint8_t)(g->ext2.won ? g->ext2.won : g->ext.ended ? 1 : 0);
    if (!(g->ext.ended || g->game_over)) return false;
    if (g->ext.recorded && g->ext4.rec_won == won) return false;    // already in the list with these wins
    bool again = g->ext.recorded != 0;
    g->ext.recorded = 1;
    g->ext4.rec_won = won;
    mv_run_t r = { (uint32_t)be_final_score(g), g->year, g->era, won };
    if (again && g->ext2.run_score)              // one more win: this run's old entry makes way
        for (int i = 0; i < MV_RUNS_KEPT; i++)
            if (nav->runs[i].score == g->ext2.run_score && nav->runs[i].era == g->era) {
                memmove(&nav->runs[i], &nav->runs[i + 1], (size_t)(MV_RUNS_KEPT - 1 - i) * sizeof(r));
                memset(&nav->runs[MV_RUNS_KEPT - 1], 0, sizeof(r));
                break;
            }
    g->ext2.run_score = r.score;
    int k = MV_RUNS_KEPT;
    while (k > 0 && nav->runs[k - 1].score < r.score) k--;
    if (k >= MV_RUNS_KEPT) return false;
    memmove(&nav->runs[k + 1], &nav->runs[k], (size_t)(MV_RUNS_KEPT - 1 - k) * sizeof(r));
    nav->runs[k] = r;
    nav->settings_changed = true;
    return true;
}

int mv_run_rank(const mv_nav_t *nav, uint32_t score)
{
    for (int i = 0; i < MV_RUNS_KEPT; i++) if (nav->runs[i].score && nav->runs[i].score == score) return i + 1;
    return 0;
}

static int run_rows(const mv_nav_t *nav, mv_view_t *v)
{
    int n = 0;
    for (int i = 0; i < MV_RUNS_KEPT; i++) {
        const mv_run_t *o = &nav->runs[i];
        if (!o->score) continue;
        mv_row_t *r = row(v, MV_ROW_INFO, "#%d %s", i + 1, be_era_name(o->era % BE_ERA_COUNT));
        snprintf(r->value, sizeof(r->value), "%lu", (unsigned long)o->score);
        r->vcolor = o->won ? MV_C_GOOD : MV_C_BAD;
        int many = __builtin_popcount(o->won), first = o->won ? __builtin_ctz(o->won) + 1 : 0;
        if (many > 1) snprintf(r->hint, sizeof(r->hint), "%s and %d more, %d", be_end_name(o->era, first), many - 1, o->year);
        else snprintf(r->hint, sizeof(r->hint), many ? "%s, %d" : "%sFell in %d", many ? be_end_name(o->era, first) : "", o->year);
        n++;
    }
    return n;
}

static void build_runs(const mv_nav_t *nav, mv_view_t *v)
{
    snprintf(v->title, sizeof(v->title), "Best runs");
    if (run_rows(nav, v)) snprintf(v->body, sizeof(v->body), "A run scores with each ending you reach (faster is better), and when the realm falls.");
    else snprintf(v->body, sizeof(v->body), "No finished runs yet. Reach one of the eight endings, or fall trying.");
}

static void build_ending(const mv_nav_t *nav, const be_game_t *g, mv_view_t *v)
{
    int end = g->ext2.ending ? g->ext2.ending : BE_END_COLONY;
    snprintf(v->title, sizeof(v->title), "%s", be_end_name(g->era, end));
    int sc = be_final_score(g), rank = mv_run_rank(nav, (uint32_t)sc);
    be_end_text(g, end, v->body, sizeof(v->body));
    size_t n = strlen(v->body);
    if (rank) snprintf(v->body + n, sizeof(v->body) - n, "\n\nYear %d. Score %d, best run #%d.", g->year, sc, rank);
    else snprintf(v->body + n, sizeof(v->body) - n, "\n\nYear %d. Score %d.", g->year, sc);
    act(v, A_KEEP, 0, "Keep playing");
    act(v, A_ENDNEW, 0, "Begin a new world");
}

static void build_decision(const be_game_t *g, mv_view_t *v)
{
    int d = g->decision;
    bool rival = (d >= BE_D_LOAN_DUE && d <= BE_D_WEDDING) && g->d_a > 0 && g->d_a < BE_NATIONS;
    if (rival) snprintf(v->title, sizeof(v->title), "News from the %s", g->nation[g->d_a].name);
    else if (d == BE_D_PLOT) snprintf(v->title, sizeof(v->title), "The story, chapter %d of %d", g->d_a % BE_CHAPTERS + 1, BE_CHAPTERS);
    else snprintf(v->title, sizeof(v->title), d == BE_D_ECHO ? "Years later..." : d == BE_D_AGE ? "A new age" : "A decision, ruler");
    be_decision_text(g, v->body, sizeof(v->body));
    act(v, A_DECIDE, 0, "%s", be_decision_option(g, 0));
    act(v, A_DECIDE, 1, "%s", be_decision_option(g, 1));
}

/* ------------------------------------------------------------------ */
void mv_init(mv_nav_t *nav)
{
    memset(nav, 0, sizeof(*nav));
    nav->scr[0] = MV_WORLD;
    nav->sel[0] = -1;
    nav->speed = nav->last_speed = 2;
    nav->haptic = 1;
    nav->bright = 80;
    nav->volume = 50;
    nav->autosleep = 1;
    nav->tilt = 1;
    nav->battery = -1;
}

static mv_screen_t top(const mv_nav_t *nav) { return nav->scr[nav->depth]; }

const char *mv_help_text(int s)
{
    switch (s) {
    case MV_WORLD:
        return "THE MAP\nTap a city to pick it.\nTap it again, or its card, to visit.\n\n"
               "At the top: your people, army and food a month. #1 = best of all nations.\n"
               "Red border: war.\n\nAI button on the back: pause. Hold it: sleep.";
    case MV_TOWN:
        return "A TOWN\nTilt the board or drag to look around.\nTap a person or the arrows to meet its people.\n\n"
               "Tap the card below for orders: what the city works on, or help, follow and decide for a person.";
    case MV_CONFIRM_NEW:
        return "A NEW WORLD\nTap Era, Map or Rivals to change it, then tap Begin.\n\n"
               "Space Age, Age of Dragons, Age of Sail and After the Fall each have their own words, raids and story.";
    case MV_COLONY:
        return "COLONY ORDERS\nTap an order to give it. The cost is on the right.\n\n"
               "Grey: not possible now, the reason is below it.\nEvacuate asks for a second tap.";
    case MV_SETTLERS:
        return "SETTLERS\nThe colonists we know by name.\n\nBotanists grow food, ice miners find water, "
               "engineers and pilots keep the air going.\nTap a person for their menu.";
    case MV_CITY_MENU: case MV_PERSON_MENU:
        return "ORDERS\nTap a row to do it.\nTap the scene or the back arrow to return to the town.";
    case MV_REALM:
        return "YOUR REALM\nGoal, Realm, Rivals and More are the tabs at the top.\n\n"
               "When the space row says GO, tap it to launch.";
    case MV_DECISION:
        return "A DECISION\nThe world waits for your answer. Tap one.";
    case MV_RESEARCH:
        return "SCIENCE\nTap a science: your scholars learn it, and first everything it needs.\n\n"
               "Yellow: your aim. Grey: more steps away.\nTap the aim again to go back to the road to Mars.";
    case MV_LAWS:
        return "LAWS\nUp to three at a time. Most of them help one thing and hurt another.\nTap a law to pass or repeal it.";
    case MV_BUILD:
        return "BUILD\nCities build by themselves. Here you choose and pay at once: g is gold, m is metal.\n\n"
               "The number after the name is the level, 9 is the top.";
    case MV_WORKS:
        return "GREAT WORKS\nEight wonders, each only once in the world. A work takes 30 months and is paid monthly.\n\n"
               "Rivals build too: whoever is first keeps it. Take the city and its wonder is yours.";
    case MV_RIVAL:
        return "A RIVAL\nFour things to do with them: ask, offer, sign, or threaten. The number shows how many of them they would accept now.\n\n"
               "Opinion goes from -100 to 100. Gifts, trade and weddings raise it, favours and threats cost it.";
    case MV_DEAL:
        return "TALKS\nTap a row to do it. The price or the gain is at the right.\n\nGrey: they say no, the reason is below it.\n"
               "Asking twice in a short time does not work, and drastic steps ask for a second tap.";
    case MV_WAYS:
        return "WAYS TO WIN\nEight endings. Each counts for your score, and your world goes on after it.\n\n"
               "The star ship opens when all sciences are known and the colony lives on its own. Then tap it here to build it, part by part.";
    case MV_CHART:
        return "CHARTS\nOne line for each nation, one point a year.\nThe tabs at the top change the chart.";
    default:
        return "Tap a row to open or change it. Drag to scroll.\nThe arrow at the top left goes back.\n"
               "Drastic orders ask for a second tap.";
    }
}

static void build_view(mv_nav_t *nav, const be_game_t *g, mv_view_t *v);

// every screen speaks the words of the world's era (rocket -> dragon, Mars -> Skyhold)
void mv_build(mv_nav_t *nav, const be_game_t *g, mv_view_t *v)
{
    build_view(nav, g, v);
    if (g->era == BE_ERA_SPACE || v->screen == MV_CONFIRM_NEW) return;   // it names the eras itself
    int e = g->era;
    be_era_text(e, v->title, sizeof(v->title));
    be_era_text(e, v->body, sizeof(v->body));
    be_era_text(e, v->help, sizeof(v->help));
    for (int i = 0; i < 4; i++) be_era_text(e, v->info[i], sizeof(v->info[i]));
    for (int i = 0; i < v->n_rows; i++) {
        be_era_text(e, v->rows[i].text, sizeof(v->rows[i].text));
        be_era_text(e, v->rows[i].value, sizeof(v->rows[i].value));
        be_era_text(e, v->rows[i].hint, sizeof(v->rows[i].hint));
    }
}

static void build_view(mv_nav_t *nav, const be_game_t *g, mv_view_t *v)
{
    memset(v, 0, sizeof(*v));
    v->tab = v->focus = v->sel_city = -1;
    v->depth = nav->depth;
    v->arg = nav->arg[nav->depth];
    mv_screen_t s = top(nav);
    int arg = nav->arg[nav->depth];
    if (g->game_over && s != MV_CONFIRM_NEW) s = MV_GAMEOVER;
    else if (g->decision != BE_D_NONE) s = MV_DECISION;
    else if (g->ext.ended == 1 && s != MV_CONFIRM_NEW) s = MV_ENDING;
    // a person or city can vanish while its menu is open
    if (((s == MV_PERSON_MENU || s == MV_PERSON_DECIDE) && !g->cit[arg].used) || ((s == MV_TOWN || s == MV_CITY_MENU || s == MV_COLONY || s == MV_SETTLERS || s == MV_BUILD || (s == MV_WORKS && arg != MV_ANY_CITY)) && !g->city[arg].used) ||
        (s == MV_BUILD && g->city[arg].owner != BE_PLAYER) || ((s == MV_RIVAL || s == MV_DEAL) && !g->nation[arg & 3].alive)) {
        nav->depth = 0;
        s = MV_WORLD;
    }
    v->screen = s;
    // the map and a town explain themselves once; other screens keep help behind the ? button
    if ((s == MV_WORLD || s == MV_TOWN) && !((nav->help_seen >> s) & 1u)) {
        nav->help_seen |= 1u << s;
        nav->help_open = true;
        nav->settings_changed = true;
    }
    if (nav->help_open) snprintf(v->help, sizeof(v->help), "%s", mv_help_text(s));
    bool modal = s == MV_DECISION || s == MV_GAMEOVER || s == MV_ENDING;
    v->can_back = nav->depth > 0 && !modal;
    switch (s) {
    case MV_WORLD: {
        int it = nav->sel[nav->depth];
        v->sel_city = it >= 0 && it < BE_CITIES && g->city[it].used ? it : -1;
        nav->sel[nav->depth] = (int16_t)v->sel_city;
        build_world(g, v);
        return;
    }
    case MV_TOWN:
        v->focus = nav->sel[nav->depth];
        build_town(g, v, arg);
        nav->sel[nav->depth] = (int16_t)v->focus;
        return;
    case MV_CITY_MENU: build_city_menu(g, v, arg); break;
    case MV_COLONY: build_colony(g, v, arg); break;
    case MV_SETTLERS: build_settlers(g, v, arg); break;
    case MV_HEROES: build_heroes(g, v); break;
    case MV_PERSON_MENU: build_person_menu(g, v, arg); break;
    case MV_REALM: build_realm(nav, g, v, arg); break;
    case MV_RIVAL: build_rival(g, v, arg); break;
    case MV_DEAL: build_deal(g, v, arg); break;
    case MV_WAYS: build_ways(g, v); break;
    case MV_CHRONICLE: build_chronicle(g, v); break;
    case MV_ACHIEVEMENTS: build_achievements(g, v); break;
    case MV_PERSON_DECIDE: build_person_decide(g, v, arg); break;
    case MV_RESEARCH: build_research(g, v); break;
    case MV_LAWS: build_laws(g, v); break;
    case MV_BUILD: build_build(g, v, arg); break;
    case MV_WORKS: build_works(g, v, arg); break;
    case MV_CHART: build_chart(g, v, arg); break;
    case MV_FAMILIES: build_families(g, v); break;
    case MV_SETTINGS: build_settings(nav, v); break;
    case MV_HELP: build_help(v); break;
    case MV_RUNS: build_runs(nav, v); break;
    case MV_ENDING: build_ending(nav, g, v); break;
    case MV_CONFIRM_NEW: {
        snprintf(v->title, sizeof(v->title), "A new world");
        snprintf(v->body, sizeof(v->body), g->months ? "Tap a row to change it. The current world and its people will be lost." : "Your story begins. Tap a row to change it, then begin.");
        static const char *const lbl[3] = { "Era", "Map", "Rivals" };
        for (int k = 0; k < 3; k++) {
            int o = nav->new_opt[k];
            mv_row_t *r = act(v, A_NEWOPT, k, "%s: %s", lbl[k], k == 0 ? be_era_name(o) : k == 1 ? be_map_kind_name(o) : be_rival_kind_name(o));
            snprintf(r->value, sizeof(r->value), "change");
            snprintf(r->hint, sizeof(r->hint), "%s", k == 0 ? be_era_desc(o) : k == 1 ? be_map_kind_desc(o) : be_rival_kind_desc(o));
        }
        mv_row_t *r = act(v, A_NEW_YES, 0, "Begin this world");
        r->color = MV_C_BAD;
        snprintf(r->hint, sizeof(r->hint), "%s, %s, %s rivals", be_era_name(nav->new_opt[0]), be_map_kind_name(nav->new_opt[1]),
                 be_rival_kind_name(nav->new_opt[2]));
        break;
    }
    case MV_DECISION: build_decision(g, v); break;
    case MV_GAMEOVER:
        snprintf(v->title, sizeof(v->title), "The end of an age");
        if (g->ext4.lost_to) snprintf(v->body, sizeof(v->body), "Your last city fell to the %s in %d. ", g->nation[(g->ext4.lost_to - 1) & 3].name, g->year);
        else snprintf(v->body, sizeof(v->body), "Your civilization has fallen in %d. ", g->year);
        { size_t k = strlen(v->body); snprintf(v->body + k, sizeof(v->body) - k, "Final score %d%s. The chronicle remembers.", be_final_score(g), mv_run_rank(nav, (uint32_t)be_final_score(g)) ? ", a best run" : ""); }
        act(v, A_OPEN, OPEN(MV_CONFIRM_NEW, 0), "Begin a new world");
        run_rows(nav, v);
        break;
    default: break;
    }
    for (int i = 0; i < v->n_rows && nav->armed_act; i++) {
        mv_row_t *r = &v->rows[i];
        if (r->kind != MV_ROW_ACTION || r->act != nav->armed_act || r->arg != nav->armed_arg) continue;
        r->armed = true;
        snprintf(r->hint, sizeof(r->hint), "Tap again to confirm");
    }
}

static void push(mv_nav_t *nav, mv_screen_t s, int arg)
{
    if (nav->depth >= MV_DEPTH - 2) return;
    nav->depth++;
    nav->scr[nav->depth] = s;
    nav->arg[nav->depth] = (int16_t)arg;
    nav->sel[nav->depth] = -1;
}
static void pop(mv_nav_t *nav) { if (nav->depth > 0) nav->depth--; }

static int s_era;          // era of the world the last key acted on

static void say(mv_nav_t *nav, const char *msg, bool ok)
{
    snprintf(nav->toast, sizeof(nav->toast), "%s", msg ? msg : "");
    be_era_text(s_era, nav->toast, sizeof(nav->toast));
    nav->sfx = ok ? MV_SFX_OK : MV_SFX_DENY;
}

// orders that are hard to take back need a second tap: a finger slips more easily than a button
static bool needs_confirm(const be_game_t *g, const mv_row_t *r)
{
    if (r->act == A_DEAL) {
        be_deal_info_t o;
        be_deal_info(g, r->arg & 3, r->arg >> 2, &o);
        return o.drastic && o.can;
    }
    return r->act == A_ATTACK || (r->act == A_COLONY && r->arg == BE_C_EVACUATE && r->color == MV_C_BAD) ||
           (r->act == A_NEW_YES && g->months >= 12 && !g->game_over);   // no world worth keeping yet: begin at once
}

static void next_speed(mv_nav_t *nav)
{
    nav->speed = (nav->speed + 1) & 3;
    if (nav->speed) nav->last_speed = nav->speed;
    nav->settings_changed = true;
    nav->sfx = MV_SFX_OK;
}

static void activate(mv_nav_t *nav, be_game_t *g, const mv_row_t *r)
{
    const char *msg = NULL;
    bool ok;
    switch (r->act) {
    case A_OPEN:
        if ((r->arg >> 8) == MV_CONFIRM_NEW) { nav->new_opt[0] = g->era; nav->new_opt[1] = g->map_kind; nav->new_opt[2] = g->rival_kind; }
        push(nav, (mv_screen_t)(r->arg >> 8), r->arg & 0xFF); nav->sfx = MV_SFX_OK; break;
    case A_NEWOPT: {
        static const uint8_t cnt[3] = { BE_ERA_COUNT, BE_MAPK_COUNT, BE_RIV_COUNT };
        nav->new_opt[r->arg] = (uint8_t)((nav->new_opt[r->arg] + 1) % cnt[r->arg]);
        nav->sfx = MV_SFX_MOVE;
        break;
    }
    case A_BACK: pop(nav); nav->sfx = MV_SFX_BACK; break;
    case A_FOCUS: ok = be_act_focus(g, r->arg, &msg); say(nav, msg, ok); break;
    case A_ATTACK:
        ok = be_act_attack(g, r->arg, &msg); say(nav, msg, ok);
        if (ok) { nav->sfx = MV_SFX_WAR; if (g->city[r->arg].owner == BE_PLAYER) pop(nav); }
        break;
    case A_DEAL: {
        int n = r->arg & 3, d = r->arg >> 2, wars = g->nation[0].war;
        ok = be_act_deal(g, n, d, &msg); say(nav, msg, ok);
        if (!ok) break;
        if (g->nation[0].war & ~wars) nav->sfx = MV_SFX_WAR;
        else if (d == BE_X_EXPEDITION && g->launch_fx) nav->sfx = MV_SFX_SPACE;
        else if (d == BE_X_WED || d == BE_X_VASSAL) nav->sfx = MV_SFX_FANFARE;
        break;
    }
    case A_SHIP: ok = be_act_ship(g, &msg); say(nav, msg, ok); if (ok) nav->sfx = g->ext4.ship >= BE_SHIP_PARTS ? MV_SFX_LAUNCH : MV_SFX_SPACE; break;
    case A_HELP: ok = be_act_help(g, r->arg, &msg); say(nav, msg, ok); break;
    case A_FOLLOW: ok = be_act_care(g, r->arg, 4, &msg); say(nav, msg, ok); break;
    case A_TITLE: ok = be_act_appoint(g, nav->arg[nav->depth], r->arg, &msg); say(nav, msg, ok); break;
    case A_PERSON: ok = be_act_person(g, nav->arg[nav->depth], r->arg, &msg); say(nav, msg, ok); break;
    case A_COLONY: {
        int ci = nav->arg[nav->depth];
        ok = be_act_colony(g, ci, r->arg, &msg); say(nav, msg, ok);
        if (ok && r->arg == BE_C_EVACUATE) { nav->depth = 0; nav->sfx = MV_SFX_WAR; }
        else if (ok && r->arg != BE_C_PRIORITY) nav->sfx = MV_SFX_SPACE;
        break;
    }
    case A_SPACE:
        ok = be_act_space(g, &msg); say(nav, msg, ok);
        if (ok && g->launch_fx) nav->sfx = MV_SFX_LAUNCH;
        break;
    case A_DECIDE: ok = be_act_decide(g, r->arg, &msg); say(nav, msg, ok); if (ok && (!msg || !strcmp(msg, "Done"))) nav->toast[0] = 0; break;
    case A_SPEED: next_speed(nav); break;
    case A_BRIGHT: nav->bright = nav->bright >= 100 ? 20 : nav->bright + 20; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_VOLUME: nav->volume = nav->volume >= 80 ? 0 : nav->volume + 20; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_ASLEEP: nav->autosleep = (nav->autosleep + 1) % 3; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_HAPTIC: nav->haptic = !nav->haptic; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_TILT: nav->tilt = (nav->tilt + 1) % 3; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_CALM: nav->calm = !nav->calm; nav->settings_changed = true; nav->sfx = MV_SFX_OK; break;
    case A_KEEP: g->ext.ended = 2; nav->sfx = MV_SFX_OK; break;
    case A_ENDNEW:
        g->ext.ended = 2;
        nav->new_opt[0] = g->era; nav->new_opt[1] = g->map_kind; nav->new_opt[2] = g->rival_kind;
        nav->depth = 0; push(nav, MV_CONFIRM_NEW, 0); nav->sfx = MV_SFX_OK;
        break;
    case A_STUDY: ok = be_act_goal(g, r->arg, &msg); say(nav, msg, ok); break;
    case A_LAW: ok = be_act_toggle_law(g, r->arg, &msg); say(nav, msg, ok); break;
    case A_BUILD: ok = be_act_build(g, nav->arg[nav->depth], r->arg, &msg); say(nav, msg, ok); break;
    case A_WORK: ok = be_act_wonder(g, works_city(g, nav->arg[nav->depth]), r->arg, &msg); say(nav, msg, ok); break;
    case A_RUSH: ok = be_act_rush_wonder(g, &msg); say(nav, msg, ok); if (ok && !g->ext2.work[0]) nav->sfx = MV_SFX_FANFARE; break;
    case A_RECRUIT: ok = be_act_recruit(g, &msg); say(nav, msg, ok); break;
    case A_SAVE: nav->cmd = MV_CMD_SAVE; nav->sfx = MV_SFX_OK; break;
    case A_SLEEP: nav->cmd = MV_CMD_SLEEP; break;
    case A_NEW_YES: nav->cmd = MV_CMD_NEW; nav->depth = 0; nav->sel[0] = -1; nav->sfx = MV_SFX_OK; break;
    default: break;
    }
}

/* ------------------------------------------------------------------ */
/* touch                                                               */
/* ------------------------------------------------------------------ */
// Feet of each person in the last town picture, in art pixels of the view, x < 0 = not in it. The scene is painted in
// another task: it fills one table while the touches read the other.
typedef struct { int city, cam; int16_t x[BE_CITIZENS], y[BE_CITIZENS]; } people_t;
static people_t s_people[2] = { { .city = -1 }, { .city = -1 } };
static volatile int s_shown;

void mv_people_begin(int city, int cam)
{
    people_t *p = &s_people[!s_shown];
    p->city = city;
    p->cam = cam;
    for (int i = 0; i < BE_CITIZENS; i++) p->x[i] = -1;
}
void mv_person_drawn(int citizen, int x, int y)
{
    people_t *p = &s_people[!s_shown];
    x -= p->cam;
    if (citizen < 0 || citizen >= BE_CITIZENS || x < 0 || x >= ART_W) return;
    p->x[citizen] = (int16_t)x;
    p->y[citizen] = (int16_t)y;
}
void mv_people_end(void) { s_shown = !s_shown; }
bool mv_person_pos(int citizen, int *x, int *y)
{
    const people_t *p = &s_people[s_shown];
    if (citizen < 0 || citizen >= BE_CITIZENS || p->x[citizen] < 0 || p->city < 0) return false;
    *x = p->x[citizen];
    *y = p->y[citizen];
    return true;
}

// 1 art pixel is 2 screen pixels, about 0.16 mm. A fingertip needs roughly 4 mm around the target.
#define PICK_CITY   26
#define PICK_PERSON 20

static int city_at(const be_game_t *g, int x, int y)
{
    int best = -1, bd = PICK_CITY * PICK_CITY + 1;
    for (int i = 0; i < BE_CITIES; i++) {
        const be_city_t *c = &g->city[i];
        if (!c->used) continue;
        int cx = c->x * 8 + 4, cy = c->y * 8 + 3;
        if (c->site == BE_SITE_MOON) { cx = 227; cy = 11; }        // where art_world draws the two colonies
        else if (c->site == BE_SITE_MARS) { cx = 227; cy = 31; }
        int d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static int person_at(const be_game_t *g, int city, int x, int y)
{
    int best = -1, bd = PICK_PERSON * PICK_PERSON + 1;
    const people_t *p = &s_people[s_shown];
    if (city != p->city) return -1;
    for (int i = 0; i < BE_CITIZENS; i++) {
        if (p->x[i] < 0 || !g->cit[i].used || g->cit[i].city != city) continue;
        int dx = p->x[i] - x, dy = p->y[i] - 5 - y, d = dx * dx + dy * dy;   // aim at the body, not the feet
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static void step_person(mv_nav_t *nav, const be_game_t *g, int city, int dir)
{
    int16_t res[BE_CITIZENS];
    int n = mv_residents(g, city, res, BE_CITIZENS), at = -1;
    if (!n) return;
    for (int i = 0; i < n; i++) if (res[i] == nav->sel[nav->depth]) at = i;
    at += dir;                                        // the whole town (-1) is one stop of the ring
    if (at < -1) at = n - 1;
    nav->sel[nav->depth] = at < 0 || at >= n ? -1 : res[at];
    nav->sfx = MV_SFX_MOVE;
}

void mv_input(mv_nav_t *nav, be_game_t *g, const mv_input_t *in)
{
    static mv_view_t v;
    nav->sfx = MV_SFX_NONE;
    s_era = g->era;
    mv_build(nav, g, &v);
    int16_t armed_act = nav->armed_act, armed_arg = nav->armed_arg;

    if (in->kind == MV_IN_PAUSE) {                    // a real button, works on every screen
        nav->speed = nav->speed ? 0 : (nav->last_speed ? nav->last_speed : 2);
        nav->settings_changed = true;
        nav->sfx = MV_SFX_OK;
        say(nav, nav->speed ? "The clock runs" : "Paused", true);
        return;
    }
    if (in->screen != v.screen) return;               // the screen changed under the finger, e.g. a decision came up
    nav->armed_act = 0;
    if (nav->help_open) {                             // any touch closes the help popup
        nav->help_open = false;
        nav->sfx = MV_SFX_BACK;
        return;
    }
    switch (in->kind) {
    case MV_IN_HELP: nav->help_open = true; nav->sfx = MV_SFX_OK; return;
    case MV_IN_SPEED: next_speed(nav); return;
    case MV_IN_BACK:
        if (!v.can_back) return;
        pop(nav);
        nav->sfx = MV_SFX_BACK;
        return;
    case MV_IN_REALM:
        if (v.screen != MV_WORLD) return;
        push(nav, MV_REALM, 0);
        nav->sfx = MV_SFX_OK;
        return;
    case MV_IN_TAB:
        if ((v.screen != MV_REALM && v.screen != MV_CHART) || in->a < 0 || in->a > 3) return;
        nav->arg[nav->depth] = in->a;
        nav->sfx = MV_SFX_MOVE;
        return;
    case MV_IN_PREV: case MV_IN_NEXT:
        if (v.screen == MV_TOWN) step_person(nav, g, v.scene_city, in->kind == MV_IN_PREV ? -1 : 1);
        return;
    case MV_IN_CARD:
        if (v.screen == MV_WORLD) {
            if (v.sel_city < 0) push(nav, MV_REALM, 0);
            else push(nav, MV_TOWN, v.sel_city);
        } else if (v.screen == MV_TOWN) {
            if (v.focus >= 0) push(nav, MV_PERSON_MENU, v.focus);
            else push(nav, MV_CITY_MENU, v.scene_city);
        } else return;
        nav->sfx = MV_SFX_OK;
        return;
    case MV_IN_SCENE: {
        if (v.scene_menu) { pop(nav); nav->sfx = MV_SFX_BACK; return; }   // touching outside the sheet closes it
        if (v.screen != MV_WORLD && v.screen != MV_TOWN) return;
        int hit = v.is_map ? city_at(g, in->a, in->b) : person_at(g, v.scene_city, in->a, in->b);
        int was = nav->sel[nav->depth];
        if (hit >= 0 && hit == was) {                 // touching the picked one again opens it
            push(nav, v.is_map ? MV_TOWN : MV_PERSON_MENU, hit);
            nav->sfx = MV_SFX_OK;
        } else if (hit != was) {
            nav->sel[nav->depth] = (int16_t)hit;
            nav->sfx = MV_SFX_MOVE;
        }
        return;
    }
    case MV_IN_ROW:
        for (int i = 0; i < v.n_rows; i++) {          // rows can move or go while a finger is down: act on what was touched
            const mv_row_t *r = &v.rows[i];
            if (r->kind != MV_ROW_ACTION || r->act != in->a || r->arg != in->b) continue;
            if (needs_confirm(g, r) && !(armed_act == r->act && armed_arg == r->arg)) {
                nav->armed_act = r->act;
                nav->armed_arg = r->arg;
                nav->sfx = MV_SFX_MOVE;
                return;
            }
            activate(nav, g, r);
            if (r->act != A_OPEN) nav->world_changed = true;
            return;
        }
        return;
    default: return;
    }
}
