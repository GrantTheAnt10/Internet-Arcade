// The towns people build. Included by sand.c, followed by people.inc (the people themselves, their clans and their wars),
// townsave.inc and folkart.inc.
//
// People are not cells: they stand in front of the grid, take cells out of it and put them back as buildings. Each
// building owns a strip of columns (a lot) and has a blueprint. s->plan holds the blueprints cell by cell, so building,
// repairs and turning a tent into a hut, a house and a tower are all one job: make the cells match the plan.
// Coordinates here count the border, like debris: 1..w and 1..h. Rows grow downward.

#define LOT 23              // columns per building
#define FOOT 26             // deepest foundation, in rows
#define SOLID 9             // foundations deeper than this stand on stilts
#define UNEVEN 6            // how far below its floor the ground may be when a building is started
#define GROWN 1500          // ticks until a child is an adult of 16
#define YEAR 600            // ticks per year after that
#define CLIMB 90            // highest wall people will climb
#define TOWN_MARGIN 14      // rows kept free above the tallest tower
#define HIGH_CREW 8         // people of a clan on very long ladders at a time
#define RUIN SAND_CLANS     // owner of a lot nobody lives on

enum { P_NONE, P_WALL, P_ROOF, P_GLASS, P_DOOR, P_FOOT, P_CLOTH, P_TRIM };      // low 3 bits of a plan byte; the rest numbers the window
enum { IDLE, FETCH, DIG, HAUL, BUILD, HOME, INSIDE, FLEE, MOVE, FIGHT, MARCH, ACT, TRADE, ENTER, DOUSE };
#define DOOR_OPEN 16        // ticks a door takes to open
#define VEIL 14             // ticks it takes to step through it
enum { DANCE, MOURN, WAVE, TALK, PLAY, SIT, GAZE, YIELD, ACTS };
enum { HOTHEAD, BRAVE, COWARD, KIND, LAZY, DILIGENT, BUILDER, JOKER, TRAITS };
enum { HEART, GHOST, ANGER, STAR, NOTE, SPEECH, TEAR, SPARK, RING, SKULL };

