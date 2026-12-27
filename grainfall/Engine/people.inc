// The people: who they are, their clans, their tempers and their wars. Included by sand.c after town.inc.
//
// A clan is a slot in s->clans and owns lots and people. Everything between two clans (tension, truces) sits in small
// tables indexed by slot. Fights inside a clan are brawls and normally end with somebody seeing stars. Fights between
// clans at war are for real, and end when one side has lost about half of its adults, or when everybody has had enough.

#define BRAWL_REACH 16
#define WAR_LIMIT 6600          // ticks until both sides call it a day
#define TRUCE 14400             // ticks before two clans can fall out again

static void advance(Sand *s, Folk *p, int dir, float v);

/* ---------- names ---------- */
// The first word of a clan's name goes with its colour. There are four families of colours, one per clan alive.
static const char *const FIRST[24] = {"Ember", "Copper", "Scarlet", "Sunset", "Crimson", "Amber", "River", "Frost", "Storm", "Tide", "Harbour", "Sky", "Moss", "Lime", "Jade", "Meadow", "Thorn", "Willow", "Violet", "Rose", "Dusk", "Heather", "Thistle", "Plum"};
static const char *const SECOND[16] = {"Foxes", "Herons", "Badgers", "Otters", "Wolves", "Ravens", "Bears", "Hares", "Owls", "Lynxes", "Stags", "Boars", "Falcons", "Beavers", "Magpies", "Hounds"};
static const uint8_t CLAN_RGB[8][3] = {{238, 66, 62}, {255, 142, 40}, {74, 142, 255}, {92, 214, 246}, {58, 196, 96}, {176, 226, 60}, {168, 104, 255}, {255, 120, 196}};
static const char *const NAMES[64] = {"Mila", "Tom", "Ada", "Finn", "Nora", "Otto", "Ivy", "Hugo", "Lena", "Max", "Zoe", "Emil", "Ruth", "Kai", "Elsa", "Bram", "Tess", "Rolf", "Anya", "Gus", "Wren", "Odin", "Cleo", "Ned", "Maud", "Ravi", "Suki", "Bo", "Greta", "Ezra", "Pia", "Sven",
    "Flora", "Abel", "Juno", "Knut", "Edda", "Omar", "Lotte", "Ike", "Nell", "Hans", "Vera", "Lars", "Dora", "Theo", "Yara", "Milo", "Inge", "Felix", "Opal", "Igor", "Hazel", "Jonas", "Freya", "Basil", "Tilda", "Arlo", "Signe", "Oscar", "Birdie", "Axel", "Una", "Pete"};
static const char *const TRAIT[TRAITS] = {"Hothead", "Brave", "Coward", "Kind", "Lazy", "Hard-working", "Master builder", "Joker"};
static const uint8_t *clanRgb(const Clan *c) { return CLAN_RGB[c->first / 6 * 2 + c->first % 2]; }
static const char *clanName(const Clan *c, char *out) { snprintf(out, 24, "%s %s", FIRST[c->first % 24], SECOND[c->second % 16]); return out; }
static const char *nameOf(const Folk *p) { return NAMES[p->name & 63]; }
static int years(const Folk *p) { return p->age < GROWN ? p->age * 16 / GROWN : 16 + (p->age - GROWN) / YEAR; }
static bool elder(const Folk *p) { return p->age > GROWN + 46 * YEAR; }
static bool leads(const Sand *s, const Folk *p) { return s->clans[p->clan].leader == p->id; }

/* ---------- news ---------- */
static void tell(Sand *s, int kind, int clan, const char *fmt, ...) {
    if (s->nnews == MAX_NEWS) { memmove(s->news, s->news + 1, sizeof(SandNews) * (MAX_NEWS - 1)); s->nnews--; }
    SandNews *n = &s->news[s->nnews++]; const uint8_t *c = clanRgb(&s->clans[clan]); memset(n, 0, sizeof *n);
    n->kind = kind; n->r = c[0]; n->g = c[1]; n->b = c[2];
    va_list a; va_start(a, fmt); vsnprintf(n->text, sizeof n->text, fmt, a); va_end(a);
}
static bool quietFor(Sand *s, int kind, uint32_t ticks) {           // keeps small events from flooding the news
    if (s->lastSmall[kind] && s->tick - s->lastSmall[kind] < ticks) return false;
    s->lastSmall[kind] = s->tick; return true;
}
bool sand_take_news(Sand *s, SandNews *out) {
    if (!s->nnews) return false;
    if (out) *out = s->news[0];
    memmove(s->news, s->news + 1, sizeof(SandNews) * (size_t)--s->nnews); return true;
}

/* ---------- little things in the air ---------- */
static void puff(Sand *s, float x, float y, int kind) {
    static const uint8_t RGB[RING][3] = {{255, 84, 120}, {224, 232, 250}, {255, 70, 50}, {255, 226, 90}, {170, 230, 255}, {240, 242, 250}, {110, 170, 255}, {255, 220, 120}};
    if (s->npuffs < MAX_PUFFS) s->puffs[s->npuffs++] = (Puff){x, y, 0, -.18f, kind, kind == STAR ? 26 : 80, kind < RING ? rgb(RGB[kind][0], RGB[kind][1], RGB[kind][2]) : 0};
}
static void spark(Sand *s, float x, float y, float vx, float vy, int life, uint32_t c) { if (s->npuffs < MAX_PUFFS) s->puffs[s->npuffs++] = (Puff){x, y, vx, vy, SPARK, life, c}; }
static void ring(Sand *s, float x, float y, uint32_t c) { if (s->npuffs < MAX_PUFFS) s->puffs[s->npuffs++] = (Puff){x, y, 0, 0, RING, 45, c}; }
static void firework(Sand *s, float x, float y, uint32_t c) {
    if (s->npuffs > MAX_PUFFS / 2) return;
    for (int k = 0; k < 16; k++) { float a = (float)k * .3927f, v = k & 1 ? .75f : .4f; spark(s, x, y, cosf(a) * v, sinf(a) * v - .2f, 44 + (int)(rnd(s) >> 9 & 15), k % 3 ? c : rgb(255, 244, 200)); }
}

/* ---------- clans ---------- */
static Folk *byId(Sand *s, int id) { if (id) for (int k = 0; k < s->nfolk; k++) if (s->folk[k].id == id) return &s->folk[k]; return NULL; }
static Folk *someone(Sand *s, int clan) {           // to put a name to the news
    Folk *best = NULL; int n = 0;
    for (int k = 0; k < s->nfolk; k++) { Folk *p = &s->folk[k]; if (p->clan == clan && p->age >= GROWN && rnd(s) % (uint32_t)++n == 0) best = p; }
    return best;
}
static uint32_t colorOf(const Sand *s, int clan) { const uint8_t *c = clanRgb(&s->clans[clan]); return rgb(c[0], c[1], c[2]); }
static void celebrate(Sand *s, int clan, int ticks) { Clan *c = &s->clans[clan]; if (c->party < ticks) c->party = ticks; }
static int newClan(Sand *s, int homeX) {
    for (int k = 0; k < SAND_CLANS; k++) if (!s->clans[k].used) {
        Clan *c = &s->clans[k]; uint32_t taken = 0, animals = 0;
        for (int q = 0; q < SAND_CLANS; q++) if (s->clans[q].used) { taken |= 1u << (s->clans[q].first / 6); animals |= 1u << s->clans[q].second; }
        int family = (int)(rnd(s) >> 9 & 3); while (taken >> family & 1) family = (family + 1) & 3;
        int animal = (int)(rnd(s) >> 9 & 15); while (animals >> animal & 1) animal = (animal + 1) & 15;
        *c = (Clan){.used = true, .first = (uint8_t)(family * 6 + (int)((rnd(s) >> 9) % 6)), .second = (uint8_t)animal, .enemy = -1, .homeX = homeX, .calm = 1200, .mood = TOWN_SETTLING};
        for (int q = 0; q < SAND_CLANS; q++) { s->tension[k][q] = s->tension[q][k] = q != k && s->clans[q].used && !s->peaceful ? 55 : 0; s->truce[k][q] = s->truce[q][k] = 0; s->cause[k][q] = s->cause[q][k] = 0; }
        return k;
    }
    return -1;
}
static void countClans(Sand *s) {
    s->outside = 0; for (int k = 0; k < s->nfolk; k++) s->outside += !s->folk[k].inside;
    for (int k = 0; k < SAND_CLANS; k++) { Clan *c = &s->clans[k]; c->pop = c->adults = c->homes = c->lots = 0; }
    for (int k = 0; k < s->nfolk; k++) { Clan *c = &s->clans[s->folk[k].clan]; c->pop++; c->adults += s->folk[k].age >= GROWN; }
    for (int k = 0; k < s->nlots; k++) if (s->lots[k].clan < RUIN) { Clan *c = &s->clans[s->lots[k].clan]; c->lots++; c->homes += homes(&s->lots[k]); }
}
static bool fighter(const Folk *p) { return p->age >= GROWN && !elder(p) && p->trait != COWARD; }
static void setTension(Sand *s, int a, int b, float v) { s->tension[a][b] = s->tension[b][a] = v < 0 ? 0 : v > 100 ? 100 : v; }
enum { BORDER, THEFT, MURDER, HUNGER, INSULT, GRUDGE, POWER, CAUSES };
static void offend(Sand *s, int a, int b, float by, int cause) {        // a has a bone to pick with b
    if (a == b || a >= RUIN || b >= RUIN || s->peaceful || !s->clans[a].used || !s->clans[b].used) return;
    if (s->truce[a][b]) by *= .15f;
    if (s->cause[a][b] != POWER && (by >= 3 || !s->cause[a][b] || chance(s, 5))) s->cause[a][b] = s->cause[b][a] = (uint8_t)cause;
    setTension(s, a, b, s->tension[a][b] + by);
}

static Folk *addFolk(Sand *s, int x, int y, int clan, int age) {
    if (s->nfolk >= MAX_FOLK) return NULL;
    while (y > 1 && firm(s, x, y)) y--;
    if (firm(s, x, y)) return NULL;
    Folk *p = &s->folk[s->nfolk++]; uint32_t name = rnd(s) >> 9;
    for (int tries = 0; tries < 6; tries++) { bool used = false; for (int k = 0; k < s->nfolk - 1; k++) if (s->folk[k].name == (name & 63) && s->folk[k].clan == clan) { used = true; break; } if (!used) break; name = rnd(s) >> 9; }
    *p = (Folk){.x = (float)x + .5f, .y = (float)y + .5f, .hp = 100, .anger = 5, .age = age, .span = GROWN + YEAR * (54 + (int)(rnd(s) >> 9) % 26), .id = ++s->nextId, .clan = (uint8_t)clan,
        .name = (uint8_t)(name & 63), .trait = (uint8_t)((rnd(s) >> 9) % TRAITS), .look = (uint8_t)(rnd(s) >> 9), .face = rnd(s) & 512 ? 1 : -1, .timer = 40};
    s->clans[clan].pop++; if (age >= GROWN) s->clans[clan].adults++;
    return p;
}
static void vanish(Sand *s, int k);
static int freeClan(Sand *s, int homeX) {           // the dead only leave their slot when time runs, and the player may be building while it stands still
    int c = newClan(s, homeX); if (c >= 0) return c;
    for (int k = 0; k < SAND_CLANS; k++) if (s->clans[k].used && !s->clans[k].pop) vanish(s, k);
    return newClan(s, homeX);
}
// Somebody the player put here joins the clan whose land or people are near, or starts a new one.
static bool dropFolk(Sand *s, int x, int y) {
    int reach = s->w / 3 < 60 ? s->w / 3 : 60, clan = -1, near = 9999, fresh = 0;
    for (int k = 0; k < s->nfolk; k++) { int d = abs((int)s->folk[k].x - x); if (d < near) { near = d; clan = s->folk[k].clan; } }
    for (int k = 0; k < s->nlots; k++) { int d = abs(s->lots[k].x + LOT / 2 - x) - LOT / 2; if (s->lots[k].clan < RUIN && d < near) { near = d; clan = s->lots[k].clan; } }
    if (s->nfolk >= MAX_FOLK) return false;
    if (clan < 0 || near > reach) { int c = freeClan(s, x); if (c >= 0) { clan = c; fresh = 1; } }
    if (clan < 0) return false;
    Folk *p = addFolk(s, x, y, clan, GROWN + (int)(rnd(s) >> 9) % (YEAR * 20));
    if (!p) { if (fresh) s->clans[clan].used = false; return false; }
    if (fresh) { char n[24]; s->clans[clan].leader = p->id; tell(s, NEWS_TOWN, clan, "%s pitches camp and founds the %s", nameOf(p), clanName(&s->clans[clan], n)); }
    return true;
}

