// Off-device tests for the engine:  make -C grainfall/Tests
#include "../Engine/sand.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static void steps(Sand *s, int n) { while (n--) sand_step(s); }
static void fill(Sand *s, int x0, int y0, int x1, int y1, int t) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) for (int k = 0; k < 60 && sand_type_at(s, x, y) != t; k++) sand_paint(s, x, y, x, y, 0, t); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
static void shot(Sand *s, const char *name, bool thermal) {
    const char *dir = getenv("SHOTS"); if (!dir) return;
    int w = sand_width(s), h = sand_height(s), gw = sand_glow_width(s);
    uint32_t *p = malloc((size_t)(w * h) * 4), *g = malloc((size_t)(gw * sand_glow_height(s)) * 4);
    sand_render(s, p, g, thermal);
    char path[512]; snprintf(path, sizeof path, "%s/%s.ppm", dir, name); FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
        int v = (int)(p[y * w + x] >> (8 * c) & 255) + (int)(g[y / 4 * gw + x / 4] >> (8 * c) & 255); fputc(v > 255 ? 255 : v, f);
    }
    fclose(f); free(p); free(g);
}

static void conservation(void) {
    for (int g = 0; g < 8; g++) {
        Sand *s = sand_create(120, 160, 5); sand_set_gravity(s, g);
        fill(s, 40, 40, 80, 70, M_SAND); fill(s, 40, 80, 80, 110, M_WATER); fill(s, 30, 120, 60, 130, M_OIL);
        int a = sand_count(s, M_SAND), b = sand_count(s, M_WATER), c = sand_count(s, M_OIL);
        steps(s, 3000);
        CHECK(sand_count(s, M_SAND) == a && sand_count(s, M_WATER) == b && sand_count(s, M_OIL) == c, "matter lost with gravity %d", g);
        CHECK(sand_awake_chunks(s) == 0, "gravity %d never settles: %d chunks awake", g, sand_awake_chunks(s));
        sand_free(s);
    }
}
static void level(void) {               // water finds its level, and oil ends up on top of it
    Sand *s = sand_create(200, 120, 9);
    fill(s, 0, 40, 30, 119, M_WATER); fill(s, 60, 80, 90, 119, M_OIL); steps(s, 4000);
    int lo = 999, hi = 0, wrong = 0;
    for (int x = 0; x < 200; x++) { int n = 0; for (int y = 0; y < 120; y++) { n += sand_type_at(s, x, y) != M_EMPTY; if (y < 119 && sand_type_at(s, x, y) == M_WATER && sand_type_at(s, x, y + 1) == M_OIL) wrong++; } if (n < lo) lo = n; if (n > hi) hi = n; }
    CHECK(hi - lo <= 3, "surface uneven: %d..%d", lo, hi); if (hi - lo > 3) for (int y = 95; y < 120; y++) { for (int x = 0; x < 200; x++) putchar(".sw"[sand_type_at(s, x, y) > 2 ? 1 : sand_type_at(s, x, y)]); puts(""); } CHECK(!wrong, "%d water cells resting on oil", wrong);
    sand_free(s);
}
static void reactions(void) {
    Sand *s = sand_create(100, 100, 3);
    fill(s, 0, 95, 99, 99, M_WATER); fill(s, 40, 60, 60, 70, M_LAVA); steps(s, 2400);
    CHECK(sand_count(s, M_STONE) > 100, "lava in water made %d stone", sand_count(s, M_STONE));
    sand_clear(s); fill(s, 20, 80, 80, 99, M_WOOD); fill(s, 45, 75, 55, 79, M_FIRE); steps(s, 3000);
    CHECK(sand_count(s, M_WOOD) < 300, "wood left: %d", sand_count(s, M_WOOD));
    sand_clear(s); fill(s, 20, 80, 80, 99, M_ICE); steps(s, 3000);
    CHECK(sand_count(s, M_ICE) == 61 * 20, "ice melted by itself, %d left", sand_count(s, M_ICE));
    sand_clear(s); fill(s, 0, 60, 99, 99, M_SAND); sand_paint(s, 50, 10, 50, 10, 0, T_LIGHTNING); steps(s, 400);
    CHECK(sand_count(s, M_GLASS) > 3, "lightning made %d glass", sand_count(s, M_GLASS));
    sand_clear(s); fill(s, 0, 60, 99, 99, M_STONE); fill(s, 40, 55, 60, 59, M_ACID); steps(s, 2000);
    CHECK(sand_count(s, M_STONE) < 3970 && !sand_count(s, M_ACID), "acid: %d stone, %d acid", sand_count(s, M_STONE), sand_count(s, M_ACID));
    sand_clear(s); fill(s, 0, 90, 99, 99, M_WATER); fill(s, 20, 80, 60, 84, M_CRYO); steps(s, 900);
    CHECK(sand_count(s, M_ICE) > 20, "cryo made %d ice", sand_count(s, M_ICE));
    sand_clear(s); fill(s, 45, 50, 55, 50, M_CLONER); fill(s, 45, 49, 55, 49, M_WATER); steps(s, 600);
    CHECK(sand_count(s, M_WATER) > 300, "cloner made %d water", sand_count(s, M_WATER));
    sand_clear(s); fill(s, 0, 50, 99, 99, M_SAND); int n = sand_count(s, M_SAND); sand_paint(s, 50, 20, 50, 20, 0, T_HOLE); steps(s, 600);
    CHECK(sand_count(s, M_SAND) < n * 3 / 4, "black hole left %d of %d", sand_count(s, M_SAND), n);
    sand_clear(s); fill(s, 0, 60, 99, 99, M_SAND); n = sand_count(s, M_SAND); sand_paint(s, 50, 45, 50, 45, 0, T_VORTEX); steps(s, 240);
    CHECK(sand_count(s, M_SAND) < n - 300, "vortex picked up only %d", n - sand_count(s, M_SAND)); steps(s, 1200);
    CHECK(sand_count(s, M_SAND) == n, "vortex lost %d of %d sand", n - sand_count(s, M_SAND), n);
    sand_clear(s); fill(s, 40, 80, 60, 99, M_TNT); fill(s, 45, 75, 55, 79, M_FIRE); steps(s, 600);
    CHECK(!sand_count(s, M_TNT) && sand_take_events(s).boom > 10, "TNT left: %d", sand_count(s, M_TNT));
    sand_free(s);
}
static void saving(void) {
    Sand *a = sand_create(100, 120, 4), *b = sand_create(100, 120, 8), *c = sand_create(60, 200, 8);
    fill(a, 10, 60, 90, 119, M_SAND); fill(a, 10, 40, 50, 59, M_LAVA);
    size_t n = sand_save_size(a); uint8_t *d = malloc(n); sand_save(a, d);
    CHECK(sand_load(b, d, n), "load failed");
    int diff = 0; for (int y = 0; y < 120; y++) for (int x = 0; x < 100; x++) diff += sand_type_at(a, x, y) != sand_type_at(b, x, y) || (int)sand_temp_at(a, x, y) != (int)sand_temp_at(b, x, y);
    CHECK(!diff, "%d cells changed in a round trip", diff);
    CHECK(sand_load(c, d, n) && sand_type_at(c, 30, 199) == M_SAND, "loading into another size");
    CHECK(!sand_load(b, d, n - 1) && !sand_load(b, (const uint8_t *)"nonsense", 8), "accepted a broken file");
    for (int r = 0; r < 200; r++) { for (int k = 0; k < 400; k++) d[8 + (size_t)rand() % (n - 8)] = (uint8_t)rand(); if (sand_load(b, d, n)) steps(b, 5); }
    sand_clear(a); fill(a, 0, 70, 99, 119, M_SAND); int sand = sand_count(a, M_SAND);
    sand_paint(a, 50, 55, 50, 55, 0, T_VORTEX); steps(a, 150);
    CHECK(sand_count(a, M_SAND) < sand - 300, "vortex test scene has nothing in the air");
    sand_save(a, d); sand_load(b, d, n);
    CHECK(sand_count(b, M_SAND) == sand, "saving mid-vortex kept %d of %d sand", sand_count(b, M_SAND), sand);
    free(d); sand_free(a); sand_free(b); sand_free(c);
}
static void fuzz(void) {
    static const int tools[] = {T_LIGHTNING, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK, T_FOLK, T_FOLK};
    for (int seed = 1; seed <= 12; seed++) {
        srand((unsigned)seed); Sand *s = sand_create(60 + seed * 17, 80 + seed * 13, (uint32_t)seed);
        for (int k = 0; k < 1500; k++) {
            int t = rand() % 60 ? rand() % M_COUNT : tools[rand() % 8], w = sand_width(s), h = sand_height(s);
            sand_paint(s, rand() % (w + 40) - 20, rand() % (h + 40) - 20, rand() % (w + 40) - 20, rand() % (h + 40) - 20, rand() % 7, t);
            if (rand() % 100 == 0) sand_set_gravity(s, rand());
            sand_step(s);
            if (k % 50 == 0) shot(s, "fuzz", k & 1);
            if (k % 97 == 0) { uint32_t *p = malloc((size_t)(w * h) * 4), *g = malloc((size_t)(sand_glow_width(s) * sand_glow_height(s)) * 4); sand_render(s, p, g, k & 1); free(p); free(g); }
        }
        sand_free(s);
    }
}

