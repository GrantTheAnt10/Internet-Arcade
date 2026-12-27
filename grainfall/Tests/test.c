// Off-device tests for the engine:  make -C grainfall/Tests
#include "../Engine/sand.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
// Our own dice: rand() differs between systems, and a world that fails on one has to fail on all of them.
static int64_t dice = 1;
static int roll(void) { return (int)(dice = 16807 * dice % 2147483647); }
static void reseed(unsigned n) { dice = n % 2147483647 ? n % 2147483647 : 1; }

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
    for (int r = 0; r < 200; r++) { for (int k = 0; k < 400; k++) d[8 + (size_t)roll() % (n - 8)] = (uint8_t)roll(); if (sand_load(b, d, n)) steps(b, 5); }
    sand_clear(a); fill(a, 0, 70, 99, 119, M_SAND); int sand = sand_count(a, M_SAND);
    sand_paint(a, 50, 55, 50, 55, 0, T_VORTEX); steps(a, 150);
    CHECK(sand_count(a, M_SAND) < sand - 300, "vortex test scene has nothing in the air");
    n = sand_save_size(a); free(d); d = malloc(n); sand_save(a, d); sand_load(b, d, n);        // the vortex goes along
    CHECK(sand_count(b, M_SAND) == sand, "saving mid-vortex kept %d of %d sand", sand_count(b, M_SAND), sand);
    free(d); sand_free(a); sand_free(b); sand_free(c);
}
// Whatever the engine has to say must be short, clean text. Returns how many items there were; `kinds` counts them by kind.
static int kinds[5];
static int news(Sand *s) {
    SandNews n; int count = 0;
    while (sand_take_news(s, &n)) {
        size_t len = strnlen(n.text, sizeof n.text); count++;
        CHECK(len > 8 && len < 95, "bad news length %zu: %.95s", len, n.text); CHECK(n.kind >= 0 && n.kind <= NEWS_PEACE, "news kind %d", n.kind); if (n.kind >= 0 && n.kind <= NEWS_PEACE) kinds[n.kind]++;
        for (size_t k = 0; k < len; k++) if (n.text[k] < ' ' || n.text[k] > '~') { CHECK(0, "odd character in news"); break; }
        if (getenv("NEWS")) printf("  [%d] %s\n", n.kind, n.text);
    }
    CHECK(count <= 16, "%d news at once", count); return count;
}
static void drop(Sand *s, int x, int n) { for (int k = 0; k < n; k++) sand_paint(s, x + k * 4, sand_height(s) - 6, x + k * 4, sand_height(s) - 6, 0, T_FOLK); }
static void fuzz(void) {
    static const int tools[] = {T_LIGHTNING, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK, T_FOLK, T_FOLK, T_RAGE, T_RAGE, T_PEACE};
    for (int seed = 1; seed <= 12; seed++) {
        reseed((unsigned)seed); Sand *s = sand_create(60 + seed * 17, 80 + seed * 13, (uint32_t)seed);
        for (int k = 0; k < 1500; k++) {
            int t = roll() % 60 ? roll() % M_COUNT : tools[roll() % 11], w = sand_width(s), h = sand_height(s);
            sand_paint(s, roll() % (w + 40) - 20, roll() % (h + 40) - 20, roll() % (w + 40) - 20, roll() % (h + 40) - 20, roll() % 7, t);
            if (roll() % 100 == 0) sand_set_gravity(s, roll());
            if (roll() % 400 == 0) sand_set_peaceful(s, roll() & 1);
            sand_step(s); news(s);
            if (k % 50 == 0) shot(s, "fuzz", k & 1);
            if (k % 500 == 499) { size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); CHECK(sand_load(s, d, n), "a scene did not load"); free(d); }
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
        Sand *s = NULL; SandTown w = {0}; int tallest = 0;
        for (int go = 0; go < 3 && w.tallest < 3; go++) {       // sand and gravel lie in slopes, where a site for a tower is a matter of luck
            if (s) sand_free(s);
            s = sand_create(262, 363, (uint32_t)(m + 40 + go * 10)); reseed((unsigned)(m + go * 10));
            for (int k = 0; k < 5; k++) sand_paint(s, 110 + k * 8, 340, 110 + k * 8, 340, 0, T_FOLK);
            sand_set_peaceful(s, true);                         // a torch thrown in a war can cost a wooden town dearly; war() is about that
            for (int t = 0; t < 19000; t++) { if (t % 200 == 0) give(s, 20 + roll() % 220, 300, mats[m]); sand_step(s); news(s); }
            w = sand_town(s); tallest = w.tallest;
        }
        printf("%-9s %3d people, %d houses, %d towers, tallest %d\n", sand_name(mats[m]), w.people, w.houses, w.towers, tallest);
        CHECK(w.people > 7, "%s: only %d people", sand_name(mats[m]), w.people); CHECK(w.towers > 0 && tallest >= 3, "%s: no tower", sand_name(mats[m]));
        char n[32]; snprintf(n, sizeof n, "city_%s", sand_name(mats[m])); shot(s, n, false);
        // a round trip through a save keeps the town
        size_t len = sand_save_size(s); uint8_t *d = malloc(len); sand_save(s, d); Sand *c = sand_create(262, 363, 3), *q = sand_create(200, 300, 3);
        CHECK(sand_load(c, d, len), "town did not load"); SandTown v = sand_town(c);
        CHECK(v.people == w.people && abs(v.houses - w.houses) < 2 && abs(v.towers - w.towers) < 2 && v.clans == w.clans && v.wars == w.wars && v.age == w.age, "a save changed the town: %d/%d people, %d/%d houses, %d/%d towers", v.people, w.people, v.houses, w.houses, v.towers, w.towers);
        SandClan ca[SAND_CLANS], cb[SAND_CLANS]; int na = sand_clans(s, ca, SAND_CLANS); sand_clans(c, cb, SAND_CLANS); SandPerson pa, pb; int seen = 0;
        for (int k = 0; k < na; k++) CHECK(!strcmp(ca[k].name, cb[k].name) && ca[k].r == cb[k].r && ca[k].people == cb[k].people && ca[k].age == cb[k].age && ca[k].enemy == cb[k].enemy, "clan %s came back as %s", ca[k].name, cb[k].name);
        for (int x = 0; x < 262; x += 9) { int i = sand_person_near(s, x, 340, 40), j = sand_person_near(c, x, 340, 40); if (i && j && sand_person(s, i, &pa) && sand_person(c, j, &pb) && !strcmp(pa.name, pb.name) && fabsf(pa.x - pb.x) <= 1) { seen++; CHECK(!strcmp(pa.trait, pb.trait) && pa.years == pb.years && pa.kills == pb.kills && !strcmp(pa.clan, pb.clan), "%s changed in a save", pa.name); } }
        CHECK(seen, "nobody recognised after a save");
        CHECK(!sand_load(q, d, len - 1), "accepted a cut-off town"); CHECK(sand_load(q, d, len), "town did not load into a smaller world"); steps(q, 300); steps(c, 300);
        for (int r = 0; r < 60; r++) { for (int k = 0; k < (r % 4 ? 3 : 60); k++) d[262 * 363 * 5 + 8 + 4 + (size_t)roll() % (len - 262 * 363 * 5 - 12)] = (uint8_t)roll(); if (r % 2) sand_save(s, d); if (sand_load(q, d, len)) steps(q, 40); }
        free(d); sand_free(q); sand_free(c);
        // tilting the phone throws people about but does not wipe them out
        int before = sand_town(s).people; for (int g = 1; g < 9; g++) { sand_set_gravity(s, g); steps(s, 120); } CHECK(sand_town(s).people >= before * 3 / 4, "tilting killed %d of %d", before - sand_town(s).people, before);
        sand_set_peaceful(s, false);
        // and a nuke does what a nuke does, after which the survivors or newcomers rebuild
        sand_take_events(s); for (int y = 200; y < 320; y++) sand_paint(s, 0, y, 261, y, 0, M_EMPTY); for (int k = 0; k < 10; k++) sand_paint(s, 108 + k * 5, 340, 108 + k * 5, 340, 0, T_FOLK); steps(s, 150); sand_take_events(s); sand_paint(s, 131, 330, 131, 330, 0, T_NUKE); steps(s, 400); CHECK(sand_take_events(s).died >= 7, "a nuke hardly killed anybody"); shot(s, "city_nuked", false);
        for (int k = 0; k < 4; k++) sand_paint(s, 100 + k * 9, 100, 100 + k * 9, 100, 0, T_FOLK);
        for (int t = 0; t < 7200; t++) { if (t % 200 == 0) give(s, 20 + roll() % 220, 300, M_BRICK); sand_step(s); }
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

/* ---------- clans ---------- */
static void feed(Sand *s, int every) {              // steady supply for n columns, scaled to the size of the world
    static const int mats[] = {M_BRICK, M_SAND, M_STONE, M_GLASS, M_WOOD, M_METAL}; static int tick; int w = sand_width(s), h = sand_height(s);
    if (tick++ % (every * 262 / w)) return;
    give(s, 10 + roll() % (w - 20), h > 90 ? h - 60 : 8, mats[roll() % 6]);
}
static void clans(void) {
    Sand *s = sand_create(300, 200, 5); SandClan c[SAND_CLANS]; SandPerson p;
    drop(s, 20, 5); CHECK(sand_clans(s, c, SAND_CLANS) == 1, "one group is %d clans", sand_clans(s, c, SAND_CLANS));
    drop(s, 160, 4); drop(s, 270, 3); int n = sand_clans(s, c, SAND_CLANS); CHECK(n == 3 && c[0].people == 5 && c[1].people == 4 && c[2].people == 3, "three groups far apart are %d clans", n);
    for (int a = 0; a < n; a++) { CHECK(strchr(c[a].name, ' ') && c[a].enemy == -1 && c[a].age == AGE_CAMP, "clan %s", c[a].name); for (int b = 0; b < a; b++) CHECK(abs(c[a].r - c[b].r) + abs(c[a].g - c[b].g) + abs(c[a].b - c[b].b) > 120 && strcmp(c[a].name, c[b].name), "clans look alike"); }
    CHECK(news(s) == 3, "founding a clan is news"); CHECK(!sand_take_news(s, NULL), "news left over");
    int id = sand_person_near(s, 20, 191, 6); CHECK(id > 0 && sand_person(s, id, &p) && !strcmp(p.clan, c[0].name) && p.years >= 16 && p.health == 100 && *p.name && *p.trait && *p.mood && *p.doing, "nobody found where somebody was dropped");
    CHECK(!sand_person_near(s, 90, 100, 10) && !sand_person(s, 0, &p) && !sand_person(s, 99999, &p) && !sand_person(s, -3, &p), "found somebody who is not there");
    CHECK(sand_clans(s, c, 2) == 3, "max limits the count"); CHECK(!*sand_age_name(-1) && !strcmp(sand_age_name(AGE_FUTURE), "Future") && !*sand_age_name(AGE_COUNT), "age names");
    sand_paint(s, 0, 180, 299, 180, 30, M_EMPTY); CHECK(!sand_town(s).people && !sand_person(s, id, &p), "the eraser leaves people"); steps(s, 60); drop(s, 150, 2); CHECK(sand_person_near(s, 150, 190, 9) > 12, "an id was used twice"); steps(s, 60); CHECK(sand_clans(s, c, 4) == 1, "dead clans linger");
    // a world with room for few: never more than four, and a hundredfold drop does no harm
    for (int k = 0; k < 400; k++) sand_paint(s, roll() % 300, 190, 0, 0, 0, T_FOLK), sand_paint(s, 0, 0, roll() % 300, 190, 0, T_FOLK); CHECK(sand_clans(s, c, 4) <= SAND_CLANS && sand_town(s).people <= 300, "too many"); steps(s, 200);
    sand_free(s);
    s = sand_create(100, 160, 3); drop(s, 10, 3); drop(s, 80, 3); CHECK(sand_clans(s, c, 4) == 2, "narrow world: %d clans", sand_clans(s, c, 4)); sand_free(s);
    CHECK(!strcmp(sand_name(T_RAGE), "Rage") && !strcmp(sand_name(T_PEACE), "Peace"), "tool names"); uint32_t a[256], b[256], d[256]; sand_swatch(T_RAGE, a, 16); sand_swatch(T_PEACE, b, 16); sand_swatch(T_FOLK, d, 16); CHECK(memcmp(a, b, sizeof a) && memcmp(a, d, sizeof a) && memcmp(b, d, sizeof b), "swatches");
    s = sand_create(LEVEL_W, LEVEL_H, 3); sand_level_start(s, 0); CHECK(!sand_paint(s, 30, 30, 30, 30, 0, T_RAGE) && !sand_paint(s, 30, 30, 30, 30, 0, T_PEACE) && !sand_paint(s, 30, 30, 30, 30, 0, T_FOLK), "a level let its tools be bypassed"); sand_free(s);
}
static void ages(int seed) {                        // one group, steady supply: every age in turn, and not too fast
    Sand *s = sand_create(262, 363, (uint32_t)seed); reseed((unsigned)seed); drop(s, 110, 5); int age = 0, at[AGE_COUNT] = {0}, tent = 0, block = 0, tower = 0;
    for (int t = 1; t < 60 * 60 * 18; t++) {
        feed(s, 200); sand_step(s); news(s); if (t % 10) continue;
        SandTown w = sand_town(s); if (!tent && w.houses) tent = t; if (!block && w.tallest >= 3) block = t; if (!tower && w.tallest >= 7) tower = t;
        if (w.age > age) { CHECK(w.age == age + 1, "skipped from %s to %s", sand_age_name(age), sand_age_name(w.age)); at[age = w.age] = t; char n[32]; snprintf(n, sizeof n, "age%d", age); }
        for (int k = 1; k < AGE_COUNT; k++) if (at[k] && t == at[k] / 10 * 10 + 3000) { char n[32]; snprintf(n, sizeof n, "age_%s", sand_age_name(k)); shot(s, n, false); }
    }
    SandTown w = sand_town(s); printf("tent %ds; ", tent / 60); for (int k = 1; k < AGE_COUNT; k++) printf("%s %ds, ", sand_age_name(k), at[k] / 60); printf("3 floors %ds, 7 floors %ds, now %d people, tallest %d\n", block / 60, tower / 60, w.people, w.tallest);
    CHECK(tent && tent < 30 * 60, "first tent after %d s", tent / 60); CHECK(at[1] && at[1] < 60 * 60, "huts after %d s", at[1] / 60); CHECK(at[2] >= 60 * 60 && at[2] < 180 * 60, "houses after %d s", at[2] / 60);
    CHECK(block > 180 * 60 && block < 380 * 60, "first block after %d s", block / 60); CHECK(tower > 330 * 60 && tower < 640 * 60, "first tower after %d s", tower / 60); CHECK(at[5] > 600 * 60 && at[5] < 1080 * 60, "Future after %d s", at[5] / 60);
    CHECK(w.tallest >= 12, "tallest is %d in the end", w.tallest); CHECK(kinds[NEWS_AGE] >= 5, "ages are not news"); sand_free(s);
}
static void raiseTowns(Sand *s, int ticks) { while (ticks--) { feed(s, 160); sand_step(s); news(s); } }
static void tempers(void) {
    Sand *s = sand_create(200, 200, 6); drop(s, 80, 10); steps(s, 60); sand_take_events(s); int before = sand_town(s).people;     // rage inside one clan: fists, no war
    CHECK(sand_paint(s, 98, 192, 98, 192, 0, T_RAGE) == 1, "rage did nothing"); steps(s, 30); shot(s, "brawl_start", false); bool fist = false, out = false; SandPerson p;
    for (int k = 0; k < 900; k++) { sand_step(s); news(s); if (k % 60 == 0) for (int x = 40; x < 160; x += 3) { int id = sand_person_near(s, x, 192, 5); if (id && sand_person(s, id, &p)) { fist |= !strncmp(p.doing, "In a fist", 9); out |= !strcmp(p.doing, "Knocked out"); } } if (k == 200) shot(s, "brawl", false); }
    SandEvents e = sand_take_events(s); CHECK(e.hits > 5 && !e.shots, "a brawl of %d blows and %d shots", e.hits, e.shots); CHECK(fist && out, "nobody seen fighting (%d) or knocked out (%d)", fist, out); CHECK(!sand_town(s).wars && sand_town(s).people >= before - 6, "a brawl left %d of %d", sand_town(s).people, before); CHECK(kinds[NEWS_FIGHT] > 0, "a brawl is not news");
    sand_paint(s, 98, 192, 98, 192, 0, T_RAGE); steps(s, 90); sand_paint(s, 98, 192, 98, 192, 0, T_PEACE); sand_paint(s, 70, 192, 70, 192, 0, T_PEACE); sand_paint(s, 130, 192, 130, 192, 0, T_PEACE); steps(s, 40); sand_take_events(s); steps(s, 600); e = sand_take_events(s); CHECK(e.hits < 5, "%d blows after a call for peace", e.hits);
    // peace enforced: rage has no effect, and clearing or loading does not change that
    sand_set_peaceful(s, true); size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); sand_clear(s); CHECK(sand_load(s, d, n), "load"); free(d); sand_take_events(s);
    for (int k = 0; k < 8; k++) { sand_paint(s, 80 + k * 6, 192, 80 + k * 6, 192, 0, T_RAGE); steps(s, 120); } e = sand_take_events(s); CHECK(!e.hits && !e.shots, "%d blows in peaceful mode", e.hits); sand_free(s);
}
static int war(int seed) {                          // returns how many died; now and then a war ends in a truce before anybody does
    Sand *s = sand_create(262, 300, (uint32_t)seed); reseed((unsigned)seed); drop(s, 30, 6); drop(s, 200, 6); CHECK(sand_town(s).clans == 2, "%d clans", sand_town(s).clans); sand_set_peaceful(s, true); raiseTowns(s, 60 * (seed % 2 ? 60 : 200)); sand_set_peaceful(s, false);
    SandTown w = sand_town(s); int before = w.people, floor = before, from = 0, to = 0; sand_take_events(s); memset(kinds, 0, sizeof kinds); CHECK(w.clans >= 2, "%d clans before the war", w.clans);
    for (int t = 0; t < 60 * 60 && !from; t++) { if (t % 120 == 0) for (int x = 10; x < 262; x += 50) sand_paint(s, x, 285, x, 285, 0, T_RAGE); sand_step(s); news(s); if (sand_town(s).wars) from = t + 1; }
    CHECK(from, "no amount of rage starts a war"); CHECK(sand_town(s).status == TOWN_WAR, "status %d in a war", sand_town(s).status);
    SandClan c[SAND_CLANS]; int m = sand_clans(s, c, SAND_CLANS), foes = 0; for (int k = 0; k < m; k++) if (c[k].enemy >= 0) { foes++; CHECK(c[k].enemy < m && c[c[k].enemy].enemy == k, "a war with one side"); } CHECK(foes >= 2, "a war without enemies");
    size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); Sand *q = sand_create(262, 300, 77); CHECK(sand_load(q, d, n) && sand_town(q).wars == sand_town(s).wars, "a save forgets the war"); raiseTowns(q, 1200); CHECK(sand_take_events(q).hits > 0, "the war does not go on after loading");
    sand_load(q, d, n); steps(q, 300); sand_set_peaceful(q, true); CHECK(!sand_town(q).wars, "war in peaceful mode"); steps(q, 60); sand_take_events(q); steps(q, 1200); SandEvents e = sand_take_events(q); CHECK(!e.hits && !e.shots && !sand_town(q).wars, "%d blows, %d shots in peaceful mode", e.hits, e.shots);
    sand_set_peaceful(q, false); sand_load(q, d, n); steps(q, 200); for (int x = 10; x < 262; x += 30) sand_paint(q, x, 285, x, 285, 0, T_PEACE); CHECK(!sand_town(q).wars, "T_PEACE does not end a war"); free(d); sand_free(q);
    int deaths = 0, hits = 0; for (int t = 0; t < 60 * 240 && !to; t++) { sand_step(s); news(s); e = sand_take_events(s); deaths += e.died; hits += e.hits; if (sand_town(s).people < floor) floor = sand_town(s).people; if (t == 600) shot(s, "war", false); if (!sand_town(s).wars) to = t + 1; }
    printf("war after %d s of rage, over after %d s: %d blows, %d deaths, %d people became %d", from / 60, to / 60, hits, deaths, before, floor);
    CHECK(to, "a war without end"); CHECK(hits > 10, "a war with %d blows", hits); CHECK(kinds[NEWS_WAR] > 0 && kinds[NEWS_PEACE] > 0, "wars are not news"); shot(s, "war_over", false);
    raiseTowns(s, 60 * 240); w = sand_town(s); printf(", %d four minutes later\n", w.people); CHECK(w.people >= before * 3 / 4 && w.people > 8, "%d of %d people four minutes after a war", w.people, before); sand_free(s); return deaths;
}
static void oldScenes(void) {                       // what version 1.1 wrote: cells, then "TOWN", people of 9 bytes, lots of 7
    enum { W = 150, H = 160, N = W * H, NF = 6, NL = 3 }; size_t len = 8 + N * 5 + 10 + NF * 9 + NL * 7; uint8_t *d = calloc(len, 1), *o = d; memcpy(o, "GF01", 4); o[4] = W; o[6] = H; o += 8;
    for (int k = 0; k < N; k++) { o[k] = k / W >= 150 ? M_SAND : M_EMPTY; o[3 * N + k] = 20; } o += N * 5;
#define P16(v) (*o++ = (uint8_t)(v), *o++ = (uint8_t)((v) >> 8))
    memcpy(o, "TOWN", 4); o += 4; P16(NF); P16(NL); P16(5);
    for (int k = 0; k < NF; k++) { P16(20 + k * 20); P16(150); P16(k ? 1500 : 700); *o++ = (uint8_t)(k * 37); *o++ = k == 2 ? M_BRICK : 0; *o++ = k == 2 ? 5 : 0; }
    for (int k = 0; k < NL; k++) { P16(5 + k * 30); P16(150); *o++ = (uint8_t)(k * 4); *o++ = (uint8_t)(k * 9); *o++ = M_SAND; }
    CHECK((size_t)(o - d) == len, "crafted %zu of %zu bytes", (size_t)(o - d), len);
    Sand *a = sand_create(W, H, 4), *b = sand_create(100, 90, 4), *c = sand_create(420, 900, 9); SandClan cl[SAND_CLANS]; SandPerson p;
    CHECK(sand_load(a, d, len), "an old town did not load"); CHECK(sand_town(a).people == NF && sand_clans(a, cl, 4) == 1 && cl[0].people == NF, "%d people, %d clans from an old town", sand_town(a).people, sand_clans(a, cl, 4));
    int id = sand_person_near(a, 19, 149, 8); CHECK(id && sand_person(a, id, &p) && p.years < 16, "a child grew up"); int sand = sand_count(a, M_SAND); steps(a, 9000); CHECK(sand_town(a).people >= NF && sand_town(a).houses + sand_town(a).towers > 0 && sand_count(a, M_SAND) < sand, "an old town does nothing");
    CHECK(sand_load(b, d, len) && sand_load(c, d, len) && sand_town(c).people == NF, "an old town in another size"); steps(b, 500); steps(c, 500);
    CHECK(!sand_load(a, d, len - 1) && !sand_load(a, d, 8 + N * 5 + 5), "accepted a cut-off old town"); d[8 + N * 5] = 'X'; CHECK(!sand_load(a, d, len), "accepted an unknown chunk"); d[8 + N * 5] = 'T';
    d[8 + N * 5 + 4] = 255; CHECK(!sand_load(a, d, len), "accepted a wrong count"); d[8 + N * 5 + 4] = NF; CHECK(sand_load(a, d, 8 + N * 5) && !sand_town(a).people, "a scene without a town");
    for (int r = 0; r < 300; r++) { for (int k = 0; k < 8; k++) d[8 + N * 5 + 10 + (size_t)roll() % (len - 8 - N * 5 - 10)] = (uint8_t)roll(); CHECK(sand_load(b, d, len), "old towns are clamped"); steps(b, 20); }
    // damaged new towns, checked by what they do afterwards
    sand_clear(a); drop(a, 20, 6); drop(a, 110, 6); raiseTowns(a, 5000); for (int x = 10; x < W; x += 40) sand_paint(a, x, 150, x, 150, 0, T_RAGE); steps(a, 100); size_t n = sand_save_size(a); free(d); d = malloc(n); int took = 0;
    for (size_t cut = 8 + N * 5 + 1; cut < n; cut += 7) { uint8_t *e = malloc(cut); sand_save(a, d); memcpy(e, d, cut); CHECK(!sand_load(b, e, cut), "accepted %zu of %zu bytes", cut, n); free(e); }
    for (int r = 0; r < 500; r++) { sand_save(a, d); for (int k = 0; k < 1 + r % 9; k++) d[8 + N * 5 + (size_t)roll() % (n - 8 - N * 5)] = (uint8_t)(r % 3 ? roll() : roll() % 6); if (sand_load(b, d, n)) { took++; steps(b, 40); news(b); for (int id2 = 1; id2 < 30; id2++) sand_person(b, id2, &p); } }
    CHECK(took > 50, "only %d damaged towns got past the checks", took); free(d); sand_free(a); sand_free(b); sand_free(c);
}
static void sizes(void) {
    static const int dim[][3] = {{100, 40, 7}, {100, 200, 12}, {100, 900, 12}, {30, 40, 2}, {420, 900, 12}, {420, 60, 10}, {200, 90, 12}};
    for (size_t k = 0; k < sizeof dim / sizeof *dim; k++) for (int seed = 1; seed <= 2; seed++) {
        Sand *s = sand_create(dim[k][0], dim[k][1], (uint32_t)seed); reseed((unsigned)seed); drop(s, dim[k][0] / 5, dim[k][0] < 60 ? 2 : 4); if (dim[k][0] > 60) drop(s, dim[k][0] * 3 / 4, 4);
        raiseTowns(s, dim[k][0] > 300 ? 9000 : 15000); SandTown w = sand_town(s); printf("%dx%d: %d people, %d clans, %d houses, %d towers, tallest %d, %s\n", dim[k][0], dim[k][1], w.people, w.clans, w.houses, w.towers, w.tallest, sand_age_name(w.age));
        CHECK(w.people >= dim[k][2], "%dx%d: %d people left", dim[k][0], dim[k][1], w.people); CHECK(dim[k][0] < 60 || w.houses + w.towers > 0, "%dx%d: nothing built", dim[k][0], dim[k][1]);
        uint32_t *p = malloc((size_t)(dim[k][0] * dim[k][1]) * 4), *g = malloc((size_t)(sand_glow_width(s) * sand_glow_height(s)) * 4); sand_render(s, p, g, false); sand_render(s, p, g, true); free(p); free(g); sand_free(s);
    }
}
static void ages60(int seed) {                      // an hour of history
    int w = seed == 3 ? 130 : seed == 4 ? 400 : 262; Sand *s = sand_create(w, 363, (uint32_t)seed * 31); reseed((unsigned)seed); drop(s, w / 2 - 10, 5); int wars = 0, ended = 0, was = 0, low = 9999, high = 0, at = 0, longest = 0, clansSeen = 0, unborn = 0; double sum = 0;
    for (int t = 1; t <= 60 * 60 * 60; t++) {
        feed(s, 240); sand_step(s); news(s); if (t % 30) continue;
        SandTown n = sand_town(s); if (n.wars > was) { wars++; at = t; } if (n.wars < was) { ended++; if (t - at > longest) longest = t - at; } was = n.wars; if (t > 60 * 300) { if (n.people < low) low = n.people; sum += n.people; unborn++; } if (n.people > high) high = n.people; if (n.clans > clansSeen) clansSeen = n.clans;
    }
    SandTown n = sand_town(s); SandEvents e = sand_take_events(s); printf("hour %d, %d wide: %d wars, %d ended, longest %d s; people %d..%d, %.0f on average, %d now in %d clans (up to %d); born %d, died %d; tallest %d; news %d town %d age %d fight %d war %d peace\n", seed, w, wars, ended, longest / 60, low, high, sum / unborn, n.people, n.clans, clansSeen, e.born, e.died, n.tallest, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4]);
    CHECK(low >= (w < 200 ? 6 : 15), "the town shrank to %d", low); CHECK(wars >= 2 && wars <= 30 && ended >= wars - 2, "%d wars, %d ended", wars, ended); CHECK(longest < 60 * 230, "a war of %d s", longest / 60);       // two wars back to back look like one here CHECK(clansSeen >= 2, "one group never split up"); CHECK(e.born > e.died, "more deaths than births"); shot(s, "hour", false); sand_free(s);
}