static void tell(Sand *s, int kind, int clan, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static const char *clanName(const Clan *c, char *out);
static const char *nameOf(const Folk *p);
static Folk *someone(Sand *s, int clan);
static void celebrate(Sand *s, int clan, int ticks);
static void comeOut(Sand *s, Folk *p);

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------- blueprints ---------- */
static uint8_t tentCell(const Lot *b, int dx, int up) {         // the fire beside it is only drawn
    int d = abs((b->look & 1 ? 22 - dx : dx) - 8);
    if (up > 8 || d * 8 > 64 - up * 7) return P_NONE;
    return up < 5 && d <= (up < 4) ? P_DOOR : P_CLOTH;
}
static uint8_t hutCell(const Lot *b, int dx, int up) {
    int c = b->look & 1 ? 11 - dx : dx - 11, d = abs(c);
    if (up >= 5) { int r = up - 5; return r < 7 && d * 4 <= 32 - r * 5 ? P_ROOF : P_NONE; }
    if (d > 5) return P_NONE;
    if (c >= -3 && c <= -1) return P_DOOR;
    return c >= 2 && c <= 3 && (up == 2 || up == 3) ? P_GLASS | 1 << 3 : P_WALL;
}
static uint8_t houseCell(const Lot *b, int dx, int up) {
    int c = b->look & 1 ? 11 - dx : dx - 11, d = abs(c), eaves = b->look & 2 ? 15 : 8;
    if (up >= eaves) {
        int r = up - eaves;
        if (d * 2 <= 16 - 3 * r) return P_ROOF;
        return c >= 4 && c <= 5 && r < 5 ? P_WALL : P_NONE;     // chimney
    }
    if (d > 6) return P_NONE;
    if (up < 6 && c >= -4 && c <= -2) return P_DOOR;
    if (up >= 3 && up < 6 && c >= 1 && c <= 4) return P_GLASS | 1 << 3;
    if (up >= 9 && up < 13 && d >= 2 && d <= 4) return (uint8_t)(P_GLASS | (c < 0 ? 2 : 3) << 3);
    return P_WALL;
}
static uint8_t towerCell(const Lot *b, int dx, int up) {
    int d = abs(dx - 11), f = up / 8, r = up % 8, style = (b->look >> 2) % 3, step = 6 + (b->look >> 4 & 3) * 2;
    int half = f < step ? 11 : f < step * 2 ? 8 : 5;            // towers get slimmer on the way up
    if (up > b->floors * 8 || d > half) return P_NONE;
    if (f == 0 && r < 6) return d <= 2 ? P_DOOR : r && d >= 4 && d <= 9 ? (uint8_t)(P_GLASS | (dx < 11 ? 1 : 2) << 3) : P_WALL;
    if (b->stage == AGE_FUTURE && (d == half || (r == 7 && f % 5 == 4))) return P_TRIM;
    if (r < 2 || r == 7 || d == half) return P_WALL;
    bool pane = style == 0 ? d % 3 != 2 : style == 1 ? d % 4 < 2 : d != 6;
    if (!pane) return P_WALL;
    int bay = style == 0 ? (d + 1) / 3 : style == 1 ? (d + 2) / 4 : d > 6;
    return (uint8_t)(P_GLASS | (hash((uint32_t)(b->look * 977 + f * 131 + bay * 7 + (bay && dx < 11))) & 31) << 3);
}
static uint8_t planCell(const Lot *b, int dx, int up) { return b->floors ? towerCell(b, dx, up) : b->stage == AGE_CAMP ? tentCell(b, dx, up) : b->stage == AGE_VILLAGE ? hutCell(b, dx, up) : houseCell(b, dx, up); }
static int lotTop(const Lot *b) { return b->base - (b->floors ? b->floors * 8 : 22); }
static bool footed(const Lot *b, int dx) { return b->floors ? true : b->stage == AGE_CAMP ? abs((b->look & 1 ? 22 - dx : dx) - 8) <= 8 : abs(dx - 11) <= 6; }

// The deepest row people may dig in each column: the ground slopes away from every building no steeper than loose sand
// lies, or the hill under somebody's house would slide into the quarry. Hungry towns take that risk.
static void digLines(Sand *s) {
    for (int x = 1; x <= s->w; x++) {
        s->dig[x] = (int16_t)s->h; s->level0[x] = (int16_t)s->h; s->near[x] = 0; s->owner[x] = 0; int near = 9999;
        for (int k = 0; k < s->nlots; k++) {
            const Lot *b = &s->lots[k]; int d = x < b->x ? b->x - x : x >= b->x + LOT ? x - b->x - LOT + 1 : 0;
            int r = b->base + (d > 8 ? d - 8 : 0); if (!s->desperate && r < s->dig[x]) s->dig[x] = (int16_t)r;
            if (d >= near) continue;
            near = d; s->level0[x] = b->base; s->near[x] = (int16_t)d; if (s->desperate) s->dig[x] = (int16_t)(r > s->h ? s->h : r);
            s->owner[x] = d < 16 && b->clan < RUIN ? b->clan + 1 : 0;
        }
    }
}
static void drawPlan(Sand *s, const Lot *b, bool erase) {       // foundations are marked by inspect()
    for (int x = b->x; x < b->x + LOT; x++) {
        for (int y = 1; y <= b->base + FOOT && y <= s->h; y++) s->plan[y * s->stride + x] = !erase && y <= b->base ? planCell(b, x - b->x, b->base - y) : P_NONE;
        s->lotOf[x] = (uint8_t)(erase ? 0 : b - s->lots + 1);
    }
}

static inline bool openType(int t) { return MAT[t].cls == NONE || MAT[t].cls == GASEOUS; }
static inline bool solidPlan(int p) { return p == P_WALL || p == P_ROOF || p == P_CLOTH || p == P_TRIM; }
static inline bool fits(int plan, int t) {
    switch (plan & 7) {
    case P_WALL: case P_ROOF: case P_CLOTH: case P_TRIM: return MAT[t].cls == STATIC && t != M_VIRUS;
    case P_GLASS: return t == M_GLASS || t == M_ICE;
    case P_FOOT: return MAT[t].cls == STATIC || (MAT[t].cls == POWDER && t != M_VIRUS);
    case P_DOOR: return openType(t);
    }
    return true;
}
static inline bool built(const Sand *s, int i) {
    int p = s->plan[i] & 7; return p && p != P_DOOR && p != P_FOOT && MAT[s->cells[i].type].cls == STATIC && fits(p, s->cells[i].type);
}
// Something people stand on or bump into. They pass in front of buildings, and falling grains do not count.
static inline bool firm(const Sand *s, int x, int y) {
    int i = y * s->stride + x, c = cls(s, i);
    return (c == STATIC && !built(s, i)) || (c == POWDER && !s->cells[i].vel);
}

/* ---------- materials ---------- */
static int rawOf(const Cell *c) {       // what a cell is once it is in somebody's hands, 0 = cannot be carried
    switch (c->type) {
    case M_SAND: case M_STONE: case M_BRICK: case M_GUNPOWDER: case M_ICE: case M_SNOW: case M_WOOD: case M_COAL:
    case M_METAL: case M_GLASS: case M_SALT: case M_ASH: case M_TNT: case M_GRAVEL:
    case M_MAHOGANY: case M_BIRCH: case M_SAWDUST: case M_SOIL: case M_CEMENT: case M_GOLD: return c->type;
    case M_PLANT: case M_FUSE: case M_BAMBOO: return M_WOOD;
    case M_BLOCK: return blockOf(c->aux);
    }
    return 0;
}
static bool glassy(int raw) { return raw == M_GLASS || raw == M_SAND || raw == M_ICE || raw == M_SNOW; }
static bool deadly(int t) { return t == M_LAVA || t == M_MOLTEN_GLASS || t == M_MOLTEN_METAL || t == M_ACID || t == M_CRYO || t == M_VIRUS; }

static bool ripe(const Sand *s, int x, int y) {         // free for the taking
    if (x < 1 || y < 1 || x > s->w || y > s->h) return false;
    int i = y * s->stride + x, p = s->plan[i]; const Cell *c = &s->cells[i];
    if (!rawOf(c) || (MAT[c->type].fuel && c->aux) || s->temp[i] > 90 || s->temp[i] < -60) return false;
    if (p) return (p & 7) != P_FOOT && !fits(p, c->type);
    return y <= s->dig[x];
}
static void lay(Sand *s, int i, int raw, int plan) {
    int t = raw;
    if (raw == M_SNOW) t = M_ICE;
    else if ((plan & 7) == P_GLASS && raw != M_ICE) t = M_GLASS;
    else if (MAT[raw].cls == POWDER) t = M_BLOCK;
    put(s, i, t); if (t == M_BLOCK) s->cells[i].aux = (uint8_t)raw;
    s->temp[i] = resting(t);
}


/* ---------- lots ---------- */
static void inspect(Sand *s, Lot *b) {                  // count what is still missing
    b->walls = b->glass = b->low = b->lowGlass = b->have = b->want = 0; b->gap = FOOT;
    for (int x = b->x; x < b->x + LOT; x++) {           // foundation: solid where it is shallow, stilts down a deep hole, nothing over an abyss
        int dx = x - b->x, deep = 0; if (!footed(b, dx)) continue;
        while (deep < FOOT && b->base + deep < s->h && !fits(P_FOOT, s->cells[(b->base + deep + 1) * s->stride + x].type)) deep++;
        if (deep < b->gap) b->gap = (int16_t)deep;
        bool fill = deep < FOOT && (deep <= SOLID || dx % 7 < 2);
        for (int y = b->base + 1; y <= b->base + FOOT && y <= s->h; y++) { int k = y - b->base; s->plan[y * s->stride + x] = k <= SOLID || dx % 7 < 2 ? (fill || k > deep ? P_FOOT : P_NONE) : P_NONE; }
        if (deep && fill) { b->walls += deep; if (b->base + deep > b->low) b->low = (int16_t)(b->base + deep); }
    }
    int floor = 0, gaps = 0, all = 0; bool rising = true; b->up = 0;
    for (int y = b->base; y >= b->top; y--) {
        const uint8_t *plan = s->plan + y * s->stride + b->x; const Cell *c = s->cells + y * s->stride + b->x;
        for (int x = 0; x < LOT; x++) {
            int p = plan[x] & 7; if (!solidPlan(p) && p != P_GLASS) continue;
            b->want++; all++;
            if (fits(p, c[x].type)) b->have++;
            else if (p == P_GLASS) { b->glass++; if (!b->lowGlass) b->lowGlass = (int16_t)y; }
            else { b->walls++; gaps++; if (!b->low) b->low = (int16_t)y; }
        }
        if ((b->base - y) % 8 == 7) { if (rising && gaps * 4 < all) b->up = (uint8_t)++floor; else rising = false; gaps = all = 0; }     // a floor with a few holes is still a floor
    }
    if (!b->walls && !b->done) { b->done = true; b->keep = 0; s->ev.built++; }
}
static int homes(const Lot *b) {
    static const uint8_t ROOMS[3] = {3, 4, 6};
    int now = b->floors ? (b->up > b->floors ? b->floors : b->up) * 2 : b->walls && (!b->done || b->have * 4 < b->want * 3) ? 0 : ROOMS[b->stage > 2 ? 2 : b->stage];
    return now > b->keep ? now : b->keep;
}

static int gapInRow(Sand *s, const Lot *b, int y, bool pane) {
    int start = (int)(rnd(s) >> 8) % LOT;
    for (int k = 0; k < LOT; k++) {
        int x = b->x + (start + k) % LOT, i = y * s->stride + x, p = s->plan[i] & 7;
        if (pane ? p != P_GLASS : !solidPlan(p) && p != P_FOOT) continue;
        if (fits(p, s->cells[i].type) || (pane && MAT[s->cells[i].type].cls == STATIC)) continue;
        return i;
    }
    return 0;
}
// Fit one carried cell into the lowest gap it is good for. Returns false when the building has no use for it.
static bool fitOne(Sand *s, Lot *b, Folk *p) {
    bool pane = glassy(p->load) && b->glass > 0 && b->lowGlass && (p->load == M_GLASS || !b->walls || b->lowGlass > b->low + 9);
    int i = 0;
    if (pane) { for (int y = b->lowGlass; y >= b->top && !i; y--) { b->lowGlass = (int16_t)y; i = gapInRow(s, b, y, true); } if (!i) { b->glass = 0; pane = false; } }
    if (!i && b->low) { for (int y = b->low; y >= b->top && !i; y--) { b->low = (int16_t)y; i = gapInRow(s, b, y, false); } if (!i) b->walls = 0; }
    if (!i) return false;
    int raw = p->load, sitting = rawOf(&s->cells[i]);
    if (sitting && MAT[s->cells[i].type].cls == POWDER) raw = sitting; else p->count--;     // use the grain already lying there
    lay(s, i, raw, s->plan[i]); b->theme = (uint8_t)raw;
    if (pane) b->glass--; else if (--b->walls <= 0) inspect(s, b);
    b->hookX = (int16_t)(i % s->stride); b->hook = 150;
    return true;
}

// What a piece of a wall is once it has come loose: burning things go on burning, windows break, metal stays metal.
static void fall(Sand *s, int i) {
    Cell *c = &s->cells[i]; const bool alight = MAT[c->type].fuel && c->aux; int raw = rawOf(c); if (!raw) raw = c->type;
    c->type = (uint8_t)(MAT[raw].cls == POWDER || raw == M_METAL || raw == M_GOLD || raw == M_TNT ? raw : raw == M_GLASS ? M_SAND : raw == M_ICE ? M_SNOW : MAT[raw].fuel ? M_COAL : M_GRAVEL);
    c->aux = 0; if (alight) ignite(s, i);
    fling(s, i, frnd(s) * .4f - .2f, 0);
}
// A damaged building: whatever no longer hangs together with the ground comes down, and so does everything above a floor
// that has lost most of its walls, unless it is still being built or enlarged: that has holes for other reasons.
static bool settle(Sand *s, const Lot *b) {
    uint8_t held[512 * LOT]; const int rows = b->base - b->top + 1;       // 60 floors at most, see maxFloors()
    if (rows > 512) return false;
    int weak = rows; bool fell = false, more = true;
#define PIECE(x, up) (built(s, (b->base - (up)) * s->stride + b->x + (x)))
#define HARD(x, up) (cls(s, (b->base - (up)) * s->stride + b->x + (x)) == STATIC)       // parts of the old house carry the new one
    memset(held, 0, (size_t)(rows * LOT));
    for (int up = 0; up < rows; up++) {
        int want = 0, have = 0;
        for (int x = 0; x < LOT; x++) {
            int p = s->plan[(b->base - up) * s->stride + b->x + x] & 7; if (solidPlan(p)) { want++; have += PIECE(x, up); }        // windows carry nothing, and many towns have none
            int q = b->base - up + 1 > s->h ? 0 : s->plan[(b->base - up + 1) * s->stride + b->x + x] & 7;
            if (HARD(x, up) && !solidPlan(q) && q != P_GLASS && firm(s, b->x + x, b->base - up + 1)) held[up * LOT + x] = 1;       // stands on something that is not part of the building
        }
        if (b->done && have * 3 < want) { weak = up; break; }
    }
    while (more) {
        more = false;
        for (int pass = 0; pass < 2; pass++) for (int n = 0; n < weak * LOT; n++) {
            int q = pass ? weak * LOT - 1 - n : n, x = q % LOT, up = q / LOT; if (held[q] || !HARD(x, up)) continue;
            for (int dy = -1; dy <= 1 && !held[q]; dy++) for (int dx = -1; dx <= 1; dx++) if (x + dx >= 0 && x + dx < LOT && up + dy >= 0 && up + dy < weak && held[(up + dy) * LOT + x + dx]) { held[q] = 1; more = true; break; }
        }
    }
    for (int up = 0; up < rows && s->ndebris < MAX_DEBRIS * 3 / 4; up++) for (int x = 0; x < LOT; x++) if ((up >= weak || (up < weak && !held[up * LOT + x])) && PIECE(x, up)) { fall(s, (b->base - up) * s->stride + b->x + x); fell = true; }
#undef PIECE
#undef HARD
    return fell;
}
static void removeLot(Sand *s, int k) {
    drawPlan(s, &s->lots[k], true); s->nlots--;
    memmove(&s->lots[k], &s->lots[k + 1], (size_t)(s->nlots - k) * sizeof(Lot));
    for (int x = 1; x <= s->w; x++) if (s->lotOf[x] > k + 1) s->lotOf[x]--;
    for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->lot == k + 1) { p->lot = 0; if (p->job < FLEE) p->job = IDLE; } else if (p->lot > k + 1) p->lot--; }
    digLines(s);
}
static bool adrift(const Sand *s, const Lot *b) { return s->street[b->x + LOT / 2] > b->base + FOOT - 8; }    // the ground is gone
static void collapse(Sand *s, int k) {                  // what hangs in the air comes down, for somebody to use again
    const Lot *b = &s->lots[k]; int full = MAX_DEBRIS * 3 / 4;
    for (int y = b->base + FOOT < s->h ? b->base + FOOT : s->h; y >= b->top && s->ndebris < full; y--) for (int x = b->x; x < b->x + LOT; x++) {
        int i = y * s->stride + x, p = s->plan[i] & 7; if (p && MAT[s->cells[i].type].cls == STATIC && fits(p, s->cells[i].type)) fall(s, i);
    }
    removeLot(s, k);
}
static void replan(Sand *s, Lot *b, int stage, int floors) {
    int keep = b->want ? homes(b) : 0; b->stage = (uint8_t)stage; b->floors = (uint8_t)floors; b->top = (int16_t)lotTop(b); b->done = false; b->keep = (uint8_t)keep;
    drawPlan(s, b, false); inspect(s, b);
}
/* ---------- getting about ---------- */
static bool roomAt(const Sand *s, int x, int y) {
    for (int k = 0; k < 4; k++) if (y - k < 1 || firm(s, x, y - k)) return false;
    return true;
}
static int landing(const Sand *s, int x, int y, uint8_t *wet) {     // where you end up stepping off at row y, 0 = do not
    *wet = 0;
    while (y > 3 && cls(s, (y - 2) * s->stride + x) == LIQUID) y--;
    for (int k = 0; k <= CLIMB && y <= s->h; k++, y++) {
        int i = y * s->stride + x;
        if (deadly(s->cells[i].type) || deadly(s->cells[i + s->stride].type)) return 0;
        if (cls(s, i) == LIQUID && cls(s, i - s->stride) == LIQUID) { *wet = 1; return y; }
        if (firm(s, x, y + 1)) return y;
    }
    return 0;
}
// Everywhere somebody at (px, py) can walk or climb to: the columns s->lo..s->hi, with the row their feet would be on
// in street[].
static void survey(Sand *s, int px, int py) {
    uint8_t wet = 0; int y0 = landing(s, px, py, &wet); if (!y0) y0 = py;
    s->street[px] = (int16_t)y0; s->wet[px] = wet; s->lo = s->hi = px;
    for (int d = -1; d <= 1; d += 2) for (int x = px, y = y0;;) {
        int cx = x + d, ny = 0;
        if (cx < 1 || cx > s->w) break;
        for (int up = 0; up <= CLIMB && y - up > 3; up++) {
            if (up && firm(s, x, y - up - 3)) break;                // no headroom to climb any higher on this side
            if (roomAt(s, cx, y - up)) { ny = landing(s, cx, y - up, &wet); break; }
        }
        if (!ny) break;
        x = cx; y = ny; s->street[x] = (int16_t)y; s->wet[x] = wet;
        if (d < 0) s->lo = x; else s->hi = x;
    }
}
// The first solid thing overhead (0 = open sky), refreshed a strip at a time; nobody minds if it is a second old.
static void lookUp(Sand *s) {
    int x0 = s->sweep + 1, x1 = x0 + 15 > s->w ? s->w : x0 + 15, left = x1 - x0 + 1, low = 0; s->sweep = x1 >= s->w ? 0 : x1;
    for (int x = x0; x <= x1; x++) { s->above[x] = 0; if (s->street[x] > low) low = s->street[x]; }
    for (int y = low - 4; y >= 1 && left; y--) for (int x = x0; x <= x1; x++)
        if (!s->above[x] && y < s->street[x] - 3 && !isOpen(s, y * s->stride + x) && firm(s, x, y)) { s->above[x] = (int16_t)y; left--; }
}