static void grudge(Sand *s, const Folk *dead) {                         // those who knew the dead
    for (int k = 0; k < s->nfolk; k++) {
        Folk *q = &s->folk[k]; if (q == dead || q->clan != dead->clan || q->age < GROWN) continue;
        bool close = q->id == dead->mate; float dx = fabsf(q->x - dead->x);
        if (close || dx < 40) q->sad = (uint16_t)(close ? 2400 : 400);
        if (dead->by) q->anger = fminf(100, q->anger + (close ? 80 : dx < 40 ? 14 : 4));
        if (close) q->mate = 0;
    }
}
static void die(Sand *s, Folk *p, bool ghost) {
    char n[24], m[24]; Clan *c = &s->clans[p->clan]; Folk *by = byId(s, p->by); bool old = p->age >= p->span; if (old) p->by = 0, by = NULL;
    if (ghost) puff(s, p->x, p->y - 4, GHOST);
    int i = (int)p->y * s->stride + (int)p->x;          // drop what they carried
    for (int k = 0; p->count && k < 200; k++, i -= s->stride) { if (i < s->stride || s->cells[i].type == M_EDGE) break; if (s->cells[i].type == M_EMPTY) { put(s, i, p->load); s->temp[i] = resting(p->load); p->count--; } }
    if (ghost && s->ngraves < MAX_GRAVES && (int)p->y > 6) s->graves[s->ngraves++] = (Grave){(int16_t)p->x, (int16_t)p->y, 5400, p->clan};
    grudge(s, p); s->ev.died++; c->pop--; if (p->age >= GROWN) c->adults--;
    if (by && by != p) {
        by->kills++; Clan *k = &s->clans[by->clan]; if (by->clan != p->clan) { k->kills++; offend(s, p->clan, by->clan, 30, MURDER); }
        if (leads(s, p) && by->clan != p->clan) tell(s, NEWS_FIGHT, by->clan, "%s, leader of the %s, falls to %s of the %s", nameOf(p), clanName(c, n), nameOf(by), clanName(k, m));
        else if (by->clan == p->clan ? quietFor(s, NEWS_FIGHT, 1800) : by->kills >= 3 && quietFor(s, NEWS_WAR, 5400)) {
            if (by->clan == p->clan) tell(s, NEWS_FIGHT, p->clan, "%s of the %s dies in a fight with %s", nameOf(p), clanName(c, n), nameOf(by));
            else tell(s, NEWS_FIGHT, by->clan, "%s of the %s is the terror of the battlefield", nameOf(by), clanName(k, m));
        }
    } else if (old && (leads(s, p) || quietFor(s, NEWS_TOWN, 5400))) tell(s, NEWS_TOWN, p->clan, "%s %s of the %s dies peacefully at %d", leads(s, p) ? "Chief" : "Old", nameOf(p), clanName(c, n), years(p));
    if (leads(s, p)) c->leader = 0;
}
static void blastFolk(Sand *s, Boom b) {
    for (int k = 0; k < s->nfolk; k++) {
        Folk *p = &s->folk[k]; float dx = p->x - (float)b.x, dy = p->y - 3 - (float)b.y, d = sqrtf(dx * dx + dy * dy) + .1f, f = 1 - d / (b.r * 1.15f);
        if (f <= 0) continue;
        p->hp -= f * 230; p->by = 0; p->inside = p->veil = 0; p->job = FLEE; p->timer = 120; p->air = true;
        p->vx = dx / d * f * (3 + b.r * .05f); p->vy = dy / d * f * (3 + b.r * .05f) - 1.2f;
    }
}
static void eraseFolk(Sand *s, int x, int y, int r) {
    for (int k = 0; k < s->ngraves; ) { Grave *g = &s->graves[k]; if (abs(g->x - x) <= r && abs(g->y - y) <= r) *g = s->graves[--s->ngraves]; else k++; }
    for (int k = 0; k < s->nfolk; ) { Folk *p = &s->folk[k]; int dx = (int)p->x - x, dy = (int)p->y - 2 - y; if (!p->inside && abs(dx) <= r + 1 && abs(dy) <= r + 3) { s->clans[p->clan].pop--; s->folk[k] = s->folk[--s->nfolk]; } else k++; }
}

/* ---------- blows and bullets ---------- */
typedef struct { const char *name; float dmg; int reach, reload; float speed, gun; int range, slow; } Weapon;    // by hand, then from a distance: speed 0 = cannot
static const Weapon WEAPON[AGE_COUNT] = {
    {"club", 11, 3, 28, 0, 0, 0, 0}, {"spear", 12, 5, 30, 2.4f, 13, 46, 130}, {"sword", 15, 4, 28, 2.7f, 14, 50, 130},
    {"musket", 11, 4, 32, 7, 26, 56, 210}, {"rifle", 11, 4, 32, 9, 15, 64, 120}, {"laser rifle", 12, 4, 30, 13, 15, 72, 110}};
static bool shoots(const Sand *s, const Folk *p) { int a = s->clans[p->clan].age; return WEAPON[a].speed > 0 && (a >= AGE_CITY || p->look >> 5 & 1); }        // before gunpowder only half of them carry a bow

static void letGo(Folk *p, int job, int timer) { p->job = (uint8_t)job; p->timer = (int16_t)timer; p->foe = 0; p->tx = (int16_t)p->x; p->ladder = p->climb = false; }
// The player is hitting people: whoever sees it joins in or runs.
static void provoke(Sand *s, Folk *p, Folk *f) {
    for (int k = 0; k < s->nfolk; k++) {
        Folk *q = &s->folk[k]; if (q == p || q->clan != f->clan || q->inside || q->rest || q->warrior || q->veil || q->job == FIGHT) continue;
        if ((fabsf(q->x - p->x) > 30 || fabsf(q->y - p->y) > 30) && (fabsf(q->x - f->x) > 30 || fabsf(q->y - f->y) > 30)) continue;
        if (!s->peaceful && fabsf(q->x - p->x) < 55 && q->age >= GROWN && q->hp > 30 && (q->trait == BRAVE || q->trait == HOTHEAD || (q == f && q->trait != COWARD))) { letGo(q, FIGHT, 700); q->foe = p->id; q->anger = 90; }
        else { letGo(q, FLEE, 160); q->face = q->x > p->x ? 1 : -1; }
    }
}
static void strike(Sand *s, Folk *p, Folk *f, float dmg, float push) {
    if (p->mine) provoke(s, p, f);
    int dir = f->x >= p->x ? 1 : -1; p->face = (int8_t)dir; p->swing = 10;
    if (leads(s, f)) dmg *= .6f;
    if (f->trait == BRAVE) dmg *= .85f;
    f->hp -= dmg; f->by = p->id; f->hurt = 12; s->ev.hits++;
    if (push > 0) { f->air = true; f->vx = (float)dir * push; f->vy = -.55f - push * .25f; f->ladder = f->climb = false; }
    if (chance(s, 340)) puff(s, f->x, f->y - 6, STAR);
}
static bool clearShot(const Sand *s, float x0, float y0, float x1, float y1) {
    for (int k = 1; k < 16; k++) { float f = (float)k / 16; int y = (int)(y0 + (y1 - y0) * f); if (y > 0 && firm(s, (int)(x0 + (x1 - x0) * f), y)) return false; }       // y: somebody right under the ceiling aims from above it
    return true;
}
static void shoot(Sand *s, Folk *p, const Folk *f) {
    int age = s->clans[p->clan].age; const Weapon *w = &WEAPON[age]; if (s->nshots >= MAX_SHOTS) return;
    float dx = f->x - p->x, dy = f->y - 3 - (p->y - 3), d = sqrtf(dx * dx + dy * dy) + .1f, t = d / w->speed, vx = dx / t, vy = dy / t, miss = (frnd(s) - .5f) * (age < AGE_CITY ? .34f : .9f) * (p->trait == BRAVE ? .6f : 1);
    if (age < AGE_CITY) vy -= .5f * .05f * t;
    p->face = dx > 0 ? 1 : -1; p->swing = 8; p->reload = (uint8_t)(w->slow + (int)(rnd(s) >> 9 & 15)); s->ev.shots++;
    s->shots[s->nshots++] = (Shot){p->x + (float)p->face * 2, p->y - 3, vx, vy + miss, w->gun, (int)((float)w->range * 1.4f / w->speed) + 2, p->id, (uint8_t)age, p->clan};
}
static bool hitEvent(Sand *s, float x, float y, float dmg, int clan);
static void stepShots(Sand *s) {
    for (int k = 0; k < s->nshots; ) {
        Shot *q = &s->shots[k]; int n = 1 + (int)fmaxf(fabsf(q->vx), fabsf(q->vy)); bool gone = --q->life <= 0; int enemy = s->clans[q->clan].enemy;
        if (q->kind < AGE_CITY) q->vy += .05f;
        for (int j = 0; j < n && !gone; j++) {
            q->x += q->vx / (float)n; q->y += q->vy / (float)n; int x = (int)q->x, y = (int)q->y;
            if (x < 1 || y < 1 || x > s->w || y > s->h) { gone = true; break; }
            if (firm(s, x, y)) { spark(s, q->x - q->vx / (float)n, q->y - q->vy / (float)n, 0, -.2f, 8, rgb(255, 220, 140)); gone = true; }
        }
        if (enemy < 0 && !q->wild) gone = true;
        if (q->wild && !gone && hitEvent(s, q->x, q->y, q->dmg, q->clan)) gone = true;
        float x1 = q->x, x0 = q->x - q->vx, y1 = q->y, y0 = q->y - q->vy; if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
        if (enemy >= 0 || q->wild) for (int f = 0; f < s->nfolk; f++) {           // whoever the last leg of the flight went through
            Folk *p = &s->folk[f]; if ((q->wild ? p->id == q->from : p->clan != enemy || p->age < GROWN) || p->inside || p->x < x0 - 1.5f || p->x > x1 + 1.5f) continue;
            float at = fabsf(q->vx) > .1f ? y1 - (y1 - y0) * fminf(1, fmaxf(0, fabsf(p->x - q->x) / fabsf(q->vx))) : y1;
            if (at > p->y + .6f || at < p->y - 6.5f || (p->rest && at < p->y - 2)) continue;
            Folk *by = byId(s, q->from); if (by) strike(s, by, p, q->dmg, .35f); else { p->hp -= q->dmg; p->hurt = 12; }
            if (by) by->swing = 0;
            gone = true; break;
        }
        if (gone) *q = s->shots[--s->nshots]; else k++;
    }
}