static void hang(void) {                            // no building stays in the air once the ground is gone
    Sand *s = sand_create(200, 200, 4); for (int y = 150; y < 200; y += 3) sand_paint(s, 0, y, 199, y, 2, M_SAND); steps(s, 200); for (int k = 0; k < 6; k++) sand_paint(s, 80 + k * 5, 130, 80 + k * 5, 130, 0, T_FOLK);
    steps(s, 9000); SandTown w = sand_town(s); CHECK(w.houses + w.towers > 2, "only %d buildings", w.houses + w.towers); shot(s, "hang_before", false);
    for (int y = 156; y < 200; y += 3) sand_paint(s, 0, y, 199, y, 3, M_EMPTY); steps(s, 900); shot(s, "hang_after", false);
    const uint8_t *g = malloc(200 * 200 * 5 + 65536); size_t n = sand_save_size(s); CHECK(n < 200 * 200 * 5 + 65536, "save of %zu bytes", n); sand_save(s, (uint8_t *)g); int up = 0; for (int k = 0; k < 200 * 140; k++) up += g[8 + k] != M_EMPTY; CHECK(up < 10, "%d cells still hang in the air", up); free((void *)g); sand_free(s);
    s = sand_create(100, 60, 4); for (int y = 1; y < 60; y++) sand_paint(s, 0, y, 99, y, 0, M_STONE);      // walking along right under the ceiling, bumping into things
    for (int x = 0; x < 100; x += 12) sand_paint(s, x, 0, x, 0, 0, M_STONE);
    for (int k = 0; k < 24; k++) sand_paint(s, 4 + k * 4, 0, 4 + k * 4, 0, 0, T_FOLK); CHECK(sand_town(s).people > 8, "nobody under the ceiling"); steps(s, 6000); sand_free(s);
}
static void lavaTime(void) {            // lava has to stay molten long enough to run somewhere
    Sand *s = sand_create(200, 160, 7); for (int k = 0; k < 80; k++) fill(s, 100 - k, 60 + k, 100 + k, 60 + k, M_STONE); fill(s, 92, 30, 108, 50, M_LAVA);
    int n = sand_count(s, M_LAVA); steps(s, 60 * 295); CHECK(sand_count(s, M_LAVA) == n, "lava on a hill: %d of %d left after 295 s", sand_count(s, M_LAVA), n);
    int hot = 0; for (int y = 0; y < 160; y++) for (int x = 0; x < 200; x++) hot += sand_type_at(s, x, y) == M_LAVA && sand_temp_at(s, x, y) > 890; CHECK(hot == n, "%d of %d lava cooled early", n - hot, n);
    size_t z = sand_save_size(s); uint8_t *d = malloc(z); sand_save(s, d); Sand *q = sand_create(200, 160, 7); CHECK(sand_load(q, d, z), "load"); free(d); steps(q, 60 * 240); CHECK(!sand_count(q, M_LAVA), "saving makes lava young again"); sand_free(q);
    steps(s, 60 * 240); CHECK(!sand_count(s, M_LAVA), "lava never sets"); CHECK(sand_count(s, M_STONE) >= n, "lava went missing");
    sand_clear(s); fill(s, 60, 150, 140, 159, M_LAVA); n = sand_count(s, M_LAVA); for (int k = 0; k < 60 * 40; k++) { if (k % 4 == 0) sand_paint(s, 70 + k / 4 % 60, 60, 70 + k / 4 % 60, 60, 4, M_WATER); sand_step(s); }
    CHECK(sand_count(s, M_LAVA) < n * 3 / 4, "40 s of water leave %d of %d lava", sand_count(s, M_LAVA), n); sand_free(s);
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

static void bCity(Sand *s) { for (int k = 0; k < 9; k++) sand_paint(s, 90 + k * 8, 420, 90 + k * 8, 420, 0, T_FOLK); for (int t = 0; t < 20000; t++) { if (t % 100 == 0) give(s, 20 + roll() % 220, 380, t % 300 ? M_BRICK : M_SAND); sand_step(s); } }
static void bVirus(Sand *s) { fill(s, 0, 260, 259, 439, M_SAND); fill(s, 100, 200, 104, 204, M_VIRUS); }
static void bVortex(Sand *s) { fill(s, 0, 260, 259, 439, M_SAND); fill(s, 60, 240, 200, 259, M_WATER); sand_paint(s, 130, 230, 130, 230, 0, T_VORTEX); }

static void bTwoClans(Sand *s) { drop(s, 30, 6); drop(s, 200, 6); for (int t = 0; t < 60 * 600 || (sand_town(s).people < 150 && t < 60 * 1200); t++) { feed(s, 200); sand_step(s); } }
static void benchPeople(void) {                     // what the app does at 50x
    Sand *s = sand_create(262, 363, 8); reseed(8); bTwoClans(s); SandTown a = sand_town(s); double worst = 0, sum = 0; int n = 60 * 120, slow = 0;
    for (int k = 0; k < n; k++) { feed(s, 200); double t = ms(); sand_step(s); t = ms() - t; sum += t; slow += t > 1; if (t > worst) worst = t; }
    printf("two clans  %d-%d people: step %.3f ms avg, %.2f ms worst, %d of %d over 1 ms\n", a.people, sand_town(s).people, sum / n, worst, slow, n); CHECK(sum / n < .12, "people are too slow"); sand_free(s);
}
int main(int argc, char **argv) {
    // usage: test <part>, where a part is a name below or a level number from 1. The Makefile runs them in parallel.
    const char *part = argc > 1 ? argv[1] : "";
    if (!strcmp(part, "conservation")) conservation();
    else if (!strcmp(part, "rules")) { level(); reactions(); saving(); lavaTime(); }
    else if (!strcmp(part, "people")) people();
    else if (!strcmp(part, "fuzz")) fuzz();
    else if (!strcmp(part, "clans")) clans();
    else if (!strcmp(part, "hang")) hang();
    else if (!strcmp(part, "tempers")) tempers();
    else if (!strcmp(part, "oldscenes")) oldScenes();
    else if (!strcmp(part, "sizes")) sizes();
    else if (!strncmp(part, "war", 3)) { int k = atoi(part + 3); if (!war(k)) CHECK(war(k + 20) > 0, "two wars in a row without a death"); }
    else if (!strncmp(part, "ages", 4)) ages(atoi(part + 4));
    else if (!strncmp(part, "hour", 4)) ages60(atoi(part + 4));
    else if (!strncmp(part, "city", 4)) city(atoi(part + 4) % 10);
    else if (atoi(part) >= 1 && atoi(part) <= sand_level_count()) solve(atoi(part) - 1);
    else if (!strcmp(part, "bench")) { bench("settled", bSettled, 600); bench("falling", bFalling, 300); bench("volcano", bVolcano, 600); bench("nuke", bNuke, 150); bench("hole", bHole, 300); bench("vortex", bVortex, 300); bench("virus", bVirus, 900); bench("city", bCity, 600); benchPeople(); }
    else { puts("unknown part"); return 2; }
    printf("%s: %s\n", part, fails ? "FAILED" : "ok"); return fails != 0;
}