/* ---------- town planning ---------- */
static int slots(const Sand *s) { return s->w / (LOT + 2); }
static int alive(const Sand *s) { int n = 0; for (int k = 0; k < SAND_CLANS; k++) n += s->clans[k].used; return n; }
// How many buildings a clan may claim. Somebody on their own leaves space for whoever turns up later.
static int mostLots(const Sand *s) { int n = alive(s), m = n < 2 ? slots(s) * 6 / 10 : slots(s) / n; return m < 2 ? 2 : m; }

static bool foundLot(Sand *s, int clan, int near) {
    if (s->nlots >= MAX_LOTS) return false;
    int best = 0, bestBase = 0; float cost = 1e9f; bool first = !s->clans[clan].lots;
    for (int tries = 0; tries < 2 && !best; tries++) for (int x0 = s->lo; x0 + LOT - 1 <= s->hi; x0++) {
        int hi = 9999, lo = 0, sum = 0, room = 40; bool ok = true;
        if ((x0 > 2 && s->lotOf[x0 - 2]) || s->lotOf[x0]) continue;
        for (int x = x0 - 2; x < x0 + LOT + 2 && ok; x++) if (x >= 1 && x <= s->w && s->lotOf[x]) ok = false;
        for (int x = x0; x < x0 + LOT && ok; x++) { int y = s->street[x]; if (s->wet[x]) ok = false; sum += y; if (y < hi) hi = y; if (y > lo) lo = y; }
        if (!ok || lo - hi > (!tries ? 9 : !first ? 14 : 34)) continue;
        int base = tries ? lo - 1 : sum / LOT; if (base < lo - UNEVEN + 1) base = lo - UNEVEN + 1;
        if (base < 26) continue;
        for (int y = base; y > base - 24 && ok; y -= 3) for (int x = x0; x < x0 + LOT; x += 3) { int t = s->cells[y * s->stride + x].type; if (t == M_CLONER || t == M_DRAIN || deadly(t)) ok = false; }
        for (int k = 0; k < s->nlots; k++) { int d = abs(s->lots[k].x - x0) - LOT; if (s->lots[k].clan != clan && d < room) room = d; }     // good fences
        float c = (float)abs(x0 + LOT / 2 - near) + 4 * (float)(lo - hi) + 2 * (float)(40 - room);
        if (ok && c < cost) { cost = c; best = x0; bestBase = base; }
    }
    if (!best) return false;
    int age = s->clans[clan].age; Lot *b = &s->lots[s->nlots++]; s->clans[clan].lots++;
    *b = (Lot){.x = (int16_t)best, .base = (int16_t)bestBase, .clan = (uint8_t)clan, .look = (uint8_t)(rnd(s) >> 9)};
    replan(s, b, age > AGE_TOWN ? AGE_TOWN : age, 0); digLines(s);
    return true;
}
static int maxFloors(const Lot *b) { int f = (b->base - TOWN_MARGIN) / 8; return f > 60 ? 60 : f; }
// What the k-th oldest of n buildings should be. The edge of town is always one age behind the centre.
static int wantedStage(const Lot *b, int k, int n, int age) { int st = age <= AGE_TOWN || k * 5 < n * 3 + 1 ? age : age - 1; return st > AGE_TOWN && maxFloors(b) < 3 ? AGE_TOWN : st; }
static int wantedFloors(const Lot *b, int stage, int extra) {
    int f = stage <= AGE_TOWN ? 0 : stage == AGE_CITY ? 3 + b->look % 3 : stage == AGE_METROPOLIS ? 7 + b->look % 6 : 15 + b->look % 9 + extra, most = maxFloors(b);
    return f > most ? most : f;
}