/* ---------- brawls ---------- */
static bool canBrawl(const Folk *p) { return p->age >= GROWN && !p->inside && !p->rest && !p->air && !p->warrior && p->job != FLEE && p->job != FIGHT && !(p->job == ACT && p->act == YIELD); }
static void brawl(Sand *s, Folk *p, Folk *f) {
    static const char *const WHY[8] = {"a bucket of sand", "a stolen hat", "the last sausage", "who snores louder", "a bad joke", "a borrowed ladder", "a crooked wall", "whose turn it is to dig"};
    char n[24], m[24]; Clan *c = &s->clans[p->clan];
    p->job = FIGHT; p->timer = 700; p->foe = f->id; p->inside = 0; c->calm = 1500 + (int)(rnd(s) >> 9) % 1500;
    if (f->job != FIGHT) { if ((f->trait == COWARD || f->anger < 12) && !f->rage && chance(s, 300)) { letGo(f, FLEE, 160); f->face = f->x > p->x ? 1 : -1; } else { f->job = FIGHT; f->timer = 700; f->foe = p->id; } }
    puff(s, p->x, p->y - 9, ANGER);
    if (f->clan != p->clan) { offend(s, f->clan, p->clan, 12, INSULT); if (quietFor(s, NEWS_FIGHT, 2400)) tell(s, NEWS_FIGHT, p->clan, "%s of the %s takes a swing at %s of the %s", nameOf(p), clanName(c, n), nameOf(f), clanName(&s->clans[f->clan], m)); }
    else if (quietFor(s, NEWS_FIGHT, 3600)) tell(s, NEWS_FIGHT, p->clan, "%s and %s of the %s come to blows over %s", nameOf(p), nameOf(f), clanName(c, n), WHY[rnd(s) >> 9 & 7]);
}
static void stepBrawl(Sand *s, Folk *p, int x, int y) {
    Folk *f = byId(s, p->foe);
    if (!f || f->inside || f->rest || --p->timer <= 0 || s->peaceful || abs((int)f->x - x) > 60) { p->anger *= .4f; letGo(p, IDLE, 40); return; }
    int dx = (int)f->x - x, dy = (int)f->y - y;
    if (abs(dx) > 3 || abs(dy) > 5) { advance(s, p, dx > 0 ? 1 : -1, .6f); return; }
    p->face = dx > 0 ? 1 : dx < 0 ? -1 : p->face;
    if (abs(dx) < 2) { int a = p->x > f->x || (p->x == f->x && p->id > f->id) ? 1 : -1; if (!firm(s, x + a, y) && x + a >= 1 && x + a <= s->w) p->x += (float)a * .3f; }     // room to swing
    if (p->reload || f->air) return;
    p->reload = (uint8_t)(18 + (rnd(s) >> 9 & 15)); p->swing = 10;
    if (!chance(s, 720)) return;
    strike(s, p, f, 9 + frnd(s) * 8, .5f + frnd(s) * .5f);
    if (f->hp > 30) return;
    if (chance(s, p->rage ? 260 : p->clan != f->clan ? 300 : 120)) { f->hp = 0; puff(s, f->x, f->y - 8, SKULL); }
    else { f->rest = 240; f->hp = 30; f->anger = 10; f->rage = 0; letGo(f, IDLE, 60); }
    p->anger = p->rage ? 80 : 8; letGo(p, p->rage ? IDLE : ACT, p->rage ? 10 : 120); p->act = DANCE; p->stroll = 0;
}

/* ---------- wars ---------- */
static void muster(Sand *s, int k) {
    Clan *c = &s->clans[k]; int have = 0, able = 0, theirs = 0, most;
    for (int q = 0; q < s->nfolk; q++) if (s->folk[q].clan == k) { have += s->folk[q].warrior; able += fighter(&s->folk[q]); } else if (s->folk[q].clan == c->enemy) theirs += fighter(&s->folk[q]);
    most = able * (c->attacker ? 7 : 8) / 10; if (most > theirs + 3) most = theirs + 3; if (most > 10) most = 10; if (most < 3) most = able < 3 ? able : 3;
    for (int pass = 0; pass < 2 && have < most; pass++) for (int q = 0; q < s->nfolk && have < most; q++) {
        Folk *p = &s->folk[q]; if (p->clan != k || p->warrior || p->mine || !fighter(p) || p->rest || p->hp < 70 || (!pass && p->trait != BRAVE && p->trait != HOTHEAD && !leads(s, p))) continue;
        p->warrior = true; comeOut(s, p); letGo(p, MARCH, 0); p->act = 0; p->tx = 0; have++;
    }
}
static void startWar(Sand *s, int a, int b) {
    static const char *const WHY[CAUSES] = {"a border row", "stolen bricks", "a killing", "the last of the material", "an insult", "an old grudge", "who is in charge"};
    char n[24], m[24]; Clan *c = &s->clans[a], *d = &s->clans[b];
    tell(s, NEWS_WAR, a, "The %s declare war on the %s over %s", clanName(c, n), clanName(d, m), WHY[s->cause[a][b] % CAUSES]);
    for (int k = 0; k < 2; k++) { Clan *e = k ? d : c; e->enemy = (int8_t)(k ? a : b); e->attacker = !k; e->warTime = e->razed = e->lull = e->party = 0; e->start = e->adults; muster(s, k ? b : a); }
}
static void standDown(Sand *s, int k) {
    Clan *c = &s->clans[k]; c->enemy = -1; c->attacker = false; c->warTime = 0; c->calm = 1800; for (int q = 0; q < SAND_CLANS; q++) if (q != k) setTension(s, k, q, s->tension[k][q] * .4f);          // no stomach for another one
    if (c->split > -200) c->split = -200;
    for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->clan == k) { if (p->warrior) letGo(p, IDLE, 30); p->warrior = false; p->anger *= .3f; } }
    for (int q = s->nshots; q-- > 0; ) if (s->shots[q].clan == k) s->shots[q] = s->shots[--s->nshots];
}
static void truce(Sand *s, int a, int b, const char *fmt) {             // fmt takes both names
    char n[24], m[24]; standDown(s, a); standDown(s, b); setTension(s, a, b, 0); s->truce[a][b] = s->truce[b][a] = TRUCE; s->cause[a][b] = s->cause[b][a] = BORDER;
    if (fmt) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
        tell(s, NEWS_PEACE, a, fmt, clanName(&s->clans[a], n), clanName(&s->clans[b], m));
#pragma GCC diagnostic pop
    }
}
static void surrender(Sand *s, int loser, int winner) {                 // the losers join the winners, houses and all
    char n[24], m[24]; Clan *l = &s->clans[loser], *w = &s->clans[winner];
    truce(s, loser, winner, NULL);
    if (l->pop >= 12 && l->lots > 2 && chance(s, 460)) {       // beaten, not broken: they hand over a building and go home
        int best = -1, near = 9999; for (int k = 0; k < s->nlots; k++) if (s->lots[k].clan == loser && abs(s->lots[k].x - w->homeX) < near) { near = abs(s->lots[k].x - w->homeX); best = k; }
        if (best >= 0) s->lots[best].clan = (uint8_t)winner;
        tell(s, NEWS_PEACE, winner, "The %s give up a building to the %s and sue for peace", clanName(l, n), clanName(w, m));
        countClans(s); digLines(s); celebrate(s, winner, 300); return;
    }
    if (l->pop > 0) tell(s, NEWS_PEACE, winner, "The %s surrender and join the %s", clanName(l, n), clanName(w, m));
    else tell(s, NEWS_PEACE, winner, "The %s are no more. The %s take their land", clanName(l, n), clanName(w, m));
    for (int k = 0; k < s->nfolk; k++) { Folk *p = &s->folk[k]; if (p->clan == loser) { p->clan = (uint8_t)winner; p->anger = 0; if (!p->inside && p->age >= GROWN) { letGo(p, ACT, 260); p->act = YIELD; } } }
    for (int k = 0; k < s->nlots; k++) if (s->lots[k].clan == loser) s->lots[k].clan = (uint8_t)winner;
    if (l->age > w->age) { w->age = l->age; w->time = l->time; }
    *l = (Clan){.enemy = -1}; w->split = -200; countClans(s); digLines(s); celebrate(s, winner, 420);
}
static void vanish(Sand *s, int k) {                 // nobody left
    Clan *c = &s->clans[k]; char n[24];
    if (c->enemy >= 0 && s->clans[c->enemy].pop) { surrender(s, k, c->enemy); return; }
    if (c->enemy >= 0) truce(s, k, c->enemy, NULL);
    tell(s, NEWS_TOWN, k, "The %s are no more", clanName(c, n));
    for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == k) s->lots[q].clan = RUIN;
    *c = (Clan){.enemy = -1}; digLines(s);
}
static void sabotage(Sand *s, Folk *p, Lot *b) {
    Clan *victim = &s->clans[b->clan]; int age = s->clans[p->clan].age, x = b->x + (int)(rnd(s) >> 9) % LOT, y = b->base - (int)(rnd(s) >> 9) % (age >= AGE_CITY ? 34 : 13); if (y < 2) return;
    int i = y * s->stride + x; p->swing = 10; p->face = x > (int)p->x ? 1 : -1;
    if (abs(x - (int)p->x) > (age >= AGE_CITY ? 20 : 11) || !built(s, i)) return;
    int t = stuffOf(&s->cells[i]);
    if (s->cells[i].type != M_BLOCK && (MAT[t].fuel || chance(s, 420))) {      // a torch: real fire, which burns what burns (masonry of coal would take the whole town along)
        if (MAT[t].fuel) victim->razed -= 150; ignite(s, i);             // it spreads, so a few of them are plenty
        for (int k = 0; k < 8; k++) if (s->cells[i + s->d[k]].type == M_EMPTY) spawn(s, i + s->d[k], M_FIRE);
        for (int k = 0; k < 5; k++) spark(s, p->x, p->y - 5, ((float)x - p->x) / 14, ((float)y - p->y + 5) / 14, 14 - k, rgb(255, 170 - k * 20, 50));
        return;
    }
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        int j = i + dy * s->stride + dx; if (!built(s, j) || victim->razed <= 0) continue;
        t = s->cells[j].type; victim->razed--;
        if (t == M_BRICK || t == M_STONE) t = M_GRAVEL; else if (t == M_BLOCK) t = blockOf(s->cells[j].aux);
        s->cells[j].type = (uint8_t)t; s->cells[j].aux = 0; fling(s, j, (float)dx * .4f + frnd(s) * .6f - .3f, -.8f - frnd(s) * .6f);
    }
}
static int warTarget(Sand *s, const Folk *p, Clan *c) {                 // where to go when there is nobody to fight
    int best = 0, near = 9999, x = (int)p->x; bool guard = !c->attacker && c->warTime < 2400;
    for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; if (b->clan != (guard ? p->clan : c->enemy)) continue; int d = abs(b->x + LOT / 2 - (guard ? s->clans[c->enemy].homeX : x)); if (d < near) { near = d; best = b->x + LOT / 2; } }
    if (!best) for (int k = 0; k < s->nfolk; k++) if (s->folk[k].clan == c->enemy) { int d = abs((int)s->folk[k].x - x); if (d < near) { near = d; best = (int)s->folk[k].x; } }
    if (!best) best = x;
    best += (int)(rnd(s) >> 9) % 25 - 12; return best < 2 ? 2 : best > s->w - 1 ? s->w - 1 : best;
}
static void stepWarrior(Sand *s, Folk *p, int x, int y, float v) {
    Clan *c = &s->clans[p->clan]; const Weapon *w = &WEAPON[c->age];
    if (c->enemy < 0) { p->warrior = false; letGo(p, IDLE, 20); return; }
    bool bow = shoots(s, p); int range = bow ? w->range : 34;
    Folk *f = p->foe ? byId(s, p->foe) : NULL;
    if (f && (f->inside || f->clan != c->enemy || abs((int)f->x - x) > range + 12)) f = NULL;
    if ((s->tick + (uint32_t)p->id) % 14 == 0 || (p->foe && !f)) {      // the nearest enemy, preferably on their feet and armed
        int near = 9999; f = NULL;
        for (int k = 0; k < s->nfolk; k++) {
            Folk *q = &s->folk[k]; if (q->clan != c->enemy || q->inside || q->age < GROWN) continue;
            int d = abs((int)q->x - x) + abs((int)q->y - y) * 2; if (d > range) continue;
            d += (q->rest ? 30 : 0) + (q->warrior ? 0 : 20); if (d < near) { near = d; f = q; }
        }
    }
    p->foe = f ? f->id : 0;
    int way = f ? (f->x > p->x ? 1 : -1) : p->tx > x ? 1 : -1; bool wait = false;      // fight in a line, not in a heap
    for (int k = 0; k < s->nfolk && !p->ladder; k++) {
        const Folk *q = &s->folk[k]; float gap = q->x - p->x; if (!q->warrior || q == p || q->inside || q->rest || q->clan != p->clan || fabsf(gap) > 8.5f || fabsf(q->y - p->y) > 5) continue;
        if (gap * (float)way > 0 || (gap == 0 && q->id < p->id)) wait = true;
        if (fabsf(gap) < 7 && (s->tick + (uint32_t)p->id) % 3 == 0) { float to = p->x + (gap < 0 || (gap == 0 && q->id < p->id) ? .6f : -.6f); if (to >= 1 && to < (float)(s->w + 1) && !firm(s, (int)to, y)) p->x = to; }
    }
    if (wait && chance(s, 30)) wait = false;
    if (p->hp < 26 && p->trait != BRAVE && !p->rest && f && chance(s, 40)) { p->job = FLEE; p->timer = 150; p->face = f->x > p->x ? -1 : 1; return; }
    if (f) {
        int dx = (int)f->x - x, dy = (int)f->y - y, dir = dx > 0 ? 1 : dx < 0 ? -1 : p->face; p->face = (int8_t)dir;
        if (abs(dx) <= w->reach && abs(dy) <= 6) {
            if (p->reload || f->air) return;
            p->reload = (uint8_t)(w->reload + (int)(rnd(s) >> 9 & 7)); p->swing = 10;
            if (chance(s, 700)) strike(s, p, f, w->dmg * (.7f + frnd(s) * .6f), f->rest ? 0 : .6f);
        } else if (bow && clearShot(s, p->x, p->y - 3, f->x, f->y - 3)) {
            if (!p->reload) shoot(s, p, f);
            else if (abs(dx) > w->range * 2 / 3 && !wait) advance(s, p, dir, v * .6f);
        } else if (abs(dx) > 1 && !wait) advance(s, p, dir, v * 1.25f);
        return;
    }
    if (p->tx < 1 || p->tx > s->w || (s->tick + (uint32_t)p->id) % 180 == 0) p->tx = (int16_t)warTarget(s, p, c);
    if (abs(p->tx - x) > 2 && !wait) advance(s, p, way, v * 1.1f);
    int k = s->lotOf[x]; if (!k || s->lots[k - 1].clan != c->enemy) return;
    if (!p->reload && s->clans[c->enemy].razed > 0 && abs((int)p->y - s->lots[k - 1].base) < 24) { p->reload = (uint8_t)(34 + (rnd(s) >> 9 & 31)); sabotage(s, p, &s->lots[k - 1]); }
}
static void endWars(Sand *s, bool quiet) { for (int a = 0; a < SAND_CLANS; a++) if (s->clans[a].used && s->clans[a].enemy > a) truce(s, a, s->clans[a].enemy, quiet ? NULL : "The %s and the %s lay down their arms"); }
void sand_set_peaceful(Sand *s, bool on) {
    s->peaceful = on; if (!on) return;
    endWars(s, false); s->nshots = 0;
    for (int k = 0; k < s->nfolk; k++) { Folk *p = &s->folk[k]; p->rage = 0; p->anger = fminf(p->anger, 20); if (p->job == FIGHT) letGo(p, IDLE, 20); }
    for (int a = 0; a < SAND_CLANS; a++) for (int b = 0; b < SAND_CLANS; b++) s->tension[a][b] = 0;
}
static int mostClans(const Sand *s) { return clamp(s->w / 85, 2, SAND_CLANS); }
static void splinter(Sand *s, int k, bool revolt);
static void moodTool(Sand *s, int x, int y, bool rage) {
    int touched[SAND_CLANS] = {0};
    ring(s, (float)x, (float)y, rage ? rgb(255, 60, 40) : rgb(130, 220, 255));
    for (int k = 0; k < s->nfolk; k++) {
        Folk *p = &s->folk[k]; float dx = p->x - (float)x, dy = p->y - 3 - (float)y; if (dx * dx + dy * dy > 31 * 31) continue;
        touched[p->clan]++;
        if (rage && !s->peaceful) { p->anger = 100; p->rage = 700; if (p->inside) { comeOut(s, p); letGo(p, IDLE, 5); } if (k % 2 == 0) puff(s, p->x, p->y - 9, ANGER); }
        else if (!rage) { p->anger = p->rage = 0; p->sad = 0; if (p->job == FIGHT) letGo(p, ACT, 150), p->act = WAVE; if (k % 2 == 0) puff(s, p->x, p->y - 9, HEART); }
    }
    for (int a = 0; a < SAND_CLANS; a++) if (touched[a]) {
        Clan *c = &s->clans[a]; if (!rage) { if (c->enemy >= 0) truce(s, a, c->enemy, "A sudden calm: the %s and the %s make peace"); c->calm = 3600; for (int b = 0; b < SAND_CLANS; b++) if (b != a) setTension(s, a, b, s->tension[a][b] * .3f); continue; }
        if (s->peaceful) continue;
        c->calm = 0; int foe = -1, near = 9999;             // they take it out on the neighbours too
        for (int b = 0; b < SAND_CLANS; b++) if (b != a && s->clans[b].used) { int d = touched[b] ? 0 : abs(s->clans[b].homeX - x); if (d < near) { near = d; foe = b; } }
        if (foe >= 0) { s->truce[a][foe] = s->truce[foe][a] = 0; offend(s, a, foe, (float)(touched[a] * 7 + (touched[foe] ? 30 : 0)), INSULT); }
        else if (touched[a] >= 6 && c->pop >= 12 && c->adults >= 9 && alive(s) < mostClans(s)) { splinter(s, a, true); break; }      // no neighbours: they turn on each other
    }
}

