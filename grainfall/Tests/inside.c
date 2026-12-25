// Tests that need to look inside the engine or set a scene up exactly. Everything the public interface can show is in test.c.
#include "../Engine/sand.c"
#include <stdio.h>
#include <stdlib.h>
// Our own dice: rand() differs between systems, and a world that fails on one has to fail on all of them.
static int64_t dice = 1;
static int roll(void) { return (int)(dice = 16807 * dice % 2147483647); }
static void reseed(unsigned n) { dice = n % 2147483647 ? n % 2147483647 : 1; }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static char said[4096];
static void news(Sand *s) { SandNews n; while (sand_take_news(s, &n)) { size_t k = strlen(said); snprintf(said + k, sizeof said - k, "%s\n", n.text); } }
static void put1(Sand *s, int x, int y, int tool) { sand_paint(s, x, y, x, y, 0, tool); }
static void sane(const Sand *s, const char *when) {
    for (int k = 0; k < s->nfolk; k++) {
        const Folk *p = &s->folk[k]; CHECK(p->x >= 1 && p->x < (float)(s->w + 1) && p->y >= 1 && p->y < (float)(s->h + 1), "%s: somebody at %.2f, %.2f in a world of %d x %d", when, p->x, p->y, s->w, s->h);
        CHECK(p->clan < SAND_CLANS && s->clans[p->clan].used, "%s: somebody of clan %d", when, p->clan);
    }
}
static bool reload(Sand *s, Sand *to) { size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); bool ok = sand_load(to, d, n); free(d); return ok; }