static bool trading(const Clan *c) { return c->poor > 1800; }
static const int SINCE[AGE_COUNT] = {0, 1200, 4500, 12000, 21600, 39600}, HANDS[AGE_COUNT] = {0, 4, 7, 12, 20, 30};     // ticks and people an age asks for
static void nextAge(Sand *s, int k) {
    static const char *HOW[AGE_COUNT] = {"", "raises the first real roof", "invents the brick oven", "draws up the first tower block", "builds the first elevator", "switches on the neon"};
    Clan *c = &s->clans[k]; char n[24]; const Folk *p = someone(s, k); c->age++; c->extra = 0;
    if (p) tell(s, NEWS_AGE, k, "%s of the %s %s: %s age!", nameOf(p), clanName(c, n), HOW[c->age], sand_age_name(c->age));
    celebrate(s, k, 260);
}
// All plans are finished: move on to the next age, bring the buildings up to it, or add one at the edge of town.
static int grow(Sand *s, int who, const int *list, int n, bool supply) {
    Clan *c = &s->clans[who];
    if (!n) return foundLot(s, who, c->homeX) ? TOWN_BUILDING : TOWN_NO_ROOM;
    if (!supply) return TOWN_HUNGRY;
    int limit = 1 + c->pop / 9, changed = 0, mid = 0, room = 0;
    for (int k = 0; k < n; k++) { mid += s->lots[list[k]].x + LOT / 2; room += homes(&s->lots[list[k]]); }
    for (int k = 0; k < n && changed < limit; k++) {
        Lot *b = &s->lots[list[k]]; int st = wantedStage(b, k, n, c->age), f = wantedFloors(b, st, k * 5 < n * 3 + 1 ? c->extra : 0);
        if (st < b->stage || (st == b->stage && f <= b->floors)) continue;
        replan(s, b, st, f > b->floors ? f : b->floors); changed++;
    }
    int need = HANDS[c->age < AGE_FUTURE ? c->age + 1 : 0]; if (need > room * 3 / 4) need = room * 3 / 4;
    if (!changed && c->age < AGE_FUTURE && c->time >= SINCE[c->age + 1] && c->pop >= need && c->enemy < 0) { nextAge(s, who); return TOWN_BUILDING; }
    if (n < mostLots(s) && (n < 2 + c->age || c->pop * 10 >= room * 7) && foundLot(s, who, mid / n)) changed++;
    if (changed) return TOWN_BUILDING;
    if (c->age < AGE_FUTURE) return TOWN_SETTLING;
    if (c->extra >= 40) return TOWN_FINISHED;
    c->extra += 2; return TOWN_SETTLING;
}