/* ---------- clan affairs, twice a second ---------- */
static void splinter(Sand *s, int k, bool revolt) {
    Clan *c = &s->clans[k]; char n[24], m[24]; int left = s->w, right = 0, first = -1;
    for (int q = 0; q < s->nlots; q++) { const Lot *b = &s->lots[q]; if (b->x < left) left = b->x; if (b->x + LOT > right) right = b->x + LOT; }
    int gapL = left - 1, gapR = s->w - right, side = gapL > gapR ? -1 : 1, gap = gapL > gapR ? gapL : gapR, home = side < 0 ? gap / 3 : s->w - gap / 3;
    int leave = c->adults * 9 / 20;
    int found = newClan(s, home); if (found < 0) return;
    Clan *d = &s->clans[found]; d->age = c->age > 0 ? c->age - 1 : 0; d->time = SINCE[d->age]; d->calm = 3000;
    if (gap < LOT * 2 + 12 || c->lots > 4) {            // little free land: they keep the houses at that end of town
        int take = c->lots * 2 / 5; if (take < 1) take = 1;
        while (take--) { int best = -1; for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == k && (best < 0 || (s->lots[q].x - s->lots[best].x) * side > 0)) best = q; if (best >= 0) { s->lots[best].clan = (uint8_t)found; home = s->lots[best].x + LOT / 2; } }
        d->homeX = home; d->age = c->age; d->time = SINCE[c->age];
    }
    for (int pass = 0; pass < 3; pass++) for (int q = 0; q < s->nfolk && leave > 0; q++) {
        Folk *p = &s->folk[q]; if (p->clan != k || p->mine || leads(s, p) || p->age < GROWN || (first < 0 && elder(p)) || (!pass && p->trait != HOTHEAD) || (pass == 1 && abs((int)p->x - home) > s->w / 3)) continue;
        p->clan = (uint8_t)found; comeOut(s, p); p->lot = 0; letGo(p, MOVE, 60 + s->w * 4); p->tx = (int16_t)home; p->mate = 0; leave--; if (first < 0) first = q;
    }
    countClans(s); digLines(s); setTension(s, k, found, s->peaceful ? 0 : revolt ? 100 : 60); s->cause[k][found] = s->cause[found][k] = revolt ? POWER : GRUDGE; c->split = -240;
    if (first < 0) { d->used = false; for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == found) s->lots[q].clan = (uint8_t)k; return; }
    d->leader = s->folk[first].id; tell(s, revolt ? NEWS_FIGHT : NEWS_TOWN, found, revolt ? "%s leads a revolt against the %s: the %s are born" : "%s walks out on the %s and founds the %s", nameOf(&s->folk[first]), clanName(c, n), clanName(d, m));
}
// With nothing left to build with, now and then somebody walks off the edge of the world and comes back with an armful.
static void sendTrader(Sand *s, int k) {
    Folk *p = NULL; int n = 0; char nm[24];
    for (int q = 0; q < s->nfolk; q++) { Folk *f = &s->folk[q]; if (f->clan == k && idle(f) && !f->count && !elder(f) && rnd(s) % (uint32_t)++n == 0) p = f; }
    if (!p) return;
    comeOut(s, p); letGo(p, TRADE, 0); p->tx = (int16_t)(p->x < (float)s->w / 2 ? 1 : s->w); p->timer = (int16_t)(400 + abs(p->tx - (int)p->x) * 6);
    if (quietFor(s, NEWS_TOWN, 5400)) tell(s, NEWS_TOWN, k, "The %s have run out and send %s to trade far away", clanName(&s->clans[k], nm), nameOf(p));
}
static void buy(Sand *s, Folk *p) {
    static const uint8_t GOODS[4] = {M_BRICK, M_STONE, M_WOOD, M_BRICK}; int walls = 0, glass = 0;
    for (int k = 0; k < s->nlots; k++) if (s->lots[k].clan == p->clan) { walls += s->lots[k].walls; glass += s->lots[k].glass; }
    if (walls + glass <= 0) return;
    p->load = (int)((rnd(s) >> 9) % (uint32_t)(walls + glass)) < glass ? M_GLASS : GOODS[rnd(s) >> 9 & 3]; p->count = (uint8_t)armful(s, p);
}
static void stepClans(Sand *s) {
    countClans(s); int was = s->desperate; if (was) s->desperate--;
    for (int k = 0; k < SAND_CLANS; k++) if (s->clans[k].used && s->clans[k].hungry > 1200) s->desperate = 120;
    if (!was != !s->desperate) digLines(s);
    int n = alive(s), most = mostClans(s); char nm[24], mm[24];
    for (int k = 0; k < SAND_CLANS; k++) {
        Clan *c = &s->clans[k]; if (!c->used) continue;
        if (!c->pop) { vanish(s, k); continue; }
        if (c->enemy < 0) c->time += 30;
        if (c->calm > 0) c->calm = c->calm > 30 ? c->calm - 30 : 0;
        c->hungry = c->mood == TOWN_HUNGRY ? c->hungry + 30 : c->hungry * 7 / 8;
        c->poor = c->bare ? c->poor < 3600 ? c->poor + 30 : 3600 : c->poor > 90 ? c->poor - 90 : 0;
        if (trading(c) && c->lots && c->enemy < 0 && !c->party && chance(s, (uint32_t)(30 + c->adults * 9))) sendTrader(s, k);
        if (c->lots) { int mid = 0; for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == k) mid += s->lots[q].x + LOT / 2; c->homeX = mid / c->lots; }
        if (!c->leader || !byId(s, c->leader)) {        // the one with the most to show for it
            Folk *best = NULL; int v = -1;
            for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->clan != k || p->age < GROWN) continue; int e = years(p) + p->kills * 15 + (p->trait == BRAVE) * 20 - (p->trait == COWARD || p->trait == LAZY) * 30; if (e > v || !best) { v = e; best = p; } }
            c->leader = best ? best->id : 0;
            if (best) { puff(s, best->x, best->y - 10, NOTE); if (quietFor(s, NEWS_TOWN, 1200)) tell(s, NEWS_TOWN, k, "%s now leads the %s", nameOf(best), clanName(c, nm)); }
        }
        // empty houses nearby, or no land of our own: somebody else's leftovers will do
        for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == RUIN && (!c->lots || abs(s->lots[q].x + LOT / 2 - c->homeX) < 80)) { s->lots[q].clan = (uint8_t)k; c->lots++; digLines(s); }
        if (!c->lots && c->mood == TOWN_NO_ROOM && n > 1 && c->enemy < 0) {
            if (++c->lull > 60) for (int q = 0; q < SAND_CLANS; q++) if (q != k && s->clans[q].used && s->clans[q].lots && s->clans[q].enemy < 0) {
                tell(s, NEWS_TOWN, q, "The %s take in the homeless %s", clanName(&s->clans[q], mm), clanName(c, nm));
                for (int e = 0; e < s->nfolk; e++) if (s->folk[e].clan == k) s->folk[e].clan = (uint8_t)q;
                *c = (Clan){.enemy = -1}; countClans(s); break;
            }
            if (!c->used) continue;
        }
        int big = s->w / 11 < 12 ? 12 : s->w / 11 > 26 ? 26 : s->w / 11;
        if (n < most && c->enemy < 0 && c->pop >= big && c->lots > 1) { c->split += c->pop > c->homes || c->hungry > 1200 ? 2 : 1; if (c->split > 200 && chance(s, 60)) { splinter(s, k, false); n = alive(s); } }
    }
    for (int a = 0; a < SAND_CLANS; a++) for (int b = a + 1; b < SAND_CLANS; b++) {
        Clan *c = &s->clans[a], *d = &s->clans[b]; if (!c->used || !d->used) continue;
        if (s->truce[a][b]) { s->truce[a][b] = s->truce[b][a] = s->truce[a][b] > 30 ? s->truce[a][b] - 30 : 0; continue; }
        if (c->enemy >= 0 || d->enemy >= 0 || s->peaceful || c->adults < 4 || d->adults < 4) continue;
        const Folk *l = byId(s, c->leader), *m = byId(s, d->leader); float rise = .1f; int near = 9999;
        for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == a) for (int e = 0; e < s->nlots; e++) if (s->lots[e].clan == b) { int g = abs(s->lots[q].x - s->lots[e].x) - LOT; if (g < near) near = g; }
        if (near < 30) rise += .03f;
        if (c->hungry > 600 || d->hungry > 600) { rise += .04f; if (!s->cause[a][b]) s->cause[a][b] = s->cause[b][a] = HUNGER; }
        for (int q = 0; q < 2; q++) { const Folk *p = q ? m : l; if (p) rise *= p->trait == HOTHEAD ? 1.5f : p->trait == KIND ? .5f : 1; }
        setTension(s, a, b, s->tension[a][b] + rise);
        if (s->tension[a][b] >= 60 && s->tension[a][b] - rise < 60) tell(s, NEWS_FIGHT, a, "Bad blood between the %s and the %s", clanName(c, nm), clanName(d, mm));
        if (s->tension[a][b] >= 100) { bool first = c->pop > d->pop || (c->pop == d->pop && chance(s, 512)); startWar(s, first ? a : b, first ? b : a); }
    }
    for (int a = 0; a < SAND_CLANS; a++) {              // how is the war going?
        Clan *c = &s->clans[a]; if (!c->used || c->enemy < 0 || !c->attacker) continue;
        int b = c->enemy; Clan *d = &s->clans[b]; int up = 0, down = 0, armed = 0;
        for (int q = 0; q < s->nfolk; q++) { const Folk *p = &s->folk[q]; if (p->clan == a) up += p->warrior; else if (p->clan == b) { down += p->warrior; armed += p->warrior && !p->inside && !p->rest; } }
        if (!c->warTime) for (int e = 0; e < 2; e++) { Clan *v = e ? d : c; int have = 0; for (int q = 0; q < s->nlots; q++) if (s->lots[q].clan == (e ? b : a)) have += s->lots[q].have; v->razed = 60 + have / 8; }
        c->warTime += 30; d->warTime += 30; bool beatenA = c->adults * 100 <= c->start * 60, beatenB = d->adults * 100 <= d->start * 60;
        if (c->warTime % 300 == 0 || !down) muster(s, b);          // reinforcements
        if (c->warTime % 300 == 0 && c->warTime < 3600) muster(s, a);
        d->lull = armed ? 0 : d->lull + 30;
        if (beatenA && beatenB) truce(s, a, b, "Worn out, the %s and the %s bury their dead and make peace");
        else if (beatenB || (d->lull > 900 && up > 2)) surrender(s, b, a);
        else if (beatenA) { if (c->pop * 2 < d->pop) surrender(s, a, b); else truce(s, a, b, "The %s are driven off. The %s keep their land"); }
        else if (c->warTime > WAR_LIMIT) truce(s, a, b, "The %s and the %s are tired of war and shake hands");
    }
}