// Plays each level the way a player would and checks that it can be won, and is not won for free.
static void solve(int only) {
    // {x0,y0,x1,y1,radius,tool,from tick,to tick}: hold a stroke between those ticks
    typedef struct { int x0, y0, x1, y1, r, tool, from, to; } Move;
    static const Move plays[][4] = {
        {{30, 25, 40, 25, 4, M_SAND, 0, 600}}, {{76, 212, 84, 212, 4, M_FIRE, 0, 400}, {40, 175, 40, 175, 3, M_FIRE, 60, 400}},
        {{60, 80, 100, 80, 3, M_WATER, 0, 2000}}, {{62, 97, 78, 97, 2, M_FIRE, 0, 900}}, {{104, 125, 118, 125, 3, M_ACID, 0, 2000}},
        {{138, 30, 139, 30, 2, M_FIRE, 0, 100}}, {{70, 90, 90, 90, 3, M_WATER, 0, 500}, {31, 30, 31, 30, 0, T_LIGHTNING, 700, 702}, {31, 30, 31, 30, 0, T_LIGHTNING, 1000, 1001}},
        {{55, 120, 105, 120, 3, M_LAVA, 0, 900}}, {{70, 100, 90, 100, 1, M_WATER, 0, 1500}}, {{40, 182, 120, 182, 4, M_FIRE, 0, 2000}},
        {{40, 50, 70, 50, 3, M_WATER, 0, 3000}}, {{24, 40, 24, 40, 0, T_BOMB, 0, 1}, {79, 40, 79, 40, 0, T_BOMB, 0, 1}, {133, 40, 133, 40, 0, T_BOMB, 0, 1}},
    };
    CHECK(sizeof plays / sizeof *plays == (size_t)sand_level_count(), "a level has no solution script");
    for (int l = only; l <= only; l++) {
        int wins = 0, last = 0; float p = 0;
        for (int seed = 1; seed <= 10; seed++) {
            Sand *s = sand_create(LEVEL_W, LEVEL_H, (uint32_t)seed * 7919); sand_level_start(s, l);
            if (seed == 1) { char n[32]; snprintf(n, sizeof n, "level%02d_start", l + 1); shot(s, n, false); steps(s, 1200); CHECK(!sand_level_won(s), "level %d wins itself", l + 1); sand_level_start(s, l); }
            int t = 0;
            for (; t < 7200 && !sand_level_won(s); t++) {
                for (int m = 0; m < 4; m++) { const Move *q = &plays[l][m]; if (q->tool && t >= q->from && t < q->to) sand_paint(s, q->x0, q->y0, q->x1, q->y1, q->r, q->tool); }
                sand_step(s);
                if (seed == 1 && t == 240) { char n[32]; snprintf(n, sizeof n, "level%02d_mid", l + 1); shot(s, n, false); }
            }
            wins += sand_level_won(s); last = t; p = sand_level_progress(s);
            if (seed == 1) { char n[32]; snprintf(n, sizeof n, "level%02d_end", l + 1); shot(s, n, false); }
            sand_free(s);
        }
        printf("level %2d  %-12s won %2d/10, last run %4.1fs, progress %.2f\n", l + 1, sand_level_info(l)->title, wins, last / 60.0, (double)p);
        CHECK(wins == 10, "level %d not reliably winnable", l + 1);
    }
}

