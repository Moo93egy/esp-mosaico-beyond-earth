// Host test: worlds saved by the older game open in this one and go on; broken saves are refused.
#include "be_sim.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv)
{
    static be_game_t g, h;
    static uint8_t buf[sizeof(be_game_t) + 64], out[sizeof(be_game_t)];
    uint32_t n;
    int32_t facts[6];
    int worlds = 0, waiting = 0;
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) return 2;
    while (fread(&n, 4, 1, f) == 1) {
        if (n > sizeof(buf) || fread(facts, sizeof(facts), 1, f) != 1 || fread(buf, 1, n, f) != n) { CHECK(!"file"); break; }
        worlds++;
        CHECK(be_load(&g, buf, n));
        CHECK(g.year == facts[0] && g.month == facts[1] && be_nation_pop(&g, 0) == facts[2]);
        CHECK(g.nation[0].gold == facts[3] && be_score(&g) == facts[4] && g.decision == facts[5]);
        CHECK(g.hist_n == 0 && g.research_goal == 0 && g.work[0] == 0);
        waiting += g.decision != 0;
        buf[n / 2] ^= 1; CHECK(!be_load(&h, buf, n)); buf[n / 2] ^= 1;    // one bad bit
        CHECK(!be_load(&h, buf, n - 1) && !be_load(&h, buf, 40));
        // 40 more years, saved and opened again in the new format on the way
        const char *m;
        for (int i = 0; i < 480 && !g.game_over; i++) {
            if (g.decision) be_act_decide(&g, i & 1, &m);
            be_step(&g);
            if (i % 60 == 0) {
                size_t k = be_save(&g, out, sizeof(out));
                CHECK(k == sizeof(g) && be_load(&h, out, k));
                h.checksum = g.checksum;
                CHECK(!memcmp(&h, &g, sizeof(g)));
            }
        }
        CHECK(g.hist_n > 0 || g.game_over);
    }
    fclose(f);
    CHECK(worlds == 24 && waiting > 0);
    printf(fails ? "%d FAILURES\n" : "save tests passed (%d older worlds opened, %d waited for an answer)\n", fails ? fails : worlds, waiting);
    return fails != 0;
}