static bool idle(const Folk *p) { return (p->job == IDLE || p->job == HOME || p->job == INSIDE || (p->job == ACT && p->act != YIELD && p->act != MOURN)) && !p->warrior && !p->mine && !p->air && !p->ladder && !p->climb && p->age >= GROWN && !p->rest; }
static int armful(const Sand *s, const Folk *p) { int n = 8 + s->clans[p->clan].age * 2; return p->trait == DILIGENT ? n + 4 : n; }

static void assign(Sand *s, int who) {
    Clan *c = &s->clans[who]; Folk *a = NULL;
    if (c->nap) { c->nap--; return; }
    if (c->party) return;
    for (int k = 0; k < s->nfolk && !a; k++) { int q = (c->turn + k) % s->nfolk; if (s->folk[q].clan == who && idle(&s->folk[q])) { a = &s->folk[q]; c->turn = q + 1; } }
    if (!a) { c->nap = 2; return; }
    survey(s, (int)a->x, (int)a->y); if (!c->lots && !c->homeX) c->homeX = (int)a->x;
    int list[MAX_LOTS], n = 0, walls[MAX_LOTS], panes[MAX_LOTS];
    for (int k = 0; k < s->nlots; k++) {
        Lot *b = &s->lots[k]; int m = b->x + LOT / 2;
        if (m < s->lo) m = s->lo;
        if (m > s->hi) m = s->hi;
        if (b->hurt || b->clan != who || m < b->x || m >= b->x + LOT) continue;             // any part within reach will do: rubble may block the rest
        if (adrift(s, b) || s->street[m] < b->base - 40) continue;
        walls[n] = b->walls; panes[n] = b->glass; list[n++] = k;
    }
    // what is already on its way
    memset(s->claims, 0, (size_t)s->stride * 2);
    for (int q = 0; q < s->nfolk; q++) {
        const Folk *p = &s->folk[q]; if (p->job < FETCH || p->job > BUILD) continue;
        int cells = p->job >= HAUL ? p->count : armful(s, p);
        if (p->clan == who) for (int k = 0; k < n; k++) if (list[k] == p->lot - 1) { if (p->pane) panes[k] -= cells; else walls[k] -= cells; }
        if (p->job <= DIG) for (int x = p->tx - 2; x <= p->tx + 2; x++) if (x >= 1 && x <= s->w) s->claims[x]++;
    }
    // the best thing to take in each column, for walls and for windows
    int supply = 0, sand = 0, aloft = 0;
#define ALOFT(p) (((p)->foot ? (p)->foot : (int)(p)->y) - (p)->ty > 40)
    for (int q = 0; q < s->nfolk; q++) { const Folk *p = &s->folk[q]; aloft += p->clan == who && (p->job == FETCH || p->job == DIG) && ALOFT(p); }
#undef ALOFT
    for (int x = s->lo; x <= s->hi; x++) {
        s->pickY[x] = 0; int cost = 9999;
        for (int q = 0; q < 2; q++) {
            int y = q ? s->above[x] : s->street[x] + 1; if (!y || (q && y >= s->street[x] - 3) || (!q && s->wet[x]) || !ripe(s, x, y)) continue;
            if (q && aloft >= HIGH_CREW && s->street[x] - y > 40) { supply++; continue; }      // enough people up there already
            int k = q ? (s->street[x] - y) * 3 / 4 : s->nlots && y > s->level0[x] ? 70 + (s->near[x] < 60 ? (60 - s->near[x]) * 2 : 0) : 0;     // quarry well out of town
            if (k < cost) { cost = k; s->pickY[x] = (int16_t)y; }
        }
        if (!s->pickY[x]) continue;
        if (s->owner[x] && s->owner[x] != who + 1) cost += 90;      // theirs, but who is looking
        s->pickCost[x] = (int16_t)(cost + s->claims[x] * 12 + s->shun[x]); supply++; sand += glassy(rawOf(&s->cells[s->pickY[x] * s->stride + x]));
    }
    int wanted = 0, given = 0, crew = 0, most = 8 + s->w / 24;      // a street full of builders helps nobody
    for (int q = 0; q < s->nfolk; q++) crew += s->folk[q].clan == who && s->folk[q].job >= FETCH && s->folk[q].job <= BUILD;
    for (int k = 0; k < n; k++) { int g = s->lots[list[k]].glass; wanted += s->lots[list[k]].walls + (sand && g > 8 ? g : 0); }
    for (int q = 0; q < s->nfolk && given + crew < most; q++) {
        Folk *p = &s->folk[(c->turn + q) % s->nfolk]; if (p->clan != who || !idle(p) || (p->trait == LAZY && p->timer > 0 && p->job == IDLE)) continue;
        int px = (int)p->x, bestK = -1, bestX = 0; float cost = 1e9f; bool pane = false;
        if (px < s->lo || px > s->hi || abs((int)p->y - s->street[px]) > 6) continue;
        if (p->count) {                                 // hands full: find somebody who can use it
            for (int k = 0; k < n; k++) { const Lot *b = &s->lots[list[k]]; if (b->walls <= 0 && !(glassy(p->load) && b->glass > 0)) continue; float d = (float)abs(b->x + LOT / 2 - px); if (d < cost) { cost = d; bestK = k; } }
            if (bestK < 0) continue;
            p->pane = s->lots[list[bestK]].walls <= 0;
        } else {
            for (int k = 0, tried = 0; k < n && tried < 3; k++) for (int g = 0; g < 2; g++) {
                if ((g ? panes[k] : walls[k]) <= 0 || (g && !sand)) continue;
                if (g && walls[k] > 0 && (rnd(s) & 512)) continue;
                const Lot *b = &s->lots[list[k]]; int m = b->x + LOT / 2; tried++;
                for (int x = s->lo; x <= s->hi; x++) {
                    if (!s->pickY[x] || (aloft >= HIGH_CREW && s->street[x] - s->pickY[x] > 40)) continue;
                    int raw = rawOf(&s->cells[s->pickY[x] * s->stride + x]); if (g && !glassy(raw)) continue;
                    float d = (float)(abs(px - x) + abs(x - m) + s->pickCost[x] - (!g && raw == b->theme ? 40 : 0) + (!g && raw == M_GLASS ? 60 : 0));
                    if (d < cost) { cost = d; bestK = k; bestX = x; pane = g; }
                }
            }
            if (bestK < 0) continue;
            if (pane) panes[bestK] -= armful(s, p); else walls[bestK] -= armful(s, p);
            for (int x = bestX - 2; x <= bestX + 2; x++) if (x >= s->lo && x <= s->hi) s->pickCost[x] += 12;
            p->pane = pane;
        }
        comeOut(s, p); p->lot = (uint8_t)(list[bestK] + 1);
        if (p->count) { p->job = HAUL; p->tx = (int16_t)(s->lots[list[bestK]].x + 2 + (int)(rnd(s) >> 8) % (LOT - 4)); }
        else { p->job = FETCH; p->tx = (int16_t)bestX; p->ty = s->pickY[bestX]; aloft += s->street[bestX] - p->ty > 40; }
        p->timer = (int16_t)(300 + abs(p->tx - px) * 5); given++;
    }
    c->bare = supply <= 4;
    if (wanted) c->mood = supply || given ? TOWN_BUILDING : TOWN_HUNGRY;
    else c->mood = grow(s, who, list, n, supply > 4 || trading(c));
    if (!given) c->nap = c->mood == TOWN_BUILDING ? 1 : 4;      // nothing to hand out: look again in a moment
}