static void give(Sand *s, int x, int y, int mat) { for (int k = 0; k < 8; k++) sand_paint(s, x - 8, y, x + 8, y, 5, mat); }
static int masonry(Sand *s) { int n = 0; for (int t = M_EMPTY + 1; t < M_COUNT; t++) if (t != M_EDGE && t != M_FIRE && t != M_SMOKE) n += sand_count(s, t); return n; }
static void city(int m) {
    static const int mats[] = {M_SAND, M_BRICK, M_WOOD, M_METAL, M_STONE, M_SNOW, M_GRAVEL, M_COAL, M_PLANT, M_GLASS};
    {                                                   // any material will do: they build, multiply and grow the town
        Sand *s = sand_create(262, 363, (uint32_t)m + 40); srand((unsigned)m);
        for (int k = 0; k < 5; k++) sand_paint(s, 110 + k * 8, 340, 110 + k * 8, 340, 0, T_FOLK);
        SandTown w = {0}; int tallest = 0;
        for (int t = 0; t < 9000; t++) { if (t % 200 == 0) give(s, 20 + rand() % 220, 300, mats[m]); sand_step(s); }
        w = sand_town(s); tallest = w.tallest;
        printf("%-9s %3d people, %d houses, %d towers, tallest %d\n", sand_name(mats[m]), w.people, w.houses, w.towers, tallest);
        CHECK(w.people > 7, "%s: only %d people", sand_name(mats[m]), w.people); CHECK(w.towers > 0 && tallest >= 3, "%s: no tower", sand_name(mats[m]));
        char n[32]; snprintf(n, sizeof n, "city_%s", sand_name(mats[m])); shot(s, n, false);
        // a round trip through a save keeps the town
        size_t len = sand_save_size(s); uint8_t *d = malloc(len); sand_save(s, d); Sand *c = sand_create(262, 363, 3), *q = sand_create(200, 300, 3);
        CHECK(sand_load(c, d, len), "town did not load"); SandTown v = sand_town(c);
        CHECK(v.people == w.people && abs(v.houses - w.houses) < 2 && abs(v.towers - w.towers) < 2, "a save changed the town: %d/%d people, %d/%d houses, %d/%d towers", v.people, w.people, v.houses, w.houses, v.towers, w.towers);
        CHECK(!sand_load(q, d, len - 1), "accepted a cut-off town"); CHECK(sand_load(q, d, len), "town did not load into a smaller world"); steps(q, 300); steps(c, 300);
        for (int r = 0; r < 60; r++) { for (int k = 0; k < 60; k++) d[262 * 363 * 5 + 8 + 10 + (size_t)rand() % (len - 262 * 363 * 5 - 18)] = (uint8_t)rand(); if (sand_load(q, d, len)) steps(q, 40); }
        free(d); sand_free(q); sand_free(c);
        // tilting the phone throws people about but does not wipe them out
        int before = sand_town(s).people; for (int g = 1; g < 9; g++) { sand_set_gravity(s, g); steps(s, 120); } CHECK(sand_town(s).people >= before * 3 / 4, "tilting killed %d of %d", before - sand_town(s).people, before);
        // and a nuke does what a nuke does, after which the survivors or newcomers rebuild
        sand_take_events(s); for (int y = 200; y < 320; y++) sand_paint(s, 0, y, 261, y, 0, M_EMPTY); for (int k = 0; k < 10; k++) sand_paint(s, 108 + k * 5, 340, 108 + k * 5, 340, 0, T_FOLK); steps(s, 150); sand_take_events(s); sand_paint(s, 131, 330, 131, 330, 0, T_NUKE); steps(s, 400); CHECK(sand_take_events(s).died >= 7, "a nuke hardly killed anybody"); shot(s, "city_nuked", false);
        for (int k = 0; k < 4; k++) sand_paint(s, 100 + k * 9, 100, 100 + k * 9, 100, 0, T_FOLK);
        for (int t = 0; t < 7200; t++) { if (t % 200 == 0) give(s, 20 + rand() % 220, 300, M_BRICK); sand_step(s); }
        w = sand_town(s); CHECK(w.houses + w.towers > 0, "nothing rebuilt after a nuke (%d people)", w.people); shot(s, "city_rebuilt", false);
        sand_free(s);
    }
}
static void people(void) {
    Sand *s = sand_create(200, 200, 2);
    for (int k = 0; k < 5; k++) sand_paint(s, 80 + k * 8, 190, 80 + k * 8, 190, 0, T_FOLK);
    steps(s, 1500); CHECK(sand_town(s).status == TOWN_HUNGRY, "with nothing to build with they are not asking for material: %d", sand_town(s).status); CHECK(!masonry(s), "material out of thin air");
    fill(s, 20, 150, 60, 199, M_STONE); int n = masonry(s); steps(s, 4000); int now = masonry(s);
    CHECK(now <= n && now > n - 400, "%d cells of stone became %d", n, now);     // the rest is in people's hands
    int was = sand_town(s).people; sand_paint(s, 0, 180, 199, 180, 11, M_EMPTY); sand_paint(s, 0, 195, 199, 195, 11, M_EMPTY); CHECK(sand_town(s).people < was, "the eraser leaves people");
    sand_clear(s); CHECK(!sand_town(s).people && sand_save_size(s) == 8 + 200 * 200 * 5, "clear left a town behind");
    for (int k = 0; k < 10; k++) sand_paint(s, 60 + k * 8, 190, 60 + k * 8, 190, 0, T_FOLK);
    fill(s, 0, 170, 199, 199, M_LAVA); steps(s, 200); CHECK(!sand_town(s).people, "%d people survived a lava bath", sand_town(s).people);
    sand_clear(s); for (int k = 0; k < 10; k++) sand_paint(s, 60 + k * 8, 190, 60 + k * 8, 190, 0, T_FOLK);
    fill(s, 0, 150, 199, 199, M_WATER); steps(s, 1200); CHECK(sand_town(s).people >= 8, "%d of 10 swam", sand_town(s).people);
    sand_clear(s); fill(s, 60, 140, 63, 199, M_BRICK); fill(s, 120, 140, 123, 199, M_BRICK); fill(s, 60, 136, 123, 139, M_BRICK);
    for (int k = 0; k < 4; k++) sand_paint(s, 75 + k * 9, 190, 75 + k * 9, 190, 0, T_FOLK);
    steps(s, 4000); CHECK(sand_town(s).people >= 4 && sand_town(s).houses + sand_town(s).towers > 0, "shut in a brick room they did not use the bricks");
    sand_free(s);
}
static void lavaTime(void) {            // lava has to stay molten long enough to run somewhere
    Sand *s = sand_create(200, 160, 7); for (int k = 0; k < 80; k++) fill(s, 100 - k, 60 + k, 100 + k, 60 + k, M_STONE); fill(s, 92, 30, 108, 50, M_LAVA);
    int n = sand_count(s, M_LAVA); steps(s, 60 * 25); CHECK(sand_count(s, M_LAVA) > n / 2, "lava on a hill: %d of %d left after 25 s", sand_count(s, M_LAVA), n);
    steps(s, 60 * 150); CHECK(!sand_count(s, M_LAVA), "lava never sets"); sand_free(s);
}