/* ---------- one person ---------- */
static bool harmful(const Sand *s, int i) { int t = s->cells[i].type; return fiery(t) || deadly(t) || (t && s->temp[i] > 250) || (MAT[t].fuel && s->cells[i].aux); }
// Where a step into column x ends: 0 fine, 1 fire or something red-hot, 2 lava, acid or the like. Looks down as far as they would fall.
static int deathtrap(const Sand *s, int x, int y) {
    int bad = 0;
    for (int k = -4; k < 24 && y + k <= s->h; k++) {
        if (y + k < 1) continue;
        int i = (y + k) * s->stride + x; if (deadly(s->cells[i].type)) return 2;
        if (s->temp[i] > 150 || harmful(s, i)) bad = 1;
        if (k >= 0 && (firm(s, x, y + k) || cls(s, i) == LIQUID)) break;
    }
    return bad;
}
static void advance(Sand *s, Folk *p, int dir, float v) {
    float nx = p->x + (float)dir * v; int x = (int)p->x, cx = (int)nx, y = (int)p->y, up = 0; p->face = (int8_t)dir;
    if (cx == x) { p->x = nx; return; }
    if (cx < 1 || cx > s->w) return;
    while (up <= 2 && y - up >= 0 && firm(s, cx, y - up)) up++;
    if (up <= 2 && y - up >= 1) {
        if (!p->mine && deathtrap(s, cx, y - up) > deathtrap(s, x, y)) {       // not another step: turn round, or give this errand up
            if (p->job == FLEE) p->face = (int8_t)-dir; else if (p->job != MARCH && p->job != FIGHT && p->job != DOUSE && p->timer > 40) { p->timer = 40; if (p->tx >= 1 && p->tx <= s->w && s->shun[p->tx] < 200) s->shun[p->tx] += 30; }
            return;
        }
        p->x = nx; p->y -= (float)up; y -= up;
        for (int k = 0; k < 2 && !up && y < s->h && !firm(s, cx, y + 1) && cls(s, y * s->stride + cx) != LIQUID; k++, y++) p->y += 1;     // keep to the ground downhill
        return;
    }
    if (y > 5 && !firm(s, x, y - 4)) { if (!p->foot) p->foot = (int16_t)y; p->climb = true; p->y -= .4f; }
}
static bool take(Sand *s, Folk *p) {
    int best = 0, cost = 9999;
    for (int y = p->ty - 3; y <= p->ty + 3; y++) for (int x = p->tx - 3; x <= p->tx + 3; x++) {
        if (!ripe(s, x, y)) continue;
        int raw = rawOf(&s->cells[y * s->stride + x]), c = abs(x - p->tx) * 2 + abs(y - p->ty) + (y - p->ty) * 2;
        if ((p->count ? raw != p->load : p->pane && !glassy(raw)) || c >= cost) continue;
        cost = c; best = y * s->stride + x;
    }
    if (!best) return false;
    p->load = (uint8_t)rawOf(&s->cells[best]); p->count++; put(s, best, M_EMPTY); s->temp[best] = ROOM;
    int own = s->owner[best % s->stride]; if (own && own != p->clan + 1) offend(s, own - 1, p->clan, .03f, THEFT);
    return true;
}
static void haul(Sand *s, Folk *p) { p->job = HAUL; const Lot *b = &s->lots[p->lot - 1]; p->tx = (int16_t)(b->x + 2 + (int)(rnd(s) >> 8) % (LOT - 4)); p->timer = (int16_t)(400 + abs(p->tx - (int)p->x) * 5); }
static int doorOf(const Lot *b) { return b->x + (b->floors ? 11 : b->stage == AGE_CAMP ? (b->look & 1 ? 14 : 8) : b->stage == AGE_VILLAGE ? (b->look & 1 ? 13 : 9) : b->look & 1 ? 14 : 8); }
static int fireOf(const Lot *b) { return b->x + (b->look & 1 ? 2 : 20); }           // the campfire beside a tent
// Doors open for somebody standing at them and close behind them. Stepping through takes VEIL ticks each way; a veil
// beyond that is somebody still behind the door, waiting for it to open.
static bool holdDoor(Sand *s, int x) {                  // true once it is wide open
    if (!s->lotOf[x]) return true;
    Lot *b = &s->lots[s->lotOf[x] - 1]; b->ajar = 22; return b->door >= DOOR_OPEN;
}
static void comeOut(Sand *s, Folk *p) {
    if (!p->inside) return;
    p->inside = 0; int x = (int)p->x; if (s->lotOf[x]) p->veil = (uint8_t)(VEIL + DOOR_OPEN - s->lots[s->lotOf[x] - 1].door);
}
static void stepDoors(Sand *s) { for (int k = 0; k < s->nlots; k++) { Lot *b = &s->lots[k]; if (b->ajar) { b->ajar--; if (b->door < DOOR_OPEN) b->door++; } else if (b->door) b->door--; } }
static bool goHome(Sand *s, Folk *p, int far) {
    int x = (int)p->x, best = -1;
    for (int k = 0, at = s->nlots ? (int)(rnd(s) >> 8) % s->nlots : 0; k < s->nlots; k++) { int q = (at + k) % s->nlots; const Lot *b = &s->lots[q]; if (b->clan != p->clan || !homes(b) || b->hurt) continue; int d = abs(doorOf(b) - x); if (d < far) { far = d; best = q; if (d < 40) break; } }
    if (best < 0) return false;
    p->job = HOME; p->lot = (uint8_t)(best + 1); p->tx = (int16_t)doorOf(&s->lots[best]); p->timer = 900; return true;
}

// Feelings, twice a second.
static void mind(Sand *s, Folk *p) {
    Clan *c = &s->clans[p->clan]; float d = -1.6f;
    if (p->age < GROWN) p->anger = 0;
    if (c->pop > c->homes + 2) d += 2.6f * fminf(1, 3 * (float)(c->pop - c->homes) / (float)c->pop);
    if (c->hungry > 1500) d += 1.5f;
    if (c->enemy >= 0) d += .6f;
    if (p->sad && p->mate == 0) d += .3f;
    d = d > 0 ? d * (p->trait == HOTHEAD ? 1.8f : p->trait == KIND || p->trait == JOKER ? .5f : 1) : d * (p->trait == HOTHEAD ? .6f : p->trait == KIND ? 1.6f : 1);
    if (!p->rage) p->anger = fmaxf(0, fminf(s->peaceful ? 30 : 100, p->anger + d));
    if (p->trait == HOTHEAD && !s->peaceful && p->age >= GROWN && !c->calm && chance(s, 6)) p->anger = 100;        // got out of bed on the wrong side
    if (c->enemy >= 0 && !p->warrior && p->job != FLEE && !p->inside && p->job != HOME && p->job != ENTER) {      // take shelter when the enemy is at the door
        if (p->job < FETCH || p->job > BUILD || p->age < GROWN) { if (goHome(s, p, 200)) return; }
        const Clan *e = &s->clans[c->enemy];
        if (e->used) for (int k = 0; k < s->nfolk; k++) { const Folk *q = &s->folk[k]; if (q->clan == c->enemy && q->warrior && fabsf(q->x - p->x) < 44) { if (!goHome(s, p, 200)) { p->job = FLEE; p->timer = 90; p->face = q->x > p->x ? -1 : 1; } else p->foe = q->id; break; } }
    }
    if (p->anger > 60 && chance(s, 25)) puff(s, p->x, p->y - 9, ANGER);
    if (p->anger > (p->trait == HOTHEAD ? 60 : 78) && !s->peaceful && canBrawl(p) && (p->rage || (!c->calm && c->enemy < 0))) {
        Folk *f = NULL; int near = p->rage ? 60 : BRAWL_REACH;
        for (int k = 0; k < s->nfolk; k++) { Folk *q = &s->folk[k]; int g = abs((int)q->x - (int)p->x) + abs((int)q->y - (int)p->y) * 3; if (q != p && g < near && canBrawl(q)) { near = g; f = q; } }
        if (f) brawl(s, p, f);
    }
}
// Nothing to do: find some small occupation. The last branch is a stroll.
static void leisure(Sand *s, Folk *p, int x, int y) {
    Clan *c = &s->clans[p->clan]; uint32_t dice = rnd(s) >> 9 & 1023; bool child = p->age < GROWN;
    p->timer = (int16_t)(40 + (int)(rnd(s) >> 8) % 160); p->stroll = 150; p->foe = 0;
#define DO(what, where, ticks) do { p->job = ACT; p->act = what; p->tx = (int16_t)(where); p->timer = (int16_t)(ticks); return; } while (0)
    for (int k = 0; k < s->ngraves; k++) { const Grave *g = &s->graves[k]; if (g->clan == p->clan && (p->sad > 300 || dice < 40) && abs(g->x - x) < 90 && !child) DO(MOURN, g->x + (x > g->x ? 3 : -3), 420); }
    if (child || p->trait == JOKER ? dice < 420 : dice < 130) for (int k = 0; k < s->nfolk; k++) {     // company
        Folk *q = &s->folk[(k + (int)dice) % s->nfolk]; if (q == p || q->inside || q->clan != p->clan || abs((int)q->x - x) > 30 || abs((int)q->y - y) > 6) continue;
        if (child) { if (q->age < GROWN) { p->foe = q->id; DO(PLAY, q->x, 260); } continue; }
        if (q->age < GROWN || (q->job != IDLE && q->job != ACT) || q->rest) continue;
        if (!p->mate && !q->mate && !elder(p) && !elder(q)) {
            char n[24]; p->mate = q->id; q->mate = p->id; puff(s, p->x, p->y - 9, HEART); puff(s, q->x, q->y - 9, HEART);
            if (quietFor(s, NEWS_TOWN, 5400)) tell(s, NEWS_TOWN, p->clan, "%s and %s of the %s are in love", nameOf(p), nameOf(q), clanName(c, n));
        }
        p->foe = q->id; if (q->job == IDLE) { q->job = ACT; q->act = TALK; q->tx = (int16_t)q->x; q->timer = 200; q->foe = p->id; }
        DO(TALK, q->x + (q->x > p->x ? -4 : 4), 220);
    }
    if (c->age <= AGE_VILLAGE && dice < 620) for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; if (b->clan == p->clan && b->stage == AGE_CAMP && !b->walls && abs(fireOf(b) - x) < 70) DO(dice & 1 ? SIT : DANCE, fireOf(b) + (dice & 2 ? 3 + (int)(dice >> 3 & 3) : -3 - (int)(dice >> 3 & 3)), 420); }
    if (dice > 980) DO(WAVE, x, 150);
    if (dice > 950 && !child) DO(GAZE, x, 300);
