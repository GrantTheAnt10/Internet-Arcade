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
static int put1(Sand *s, int x, int y, int tool) { return sand_paint(s, x, y, x, y, 0, tool); }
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
static void doorsTest(void) {                           // the door is open before anybody goes through, both ways, and shuts again
    for (int seed = 1; seed <= 4; seed++) {
        reseed((unsigned)seed); Sand *s = sand_create(200, 260, (uint32_t)seed); sand_set_peaceful(s, true); for (int k = 0; k < 6; k++) put1(s, 90 + k * 4, 257, T_FOLK);
        static uint8_t was[1 << 14]; memset(was, 0, sizeof was); int in = 0, out = 0, shut = 0, early = 0, beside = 0, stage = 0;
        for (int t = 0; t < 60 * 420; t++) {
            if (t % 160 == 0) { int x = 12 + roll() % 176; static const int M[] = {M_BRICK, M_GLASS, M_STONE, M_WOOD}; for (int k = 0; k < 8; k++) sand_paint(s, x - 8, 200, x + 8, 200, 5, M[t / 160 % 4]); }
            sand_step(s); if (t % 500 == 499) { CHECK(s->clans[0].pop > 0, "nobody left"); sane(s, "doors"); }
            for (int k = 0; k < s->nfolk; k++) {
                const Folk *p = &s->folk[k]; int id = p->id & 16383, x = (int)p->x; const Lot *b = s->lotOf[x] ? &s->lots[s->lotOf[x] - 1] : NULL;
                int now = p->inside ? 2 : p->veil > 0 && p->veil < VEIL ? 1 : 0;
                if (now == 2 && was[id] != 2) { in++; early += was[id] != 1; } else if (was[id] == 2 && !now) out += p->veil >= VEIL;
                if (now == 1 && b) { early += b->door < DOOR_OPEN - 1; if (b->stage > stage) stage = b->stage; }
                if (p->job == ENTER && !p->veil && b && b->door < DOOR_OPEN && abs(x - p->tx) > 1) beside++;
                was[id] = (uint8_t)now;
            }
            for (int k = 0; k < s->nlots; k++) shut += !s->lots[k].door;
        }
        CHECK(in > 30 && out > 30 && beside > 100 && shut > 1000 && stage >= AGE_CITY, "seed %d: %d in, %d out, %d ticks beside a door, %d shut, stage %d", seed, in, out, beside, shut, stage); CHECK(!early, "seed %d: %d went through a closed door", seed, early); sand_free(s);
    }
}
static void block(Sand *s, int x0, int y0, int x1, int y1, int t) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) spawn(s, at(s, x, y), t); }
static void go(Sand *s, int n) { while (n--) sand_step(s); }
static void stuffTest(void) {                           // the materials in stuff.inc, and taps
    Sand *s = sand_create(160, 160, 5);
    // virus: never stops growing, spares glass and metal, burns off
    block(s, 0, 60, 159, 159, M_SAND); block(s, 100, 80, 120, 99, M_GLASS); block(s, 40, 80, 60, 99, M_METAL); block(s, 80, 90, 80, 90, M_VIRUS); go(s, 600); int early = sand_count(s, M_VIRUS), most1 = 0; for (int k = 0; k < 7200; k++) { sand_step(s); if (k % 60 == 0 && sand_count(s, M_VIRUS) > most1) most1 = sand_count(s, M_VIRUS); }
    int eaten = 160 * 100 - 840 - sand_count(s, M_SAND); CHECK(early > 60 && early < 1500 && most1 > 200, "virus: %d cells after 10 s, %d at most", early, most1); CHECK(sand_count(s, M_GLASS) == 420 && sand_count(s, M_METAL) == 420, "virus left %d glass, %d metal", sand_count(s, M_GLASS), sand_count(s, M_METAL));
    CHECK(eaten > 8000 && sand_count(s, M_VIRUS) >= eaten, "one speck ate %d of 15160 sand, %d virus there", eaten, sand_count(s, M_VIRUS));
    sand_clear(s); block(s, 40, 60, 120, 159, M_SAND); block(s, 60, 80, 100, 140, M_VIRUS); int all = sand_count(s, M_VIRUS); for (int k = 0; k < 400; k++) { if (k < 60) { sand_paint(s, 80, 110, 80, 110, 8, T_HEAT); } sand_step(s); } CHECK(sand_count(s, M_VIRUS) < all / 10, "virus: %d of %d survive a fire", sand_count(s, M_VIRUS), all);
    // seeds: fall, wait on dry stone, sprout on soil, drink fast
    sand_clear(s); block(s, 0, 150, 159, 159, M_STONE); block(s, 40, 20, 60, 22, M_SEED); go(s, 400); CHECK(sand_count(s, M_SEED) == 63 && sand_type_at(s, 50, 149) == M_SEED, "%d seeds on dry stone", sand_count(s, M_SEED));
    block(s, 20, 100, 80, 109, M_WATER); go(s, 240); CHECK(sand_count(s, M_PLANT) > 300 && sand_count(s, M_WATER) < 170, "4 s after rain: %d plant, %d of 610 water", sand_count(s, M_PLANT), sand_count(s, M_WATER));
    sand_clear(s); block(s, 0, 150, 159, 159, M_SOIL); for (int x = 10; x < 160; x += 20) block(s, x, 100, x, 100, M_SEED); go(s, 480); int top = 160; for (int i = 0; i < 160 * 160; i++) if (sand_type_at(s, i % 160, i / 160) == M_PLANT) { top = i / 160; break; } CHECK(top < 138 && sand_count(s, M_PLANT) > 200, "seeds on soil: %d plant, up to row %d", sand_count(s, M_PLANT), top); go(s, 1500); CHECK(!sand_awake_chunks(s), "a grown garden keeps %d chunks awake", sand_awake_chunks(s));
    // bamboo, cement, wax, rubber, rocket, fumes
    sand_clear(s); block(s, 20, 158, 60, 159, M_BAMBOO); go(s, 1500); CHECK(sand_count(s, M_BAMBOO) > 600 && sand_count(s, M_BAMBOO) < 2200, "%d bamboo", sand_count(s, M_BAMBOO));
    sand_clear(s); block(s, 60, 150, 90, 159, M_CEMENT); go(s, 300); CHECK(!sand_count(s, M_STONE), "dry cement set"); block(s, 60, 130, 90, 136, M_WATER); go(s, 1500); CHECK(sand_count(s, M_STONE) > 200, "cement and water made %d stone", sand_count(s, M_STONE));
    sand_clear(s); block(s, 70, 120, 80, 159, M_WAX); go(s, 600); CHECK(sand_count(s, M_WAX) == 440, "wax melts by itself"); int melted = 0; for (int k = 0; k < 1200; k++) { if (k < 90) sand_paint(s, 83, 130, 83, 130, 3, M_FIRE); sand_step(s); if (sand_count(s, M_MOLTEN_WAX) > melted) melted = sand_count(s, M_MOLTEN_WAX); } CHECK(melted > 15, "a flame melted %d wax", melted);
    sand_clear(s); block(s, 80, 20, 80, 20, M_BOUNCY); int low = 0, back = 159; for (int k = 0; k < 400; k++) { sand_step(s); int y = 0; for (int i = 0; i < 160 * 160; i++) if (sand_type_at(s, i % 160, i / 160) == M_BOUNCY) y = i / 160; if (y > low) low = y; if (low == 159 && y < back) back = y; } CHECK(low == 159 && back < 100 && sand_count(s, M_BOUNCY) == 1, "rubber fell to %d and came back to %d", low, back);
    sand_clear(s); block(s, 80, 159, 80, 159, M_FIREWORK); go(s, 100); CHECK(sand_count(s, M_FIREWORK) == 1, "a rocket went off cold"); s->temp[at(s, 80, 159)] = 500; heatUp(s, at(s, 80, 159)); wake(s, at(s, 80, 159)); sand_take_events(s); int most = 0; for (int k = 0; k < 200; k++) { sand_step(s); if (s->ndebris > most) most = s->ndebris; } CHECK(!sand_count(s, M_FIREWORK) && most > 30 && sand_take_events(s).boom > 5, "a rocket with %d sparks", most);
    sand_clear(s); block(s, 60, 150, 90, 159, M_STONE); block(s, 70, 130, 80, 149, M_VAPOR); go(s, 1500); CHECK(sand_count(s, M_STONE) < 300 && sand_count(s, M_VAPOR) < 40, "fumes: %d stone, %d fumes", sand_count(s, M_STONE), sand_count(s, M_VAPOR));
    // taps, and how thickly the brush pours
    sand_clear(s); CHECK(sand_paint(s, 80, 80, 80, 80, 0, T_PUMP + M_SAND) == 9 && !sand_paint(s, 20, 20, 20, 20, 0, T_PUMP + M_WOOD) && !sand_paint(s, 20, 20, 20, 20, 0, 9999), "taps"); go(s, 600); CHECK(sand_count(s, M_SAND) > 500, "a tap gave %d sand", sand_count(s, M_SAND));
    int n[3]; for (int k = 0; k < 3; k++) { sand_clear(s); sand_set_flow(s, k); n[k] = sand_paint(s, 80, 80, 80, 80, 10, M_SAND); } CHECK(n[0] < 60 && n[0] && n[1] > 60 && n[1] < 200 && n[2] > 300, "pours %d, %d, %d", n[0], n[1], n[2]); sand_free(s);
}
static void plagueTest(void) {                          // people catch the virus, pass it on, and some live
    int died = 0, lived = 0, passed = 0;
    for (int seed = 1; seed <= 8; seed++) {
        Sand *s = sand_create(200, 200, (uint32_t)seed); sand_set_peaceful(s, true); for (int k = 0; k < 20; k++) put1(s, 60 + k * 4, 197, T_FOLK); go(s, 90);
        int before = s->nfolk, ill = 0; s->folk[0].sick = 600; sand_take_events(s); news(s); *said = 0;
        for (int k = 0; k < 2400; k++) { sand_step(s); if (k % 60 == 0) sane(s, "plague"); int now = 0; for (int q = 0; q < s->nfolk; q++) now += s->folk[q].sick > 0; if (now > ill) ill = now; }
        passed += ill > 1; for (int q = 0; q < s->nfolk; q++) lived += s->folk[q].immune > 0; died += before - s->nfolk; sand_free(s);
    }
    CHECK(passed >= 5 && died > 5 && lived > 5, "plague: spread in %d of 8 towns, %d died, %d got over it", passed, died, lived);
    Sand *s = sand_create(120, 120, 1); put1(s, 60, 118, T_FOLK); go(s, 60); int x = (int)s->folk[0].x - 1; block(s, x + 1, 117, x + 2, 119, M_VIRUS); bool ill = false; for (int k = 0; k < 400 && s->nfolk; k++) { sand_step(s); ill |= s->nfolk && s->folk[0].sick; } CHECK(ill, "touching the virus is harmless"); sand_free(s);
}
static void heatTest(void) {                            // the heat and cold tools, and the things that came with them
    Sand *s = sand_create(160, 160, 3); block(s, 0, 150, 159, 159, M_STONE); block(s, 20, 120, 50, 149, M_BRICK); block(s, 80, 120, 110, 149, M_WATER); block(s, 78, 120, 79, 149, M_METAL); block(s, 111, 120, 112, 149, M_METAL);
    for (int k = 0; k < 75; k++) { sand_paint(s, 35, 135, 35, 135, 5, T_HEAT); sand_paint(s, 95, 135, 95, 135, 5, T_COOL); sand_step(s); }
    CHECK(sand_type_at(s, 35, 135) == M_LAVA, "a second of heat leaves brick at %.0f degrees", sand_temp_at(s, 35, 135)); CHECK(sand_type_at(s, 95, 135) == M_ICE, "a second of cold leaves water at %.0f degrees", sand_temp_at(s, 95, 135));
    for (int k = 0; k < 90; k++) { sand_paint(s, 35, 135, 35, 135, 6, T_COOL); sand_paint(s, 95, 135, 95, 135, 8, T_HEAT); sand_step(s); } CHECK(!sand_count(s, M_LAVA), "%d lava left after cooling", sand_count(s, M_LAVA)); CHECK(sand_type_at(s, 95, 135) != M_ICE, "ice survives the heat");
    sand_clear(s); block(s, 40, 140, 60, 159, M_COAL); go(s, 200); for (int k = 0; k < 30; k++) { sand_paint(s, 50, 156, 50, 156, 2, T_HEAT); sand_step(s); } int burns = 0; for (int i = 0; i < s->n; i++) burns += s->cells[i].type == M_COAL && s->cells[i].aux; CHECK(burns, "coal does not catch fire"); for (int k = 0; k < 200; k++) { sand_paint(s, 50, 150, 50, 150, 45, T_COOL); sand_step(s); } burns = 0; for (int i = 0; i < s->n; i++) burns += s->cells[i].type == M_COAL && s->cells[i].aux; CHECK(!burns, "%d coal still burning", burns);
    sand_clear(s); block(s, 0, 100, 159, 159, M_WOOD); block(s, 60, 90, 80, 99, M_MIDAS); go(s, 1500); CHECK(sand_count(s, M_GOLD) > 700 && sand_count(s, M_GOLD) < 3000 && sand_count(s, M_MIDAS) < 160, "midas made %d gold, %d left", sand_count(s, M_GOLD), sand_count(s, M_MIDAS));
    sand_clear(s); block(s, 0, 100, 159, 159, M_METAL); block(s, 60, 90, 80, 99, M_THERMITE); go(s, 100); CHECK(sand_count(s, M_THERMITE) == 210, "thermite burns by itself"); int molten = 0; for (int k = 0; k < 600; k++) { if (k < 120) sand_paint(s, 70, 88, 70, 88, 3, M_FIRE); sand_step(s); int n = sand_count(s, M_MOLTEN_METAL); if (n > molten) molten = n; } CHECK(molten > 100, "thermite melted %d metal", molten);
    sand_clear(s); block(s, 0, 80, 159, 159, M_SOIL); block(s, 40, 78, 44, 78, M_ANT); block(s, 100, 70, 140, 79, M_LEAF); go(s, 3000); int walls = 0; for (int i = 0; i < s->n; i++) walls += s->cells[i].type == M_BLOCK; CHECK(sand_count(s, M_ANT) >= 5 && walls > 60, "%d ants, %d cells of tunnel wall", sand_count(s, M_ANT), walls);
    sand_clear(s); block(s, 0, 80, 159, 159, M_WATER); for (int k = 0; k < 10; k++) block(s, 20 + k * 12, 100 + k * 3, 20 + k * 12, 100 + k * 3, M_FISH); go(s, 2000); CHECK(sand_count(s, M_FISH) == 10, "%d of 10 fish alive in water", sand_count(s, M_FISH)); sand_clear(s); block(s, 80, 100, 82, 100, M_FISH); go(s, 1500); CHECK(!sand_count(s, M_FISH), "fish live on land"); sand_free(s);
}
static Sand *hamlet(int seed, int secs) { Sand *s = sand_create(200, 200, (uint32_t)seed); reseed((unsigned)seed); sand_set_peaceful(s, true); for (int k = 0; k < 9; k++) put1(s, 70 + k * 7, 197, T_FOLK); for (int t = 0; t < 60 * secs; t++) { if (t % 160 == 0) { int x = 12 + roll() % 176; static const int M[] = {M_BRICK, M_GLASS, M_STONE, M_WOOD}; for (int k = 0; k < 6; k++) sand_paint(s, x - 6, 120, x + 6, 120, 3, M[t / 160 % 4]); } sand_step(s); } return s; }
static void eventsTest(void) {
    int torn = 0, taken = 0, slain = 0, hurt = 0;
    for (int seed = 1; seed <= 4; seed++) {
        Sand *s = hamlet(seed, 200); int have = 0, was = s->nfolk; for (int k = 0; k < s->nlots; k++) have += s->lots[k].have;
        put1(s, 30, 190, T_MONSTER); CHECK(s->nents == 1, "no monster"); int least = have; for (int k = 0; k < 60 * 80; k++) { sand_step(s); news(s); *said = 0; if (k % 60 == 0) { sane(s, "monster"); int h = 0; for (int q = 0; q < s->nlots; q++) h += s->lots[q].have; if (h < least) least = h; } if (s->nents) { CHECK(s->ents[0].x > -60 && s->ents[0].x < 260 && s->ents[0].y <= 201, "monster at %f %f", s->ents[0].x, s->ents[0].y); hurt |= s->ents[0].hp < s->ents[0].most; } }
        torn += have - least > 40; for (int k = 0; k < 60 * 60 && s->nents; k++) sand_step(s); CHECK(!s->nents, "the monster stays for ever"); (void)was; sand_free(s);
        s = hamlet(seed + 4, 90); put1(s, 100, 80, T_UFO); int before = s->nfolk; for (int k = 0; k < 60 * 45 && s->nents; k++) { sand_step(s); news(s); *said = 0; if (k % 60 == 0) sane(s, "ufo"); if (s->nents && s->ents[0].got) taken++; } CHECK(!s->nents, "the ufo stays for ever"); CHECK(before > 4, "%d people", before);
        put1(s, 100, 100, T_TORNADO); for (int k = 0; k < 60 * 17; k++) { sand_step(s); if (k % 60 == 0) sane(s, "tornado"); } CHECK(!s->nents, "a tornado blows for ever");
        put1(s, 100, 100, T_METEOR); go(s, 600); CHECK(!s->nents, "a meteor that never lands"); sane(s, "meteor"); put1(s, 100, 40, T_CLOUD); go(s, 600); CHECK(sand_count(s, M_WATER) + sand_count(s, M_SNOW) > 50, "a dry cloud"); go(s, 1000); CHECK(!s->nents, "a cloud that never leaves");
        put1(s, 100, 190, T_MONSTER); for (int k = 0; k < 14 && s->nents; k++) { put1(s, (int)s->ents[0].x, 120, T_BOMB); go(s, 200); } slain += !s->nents; sand_free(s);
    }
    CHECK(torn >= 3 && hurt && taken && slain == 4, "monster tore down houses in %d of 4 towns, hurt %d, bombs killed %d, ufo %d", torn, hurt, slain, taken);
}
static void driveTest(void) {
    Sand *s = sand_create(200, 160, 4); block(s, 0, 150, 199, 159, M_STONE); put1(s, 60, 146, T_FOLK); go(s, 200); int id = s->folk[0].id; float x = s->folk[0].x; SandDriver d;
    CHECK(!put1(s, 150, 40, T_PLAY) && !sand_driver(s, NULL), "took over nobody"); CHECK(put1(s, (int)x - 1, 146, T_PLAY) && sand_driver(s, &d) == DRIVE_PERSON && d.id == id && d.health > .9f, "nobody at the wheel");
    go(s, 200); CHECK(fabsf(s->folk[0].x - x) < 1, "walks off alone"); sand_drive(s, 1, 0, 0); go(s, 90); CHECK(s->folk[0].x > x + 30, "walked %.1f", s->folk[0].x - x); sand_drive(s, 0, 0, 0); go(s, 5); float y = s->folk[0].y, top = y; sand_drive(s, 0, -1, 0); for (int k = 0; k < 20; k++) { sand_step(s); if (s->folk[0].y < top) top = s->folk[0].y; } sand_drive(s, 0, 0, 0); go(s, 60); CHECK(y - top > 6 && y - top < 16 && fabsf(s->folk[0].y - y) < 2, "jumped %.1f", y - top);
    s->folk[0].count = 0; x = s->folk[0].x; block(s, (int)x + 1, 143, (int)x + 6, 149, M_SAND); sand_drive(s, 1, 0, 2); go(s, 40); sand_drive(s, 0, 0, 0); CHECK(sand_driver(s, &d) && d.cargo > 5 && !strcmp(d.load, "sand"), "dug %d %s", d.cargo, d.load); int had = d.cargo; sand_drive(s, 0, 1, 4); go(s, 200); sand_driver(s, &d); CHECK(!d.cargo && s->folk[0].y < 150 - had / 2, "a pillar of %d: feet at %.1f, %d left", had, s->folk[0].y, d.cargo);
    sand_drive_end(s); CHECK(!sand_driver(s, NULL), "still driving"); sand_free(s);
    s = hamlet(3, 60); put1(s, (int)s->folk[0].x - 1, (int)s->folk[0].y - 4, T_PLAY); int blows = 0; sand_take_events(s); for (int k = 0; k < 2400 && s->driven; k++) { sand_drive(s, k / 200 & 1 ? 1 : -1, 0, 1); sand_step(s); SandEvents e = sand_take_events(s); blows += e.hits + e.shots; if (k % 60 == 0) sane(s, "brawler"); } CHECK(blows > 5, "%d blows", blows);
    put1(s, 100, 140, T_PILOT); CHECK(sand_driver(s, &d) == DRIVE_UFO, "no ufo"); for (int k = 0; k < 3000; k++) { sand_drive(s, sinf((float)k * .01f), k < 200 ? .3f : 0, k < 1800 ? 1 : k < 2400 ? 2 : 4); sand_step(s); if (k % 60 == 0) sane(s, "pilot"); if (sand_driver(s, &d)) CHECK(d.x > 0 && d.y > 0 && d.x < 200 && d.y < 200, "ufo at %f %f", d.x, d.y); if (k == 1799) CHECK(d.cargo > 0, "nobody was beamed up"); } sand_drive_end(s); go(s, 600); CHECK(!s->nents, "the ufo did not leave"); sand_free(s);
}
static void reviewTest(void) {                          // bugs that were found by playing
    for (int g = 0; g < 8; g++) { Sand *s = sand_create(70, 70, (uint32_t)g + 1); sand_set_gravity(s, g); for (int i = 0; i < 70 * 70; i++) spawn(s, at(s, i % 70, i / 70), roll() % 3 ? M_WATER : M_FISH); go(s, 1200); sand_free(s); }
    int eaten[2]; for (int r = 0; r < 2; r++) { Sand *s = sand_create(200, 200, 9); block(s, 0, 0, 199, 199, M_WOOD); block(s, 100, 100, 100, 100, M_VIRUS); for (int k = 0; k < 5; k++) { go(s, 600); if (r) CHECK(reload(s, s), "load"); } eaten[r] = 40000 - sand_count(s, M_WOOD); sand_free(s); } CHECK(eaten[0] > 500 && eaten[1] < eaten[0] * 3 / 2 && eaten[1] > eaten[0] / 2, "a virus ate %d, and %d when reloaded on the way", eaten[0], eaten[1]);
    Sand *s = hamlet(4, 200); int tried = 0, thrown = 0; for (int k = 0; k < s->nlots; k++) { Lot *b = &s->lots[k]; if (!homes(b)) continue; Folk *p = NULL; for (int q = 0; q < s->nfolk; q++) if (s->folk[q].age >= GROWN && s->folk[q].clan == b->clan) p = &s->folk[q]; if (!p) continue; sand_drive_end(s); s->driven = p->id; p->mine = true; p->x = (float)doorOf(b) + .5f; p->y = (float)b->base; p->air = false; p->inside = 1; p->veil = 0; p->job = INSIDE; p->lot = (uint8_t)(k + 1); p->timer = 60; go(s, 900); p = byId(s, s->driven); tried++; thrown += !p || !p->inside; } CHECK(tried && !thrown, "%d of %d were thrown out of a house", thrown, tried); sand_free(s);
    s = sand_create(262, 300, 2); block(s, 0, 290, 261, 299, M_METAL); put1(s, 130, 279, T_PILOT); sand_drive(s, 0, 0, 2); go(s, 600); SandDriver d; CHECK(sand_driver(s, &d) && d.health > .9f, "the laser wrecked its own ufo"); sand_clear(s); block(s, 0, 290, 261, 299, M_METAL); put1(s, 130, 285, T_MONSTER); go(s, 60); float was = s->ents[0].hp; put1(s, (int)s->ents[0].x, 150, T_PILOT); for (int k = 0; k < 100; k++) { sand_drive(s, s->ents[0].x > s->ents[1].x ? .3f : -.3f, 0, 2); sand_step(s); } CHECK(s->ents[0].hp < was - 100, "a laser took %.0f off the monster", was - s->ents[0].hp); sand_free(s);
    int fought = 0; for (int seed = 1; seed <= 4; seed++) { s = hamlet(seed, 60); sand_set_peaceful(s, false); Folk *p = &s->folk[0]; put1(s, (int)p->x - 1, (int)p->y - 4, T_PLAY); for (int k = 0; k < 1500 && s->driven; k++) { sand_drive(s, k / 150 & 1 ? 1 : -1, 0, 1); sand_step(s); for (int q = 0; q < s->nfolk; q++) fought += s->folk[q].job == FIGHT && s->folk[q].foe == s->driven; } sand_free(s); } CHECK(fought > 100, "nobody fights back: %d", fought);
    s = hamlet(6, 90); for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->inside) continue; put1(s, (int)p->x - 1, (int)p->y - 4, T_PLAY); uint64_t key = sand_driver_key(s); const Folk *a = byId(s, s->driven); int name = a->name, born = a->span; CHECK(key, "no key"); CHECK(reload(s, s), "load"); CHECK(!sand_driver(s, NULL) && sand_drive_again(s, key), "lost somebody in a load"); a = byId(s, s->driven); CHECK(a && a->name == name && a->span == born, "somebody else after a load"); } sand_free(s);
}
static void livelyTest(void) {                          // rubber hops for ever and burns, the virus pours and swells
    Sand *s = sand_create(120, 120, 5); block(s, 60, 119, 60, 119, M_BOUNCY); int up = 0, high = 0;
    for (int k = 0; k < 6000; k++) { sand_step(s); if (k > 3000 && k % 5 == 0) { bool floor = false; for (int x = 0; x < 120; x++) floor |= sand_type_at(s, x, 119) == M_BOUNCY; up += !floor; } } CHECK(up > 400, "rubber was off the floor %d of 600 times", up);
    sand_clear(s); block(s, 20, 110, 99, 119, M_BOUNCY); go(s, 600); for (int y = 0; y < 106; y++) for (int x = 0; x < 120; x++) high += sand_type_at(s, x, y) == M_BOUNCY; CHECK(high > 10 && sand_count(s, M_BOUNCY) == 800, "%d of %d balls in the air over a heap", high, sand_count(s, M_BOUNCY));
    CHECK(reload(s, s) && sand_count(s, M_FIRE) == 0, "load"); go(s, 300); CHECK(sand_count(s, M_BOUNCY) == 800, "rubber caught fire in a load");
    for (int k = 0; k < 40; k++) { sand_paint(s, 60, 115, 60, 115, 5, M_FIRE); sand_step(s); } go(s, 40); int lit = 0; for (int i = 0; i < s->n; i++) lit += s->cells[i].type == M_BOUNCY && s->cells[i].aux; CHECK(lit > 20, "%d balls burn", lit); CHECK(reload(s, s), "load"); int still = 0; for (int i = 0; i < s->n; i++) still += s->cells[i].type == M_BOUNCY && s->cells[i].aux; CHECK(still > lit / 2, "a load put out %d of %d", lit - still, lit); go(s, 1800); CHECK(sand_count(s, M_BOUNCY) < 100, "%d of 800 balls survive a fire", sand_count(s, M_BOUNCY));
    for (int g = 0; g < 8; g += 2) { sand_clear(s); sand_set_gravity(s, g); block(s, 58, 58, 62, 62, M_VIRUS); go(s, 60); int mid = 0; for (int y = 58; y <= 62; y++) for (int x = 58; x <= 62; x++) mid += sand_type_at(s, x, y) == M_VIRUS; CHECK(!mid, "virus hangs in the air, gravity %d", g);
        int n = 25, was; for (int k = 0; k < 24; k++) { was = n; go(s, 600); n = sand_count(s, M_VIRUS); CHECK(n > was || n > 14000, "virus went from %d to %d, gravity %d", was, n, g); } CHECK(n > 6000, "virus only grew to %d", n); }
    // acid makes it mutate: it goes through everything, spreads the change, keeps it in a save, and still burns
    int size[2]; for (int r = 0; r < 2; r++) { sand_set_gravity(s, 0); sand_clear(s); block(s, 58, 115, 62, 119, M_VIRUS); if (r) block(s, 59, 112, 61, 114, M_ACID); go(s, 1800); size[r] = sand_count(s, M_VIRUS); if (r) CHECK(!sand_count(s, M_ACID), "acid left"); } CHECK(size[1] > size[0] * 2, "mutated virus grew to %d, plain %d", size[1], size[0]);
    int strong = 0; for (int i = 0; i < s->n; i++) strong += s->cells[i].type == M_VIRUS && s->cells[i].vel; CHECK(strong > size[1] * 9 / 10, "%d of %d mutated", strong, size[1]); CHECK(reload(s, s), "load"); int kept = 0; for (int i = 0; i < s->n; i++) kept += s->cells[i].type == M_VIRUS && s->cells[i].vel; CHECK(kept == strong, "%d of %d mutated after a load", kept, strong);
    static const uint8_t HARD[] = {M_GLASS, M_METAL, M_GOLD, M_STONE, M_CLONER, M_DRAIN, M_ICE, M_CRYO, M_WATER, M_ACID}; for (int q = 0; q < 10; q++) for (int r = 0; r < 2; r++) { sand_clear(s); block(s, 0, 80, 119, 119, HARD[q]); block(s, 56, 74, 64, 79, M_VIRUS); if (r) for (int i = 0; i < s->n; i++) if (s->cells[i].type == M_VIRUS) s->cells[i].vel = 1; go(s, 1800); int gone = 4800 - sand_count(s, HARD[q]); if (r) CHECK(gone > 60, "mutated virus ate %d of %s", gone, MAT[HARD[q]].name); else if (q < 3 || q == 4) CHECK(!gone, "plain virus ate %d of %s", gone, MAT[HARD[q]].name); }
    sand_clear(s); block(s, 20, 60, 99, 119, M_VIRUS); for (int i = 0; i < s->n; i++) if (s->cells[i].type == M_VIRUS) s->cells[i].vel = 1; for (int k = 0; k < 700; k++) { if (k < 200) sand_paint(s, 30 + k % 60, 90, 30 + k % 60, 90, 6, T_HEAT); sand_step(s); } CHECK(sand_count(s, M_VIRUS) < 480, "%d of 4800 mutated virus survive a fire", sand_count(s, M_VIRUS)); sand_free(s);
}
// A finished building made of one material, on stone, and what is left of it after some trouble at the door.
static int ruin(int floors, int raw, int tool, int secs, int *windows) {
    Sand *s = sand_create(120, 200, 3); block(s, 0, 189, 119, 199, M_STONE);
    loadLot(s, 50, 189, RUIN, floors ? AGE_CITY : AGE_TOWN, floors, 3, raw, 0, false); Lot *b = &s->lots[0]; const int x0 = b->x, top = b->top;
    for (int y = top; y <= b->base; y++) for (int x = x0; x < x0 + LOT; x++) { int i = y * s->stride + x, p = s->plan[i] & 7; if (solidPlan(p) || p == P_GLASS) lay(s, i, p == P_GLASS ? M_GLASS : raw, p); }
    inspect(s, b); int have = b->have; CHECK(have > 200, "no building");
    for (int t = 0; t < 60 * secs; t++) { if (t < 90) sand_paint(s, x0 - 2, 186, x0 - 2, 186, 2, tool); sand_step(s); }
    int left = 0, up = 0; for (int y = top; y <= 189; y++) for (int x = x0; x < x0 + LOT; x++) if (built(s, y * s->stride + x)) { left++; up += y < top + (189 - top) / 3; }
    if (windows) *windows = up;
    sand_free(s); return left * 100 / have;
}
static void ruinsTest(void) {                           // buildings behave like what they are made of
    static const uint8_t BURNS[] = {M_WOOD, M_BIRCH, M_MAHOGANY, M_COAL, M_SAWDUST, M_GUNPOWDER, M_TNT}, STANDS[] = {M_BRICK, M_STONE, M_METAL, M_SAND, M_SOIL, M_CEMENT, M_GRAVEL, M_GOLD, M_SALT, M_ASH};
    for (int f = 0; f < 6; f += 5) {
        for (int k = 0; k < 7; k++) { int up, left = ruin(f, BURNS[k], M_FIRE, 40, &up); CHECK(left < 40 && !up, "%d%% of a %s building survives a fire, %d cells high up", left, MAT[BURNS[k]].name, up); }
        for (int k = 0; k < 10; k++) { int left = ruin(f, STANDS[k], M_FIRE, 40, NULL); CHECK(left == 100, "fire left %d%% of a %s building", left, MAT[STANDS[k]].name); }
    }
    int brick = ruin(5, M_BRICK, M_ACID, 60, NULL), gold = ruin(5, M_GOLD, M_ACID, 60, NULL), sand = ruin(5, M_SAND, M_ACID, 60, NULL); CHECK(brick < 100 && gold == 100 && sand == 100, "acid left %d%% brick, %d%% gold, %d%% sand", brick, gold, sand);
    int salt = ruin(0, M_SALT, M_WATER, 60, NULL), soil = ruin(0, M_SOIL, M_WATER, 60, NULL); CHECK(salt < 98 && soil == 100, "water left %d%% salt, %d%% soil", salt, soil);
    Sand *s = sand_create(120, 200, 3); block(s, 0, 189, 119, 199, M_STONE); loadLot(s, 50, 189, RUIN, AGE_CITY, 5, 3, M_METAL, 0, false); Lot *b = &s->lots[0];
    for (int y = b->top; y <= b->base; y++) for (int x = b->x; x < b->x + LOT; x++) { int i = y * s->stride + x, p = s->plan[i] & 7; if (solidPlan(p) || p == P_GLASS) lay(s, i, p == P_GLASS ? M_GLASS : M_METAL, p); }
    inspect(s, b); block(s, b->x - 1, b->base - 12, b->x + LOT - 1, b->base - 9, M_EMPTY); go(s, 600); int hang = 0; for (int y = b->top; y < b->base - 24; y++) for (int x = b->x; x < b->x + LOT; x++) hang += built(s, y * s->stride + x); CHECK(!hang, "%d cells of a tower stay up without a middle", hang); sand_free(s);
}
static void brigadeTest(void) {                         // a house on fire: somebody comes and puts it out
    int saved = 0, came = 0, had = 0, kept = 0;
    for (int seed = 1; seed <= 6; seed++) {
        Sand *s = hamlet(seed, 200); if (!s->nlots) { sand_free(s); continue; }
        Lot *b = &s->lots[0]; for (int y = b->base - 5; y <= b->base; y++) for (int x = b->x; x < b->x + LOT; x++) if (built(s, y * s->stride + x) && s->cells[y * s->stride + x].type != M_GLASS) { put(s, y * s->stride + x, M_WOOD); ignite(s, y * s->stride + x); }
        for (int q = 0; q < s->nlots; q++) had += s->lots[q].have;
        int crew = 0; for (int k = 0; k < 2400; k++) { sand_step(s); news(s); *said = 0; if (k % 60 == 0) sane(s, "fire"); int n = 0; for (int q = 0; q < s->nfolk; q++) n += s->folk[q].job == DOUSE; if (n > crew) crew = n; }
        int lit = 0; for (int i = 0; i < s->n; i++) lit += s->cells[i].type != M_EDGE && MAT[s->cells[i].type].fuel && s->cells[i].aux; for (int q = 0; q < s->nlots; q++) kept += s->lots[q].have;
        came += crew > 0; saved += !lit; go(s, 1000); for (int q = 0; q < s->nfolk; q++) CHECK(s->folk[q].job != DOUSE || lit, "still pouring water on nothing"); sand_free(s);
    }
    CHECK(came >= 5 && saved >= 5 && kept * 10 > had * 7, "fire brigade: came %d of 6 times, put it out %d times, %d of %d cells kept", came, saved, kept, had);
}
static int standsUp(Sand *s) { int n = 0; for (int q = 0; q < s->nlots; q++) for (int y = s->lots[q].top; y <= s->lots[q].base; y++) for (int x = s->lots[q].x; x < s->lots[q].x + LOT; x++) n += built(s, y * s->stride + x); return n; }
static Sand *tower(bool glass, int style) {
    Sand *s = sand_create(120, 200, 3); block(s, 0, 189, 119, 199, M_STONE); loadLot(s, 50, 189, RUIN, AGE_CITY, 8, style, M_BRICK, 0, false); Lot *b = &s->lots[0];
    for (int y = b->top; y <= b->base; y++) for (int x = b->x; x < b->x + LOT; x++) { int i = y * s->stride + x, p = s->plan[i] & 7; if (solidPlan(p) || (glass && p == P_GLASS)) lay(s, i, p == P_GLASS ? M_GLASS : M_BRICK, p); }
    inspect(s, b); go(s, 30); return s;
}
static Sand *again(Sand *s) { size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); Sand *o = sand_create(s->w, s->h, 9); CHECK(sand_load(o, d, n), "own scene refused"); free(d); sand_free(s); return o; }
static void hangTest(void) {                            // nothing hangs in the air, and nothing falls that should stand
    for (int style = 0; style < 6; style++) for (int hit = 0; hit < 3; hit++) {       // a scratch, with and without windows
        Sand *s = tower(hit == 2, style); Lot *b = &s->lots[0]; int was = standsUp(s), y = b->base - (hit ? 30 : 4); sand_paint(s, b->x + 1, y, b->x + 1, y, 1, M_EMPTY); go(s, 600);
        int now = standsUp(s); CHECK(now * 10 > was * 9, "style %d: a scratch took %d of %d cells", style, was - now, was); sand_free(s);
    }
    for (int way = 0; way < 6; way++) {                 // cut in two: slowly, at once, saved, tilted, over a crater
        Sand *s = tower(true, 3); int x0 = s->lots[0].x - 2, base = s->lots[0].base, was = standsUp(s), y = base - 14;
        if (way == 3 || way == 4) sand_set_gravity(s, way == 3 ? 2 : 4);
        if (way == 5) block(s, x0 - 8, base, x0 + LOT + 8, 199, M_EMPTY);
        else for (int x = x0; x < x0 + LOT + 3; x++) { sand_paint(s, x, y, x, y, 0, M_EMPTY); sand_paint(s, x, y - 1, x, y - 1, 0, M_EMPTY); if (way < 2) go(s, way * 12 + 4); }
        if (way == 2) s = again(s); if (way == 3 || way == 4) { go(s, 300); sand_set_gravity(s, 0); }
        go(s, 1500); int now = standsUp(s); CHECK(now * 3 < was, "cut in two, way %d: %d of %d cells still up", way, now, was); sand_free(s);
    }
}
static void growingTest(void) {                         // saving and loading does not knock down what is being enlarged, nor does losing one brick
    int saves = 0, fell = 0, chipped = 0;
    for (int seed = 1; seed <= 6; seed++) {
        Sand *s = sand_create(196, 290, (uint32_t)seed); block(s, 0, 280, 195, 289, M_STONE); for (int k = 0; k < 6; k++) put1(s, 60 + k * 12, 276, T_FOLK);
        for (int t = 0; t < 40000; t++) {
            if (t % 200 == 0) { int x = 20 + t / 200 * 37 % 156; sand_paint(s, x - 8, 60, x + 8, 60, 3, M_BRICK); } sand_step(s); news(s); *said = 0; if (t % 1200 != 1199) continue;
            size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d);
            for (int way = 0; way < 2; way++) {
                Sand *o = sand_create(196, 290, 9); sand_load(o, d, n); int had[MAX_LOTS], lots = o->nlots; for (int q = 0; q < lots; q++) had[q] = o->lots[q].have;
                if (way) for (int q = 0; q < lots; q++) { const Lot *b = &o->lots[q]; if (b->done) continue; for (int i = b->top * o->stride + b->x, k = 0; i < (b->base + 1) * o->stride; i++) if (i % o->stride >= b->x && i % o->stride < b->x + LOT && built(o, i) && !k++) put(o, i, M_EMPTY); }
                go(o, 400); for (int q = 0; q < lots && q < o->nlots; q++) { bool gone = o->lots[q].have < had[q] - 30; saves++; if (way) chipped += gone; else fell += gone; } sand_free(o);
            }
            free(d);
        }
        sand_free(s);
    }
    printf("of %d buildings %d fell after loading, %d after losing a brick\n", saves, fell, chipped);
    CHECK(saves > 200 && fell <= saves / 200 && chipped <= saves / 200, "of %d buildings %d fell after loading, %d after losing a brick", saves, fell, chipped);
    Sand *s = sand_create(196, 247, 1); put1(s, 90, 31, T_UFO); put1(s, 90, 32, T_CLOUD); go(s, 5); size_t n = sand_save_size(s); uint8_t *d = malloc(n); sand_save(s, d); Sand *o = sand_create(112, 141, 1); CHECK(sand_load(o, d, n) && o->nents == 2 && o->ents[0].y >= -10 && o->ents[1].y >= 10, "events lost in a smaller world"); free(d); sand_free(s); sand_free(o);
}
static void lastingTest(void) {                         // the virus waits out the heat, events survive a save, people mind the lava
    for (int seed = 1; seed <= 6; seed++) {
        Sand *s = sand_create(160, 160, (uint32_t)seed); block(s, 0, 150, 159, 159, M_METAL); block(s, 78, 147, 82, 149, M_VIRUS); if (seed > 3) for (int i = 0; i < s->n; i++) if (s->cells[i].type == M_VIRUS) s->cells[i].vel = 1;
        go(s, 120); for (int k = 0; k < 2; k++) { sand_paint(s, 80, 146, 80, 146, 12, T_HEAT); sand_step(s); } int was = sand_count(s, M_VIRUS); go(s, 3600); CHECK(was < 10 || sand_count(s, M_VIRUS) > was * 3 / 2, "warmed virus: %d, then %d", was, sand_count(s, M_VIRUS)); sand_free(s);
    }
    static const int KINDS[] = {T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_METEOR, T_CLOUD, T_TORNADO, T_UFO, T_MONSTER};
    for (int k = 0; k < 9; k++) for (int folk = 0; folk < 2; folk++) {
        Sand *s = sand_create(200, 200, 5); block(s, 0, 190, 199, 199, M_STONE); if (folk) for (int q = 0; q < 4; q++) put1(s, 20 + q * 9, 186, T_FOLK); put1(s, 100, 60, KINDS[k]); go(s, 20); CHECK(s->nents == 1, "no event %d", k); Ent a = s->ents[0];
        s = again(s); CHECK(s->nents == 1 && s->nfolk == (folk ? 4 : 0) + 0 * k, "event %d: %d, %d people after loading", k, s->nents, s->nfolk);
        if (s->nents) { Ent b = s->ents[0]; CHECK(b.kind == a.kind && b.life == a.life && b.act == a.act && fabsf(b.x - a.x) < .01f && fabsf(b.y - a.y) < .01f && fabsf(b.vx - a.vx) < .01f && fabsf(b.vy - a.vy) < .01f && fabsf(b.hp - a.hp) < .01f, "event %d changed", k); }
        size_t n = sand_save_size(s); uint8_t *d = malloc(n), *e = malloc(n); sand_save(s, d); Sand *o = sand_create(k % 2 ? 60 : 200, k % 3 ? 200 : 70, 4);
        for (size_t cut = n - ENT_BYTES - 4; cut < n; cut++) { uint8_t *c = malloc(cut); memcpy(c, d, cut); CHECK(!sand_load(o, c, cut), "a cut-off event, %zu of %zu", cut, n); free(c); }
        for (int r = 0; r < 120; r++) { memcpy(e, d, n); for (int q = 0; q < 1 + r % 6; q++) e[n - 5 - (size_t)(rnd(o) >> 8) % (ENT_BYTES + 1)] = (uint8_t)(rnd(o) >> 9); if (sand_load(o, e, n)) { go(o, 12); if (r % 8 == 0) sane(o, "damaged event"); } }
        free(d); free(e); sand_free(o); sand_free(s);
    }
    int walked = 0, met = 0;                            // what a meteor leaves behind does not go on killing people for minutes
    for (int seed = 1; seed <= 6; seed++) {
        Sand *s = hamlet(seed, 200); sand_set_peaceful(s, true); for (int k = 0; k < 60; k++) { int x = 15 + k * 37 % 170; sand_paint(s, x - 8, 60, x + 8, 60, 3, M_BRICK); go(s, 60); }
        put1(s, 100, 190, T_METEOR); go(s, 700); met += s->nfolk;
        for (int t = 0; t < 9000; t++) { sand_step(s); news(s); *said = 0; if (t % 300 == 0) { int x = 15 + t / 300 * 53 % 170; sand_paint(s, x - 8, 60, x + 8, 60, 2, M_BRICK); } for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; walked += !p->inside && p->hp < 7 && p->hp > 0 && s->cells[(int)p->y * s->stride + (int)p->x].type == M_LAVA; } }
        sand_free(s);
    }
    printf("%d ticks of dying in lava, %d people\n", walked, met); CHECK(met > 20 && walked <= 3, "people walk into the lava, %d ticks", walked);
}
static void skyTest(void) {
    Sand *s = sand_create(120, 120, 1); static uint32_t a[120 * 120], g[4000]; int dark = 0, bright = 0; CHECK(sand_daylight(s) == 0, "night by default"); sand_set_sky(s, 0); CHECK(sand_daylight(s) > .9f, "starts in the morning");
    for (int k = 0; k < 60 * 240; k++) { sand_step(s); if (k % 240) continue; sand_render(s, a, g, false); int v = 0; for (int i = 0; i < 120 * 120; i += 7) v += (int)(a[i] >> 8 & 255); v /= 120 * 120 / 7; dark += v < 25; bright += v > 110; } CHECK(dark > 12 && bright > 25, "a day of %d dark and %d bright frames of 60", dark, bright);
    sand_set_sky(s, 1); CHECK(sand_daylight(s) == 1, "always day"); sand_set_sky(s, 2); CHECK(sand_daylight(s) == 0, "always night"); sand_free(s);
    s = hamlet(2, 240); sand_set_sky(s, 0); s->clock = 0; long in[2] = {0}, all[2] = {0}; for (int k = 0; k < DAY * 2; k++) { sand_step(s); int n = bedtime(s); for (int q = 0; q < s->nfolk; q++) { in[n] += s->folk[q].inside; all[n]++; } } CHECK((double)in[1] / (double)all[1] > (double)in[0] / (double)all[0], "indoors: %.2f by night, %.2f by day", (double)in[1] / (double)all[1], (double)in[0] / (double)all[0]); sand_free(s);
}
static void wildTest(void) {                            // anything goes; nobody may leave the world or lose their clan
    static const int tools[] = {T_LIGHTNING, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK, T_FOLK, T_FOLK, T_RAGE, T_RAGE, T_PEACE, T_HEAT, T_COOL, T_METEOR, T_CLOUD, T_TORNADO, T_UFO, T_MONSTER, T_PLAY, T_PLAY, T_PLAY, T_PILOT};
    for (int seed = 1; seed <= 8; seed++) {
        reseed((unsigned)seed); int w = 60 + seed * 29, h = 90 + seed * 13; Sand *s = sand_create(w, h, (uint32_t)seed);
        for (int k = 0; k < 9000 && !fails; k++) {
            if (roll() % 12 == 0) { int t = roll() % 4 ? roll() % M_COUNT : tools[roll() % 22], x = roll() % w, y = roll() % h; if (t >= M_COUNT || roll() % 5 == 0) sand_paint(s, x, y, x + roll() % 9 - 4, y, roll() % 5, t); }
            if (roll() % 900 == 0) sand_set_gravity(s, roll() % 3 ? 0 : roll());
            if (roll() % 20 == 0) sand_drive(s, (float)(roll() % 5 - 2) / 2, (float)(roll() % 5 - 2) / 2, roll()); if (roll() % 700 == 0) sand_drive_end(s); if (roll() % 900 == 0) sand_set_sky(s, roll() % 3);
            if (k % 40 == 0) { static uint32_t px[60000], g[8000]; sand_render(s, px, g, k % 80 == 0); }
            if (roll() % 6 == 0) continue;              // the game may be paused
            sand_step(s); news(s); *said = 0; sane(s, "wild"); if (k % 1500 == 1499) CHECK(reload(s, s), "a scene did not load");
        }
        sand_free(s);
    }
}
int main(int argc, char **argv) {
    static const struct { const char *name; void (*run)(void); } T[] = {{"slots", slotsTest}, {"edge", edgeTest}, {"blame", blameTest}, {"graves", gravesTest}, {"crowd", crowdTest}, {"trade", tradeTest}, {"climb", climbTest}, {"revolt", revoltTest}, {"doors", doorsTest}, {"stuff", stuffTest}, {"plague", plagueTest}, {"heat", heatTest}, {"events", eventsTest}, {"drive", driveTest}, {"sky", skyTest}, {"review", reviewTest}, {"lively", livelyTest}, {"ruins", ruinsTest}, {"brigade", brigadeTest}, {"hang", hangTest}, {"growing", growingTest}, {"lasting", lastingTest}, {"wild", wildTest}};
    int ran = 0; for (size_t k = 0; k < sizeof T / sizeof *T; k++) if (argc < 2 || !strcmp(argv[1], T[k].name)) { T[k].run(); ran++; printf("%s: %s\n", T[k].name, fails ? "FAILED" : "ok"); }
    if (!ran) puts("unknown part");
    return fails || !ran;
}