static void bench(const char *name, void (*setup)(Sand *), int n) {
    Sand *s = sand_create(260, 440, 11); setup(s); double worst = 0, sum = 0, draw = 0;
    uint32_t *p = malloc(260 * 440 * 4), *g = malloc((size_t)(sand_glow_width(s) * sand_glow_height(s)) * 4);
    for (int k = 0; k < n; k++) { double a = ms(); sand_step(s); double b = ms(); sand_render(s, p, g, false); double c = ms(); sum += b - a; draw += c - b; if (b - a > worst) worst = b - a; if (k == n / 3) shot(s, name, false); if (k == n / 3 + 1) { char t[64]; snprintf(t, sizeof t, "%s_thermal", name); shot(s, t, true); } }
    printf("%-10s step %.2f ms avg, %.2f ms worst; draw %.2f ms\n", name, sum / n, worst, draw / n);
    free(p); free(g); sand_free(s);
}
static void bSettled(Sand *s) { fill(s, 0, 300, 259, 439, M_SAND); steps(s, 400); }
static void bFalling(Sand *s) { fill(s, 0, 0, 259, 160, M_SAND); fill(s, 0, 200, 259, 330, M_WATER); }
static void bVolcano(Sand *s) { for (int k = 0; k < 160; k++) fill(s, 130 - k * 3 / 4, 270 + k, 130 + k * 3 / 4, 270 + k, M_STONE); fill(s, 0, 380, 259, 439, M_WATER); for (int k = 0; k < 200; k++) { sand_paint(s, 130, 240, 130, 250, 5, M_LAVA); sand_step(s); } }
static void bNuke(Sand *s) { fill(s, 0, 260, 259, 439, M_SAND); fill(s, 60, 200, 120, 259, M_BRICK); fill(s, 150, 220, 230, 259, M_WOOD); fill(s, 0, 240, 50, 259, M_WATER); sand_paint(s, 130, 160, 130, 160, 0, T_NUKE); }
static void bHole(Sand *s) { bNuke(s); sand_clear(s); fill(s, 0, 260, 259, 439, M_SAND); sand_paint(s, 130, 200, 130, 200, 0, T_HOLE); }