#undef DO
    if ((dice > (bedtime(s) ? 120 : 560) || s->outside > s->w / 6) && goHome(s, p, 200)) return;          // streets get crowded
    p->tx = (int16_t)(x + (int)(rnd(s) >> 8) % 41 - 20); if (p->tx < 2) p->tx = 2; if (p->tx > s->w - 1) p->tx = (int16_t)(s->w - 1);
}

// Whoever touches the virus falls ill, and so may anybody standing close. Some get over it and are safe for a while.
static void catchIt(Sand *s, Folk *p) {
    if (p->sick || p->immune) return;
    p->sick = 600; char n[24]; if (quietFor(s, NEWS_TOWN, 1800)) tell(s, NEWS_TOWN, p->clan, "%s of the %s has caught the virus", nameOf(p), clanName(&s->clans[p->clan], n));
}
static bool illness(Sand *s, Folk *p, int x, int y) {   // false = did not make it
    if (p->immune) { p->immune--; return true; }
    if (!p->sick) {
        if (p->inside || (s->tick + (uint32_t)p->id) % 8) return true;
        for (int dy = -1; dy < 5; dy++) for (int dx = -1; dx <= 1; dx++) if (y - dy >= 1) {
            int t = s->cells[(y - dy) * s->stride + x + dx].type; if (t == M_VIRUS) { catchIt(s, p); return true; }
            if (t != M_MIDAS) continue;
            char n[24]; if (quietFor(s, NEWS_TOWN, 600)) tell(s, NEWS_TOWN, p->clan, "%s of the %s has turned to gold", nameOf(p), clanName(&s->clans[p->clan], n));
            for (int r = 0; r < 6; r++) for (int q = -1; q <= 1; q++) { int xx = x + q, yy = y - r; if (xx < 1 || yy < 1 || xx > s->w || (!r && !q)) continue; int i = yy * s->stride + xx; if (isOpen(s, i)) { put(s, i, M_GOLD); s->temp[i] = ROOM; } }
            p->by = 0; p->eaten = true; return false;   // a statue
        }
        return true;
    }
    if (!--p->sick) { p->immune = 7200; return true; }
    p->hp -= .13f + (float)((uint32_t)p->id * 37 % 8) * .025f;
    if (!p->inside && (s->tick + (uint32_t)p->id) % 20 == 0) for (int k = 0; k < s->nfolk; k++) { Folk *q = &s->folk[k]; if (q != p && !q->inside && fabsf(q->x - p->x) < 5 && fabsf(q->y - p->y) < 5 && chance(s, 110)) catchIt(s, q); }
    if (p->hp > 0) return true;
    p->by = 0; if (!p->inside) for (int dx = -1; dx <= 1; dx++) { int xx = x + dx; if (xx < 1 || xx > s->w) continue; int i = y * s->stride + xx; if (s->cells[i].type == M_EMPTY) put(s, i, M_VIRUS); }     // and the virus goes on
    return false;
}
/* ---------- fire brigade ---------- */
static bool alight(const Sand *s, int i) { const Cell *c = &s->cells[i]; return fiery(c->type) || (MAT[c->type].fuel && c->aux); }
static bool hoses(const Sand *s, const Folk *p) { return s->clans[p->clan].age >= AGE_CITY; }
// Fire in a building: whoever of the clan is near and not busy with worse comes running with a bucket, later with a hose.
static void fireAlarm(Sand *s, int k) {
    const Lot *b = &s->lots[k]; if (b->clan >= RUIN) return;
    int n = 0; const int m = b->x + LOT / 2;
    for (int t = 0; t < 24 && n < 3; t++) { int x = b->x + (int)(rnd(s) >> 9) % LOT, y = b->base - (int)(rnd(s) >> 9) % (b->base - b->top + 1); const Cell *c = &s->cells[y * s->stride + x]; n += MAT[c->type].fuel && c->aux; }
    if (n < 2) return;                                  // sparks and torches do not count
    Clan *c = &s->clans[b->clan]; int crew = 0, most = clamp(2 + c->pop / 10, 3, 9); bool fresh = true;
    for (int q = 0; q < s->nfolk; q++) if (s->folk[q].job == DOUSE && s->folk[q].lot == k + 1) { crew++; fresh = false; }
    for (; crew < most; crew++) {
        Folk *best = NULL; float far = 110;
        for (int q = 0; q < s->nfolk; q++) {
            Folk *p = &s->folk[q]; float d = fabsf(p->x - (float)m);
            if (p->clan != b->clan || p->mine || p->warrior || p->sick || p->rest || p->air || p->inside || p->veil || p->ladder || p->climb || p->hp < 50 || p->trait == COWARD || p->age < GROWN || elder(p) || p->job == DOUSE || p->job == FIGHT) continue;
            if (d < far) { far = d; best = p; }
        }
        if (!best) break;
        int side = best->x < (float)m ? -1 : 1; letGo(best, DOUSE, 900); best->lot = (uint8_t)(k + 1);
        int x = m + side * (LOT / 2 + (hoses(s, best) ? 8 : 4) + crew * 2 % 7); best->tx = (int16_t)clamp(x, 2, s->w - 1);
    }
    char n1[24]; if (crew && fresh && quietFor(s, NEWS_FIGHT, 1200)) tell(s, NEWS_FIGHT, b->clan, "Fire! The %s run for %s", clanName(c, n1), c->age >= AGE_CITY ? "the hoses" : "water");
}
static void douse(Sand *s, Folk *p, int x, int y) {
    const Lot *b = &s->lots[p->lot - 1]; const bool hose = hoses(s, p); if ((s->tick + (uint32_t)p->id) % (hose ? 3 : 9)) return;
    const int high = hose ? 60 : 16, wide = hose ? 4 : 3;
    for (int t = 0; t < 14; t++) {
        int cx = b->x - 3 + (int)(rnd(s) >> 9) % (LOT + 6), cy = y + 2 - (int)(rnd(s) >> 9) % high; if (cx < 1 || cy < 1 || cx > s->w || cy > s->h || abs(cx - x) > 40 || !alight(s, cy * s->stride + cx)) continue;
        p->face = cx > x ? 1 : -1; p->swing = 6; if (p->timer < 120) p->timer = 120;
        for (int k = 0; k < 4; k++) spark(s, p->x + (float)p->face * 3, p->y - 4, ((float)cx - p->x) / 15 + frnd(s) * .1f, ((float)cy - p->y + 4) / 15 - .12f, 13 + k, k & 1 ? rgb(120, 190, 255) : rgb(210, 236, 255));
        for (int dy = -wide; dy <= wide; dy++) for (int dx = -wide; dx <= wide; dx++) {
            int xx = cx + dx, yy = cy + dy; if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) continue;
            int i = yy * s->stride + xx; Cell *c = &s->cells[i]; if (fiery(c->type)) put(s, i, M_SMOKE); else if (MAT[c->type].fuel && c->aux) c->aux = 0; else if (MAT[c->type].cls == LIQUID) continue;
            s->temp[i] = fminf(s->temp[i], -15);      // soaked, or the neighbours would light it again at once
            wake(s, i);
        }
        return;
    }
}
static int beamUp(Sand *s, Ent *b, Folk *p);
static void faceMonster(Sand *s, Ent *b, Folk *p);
static void driveFolk(Sand *s, Folk *p, int x, int y, bool stands, float v);
static bool stepFolk(Sand *s, Folk *p, bool upright) {
    const bool mine = p->mine = p->id == s->driven; if (!mine && ++p->age >= p->span) return false;
    if (p->reload) p->reload--; if (p->swing) p->swing--; if (p->hurt && !--p->hurt) p->by = 0;       // whatever kills them now, that blow did not
    if (p->rage) p->rage--; if (p->sad) p->sad--;
    if ((s->tick + (uint32_t)p->id * 7) % 32 == 0 && !mine) mind(s, p);
    int x = (int)p->x, y = (int)p->y; const int st = s->stride;
    if (!illness(s, p, x, y)) return false;
    if (p->inside) {
        const Lot *b = p->lot && p->lot <= s->nlots ? &s->lots[p->lot - 1] : NULL;
        if (mine) p->timer = fabsf(s->padX) > .4f || s->padY < -.4f || s->pad ? 0 : 60;
        if (--p->timer <= 0 || !b || !homes(b) || b->hurt || !upright) { comeOut(s, p); p->job = IDLE; p->timer = 8; }
        if (p->hp < 100) p->hp += .1f;
        return p->hp > 0;
    }
    // harm
    for (int k = 0; k < 6; k += 2) {
        if (y - k < 1) break;
        int i = (y - k) * st + x, t = s->cells[i].type; float T = s->temp[i];
        if (deadly(t)) p->hp -= t == M_VIRUS ? .3f : t == M_ACID || t == M_CRYO ? 2 : 6;
        else if (t == M_VAPOR) p->hp -= .4f;
        else if (fiery(t) || (MAT[t].fuel && s->cells[i].aux)) p->hp -= 1;
        else if (T > 160 || T < -80) p->hp -= .7f;
    }
    if (y > 5 && cls(s, (y - 4) * st + x) == LIQUID) p->hp -= .25f;
    if (p->hp <= 0) return false;
    if (p->hp < 100) p->hp += p->job == FIGHT || p->warrior ? .02f : .1f;
    // black holes and vortices
    bool held = false;
    for (int e = 0; e < s->nents; e++) {
        Ent *b = &s->ents[e];
        if (b->kind == T_TORNADO) { if (funnel(b, p->x, p->y - 3, &p->vx, &p->vy, p->look & 31, s->tick)) { held = p->air = true; p->job = FLEE; p->timer = 60; p->ladder = p->climb = false; } continue; }
        if (b->kind == T_UFO) { int took = beamUp(s, b, p); if (took == 2) { p->eaten = true; return false; } held |= took == 1; continue; }
        if (b->kind == T_MONSTER) { faceMonster(s, b, p); continue; }
        if (b->kind != T_HOLE && b->kind != T_VORTEX) continue;
        float dx = b->x - p->x, dy = b->y - p->y, d = sqrtf(dx * dx + dy * dy) + .1f;
        if (d > (b->kind == T_HOLE ? 85 : 60)) continue;
        held = p->air = true; p->job = FLEE; p->timer = 60;
        if (b->kind == T_HOLE) { if (d < 6) { p->eaten = true; return false; } float a = 12 / (d + 12); p->vx = p->vx * .93f + (dx - dy * .3f) / d * a; p->vy = p->vy * .93f + (dy + dx * .3f) / d * a; }
        else { float in = fminf((d - 14 - (float)(p->look & 31)) * .05f, 1.5f); p->vx += ((-dy * 2 + dx * in) / d - p->vx) * .15f; p->vy += ((dx * 2 + dy * in) / d - p->vy) * .15f; }
    }
    if (held || !upright || p->air) p->veil = 0;
    else if (p->veil && p->job != ENTER) { holdDoor(s, x); p->veil--; return true; }        // on the way out, or had second thoughts
    if (!upright && !held) p->air = true;
    if (p->air) {                                       // tumbling through the air
        if (!held) { p->vx += (float)DX[upright ? 0 : s->g] * .12f; p->vy += (float)DY[upright ? 0 : s->g] * .12f; if (mine && upright && fabsf(p->vx + s->padX * .08f) < 1.1f) p->vx += s->padX * .08f; }
        p->vx = fmaxf(-5, fminf(5, p->vx * .99f)); p->vy = fmaxf(-5, fminf(5, p->vy * .99f));
        int n = 1 + (int)fmaxf(fabsf(p->vx), fabsf(p->vy)); float hit = 0;
        for (int k = 0; k < n; k++) {
            float nx = p->x + p->vx / (float)n, ny = p->y + p->vy / (float)n;
            bool wx = nx < 1 || nx >= (float)(s->w + 1) || firm(s, (int)nx, y), wy = ny < 1 || ny >= (float)(s->h + 1) || firm(s, wx ? x : (int)nx, (int)ny);
            if (wx) p->vx *= -.2f; else p->x = nx;
            if (wy) { hit = fabsf(p->vy); p->vy = 0; p->vx *= .5f; } else p->y = ny;
            x = (int)p->x; y = (int)p->y;
            if (wx || wy) break;
        }
        bool swim = y > 2 && cls(s, y * st + x) == LIQUID;
        if (upright && !held && p->vy >= 0 && (swim || firm(s, x, y + 1))) { p->air = false; p->vx = p->vy = 0; p->foot = 0; if (hit > 2 && p->rest < 30) p->rest = 30; }
        return true;
    }
    if (p->rest) { if (--p->rest > 40 && p->rest % 40 == 0) puff(s, p->x, p->y - 3, STAR); return true; }         // out cold
    if (firm(s, x, y)) { p->y -= 1; if (p->y < 1.5f) p->y = 1.5f; return true; }                 // buried: dig out upward
    bool wasUp = p->ladder || p->climb, wet = cls(s, y * st + x) == LIQUID; p->ladder = p->climb = false;
    if (y > 2 && cls(s, (y - 2) * st + x) == LIQUID) p->y -= .3f;                                 // float
    if (mine) p->warrior = false;
    float v = (p->age < GROWN ? .38f : p->count && !p->warrior ? .42f : .5f) * (wet ? .5f : 1) * (p->trait == LAZY ? .8f : p->trait == DILIGENT ? 1.2f : 1) * (elder(p) ? .75f : 1);
    if (!mine && p->job != FLEE && (p->job != DOUSE || p->hp < 45) && (s->tick + p->look) % 3 == 0 && (!p->warrior || p->hp < 45)) {            // danger nearby?
        int fx = x + (int)(rnd(s) >> 8) % 19 - 9, fy = y - 3 + (int)(rnd(s) >> 8) % 13 - 6;
        if (fx >= 1 && fy >= 1 && fx <= s->w && fy <= s->h && harmful(s, fy * st + fx)) { p->job = FLEE; p->timer = 100; p->face = fx > x || (fx == x && (p->look & 1)) ? -1 : 1; }
    }
    bool stands = wet || firm(s, x, y + 1);
    if (mine && (p->job != ENTER || fabsf(s->padX) > .6f || s->padY < -.5f || s->pad)) { driveFolk(s, p, x, y, stands, v); return true; }
    if (p->job != DIG && wasUp && !stands && p->job != FLEE) {       // back down the ladder, unless the way on is up here
        int dir = p->tx > x ? 1 : -1;
        if (p->job != IDLE && p->job != BUILD && x != p->tx && x + dir >= 1 && x + dir <= s->w && firm(s, x + dir, y)) advance(s, p, dir, 1);
        if (!p->climb && x == (int)p->x) { p->ladder = true; p->y += .9f; }
        return true;
    }
    if (stands && !p->climb) p->foot = 0;
    int away = p->tx - x, dir = away > 0 ? 1 : -1; Clan *c = &s->clans[p->clan];
    if (p->warrior && p->job != FLEE) p->job = MARCH;
    else if (c->party > 0 && (p->job == IDLE || p->job == ACT) && !(p->job == ACT && (p->act == YIELD || p->act == DANCE)) && !p->count) { p->job = ACT; p->act = DANCE; p->tx = (int16_t)x; p->timer = (int16_t)c->party; }
    switch (p->job) {
    case FLEE:
        if (--p->timer <= 0) { p->job = IDLE; p->timer = 30; break; }
        if ((x <= 2 && p->face < 0) || (x >= s->w - 1 && p->face > 0)) p->face = (int8_t)-p->face;
        advance(s, p, p->face, .8f); break;
    case MARCH: stepWarrior(s, p, x, y, v); break;
    case FIGHT: stepBrawl(s, p, x, y); break;
    case FETCH:
        if (--p->timer <= 0) { if (s->shun[p->tx] < 200) s->shun[p->tx] += 60; p->job = IDLE; p->timer = 20; break; }
        if (abs(away) > (p->ty < y - 6 ? 0 : 1)) { advance(s, p, dir, v); break; }       // a ladder has to stand right under the spot, the next column may have a lower ceiling
        p->job = DIG; p->timer = (int16_t)(700 + (y > p->ty ? (y - p->ty) * 2 : 0)); break;       // time enough for the climb
    case DIG:
        if (--p->timer <= 0 || !p->lot) { p->job = p->count && p->lot ? HAUL : IDLE; if (p->job == HAUL) haul(s, p); break; }
        if (p->ty < y - 6) {                            // out of reach: up a ladder
            if (y > 6 && !firm(s, x, y - 5)) { if (!p->foot) p->foot = (int16_t)y; p->ladder = true; p->y -= .7f; }
            else p->ty = (int16_t)(y - 5);
            break;
        }
        p->ladder = !stands;
        if (s->tick % 4 != (p->look & 3)) break;
        if (p->ty > y + 4) p->ty = (int16_t)(y + 1);
        if (!take(s, p) || p->count >= armful(s, p)) { if (p->count) haul(s, p); else { p->job = IDLE; p->timer = 10; if (s->shun[p->tx] < 200) s->shun[p->tx] += 20; } }
        break;
    case HAUL:
        if (!p->lot || --p->timer <= 0) { p->job = IDLE; p->timer = 30; break; }
        if (abs(away) > 1) { advance(s, p, dir, v); break; }
        p->job = BUILD; p->timer = 300; break;
    case BUILD: {
        if (!p->lot || !p->count || --p->timer <= 0) { p->job = IDLE; p->timer = p->trait == LAZY ? 200 : 5; break; }
        if ((s->tick + (uint32_t)p->id) % (p->trait == BUILDER ? 2 : 3)) break;
        if (!fitOne(s, &s->lots[p->lot - 1], p)) { p->job = IDLE; p->timer = 5; }
        break;
    }
    case HOME:
        if (!p->lot || --p->timer <= 0) { p->job = IDLE; p->timer = 60; break; }
        if (abs(away) > 4) { advance(s, p, dir, v * (c->enemy >= 0 ? 1.3f : .7f)); break; }
        p->job = ENTER; p->timer = 160; break;          // stop beside the door, so that it can be seen to open
    case ENTER:
        if (!p->lot || --p->timer <= 0 || abs(away) > 6) { p->job = IDLE; p->timer = 60; break; }
        if (away) p->face = (int8_t)dir;
        if (!holdDoor(s, p->tx)) break;
        if (away) { advance(s, p, dir, v * (c->enemy >= 0 ? 1 : .5f)); break; }
        if (++p->veil < VEIL) break;
        p->veil = 0; p->job = INSIDE; p->inside = 1; p->timer = (int16_t)(s->outside > s->w / 8 ? 1200 + (int)(rnd(s) >> 8) % 2400 : (bedtime(s) ? 900 : 400) + (int)(rnd(s) >> 8) % 900); break;
    case TRADE:
        if (--p->timer <= 0) { p->job = IDLE; p->timer = 60; break; }
        if (abs(away) > 0) { advance(s, p, dir, v); break; }
        buy(s, p); p->job = IDLE; p->timer = 200; break;       // assign() finds a use for it
    case DOUSE:
        if (!p->lot || --p->timer <= 0) { p->job = IDLE; p->lot = 0; p->timer = 10; break; }
        if (abs(away) > 1) advance(s, p, dir, v * 1.7f);
        douse(s, p, x, y); break;
    case MOVE:
        if (--p->timer <= 0 || abs(away) < 3) { p->job = IDLE; p->timer = 20; break; }
        advance(s, p, dir, v); break;
    case ACT:
        if (--p->timer <= 0) { p->job = IDLE; p->timer = 20; p->stroll = 150; break; }
        if (p->act == PLAY) {                           // tag: run up, touch, run away
            const Folk *q = (s->tick + (uint32_t)p->id) % 16 == 0 ? byId(s, p->foe) : NULL; if (q) p->tx = (int16_t)((p->timer >> 6 & 1) ? q->x : x + (q->x > p->x ? -14 : 14));
            if (p->tx > 1 && p->tx < s->w && abs(away) > 1) advance(s, p, dir, v * 1.2f);
        } else if (abs(away) > 1 && p->act != YIELD) { if (p->timer < 40) p->timer = 40; if (!p->stroll--) { p->job = IDLE; break; } advance(s, p, dir, v * .6f); }
        else if ((s->tick + (uint32_t)p->id * 31) % 90 == 0) {
            if (p->act == DANCE) puff(s, p->x, p->y - 8, NOTE);
            else if (p->act == TALK) { const Folk *q = byId(s, p->foe); if (q) p->face = q->x > p->x ? 1 : -1; puff(s, p->x, p->y - 9, q && q->id == p->mate ? HEART : SPEECH); }
            else if (p->act == MOURN) puff(s, p->x, p->y - 6, TEAR);
        }
        break;
    default:
        if (p->timer > 0) { p->timer--; break; }
        if (abs(away) > 1 && abs(away) < 60 && p->stroll > 0) { p->stroll--; advance(s, p, dir, v * .5f); break; }
        leisure(s, p, x, y);
    }
    x = (int)p->x; y = (int)p->y;
    if (!p->ladder && !p->climb && cls(s, y * st + x) != LIQUID && !firm(s, x, y + 1) && !firm(s, x, y)) p->air = true;
    return true;
}