static void slotsTest(void) {                           // people come and go while the game is paused
    Sand *s = sand_create(262, 363, 1), *q = sand_create(262, 363, 2);
    for (int k = 0; k < 12; k++) { put1(s, 100, 350, T_FOLK); CHECK(s->nfolk == 1, "drop %d did nothing", k); sane(s, "paused"); if (k < 11) sand_paint(s, 100, 350, 100, 350, 5, M_EMPTY); }
    sand_step(s); sane(s, "after a step"); CHECK(reload(s, q) && sand_town(q).people == 1, "the scene does not load");
    // all four at once, one of them at war, then a stranger
    sand_clear(s); sand_take_events(s); for (int k = 0; k < 4; k++) put1(s, 10 + k * 80, 350, T_FOLK);
    CHECK(alive(s) == 4, "%d clans", alive(s)); startWar(s, 0, 1); sand_paint(s, 10, 350, 10, 350, 5, M_EMPTY); sand_paint(s, 170, 350, 170, 350, 5, M_EMPTY);
    put1(s, 170, 350, T_FOLK); put1(s, 10, 350, T_FOLK); sane(s, "a new neighbour"); CHECK(alive(s) == 4 && s->nfolk == 4, "%d clans, %d people", alive(s), s->nfolk);
    for (int k = 0; k < 4; k++) { int e = s->clans[k].enemy; CHECK(e < 0 || s->clans[e].enemy == k, "a war with one side"); }
    for (int k = 0; k < 300; k++) sand_step(s);
    // a scene whose people all live beyond the edge of a smaller world
    sand_clear(s); for (int k = 0; k < 4; k++) put1(s, k < 2 ? 2 + k * 80 : 255 - (k - 2) * 80, 350, T_FOLK); CHECK(alive(s) == 4, "%d clans", alive(s));
    Sand *small = sand_create(60, 363, 3); CHECK(reload(s, small) && !small->nfolk && !alive(small), "%d people, %d clans in a small world", small->nfolk, alive(small)); put1(small, 30, 350, T_FOLK); sane(small, "small"); CHECK(small->nfolk == 1, "nobody can move in");
    sand_free(s); sand_free(q); sand_free(small);
}
static void edgeTest(void) {                            // a battle against the edge of the world
    for (int seed = 1; seed <= 8; seed++) {
        int w = seed % 2 ? 262 : 130; Sand *s = sand_create(w, 240, (uint32_t)seed); bool left = seed % 4 < 2, fought = false;
        for (int k = 0; k < 14; k++) for (int far = 0; far < 2; far++) { int x = 2 + k % 9 + far * (75 + k % 9); put1(s, left ? x : w - 1 - x, 237, T_FOLK); sand_step(s); }
        for (int t = 0; t < 7000 && !fails; t++) {
            if (t % 600 == 50) for (int q = 0; q < 8; q++) { put1(s, left ? 8 : w - 8, 237, T_RAGE); put1(s, left ? 80 : w - 80, 237, T_RAGE); }
            if (t % 900 == 0) sand_paint(s, w / 2 - 15, 120, w / 2 + 15, 120, 4, M_SAND);
            sand_step(s); fought |= sand_town(s).wars > 0; sane(s, "battle");
        }
        CHECK(fought, "seed %d: no war", seed); sand_free(s);
    }
}
static void blameTest(void) {
    for (int how = 0; how < 3; how++) {                 // old age, lava long after the blow, and the blow itself
        Sand *s = sand_create(262, 200, 4); put1(s, 40, 197, T_FOLK); put1(s, 200, 197, T_FOLK); for (int k = 0; k < 60; k++) sand_step(s); news(s); *said = 0;
        CHECK(s->nfolk == 2 && s->folk[0].clan != s->folk[1].clan, "set-up"); int victim = s->folk[0].id, clan = s->folk[0].clan, other = s->folk[1].clan; float before = s->tension[clan][other];
        strike(s, &s->folk[1], &s->folk[0], how == 2 ? 200 : 20, 0);
        if (how == 0) s->folk[0].age = s->folk[0].span - 1;
        if (how == 1) { for (int k = 0; k < 120; k++) sand_step(s); Folk *p = byId(s, victim); CHECK(p && p->hp > 80, "one blow killed"); if (p) for (int k = 0; k < 9; k++) sand_paint(s, (int)p->x - 9, (int)p->y - 1 - k, (int)p->x + 8, (int)p->y - 1 - k, 0, M_LAVA); }
        for (int k = 0; k < 90; k++) sand_step(s); news(s); CHECK(!byId(s, victim), "case %d: still alive", how); float rise = s->tension[clan][other] - before; int kills = 0; for (int k = 0; k < s->nfolk; k++) kills += s->folk[k].kills;
        if (how == 2) CHECK(kills == 1 && rise > 20 && strstr(said, "falls to"), "a killing does not count: %d kills, tension +%.1f, %s", kills, rise, said);
        else CHECK(!kills && !s->clans[other].kills && rise < 5 && !strstr(said, "falls to"), "case %d: blamed for it: %d kills, tension +%.1f, %s", how, kills, rise, said);
        if (how == 0) CHECK(strstr(said, "dies peacefully"), "no word of a peaceful death: %s", said);
        sand_free(s);
    }
}
static void gravesTest(void) {                          // they fade even with nobody left to see it
    Sand *s = sand_create(200, 100, 1); put1(s, 100, 97, T_FOLK); sand_step(s); s->folk[0].hp = -1; sand_step(s); CHECK(!s->nfolk && s->ngraves == 1, "%d people, %d graves", s->nfolk, s->ngraves);
    for (int k = 0; k < 5500; k++) sand_step(s); CHECK(!s->ngraves && !alive(s), "%d graves, %d clans after 90 s", s->ngraves, alive(s)); sand_free(s);
}
static void crowdTest(void) {                           // the number of people a world feeds does not depend on how many clans there are
    Sand *s = sand_create(130, 200, 2); put1(s, 60, 197, T_FOLK); s->clans[0].leader = 0; while (s->nfolk < 50) addFolk(s, 20 + s->nfolk, 197, 0, GROWN + YEAR);
    for (int k = 0; k < 4; k++) s->lots[s->nlots++] = (Lot){.x = (int16_t)(2 + k * 25), .base = 199, .top = 178, .stage = AGE_TOWN, .keep = 40, .done = true};      // room for plenty
    countClans(s); int most = 0; for (int k = 0; k < 40000 && most < 60; k++) { s->nlots = 4; s->tick++; births(s); if (s->nfolk > most) most = s->nfolk; }
    CHECK(most >= 60, "one clan stops at %d", most); sand_free(s);
}
static int solid(const Sand *s) { int n = 0; for (int t = M_EMPTY + 1; t < M_COUNT; t++) if (t != M_EDGE && t != M_FIRE && t != M_SMOKE) n += sand_count(s, t); return n; }
static void tradeTest(void) {                           // left alone with nothing to build with, they manage, slowly
    Sand *s = sand_create(196, 290, 3); for (int k = 0; k < 6; k++) put1(s, 90 + k * 4, 287, T_FOLK);
    for (int k = 0; k < 1700; k++) sand_step(s); CHECK(!solid(s), "material out of thin air within half a minute"); CHECK(sand_town(s).status == TOWN_HUNGRY, "status %d", sand_town(s).status); news(s); *said = 0;
    bool trader = false; int at = 0; SandPerson o; for (int t = 0; t < 60 * 900; t++) { sand_step(s); if (t < 9000) for (int k = 0; k < s->nfolk; k++) trader |= sand_person(s, s->folk[k].id, &o) && !strncmp(o.doing, "Off to trade", 12); if (!at && sand_town(s).age >= AGE_TOWN) at = t; news(s); }
    CHECK(trader && strstr(said, "to trade far away"), "nobody went"); SandTown w = sand_town(s); printf("fifteen minutes on their own: %d people, %d houses, %d towers, %s; Town after %d s, %d cells\n", w.people, w.houses, w.towers, sand_age_name(w.age), at / 60, solid(s));
    CHECK(w.age >= AGE_CITY && at > 60 * 60, "%s, Town after %d s", sand_age_name(w.age), at / 60); sand_free(s);
}
static void climbTest(void) {                           // bricks painted at the top of a tall world are within reach, and only a few people at a time go for them
    Sand *s = sand_create(200, 580, 5); for (int k = 0; k < 6; k++) put1(s, 90 + k * 4, 577, T_FOLK); int most = 0;
    for (int t = 0; t < 15000; t++) { if (t % 1500 == 0) for (int y = 30; y < 50; y++) sand_paint(s, 40, y, 160, y, 0, M_BRICK); sand_step(s); int up = 0; for (int k = 0; k < s->nfolk; k++) up += s->folk[k].ladder && s->folk[k].job == DIG && s->folk[k].foot - (int)s->folk[k].y > 60; if (up > most) most = up; }
    SandTown w = sand_town(s); printf("%d people, %d houses, %d towers from bricks 530 rows up; %d on ladders at once\n", w.people, w.houses, w.towers, most); CHECK(w.houses + w.towers > 1 && w.age >= AGE_TOWN, "%d buildings, %s", w.houses + w.towers, sand_age_name(w.age)); CHECK(most > 0 && most <= HIGH_CREW * alive(s), "%d people on long ladders", most); sand_free(s);
}
static void revoltTest(void) {                          // rage in a town without neighbours
    for (int seed = 1; seed <= 4; seed++) {
        Sand *s = sand_create(196, 200, (uint32_t)seed); for (int k = 0; k < 20; k++) put1(s, 60 + k * 3, 197, T_FOLK);
        for (int k = 0; k < 120; k++) sand_step(s);
        CHECK(alive(s) == 1, "set-up"); news(s); *said = 0; sand_set_peaceful(s, true); put1(s, 90, 190, T_RAGE); CHECK(alive(s) == 1, "a revolt in peaceful mode"); sand_set_peaceful(s, false);
        for (int k = 0; k < 10; k++) { put1(s, 90, 190, T_RAGE); for (int q = 0; q < 12; q++) sand_step(s); }
        bool war = false; sand_take_events(s); for (int k = 0; k < 3600; k++) { sand_step(s); war |= sand_town(s).wars > 0; news(s); sane(s, "revolt"); }
        CHECK(war && strstr(said, "leads a revolt") && strstr(said, "who is in charge"), "seed %d, war %d: %s", seed, war, said); CHECK(sand_take_events(s).died > 0, "seed %d: a revolt without victims", seed); sand_free(s);
    }
}
static void wildTest(void) {                            // anything goes; nobody may leave the world or lose their clan
    static const int tools[] = {T_LIGHTNING, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK, T_FOLK, T_FOLK, T_RAGE, T_RAGE, T_PEACE};
    for (int seed = 1; seed <= 8; seed++) {
        reseed((unsigned)seed); int w = 60 + seed * 29, h = 90 + seed * 13; Sand *s = sand_create(w, h, (uint32_t)seed);
        for (int k = 0; k < 9000 && !fails; k++) {
            if (roll() % 12 == 0) { int t = roll() % 4 ? roll() % M_COUNT : tools[roll() % 11], x = roll() % w, y = roll() % h; if (t >= M_COUNT || roll() % 5 == 0) sand_paint(s, x, y, x + roll() % 9 - 4, y, roll() % 5, t); }
            if (roll() % 900 == 0) sand_set_gravity(s, roll() % 3 ? 0 : roll());
            if (roll() % 6 == 0) continue;              // the game may be paused
            sand_step(s); news(s); *said = 0; sane(s, "wild"); if (k % 1500 == 1499) CHECK(reload(s, s), "a scene did not load");
        }
        sand_free(s);
    }
}
int main(int argc, char **argv) {
    static const struct { const char *name; void (*run)(void); } T[] = {{"slots", slotsTest}, {"edge", edgeTest}, {"blame", blameTest}, {"graves", gravesTest}, {"crowd", crowdTest}, {"trade", tradeTest}, {"climb", climbTest}, {"revolt", revoltTest}, {"wild", wildTest}};
    int ran = 0; for (size_t k = 0; k < sizeof T / sizeof *T; k++) if (argc < 2 || !strcmp(argv[1], T[k].name)) { T[k].run(); ran++; printf("%s: %s\n", T[k].name, fails ? "FAILED" : "ok"); }
    if (!ran) puts("unknown part");
    return fails || !ran;
}