static void bCity(Sand *s) { for (int k = 0; k < 9; k++) sand_paint(s, 90 + k * 8, 420, 90 + k * 8, 420, 0, T_FOLK); for (int t = 0; t < 20000; t++) { if (t % 100 == 0) give(s, 20 + rand() % 220, 380, t % 300 ? M_BRICK : M_SAND); sand_step(s); } }
static void bVortex(Sand *s) { fill(s, 0, 260, 259, 439, M_SAND); fill(s, 60, 240, 200, 259, M_WATER); sand_paint(s, 130, 230, 130, 230, 0, T_VORTEX); }

int main(int argc, char **argv) {
    // usage: test <part>, where a part is a name below or a level number from 1. The Makefile runs them in parallel.
    const char *part = argc > 1 ? argv[1] : "";
    if (!strcmp(part, "conservation")) conservation();
    else if (!strcmp(part, "rules")) { level(); reactions(); saving(); lavaTime(); }
    else if (!strcmp(part, "people")) people();
    else if (!strcmp(part, "fuzz")) fuzz();
    else if (!strncmp(part, "city", 4)) city(atoi(part + 4) % 10);
    else if (atoi(part) >= 1 && atoi(part) <= sand_level_count()) solve(atoi(part) - 1);
    else if (!strcmp(part, "bench")) { bench("settled", bSettled, 600); bench("falling", bFalling, 300); bench("volcano", bVolcano, 600); bench("nuke", bNuke, 150); bench("hole", bHole, 300); bench("vortex", bVortex, 300); bench("city", bCity, 600); }
    else { puts("unknown part"); return 2; }
    printf("%s: %s\n", part, fails ? "FAILED" : "ok"); return fails != 0;
}