static void births(Sand *s) {
    const int n = alive(s);                             // the world feeds a certain number, whoever they belong to
    for (int q = 0; q < SAND_CLANS; q++) {
        Clan *c = &s->clans[q]; if (!c->used || !c->pop || (c->pop >= c->homes && (c->adults < 2 || c->pop > 5)) || c->enemy >= 0 || c->pop >= clamp(s->w * 2 / 3, 80, 240) / (n > 2 ? n * 2 / 3 : n) || frnd(s) >= powf((float)c->pop + 3, .8f) / 1900) continue;
        int k = s->nlots ? (int)(rnd(s) >> 8) % s->nlots : 0, x, y; const Lot *b = &s->lots[k]; char n[24];
        if (c->homes < 3) { const Folk *m = someone(s, q); if (!m) continue; x = (int)m->x; y = (int)m->y; }        // the first few manage under the open sky
        else if (!s->nlots || b->clan != q || !homes(b)) continue;
        else { x = doorOf(b); y = b->base; }
        Folk *p = addFolk(s, x, y, q, 0);
        if (p && c->homes >= 3) p->veil = VEIL + DOOR_OPEN;            // and comes out to see the world
        if (p) { s->ev.born++; puff(s, (float)x, (float)y - 9, HEART); if (c->pop % 25 == 0 && quietFor(s, NEWS_TOWN, 1800)) tell(s, NEWS_TOWN, q, "Little %s is born. The %s are now %d", nameOf(p), clanName(c, n), c->pop); }
    }
}
static void stepTown(Sand *s) {
    bool upright = s->g == 0 || s->g == 1 || s->g == 7;
    if (s->tick % 30 == 0) stepClans(s);
    for (int k = 0; k < s->nfolk; ) {
        Folk *p = &s->folk[k];
        if (stepFolk(s, p, upright)) { k++; continue; }
        die(s, p, !p->eaten); s->folk[k] = s->folk[--s->nfolk];
    }
    if (s->nshots) stepShots(s);
    stepDoors(s);
    if (upright && s->nfolk) {
        lookUp(s);
        if (s->tick % 5 == 0) for (int k = 0; k < SAND_CLANS; k++) { s->whose = (s->whose + 1) % SAND_CLANS; if (s->clans[s->whose].pop) { assign(s, s->whose); break; } }
    }
    if (s->nlots && s->tick % 8 == 0) {
        int k = (int)(s->tick / 8 % (uint32_t)s->nlots); Lot *b = &s->lots[k]; const int had = b->have; inspect(s, b);
        if (b->have < had - 3) b->hurt = 6; else if (b->have < had && b->done && !b->hurt) b->hurt = 1;       // scaffolding holds what is unfinished
        if (!s->nfolk && b->gap > 2 && !b->hurt) b->hurt = 1;        // nobody left to prop it up
        if (b->hurt && upright && !settle(s, b)) b->hurt--;
        if (upright) fireAlarm(s, k);
        b->adrift = !upright || !s->nfolk ? 0 : adrift(s, b) ? b->adrift + 100 : b->gap > 2 ? b->adrift + 1 : 0; if (b->adrift > 300 || b->adrift * s->nlots > 450) collapse(s, k);     // a minute to prop it up
    }
    if (s->tick % 8 == 0) for (int x = 1; x <= s->w; x++) if (s->shun[x]) s->shun[x]--;
    for (int k = 0; k < s->nlots; k++) if (s->lots[k].hook) s->lots[k].hook--;
    births(s);
    for (int k = 0; k < SAND_CLANS; k++) if (s->clans[k].party) {
        Clan *c = &s->clans[k]; c->party--; if (c->party % 24 || !s->nlots) continue;
        const Lot *b = &s->lots[(int)(rnd(s) >> 9) % s->nlots]; if (b->clan != k) continue;
        int up = b->floors ? b->up * 8 : 20; firework(s, (float)(b->x + 4 + (int)(rnd(s) >> 9) % 15), (float)(b->base - up - 12 - (int)(rnd(s) >> 9) % 18), chance(s, 700) ? colorOf(s, k) : rgb(255, 220, 110));
    }
    for (int k = 0; k < s->npuffs; ) { Puff *q = &s->puffs[k]; q->x += q->vx; q->y += q->vy; if (q->kind == SPARK) { q->vx *= .95f; q->vy = q->vy * .95f + .012f; } if (--q->life <= 0) *q = s->puffs[--s->npuffs]; else k++; }
    for (int k = 0; k < s->ngraves; ) { Grave *g = &s->graves[k]; if (upright && g->y < s->h && !firm(s, g->x, g->y + 1)) g->y++; if (--g->life <= 0) *g = s->graves[--s->ngraves]; else k++; }
}

/* ---------- what the app asks ---------- */
SandTown sand_town(const Sand *s) {
    SandTown t = {.people = s->nfolk, .status = TOWN_NONE}; int big = 0;
    for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; t.homes += homes(b); if (b->floors) { int f = b->up > b->floors ? b->floors : b->up; if (f) t.towers++; if (f > t.tallest) t.tallest = f; } else if (homes(b)) t.houses++; }
    if (t.homes > MAX_FOLK) t.homes = MAX_FOLK;
    int count[SAND_CLANS] = {0}; for (int k = 0; k < s->nfolk; k++) { count[s->folk[k].clan]++; if (s->folk[k].job >= FETCH && s->folk[k].job <= BUILD) t.status = TOWN_BUILDING; }
    for (int k = 0; k < SAND_CLANS; k++) if (count[k]) {
        const Clan *c = &s->clans[k]; t.clans++; if (c->age > t.age) t.age = c->age; if (c->enemy > k) t.wars++;
        if (count[k] > big) { big = count[k]; if (t.status != TOWN_BUILDING) t.status = c->mood; }
    }
    if (t.wars) t.status = TOWN_WAR;
    return t;
}
const char *sand_age_name(int age) { static const char *const N[AGE_COUNT] = {"Camp", "Village", "Town", "City", "Metropolis", "Future"}; return age >= 0 && age < AGE_COUNT ? N[age] : ""; }
int sand_clans(const Sand *s, SandClan *out, int max) {
    int order[SAND_CLANS], n = 0, count[SAND_CLANS] = {0}; for (int k = 0; k < s->nfolk; k++) count[s->folk[k].clan]++;
    for (int k = 0; k < SAND_CLANS; k++) if (count[k]) { int i = n++; for (; i > 0 && count[order[i - 1]] < count[k]; i--) order[i] = order[i - 1]; order[i] = k; }
    for (int i = 0; i < n && i < max && out; i++) {
        const Clan *c = &s->clans[order[i]]; const uint8_t *rgb8 = clanRgb(c); SandClan *o = &out[i];
        *o = (SandClan){.r = rgb8[0], .g = rgb8[1], .b = rgb8[2], .people = count[order[i]], .age = c->age, .kills = c->kills, .enemy = -1}; clanName(c, o->name);
        for (int k = 0; k < s->nfolk; k++) o->fighters += s->folk[k].clan == order[i] && fighter(&s->folk[k]);
        for (int k = 0; k < s->nlots; k++) o->buildings += s->lots[k].clan == order[i] && homes(&s->lots[k]) > 0;
        for (int k = 0; k < n && k < max; k++) if (order[k] == c->enemy) o->enemy = k;
    }
    return n;
}
int sand_person_near(const Sand *s, int x, int y, int reach) {
    int best = 0; float near = (float)reach + .5f;
    for (int k = 0; k < s->nfolk; k++) { const Folk *p = &s->folk[k]; if (p->inside || p->veil > VEIL) continue; float dx = p->x - 1.5f - (float)x, dy = p->y - 4.5f - (float)y, d = sqrtf(dx * dx + dy * dy); if (d < near) { near = d; best = p->id; } }
    return best;
}
static void matName(char *out, int t) { snprintf(out, 16, "%s", MAT[t].name); for (char *c = out; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32; }
bool sand_person(const Sand *s, int id, SandPerson *o) {
    const Folk *p = NULL; if (id > 0) for (int k = 0; k < s->nfolk && !p; k++) if (s->folk[k].id == id) p = &s->folk[k];
    if (!p) return false;
    if (!o) return true;
    const Clan *c = &s->clans[p->clan]; const uint8_t *rgb8 = clanRgb(c); char m[16], *d = o->doing; const size_t n = sizeof o->doing; const char *foe = NULL;
    memset(o, 0, sizeof *o); snprintf(o->name, sizeof o->name, "%s", nameOf(p)); clanName(c, o->clan); snprintf(o->trait, sizeof o->trait, "%s", TRAIT[p->trait]);
    o->r = rgb8[0]; o->g = rgb8[1]; o->b = rgb8[2]; o->years = years(p); o->kills = p->kills; o->health = p->hp > 100 ? 100 : p->hp < 1 ? 1 : (int)p->hp; o->x = p->x - 1; o->y = p->y - 4;
    for (int k = 0; k < s->nfolk; k++) if (p->foe && s->folk[k].id == p->foe) foe = nameOf(&s->folk[k]);
    snprintf(o->mood, sizeof o->mood, "%s", p->rest > 40 ? "Dizzy" : p->job == FLEE ? "Terrified" : p->rage || p->anger > 85 ? "Furious" : p->sad > 100 ? "Grieving" : p->anger > 60 ? "Angry" : p->anger > 32 ? "Grumpy" : c->party ? "Overjoyed" : p->job == ACT && p->act == TALK && p->foe == p->mate && p->mate ? "In love" : p->mate || p->age < GROWN ? "Happy" : "Content");
    if (p->rest) snprintf(d, n, p->rest > 40 ? "Knocked out" : "Getting up");
    else if (p->air) snprintf(d, n, "Flying through the air");
    else if (p->sick) snprintf(d, n, "Down with the virus");
    else if (p->warrior && p->job != FLEE) { if (foe) snprintf(d, n, "%s %s with a %s", shoots(s, p) ? "Shooting at" : "Fighting", foe, shoots(s, p) && c->age < AGE_CITY ? "bow" : WEAPON[c->age].name); else if (c->enemy >= 0 && s->lotOf[(int)p->x] && s->lots[s->lotOf[(int)p->x] - 1].clan == c->enemy) snprintf(d, n, "Raiding the enemy's town"); else snprintf(d, n, c->attacker || c->warTime >= 2400 ? "Marching to war" : "Guarding the town"); }
    else switch (p->job) {
    case FETCH: snprintf(d, n, "Off to fetch material"); break;
    case DIG: if (p->count) { matName(m, p->load); snprintf(d, n, "Gathering %s", m); } else snprintf(d, n, "Looking for material"); break;
    case HAUL: matName(m, p->load); snprintf(d, n, "Carrying %d %s to the site", p->count, m); break;
    case BUILD: { static const char *const W[AGE_COUNT] = {"Pitching a tent", "Building a hut", "Building a house", "Building an apartment block", "Building a tower", "Building a skyscraper"}; snprintf(d, n, "%s", W[p->lot && p->lot <= s->nlots ? s->lots[p->lot - 1].stage : 0]); break; }
    case HOME: snprintf(d, n, c->enemy >= 0 ? "Running for shelter" : "Walking home"); break;
    case ENTER: snprintf(d, n, "Going inside"); break;
    case INSIDE: snprintf(d, n, c->enemy >= 0 ? "Sheltering at home" : "At home"); break;
    case FLEE: snprintf(d, n, "Running away"); break;
    case DOUSE: snprintf(d, n, "Fighting a fire"); break;
    case TRADE: snprintf(d, n, "Off to trade for material"); break;
    case MOVE: snprintf(d, n, "Leaving to found a new home"); break;
    case FIGHT: snprintf(d, n, "In a fist fight with %s", foe ? foe : "somebody"); break;
    case ACT: switch (p->act) {
        case DANCE: snprintf(d, n, "Dancing"); break;
        case MOURN: snprintf(d, n, "Mourning at a grave"); break;
        case WAVE: snprintf(d, n, "Waving at you"); break;
        case TALK: snprintf(d, n, "Chatting with %s", foe ? foe : "a friend"); break;
        case PLAY: snprintf(d, n, "Playing tag with %s", foe ? foe : "a friend"); break;
        case SIT: snprintf(d, n, "Warming up by the fire"); break;
        case GAZE: snprintf(d, n, "Looking at the stars"); break;
        default: snprintf(d, n, "Surrendering"); break;
        } break;
    default: snprintf(d, n, c->mood == TOWN_HUNGRY ? "Waiting for material" : p->timer > 0 ? "Taking a break" : "Strolling about");
    }
    return true;
}
