// People, and the town they build. Included by sand.c.
//
// People are not cells: they stand in front of the grid, take cells out of it and put them back as buildings. Each
// building owns a strip of columns (a lot) and has a blueprint. s->plan holds the blueprints cell by cell, so building,
// repairs and turning a house into a tower are all one job: make the cells match the plan.
// Coordinates here count the border, like debris: 1..w and 1..h. Rows grow downward.

#define LOT 23              // columns per building
#define FOOT 14             // deepest foundation, in rows
#define UNEVEN 6            // how far below its floor the ground may be when a building is started
#define GROWN 1500          // ticks until a child starts working
#define CLIMB 90            // highest wall people will climb
#define TOWN_MARGIN 14      // rows kept free above the tallest tower

enum { P_NONE, P_WALL, P_ROOF, P_GLASS, P_DOOR, P_FOOT };       // low 3 bits of a plan byte; the rest numbers the window
enum { IDLE, FETCH, DIG, HAUL, BUILD, HOME, INSIDE, FLEE };
enum { HEART, GHOST };

/* ---------- blueprints ---------- */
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
    if (r < 2 || r == 7 || d == half) return P_WALL;
    bool pane = style == 0 ? d % 3 != 2 : style == 1 ? d % 4 < 2 : d != 6;
    if (!pane) return P_WALL;
    int bay = style == 0 ? (d + 1) / 3 : style == 1 ? (d + 2) / 4 : d > 6;
    return (uint8_t)(P_GLASS | (hash((uint32_t)(b->look * 977 + f * 131 + bay * 7 + (bay && dx < 11))) & 31) << 3);
}
static int lotTop(const Lot *b) { return b->base - (b->floors ? b->floors * 8 : 22); }

// The deepest row people may dig in each column: the ground slopes away from town no steeper than loose sand lies.
static void digLines(Sand *s) {
    for (int x = 1; x <= s->w; x++) {
        s->dig[x] = (int16_t)s->h; s->level0[x] = (int16_t)s->h; s->near[x] = 0; int near = 9999;
        for (int k = 0; k < s->nlots; k++) {
            const Lot *b = &s->lots[k]; int d = x < b->x ? b->x - x : x >= b->x + LOT ? x - b->x - LOT + 1 : 0;
            if (d >= near) continue;
            near = d; s->level0[x] = b->base; s->near[x] = (int16_t)d; int r = b->base + (d > 8 ? d - 8 : 0); s->dig[x] = (int16_t)(r > s->h ? s->h : r);
        }
    }
}
static void drawPlan(Sand *s, const Lot *b, bool erase) {
    for (int x = b->x; x < b->x + LOT; x++) {
        for (int y = 1; y <= b->base + FOOT && y <= s->h; y++) {
            int up = b->base - y, dx = x - b->x, p = P_NONE;
            if (!erase) {
                if (up >= 0) p = b->floors ? towerCell(b, dx, up) : houseCell(b, dx, up);
                else if (b->floors || abs(dx - 11) <= 6) p = P_FOOT;
            }
            s->plan[y * s->stride + x] = (uint8_t)p;
        }
        s->lotOf[x] = (uint8_t)(erase ? 0 : b - s->lots + 1);
    }
}

static inline bool openType(int t) { return MAT[t].cls == NONE || MAT[t].cls == GASEOUS; }
static inline bool fits(int plan, int t) {
    switch (plan & 7) {
    case P_WALL: case P_ROOF: return MAT[t].cls == STATIC;
    case P_GLASS: return t == M_GLASS || t == M_ICE;
    case P_FOOT: return MAT[t].cls == STATIC || MAT[t].cls == POWDER;
    case P_DOOR: return openType(t);
    }
    return true;
}
static inline bool built(const Sand *s, int i) {
    int p = s->plan[i] & 7; return p >= P_WALL && p <= P_GLASS && MAT[s->cells[i].type].cls == STATIC && fits(p, s->cells[i].type);
}
// Something people stand on or bump into. They pass in front of buildings, and falling grains do not count.
static inline bool firm(const Sand *s, int x, int y) {
    int i = y * s->stride + x, c = cls(s, i);
    return (c == STATIC && !built(s, i)) || (c == POWDER && !s->cells[i].vel);
}

/* ---------- materials ---------- */
static int blockOf(int aux) { return aux < M_EDGE && MAT[aux].cls == POWDER ? aux : M_SAND; }
static int rawOf(const Cell *c) {       // what a cell is once it is in somebody's hands, 0 = cannot be carried
    switch (c->type) {
    case M_SAND: case M_STONE: case M_BRICK: case M_GUNPOWDER: case M_ICE: case M_SNOW: case M_WOOD: case M_COAL:
    case M_METAL: case M_GLASS: case M_SALT: case M_ASH: case M_TNT: case M_GRAVEL: return c->type;
    case M_PLANT: case M_FUSE: return M_WOOD;
    case M_BLOCK: return blockOf(c->aux);
    }
    return 0;
}
static bool glassy(int raw) { return raw == M_GLASS || raw == M_SAND || raw == M_ICE || raw == M_SNOW; }
static bool deadly(int t) { return t == M_LAVA || t == M_MOLTEN_GLASS || t == M_MOLTEN_METAL || t == M_ACID || t == M_CRYO; }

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
    b->walls = b->glass = b->low = b->lowGlass = b->have = 0;
    for (int x = b->x; x < b->x + LOT; x++) {           // foundation, only where there is ground to reach
        int deep = 0;
        for (int y = b->base + 1; y <= b->base + FOOT && y <= s->h; y++, deep++) if ((s->plan[y * s->stride + x] & 7) != P_FOOT || fits(P_FOOT, s->cells[y * s->stride + x].type)) break;
        if (deep && deep < FOOT) { b->walls += deep; if (b->base + deep > b->low) b->low = (int16_t)(b->base + deep); }
    }
    for (int y = b->base; y >= b->top; y--) for (int x = b->x; x < b->x + LOT; x++) {
        int i = y * s->stride + x, p = s->plan[i] & 7;
        if (p != P_WALL && p != P_ROOF && p != P_GLASS) continue;
        if (fits(p, s->cells[i].type)) b->have++;
        else if (p == P_GLASS) { b->glass++; if (!b->lowGlass) b->lowGlass = (int16_t)y; }
        else { b->walls++; if (!b->low) b->low = (int16_t)y; }
    }
    if (!b->walls && !b->done) { b->done = true; s->ev.built++; s->cheer = 150; }
}
static int floorsDone(const Lot *b) { return !b->floors ? 0 : !b->walls ? b->floors : b->low > b->base ? 0 : (b->base - b->low) / 8; }
static int homes(const Lot *b) { return b->floors ? floorsDone(b) * 2 : b->walls ? 0 : 4; }

static int gapInRow(Sand *s, const Lot *b, int y, bool pane) {
    int start = (int)(rnd(s) >> 8) % LOT;
    for (int k = 0; k < LOT; k++) {
        int x = b->x + (start + k) % LOT, i = y * s->stride + x, p = s->plan[i] & 7;
        if (pane ? p != P_GLASS : p != P_WALL && p != P_ROOF && p != P_FOOT) continue;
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
static void removeLot(Sand *s, int k) {
    drawPlan(s, &s->lots[k], true); s->nlots--;
    memmove(&s->lots[k], &s->lots[k + 1], (size_t)(s->nlots - k) * sizeof(Lot));
    for (int x = 1; x <= s->w; x++) if (s->lotOf[x] > k + 1) s->lotOf[x]--;
    for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->lot == k + 1) { p->lot = 0; p->job = IDLE; } else if (p->lot > k + 1) p->lot--; }
    digLines(s);
}
static void replan(Sand *s, Lot *b, int floors) {
    b->floors = (uint8_t)floors; b->top = (int16_t)lotTop(b); b->done = false;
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
// in street[] and the first solid thing overhead in above[] (0 = open sky).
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
    int left = s->hi - s->lo + 1, low = 0;
    for (int x = s->lo; x <= s->hi; x++) { s->above[x] = 0; if (s->street[x] > low) low = s->street[x]; }
    for (int y = low - 4; y >= 1 && left; y--) for (int x = s->lo; x <= s->hi; x++)
        if (!s->above[x] && y < s->street[x] - 3 && !isOpen(s, y * s->stride + x) && firm(s, x, y)) { s->above[x] = (int16_t)y; left--; }
}

/* ---------- town planning ---------- */
static bool foundLot(Sand *s, int near) {
    if (s->nlots >= MAX_LOTS) return false;
    int best = 0, bestBase = 0; float cost = 1e9f;
    for (int tries = 0; tries < 2 && !best; tries++) for (int x0 = s->lo; x0 + LOT - 1 <= s->hi; x0++) {
        int hi = 9999, lo = 0, sum = 0; bool ok = true;
        for (int x = x0 - 2; x < x0 + LOT + 2 && ok; x++) if (x >= 1 && x <= s->w && s->lotOf[x]) ok = false;
        for (int x = x0; x < x0 + LOT && ok; x++) { int y = s->street[x]; if (s->wet[x]) ok = false; sum += y; if (y < hi) hi = y; if (y > lo) lo = y; }
        if (!ok || lo - hi > (!tries ? 9 : s->nlots ? 14 : 34)) continue;
        int base = tries ? lo - 1 : sum / LOT; if (base < lo - UNEVEN + 1) base = lo - UNEVEN + 1;
        if (base < 40) continue;
        for (int y = base; y > base - 24 && ok; y -= 3) for (int x = x0; x < x0 + LOT; x += 3) { int t = s->cells[y * s->stride + x].type; if (t == M_CLONER || t == M_DRAIN || deadly(t)) ok = false; }
        float c = (float)abs(x0 + LOT / 2 - near) + 4 * (float)(lo - hi);
        if (ok && c < cost) { cost = c; best = x0; bestBase = base; }
    }
    if (!best) return false;
    Lot *b = &s->lots[s->nlots++];
    *b = (Lot){.x = (int16_t)best, .base = (int16_t)bestBase, .look = (uint8_t)(rnd(s) >> 9)};
    replan(s, b, 0); digLines(s);
    return true;
}
static int maxFloors(const Lot *b) { int f = (b->base - TOWN_MARGIN) / 8; return f > 60 ? 60 : f; }

// All plans are finished and there is material about: add a house at the edge of town and make the older buildings taller.
static int grow(Sand *s, const int *list, int n, bool supply) {
    if (!n) return foundLot(s, (s->lo + s->hi) / 2 > 0 ? s->folkX : 0) ? TOWN_BUILDING : TOWN_NO_ROOM;
    if (!supply) return TOWN_HUNGRY;
    if (s->nfolk < (s->era * 2 < 50 ? s->era * 2 : 50)) return TOWN_SETTLING;       // wait for more hands
    int mid = 0; for (int k = 0; k < n; k++) mid += s->lots[list[k]].x + LOT / 2; mid /= n;
    if (s->era < 200) s->era++;
    bool changed = n <= s->era && foundLot(s, mid);
    for (int k = 0; k < n; k++) {
        Lot *b = &s->lots[list[k]]; int age = s->era - k, want = age < 3 ? 0 : 3 + (age - 3) * 2 + b->look % 3, most = maxFloors(b);
        if (want > most) want = most;
        if (want > b->floors && want >= 3) { replan(s, b, want); changed = true; }
    }
    return changed ? TOWN_BUILDING : s->era < 40 ? TOWN_SETTLING : TOWN_FINISHED;
}

static bool idle(const Folk *p) { return (p->job == IDLE || p->job == HOME || p->job == INSIDE) && !p->air && !p->ladder && !p->climb && p->age >= GROWN && !p->rest; }
static int armful(const Sand *s) { return s->era > 16 ? 16 : 8 + s->era / 2; }

static void assign(Sand *s) {
    Folk *a = NULL;
    for (int k = 0; k < s->nfolk && !a; k++) { int q = (s->turn + k) % s->nfolk; if (idle(&s->folk[q])) { a = &s->folk[q]; s->turn = q + 1; } }
    if (!a) return;
    survey(s, (int)a->x, (int)a->y); s->folkX = (int)a->x;
    int list[MAX_LOTS], n = 0, walls[MAX_LOTS], panes[MAX_LOTS];
    for (int k = 0; k < s->nlots; k++) {
        Lot *b = &s->lots[k]; int m = b->x + LOT / 2;
        if (m < s->lo || m > s->hi) continue;
        if (s->street[m] > b->base + FOOT) { if (++b->adrift > 40) { removeLot(s, k); return; } continue; }     // the ground is gone
        b->adrift = 0; if (s->street[m] < b->base - 40) continue;
        walls[n] = b->walls; panes[n] = b->glass; list[n++] = k;
    }
    // what is already on its way
    memset(s->claims, 0, (size_t)s->stride * 2);
    for (int q = 0; q < s->nfolk; q++) {
        const Folk *p = &s->folk[q]; if (p->job < FETCH || p->job > BUILD) continue;
        int cells = p->job >= HAUL ? p->count : armful(s);
        for (int k = 0; k < n; k++) if (list[k] == p->lot - 1) { if (p->pane) panes[k] -= cells; else walls[k] -= cells; }
        if (p->job <= DIG) for (int x = p->tx - 2; x <= p->tx + 2; x++) if (x >= 1 && x <= s->w) s->claims[x]++;
    }
    // the best thing to take in each column, for walls and for windows
    int supply = 0, sand = 0;
    for (int x = s->lo; x <= s->hi; x++) {
        s->pickY[x] = 0; int cost = 9999;
        for (int q = 0; q < 2; q++) {
            int y = q ? s->above[x] : s->street[x] + 1; if (!y || (!q && s->wet[x]) || !ripe(s, x, y)) continue;
            int c = q ? (s->street[x] - y) * 3 / 4 : s->nlots && y > s->level0[x] ? 70 + (s->near[x] < 60 ? (60 - s->near[x]) * 2 : 0) : 0;     // quarry well out of town
            if (c < cost) { cost = c; s->pickY[x] = (int16_t)y; }
        }
        if (!s->pickY[x]) continue;
        s->pickCost[x] = (int16_t)(cost + s->claims[x] * 12 + s->shun[x]); supply++; sand += glassy(rawOf(&s->cells[s->pickY[x] * s->stride + x]));
    }
    int busy = 0, wanted = 0, given = 0;
    for (int k = 0; k < n; k++) wanted += s->lots[list[k]].walls + (sand ? s->lots[list[k]].glass : 0);
    for (int q = 0; q < s->nfolk && given < 16; q++) {
        Folk *p = &s->folk[(s->turn + q) % s->nfolk]; if (!idle(p)) continue;
        int px = (int)p->x, bestK = -1, bestX = 0; float cost = 1e9f; bool pane = false;
        if (px < s->lo || px > s->hi || abs((int)p->y - s->street[px]) > 6) continue;
        if (p->count) {                                 // hands full: find somebody who can use it
            for (int k = 0; k < n; k++) { const Lot *b = &s->lots[list[k]]; if (b->walls <= 0 && !(glassy(p->load) && b->glass > 0)) continue; float c = (float)abs(b->x + LOT / 2 - px); if (c < cost) { cost = c; bestK = k; } }
            if (bestK < 0) continue;
            p->pane = s->lots[list[bestK]].walls <= 0;
        } else {
            for (int k = 0, tried = 0; k < n && tried < 4; k++) for (int g = 0; g < 2; g++) {
                if ((g ? panes[k] : walls[k]) <= 0) continue;
                if (g && walls[k] > 0 && (rnd(s) & 512)) continue;
                const Lot *b = &s->lots[list[k]]; int m = b->x + LOT / 2; tried++;
                for (int x = s->lo; x <= s->hi; x++) {
                    if (!s->pickY[x]) continue;
                    int raw = rawOf(&s->cells[s->pickY[x] * s->stride + x]); if (g && !glassy(raw)) continue;
                    float c = (float)(abs(px - x) + abs(x - m) + s->pickCost[x] - (!g && raw == b->theme ? 40 : 0) + (!g && raw == M_GLASS ? 60 : 0));
                    if (c < cost) { cost = c; bestK = k; bestX = x; pane = g; }
                }
            }
            if (bestK < 0) continue;
            if (pane) panes[bestK] -= armful(s); else walls[bestK] -= armful(s);
            for (int x = bestX - 2; x <= bestX + 2; x++) if (x >= s->lo && x <= s->hi) s->pickCost[x] += 12;
            p->pane = pane;
        }
        if (p->job == INSIDE) p->inside = 0;
        p->lot = (uint8_t)(list[bestK] + 1);
        if (p->count) { p->job = HAUL; p->tx = (int16_t)(s->lots[list[bestK]].x + 2 + (int)(rnd(s) >> 8) % (LOT - 4)); }
        else { p->job = FETCH; p->tx = (int16_t)bestX; p->ty = s->pickY[bestX]; }
        p->timer = (int16_t)(300 + abs(p->tx - px) * 5); busy++; given++;
    }
    if (wanted) s->mood = supply || busy ? TOWN_BUILDING : TOWN_HUNGRY;
    else s->mood = grow(s, list, n, supply > 4);
}

/* ---------- one person ---------- */
static void puff(Sand *s, float x, float y, int kind) { if (s->npuffs < MAX_PUFFS) s->puffs[s->npuffs++] = (Puff){x, y, kind, 90}; }
static bool addFolk(Sand *s, int x, int y, int age) {
    if (s->nfolk >= MAX_FOLK) return false;
    while (y > 1 && firm(s, x, y)) y--;
    if (firm(s, x, y)) return false;
    s->folk[s->nfolk++] = (Folk){.x = (float)x + .5f, .y = (float)y + .5f, .hp = 100, .age = (uint16_t)age, .look = (uint8_t)(rnd(s) >> 9), .face = rnd(s) & 512 ? 1 : -1, .timer = 40};
    return true;
}
static void die(Sand *s, Folk *p, bool ghost) {
    if (ghost) puff(s, p->x, p->y - 4, GHOST);
    int i = (int)p->y * s->stride + (int)p->x;          // drop what they carried
    for (int k = 0; p->count && k < 200; k++, i -= s->stride) { if (i < s->stride || s->cells[i].type == M_EDGE) break; if (s->cells[i].type == M_EMPTY) { put(s, i, p->load); s->temp[i] = resting(p->load); p->count--; } }
    s->ev.died++;
}
static void blastFolk(Sand *s, Boom b) {
    for (int k = 0; k < s->nfolk; k++) {
        Folk *p = &s->folk[k]; float dx = p->x - (float)b.x, dy = p->y - 3 - (float)b.y, d = sqrtf(dx * dx + dy * dy) + .1f, f = 1 - d / (b.r * 1.15f);
        if (f <= 0) continue;
        p->hp -= f * 230; p->inside = 0; p->job = FLEE; p->timer = 120; p->air = true;
        p->vx = dx / d * f * (3 + b.r * .05f); p->vy = dy / d * f * (3 + b.r * .05f) - 1.2f;
    }
}
static void eraseFolk(Sand *s, int x, int y, int r) {
    for (int k = 0; k < s->nfolk; ) { Folk *p = &s->folk[k]; int dx = (int)p->x - x, dy = (int)p->y - 2 - y; if (!p->inside && abs(dx) <= r + 1 && abs(dy) <= r + 3) s->folk[k] = s->folk[--s->nfolk]; else k++; }
}

static void advance(Sand *s, Folk *p, int dir, float v) {
    float nx = p->x + (float)dir * v; int x = (int)p->x, cx = (int)nx, y = (int)p->y, up = 0; p->face = (int8_t)dir;
    if (cx == x) { p->x = nx; return; }
    if (cx < 1 || cx > s->w) return;
    while (up <= 2 && firm(s, cx, y - up)) up++;
    if (up <= 2 && y - up >= 1) {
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
    return true;
}
static void haul(Sand *s, Folk *p) { p->job = HAUL; const Lot *b = &s->lots[p->lot - 1]; p->tx = (int16_t)(b->x + 2 + (int)(rnd(s) >> 8) % (LOT - 4)); p->timer = (int16_t)(400 + abs(p->tx - (int)p->x) * 5); }

static bool stepFolk(Sand *s, Folk *p, bool upright) {
    if (p->age < GROWN) p->age++;
    if (p->rest) p->rest--;
    int x = (int)p->x, y = (int)p->y; const int st = s->stride;
    if (p->inside) {
        const Lot *b = p->lot && p->lot <= s->nlots ? &s->lots[p->lot - 1] : NULL;
        if (--p->timer <= 0 || !b || !homes(b) || !upright) { p->inside = 0; p->job = IDLE; p->timer = 60; }
        return p->hp > 0;
    }
    // harm
    for (int k = 0; k < 6; k += 2) {
        if (y - k < 1) break;
        int i = (y - k) * st + x, t = s->cells[i].type; float T = s->temp[i];
        if (deadly(t)) p->hp -= t == M_ACID || t == M_CRYO ? 2 : 6;
        else if (t == M_FIRE || (MAT[t].fuel && s->cells[i].aux)) p->hp -= 1;
        else if (T > 160 || T < -80) p->hp -= .7f;
    }
    if (y > 5 && cls(s, (y - 4) * st + x) == LIQUID) p->hp -= .25f;
    if (p->hp <= 0) return false;
    if (p->hp < 100) p->hp += .1f;
    // black holes and vortices
    bool held = false;
    for (int e = 0; e < s->nents; e++) {
        const Ent *b = &s->ents[e]; if (b->kind != T_HOLE && b->kind != T_VORTEX) continue;
        float dx = b->x - p->x, dy = b->y - p->y, d = sqrtf(dx * dx + dy * dy) + .1f;
        if (d > (b->kind == T_HOLE ? 85 : 60)) continue;
        held = p->air = true; p->job = FLEE; p->timer = 60;
        if (b->kind == T_HOLE) { if (d < 6) { p->eaten = true; return false; } float a = 12 / (d + 12); p->vx = p->vx * .93f + (dx - dy * .3f) / d * a; p->vy = p->vy * .93f + (dy + dx * .3f) / d * a; }
        else { float in = fminf((d - 14 - (float)(p->look & 31)) * .05f, 1.5f); p->vx += ((-dy * 2 + dx * in) / d - p->vx) * .15f; p->vy += ((dx * 2 + dy * in) / d - p->vy) * .15f; }
    }
    if (!upright && !held) p->air = true;
    if (p->air) {                                       // tumbling through the air
        if (!held) { p->vx += (float)DX[upright ? 0 : s->g] * .12f; p->vy += (float)DY[upright ? 0 : s->g] * .12f; }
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
        if (upright && !held && p->vy >= 0 && (swim || firm(s, x, y + 1))) { p->air = false; p->vx = p->vy = 0; p->foot = 0; if (hit > 2) p->rest = 30; }
        return true;
    }
    if (firm(s, x, y)) { p->y -= 1; if (p->y < 1.5f) p->y = 1.5f; return true; }                 // buried: dig out upward
    bool wasUp = p->ladder || p->climb, wet = cls(s, y * st + x) == LIQUID; p->ladder = p->climb = false;
    if (y > 2 && cls(s, (y - 2) * st + x) == LIQUID) p->y -= .3f;                                 // float
    float v = (p->age < GROWN ? .35f : p->count ? .42f : .5f) * (wet ? .5f : 1);
    // danger nearby?
    if (p->job != FLEE && (s->tick + p->look) % 3 == 0) {
        int fx = x + (int)(rnd(s) >> 8) % 19 - 9, fy = y - 3 + (int)(rnd(s) >> 8) % 13 - 6;
        if (fx >= 1 && fy >= 1 && fx <= s->w && fy <= s->h) {
            int i = fy * st + fx, t = s->cells[i].type;
            if (t == M_FIRE || deadly(t) || (t && s->temp[i] > 250) || (MAT[t].fuel && s->cells[i].aux)) { p->job = FLEE; p->timer = 100; p->face = fx > x || (fx == x && (p->look & 1)) ? -1 : 1; }
        }
    }
    bool stands = wet || firm(s, x, y + 1);
    if (p->job != DIG && wasUp && !stands && p->job != FLEE) {       // back down the ladder, unless the way on is up here
        int dir = p->tx > x ? 1 : -1;
        if (p->job != IDLE && p->job != BUILD && x != p->tx && x + dir >= 1 && x + dir <= s->w && firm(s, x + dir, y)) advance(s, p, dir, 1);
        if (!p->climb && x == (int)p->x) { p->ladder = true; p->y += .9f; }
        return true;
    }
    if (stands && !p->climb) p->foot = 0;
    int away = p->tx - x, dir = away > 0 ? 1 : -1;
    switch (p->job) {
    case FLEE:
        if (--p->timer <= 0) { p->job = IDLE; p->timer = 30; break; }
        if ((x <= 2 && p->face < 0) || (x >= s->w - 1 && p->face > 0)) p->face = (int8_t)-p->face;
        { int nx = x + p->face, q = nx >= 1 && nx <= s->w ? s->cells[y * st + nx].type : 0; if (deadly(q)) p->face = (int8_t)-p->face; }
        advance(s, p, p->face, .8f); break;
    case FETCH:
        if (--p->timer <= 0) { if (s->shun[p->tx] < 200) s->shun[p->tx] += 60; p->job = IDLE; p->timer = 20; break; }
        if (abs(away) > 1) { advance(s, p, dir, v); break; }
        p->job = DIG; p->timer = 700; break;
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
        if (!take(s, p) || p->count >= armful(s)) { if (p->count) haul(s, p); else { p->job = IDLE; p->timer = 10; if (s->shun[p->tx] < 200) s->shun[p->tx] += 20; } }
        break;
    case HAUL:
        if (!p->lot || --p->timer <= 0) { p->job = IDLE; p->timer = 30; break; }
        if (abs(away) > 1) { advance(s, p, dir, v); break; }
        p->job = BUILD; p->timer = 300; break;
    case BUILD: {
        if (!p->lot || !p->count || --p->timer <= 0) { p->job = IDLE; p->timer = 5; break; }
        if (s->tick % 3 != (uint32_t)p->look % 3) break;
        if (!fitOne(s, &s->lots[p->lot - 1], p)) { p->job = IDLE; p->timer = 5; }
        break;
    }
    case HOME:
        if (!p->lot || --p->timer <= 0) { p->job = IDLE; p->timer = 60; break; }
        if (abs(away) > 1) { advance(s, p, dir, v * .7f); break; }
        p->job = INSIDE; p->inside = 1; p->timer = (int16_t)(400 + (int)(rnd(s) >> 8) % 900); break;
    default:
        if (p->timer > 0) { p->timer--; break; }
        if (abs(away) > 1 && abs(away) < 60 && p->stroll > 0) { p->stroll--; advance(s, p, dir, v * .5f); break; }
        p->timer = (int16_t)(40 + (int)(rnd(s) >> 8) % 160); p->stroll = 150;
        p->tx = (int16_t)(x + (int)(rnd(s) >> 8) % 41 - 20); if (p->tx < 2) p->tx = 2; if (p->tx > s->w - 1) p->tx = (int16_t)(s->w - 1);
        if (s->nlots && chance(s, 400)) {
            int k = (int)(rnd(s) >> 8) % s->nlots; const Lot *b = &s->lots[k];
            if (homes(b) && abs(b->x + 11 - x) < 120) { p->job = HOME; p->lot = (uint8_t)(k + 1); p->tx = (int16_t)(b->x + (b->floors ? 11 : b->look & 1 ? 14 : 8)); p->timer = 900; }
        }
    }
    x = (int)p->x; y = (int)p->y;
    if (!p->ladder && !p->climb && cls(s, y * st + x) != LIQUID && !firm(s, x, y + 1) && !firm(s, x, y)) p->air = true;
    return true;
}

static int capacity(const Sand *s) { int c = 0; for (int k = 0; k < s->nlots; k++) c += homes(&s->lots[k]); return c > MAX_FOLK ? MAX_FOLK : c; }

static void stepTown(Sand *s) {
    bool upright = s->g == 0 || s->g == 1 || s->g == 7;
    for (int k = 0; k < s->nfolk; ) {
        Folk *p = &s->folk[k];
        if (stepFolk(s, p, upright)) { k++; continue; }
        die(s, p, !p->eaten); s->folk[k] = s->folk[--s->nfolk];
    }
    if (upright && s->nfolk && s->tick % 5 == 0) assign(s);
    if (s->nlots && s->tick % 8 == 0) inspect(s, &s->lots[s->tick / 8 % (uint32_t)s->nlots]);
    if (s->tick % 8 == 0) for (int x = 1; x <= s->w; x++) if (s->shun[x]) s->shun[x]--;
    for (int k = 0; k < s->nlots; k++) if (s->lots[k].hook) s->lots[k].hook--;
    if (s->cheer) s->cheer--;
    if (s->nfolk && s->nfolk < capacity(s) && frnd(s) < powf((float)s->nfolk + 3, .8f) / 1900) {        // a child is born
        int k = (int)(rnd(s) >> 8) % s->nlots; const Lot *b = &s->lots[k];
        if (homes(b)) { int x = b->x + (b->floors ? 11 : b->look & 1 ? 14 : 8); if (addFolk(s, x, b->base, 0)) { s->ev.born++; puff(s, (float)x, (float)b->base - 9, HEART); } }
    }
    for (int k = 0; k < s->npuffs; ) { Puff *q = &s->puffs[k]; q->y -= .18f; if (--q->life <= 0) *q = s->puffs[--s->npuffs]; else k++; }
}
SandTown sand_town(const Sand *s) {
    SandTown t = {.people = s->nfolk, .homes = capacity(s), .status = s->nfolk ? s->mood : TOWN_NONE};
    for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; if (b->floors) { int f = floorsDone(b); if (f) t.towers++; if (f > t.tallest) t.tallest = f; } else if (!b->walls) t.houses++; }
    for (int k = 0; k < s->nfolk; k++) if (s->folk[k].job >= FETCH && s->folk[k].job <= BUILD) { t.status = TOWN_BUILDING; break; }
    return t;
}

/* ---------- saving ---------- */
#define FOLK_BYTES 9
#define LOT_BYTES 7
static size_t townSize(const Sand *s) { return s->nfolk || s->nlots ? 10 + (size_t)s->nfolk * FOLK_BYTES + (size_t)s->nlots * LOT_BYTES : 0; }
static void put16(uint8_t **o, int v) { *(*o)++ = (uint8_t)v; *(*o)++ = (uint8_t)((unsigned)v >> 8); }
static int get16(const uint8_t **p) { int v = (*p)[0] | (*p)[1] << 8; *p += 2; return (int16_t)v; }
static void saveTown(const Sand *s, uint8_t *o) {
    if (!townSize(s)) return;
    memcpy(o, "TOWN", 4); o += 4; put16(&o, s->nfolk); put16(&o, s->nlots); put16(&o, s->era);
    for (int k = 0; k < s->nfolk; k++) { const Folk *p = &s->folk[k]; put16(&o, (int)p->x); put16(&o, (int)p->y); put16(&o, p->age); *o++ = p->look; *o++ = p->load; *o++ = p->count; }
    for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; put16(&o, b->x); put16(&o, b->base); *o++ = b->floors; *o++ = b->look; *o++ = b->theme; }
}
static bool townValid(const uint8_t *p, size_t len) {
    if (!len) return true;
    if (len < 10 || memcmp(p, "TOWN", 4)) return false;
    p += 4; int nf = get16(&p), nl = get16(&p);
    return nf >= 0 && nl >= 0 && nf <= MAX_FOLK && nl <= MAX_LOTS && len == 10 + (size_t)nf * FOLK_BYTES + (size_t)nl * LOT_BYTES;
}
static void loadTown(Sand *s, const uint8_t *p, size_t len, int ox, int oy) {       // after the cells; p has passed townValid
    if (!len) return;
    p += 4; int nf = get16(&p), nl = get16(&p), era = get16(&p); s->era = era < 0 ? 0 : era > 200 ? 200 : era;
    for (int k = 0; k < nf; k++) {
        int x = get16(&p) + ox, y = get16(&p) + oy, age = get16(&p), look = *p++, load = *p++, count = *p++;
        if (x < 1 || y < 1 || x > s->w || y > s->h) continue;
        Folk *f = &s->folk[s->nfolk++]; Cell c = {(uint8_t)(load < M_COUNT ? load : 0), 0, 0, 0};
        *f = (Folk){.x = (float)x + .5f, .y = (float)y + .5f, .hp = 100, .age = (uint16_t)(age < 0 || age > GROWN ? GROWN : age), .look = (uint8_t)look, .face = look & 1 ? 1 : -1};
        if (rawOf(&c) == load && load) { f->load = (uint8_t)load; f->count = (uint8_t)(count > 16 ? 16 : count); }
    }
    for (int k = 0; k < nl; k++) {
        int x = get16(&p) + ox, base = get16(&p) + oy, floors = *p++, look = *p++, theme = *p++; bool ok = x >= 1 && x + LOT - 1 <= s->w && base >= 40 && base <= s->h;
        for (int q = 0; q < LOT && ok; q++) if (s->lotOf[x + q]) ok = false;
        if (!ok) continue;
        Lot *b = &s->lots[s->nlots++]; *b = (Lot){.x = (int16_t)x, .base = (int16_t)base, .look = (uint8_t)look, .theme = (uint8_t)theme};
        int most = maxFloors(b); if (floors > most) floors = most;
        b->floors = (uint8_t)floors; b->top = (int16_t)lotTop(b); drawPlan(s, b, false); b->done = true; inspect(s, b); b->done = !b->walls;
    }
    digLines(s);
}
static void clearTown(Sand *s) {
    s->nfolk = s->nlots = s->npuffs = s->era = s->turn = s->cheer = 0; s->mood = TOWN_NONE;
    memset(s->plan, 0, (size_t)s->n); memset(s->lotOf, 0, (size_t)s->stride); memset(s->shun, 0, (size_t)s->stride); digLines(s);
}

/* ---------- drawing ---------- */
static inline uint32_t mix(uint32_t a, uint32_t b, int f) {     // f of 256 toward b
    uint32_t rb = ((a & 0xff00ff) * (uint32_t)(256 - f) + (b & 0xff00ff) * (uint32_t)f) >> 8 & 0xff00ff, g = ((a & 0xff00) * (uint32_t)(256 - f) + (b & 0xff00) * (uint32_t)f) >> 8 & 0xff00;
    return rb | g | 0xff000000u;
}
static void dot(Sand *s, uint32_t *px, int x, int y, uint32_t c) { if (x >= 1 && y >= 1 && x <= s->w && y <= s->h) px[(y - 1) * s->w + x - 1] = c; }
// One cell of a building or of a blueprint that has yet to be built. `c` is the colour it would have had.
static uint32_t planColor(const Sand *s, int i, int x, int y, int t, uint32_t c) {      // x, y in stride space
    int p = s->plan[i], kind = p & 7; bool lit = ((uint32_t)(p >> 3) * 7 + s->tick / 900 + (uint32_t)x / 23 * 5) % 8 < 5;
    if (kind == P_FOOT || !kind) return c;
    const Lot *b = &s->lots[s->lotOf[x] - 1]; bool up = !b->walls || y > b->low;         // is this row standing yet?
    if (kind == P_GLASS && fits(p, t)) return !up ? c : b->floors && y % 8 == b->base % 8 && x % 4 == 0 ? rgb(120, 96, 70) : lit ? rgb(255, 212 - (p >> 5) * 4, 122 - (p >> 5) * 6) : rgb(58, 84, 116);
    if (openType(t)) {
        if (kind == P_DOOR) return up && b->low < b->base - 5 ? (b->floors ? rgb(255, 206, 120) : rgb(96, 58, 34)) : up && !b->walls ? rgb(96, 58, 34) : c;
        if (kind == P_GLASS && up) return lit ? rgb(118, 88, 46) : rgb(26, 28, 40);
        return (x + y) & 1 && y > b->low - 26 ? mix(c, rgb(96, 156, 235), 50) : c;          // the next floors, as a blueprint
    }
    if (kind == P_ROOF && MAT[t].cls == STATIC) return mix(c, y % 3 == 0 ? rgb(20, 8, 16) : rgb(70, 24, 40), 110);
    return c;
}
static void drawPerson(Sand *s, uint32_t *px, const Folk *p, bool thermal) {
    static const uint8_t SHIRT[8][3] = {{232, 72, 72}, {70, 150, 255}, {82, 206, 110}, {250, 190, 50}, {190, 110, 250}, {250, 130, 50}, {70, 214, 214}, {244, 120, 180}};
    static const uint8_t SKIN[4][3] = {{255, 220, 185}, {234, 182, 134}, {176, 118, 76}, {112, 72, 48}}, HAIR[4][3] = {{58, 38, 28}, {196, 144, 60}, {30, 28, 34}, {150, 70, 36}};
    const uint8_t *a = SHIRT[p->look & 7], *b = SKIN[p->look >> 3 & 3], *h = HAIR[p->look >> 5 & 3];
    uint32_t shirt = rgb(a[0], a[1], a[2]), skin = rgb(b[0], b[1], b[2]), hair = rgb(h[0], h[1], h[2]), legs = rgb(66, 78, 128);
    bool works = p->job >= FETCH && p->job <= BUILD, child = p->age < GROWN; if (works) hair = rgb(255, 206, 40);
    if (thermal) shirt = skin = hair = legs = rgb(255, 170, 60);
    int g = s->g == 1 || s->g == 7 ? 0 : s->g & 6, ux = -DX[g], uy = -DY[g], rx = -uy, ry = ux, X = (int)p->x, Y = (int)p->y;
    if (s->cheer && !p->climb && !p->ladder && !p->air && !works) Y -= (int)((s->tick / 6 + p->look) % 3 == 0) * 2;
#define AT(c, r, col) dot(s, px, X + rx * (c) + ux * (r), Y + ry * (c) + uy * (r), col)
    if (p->rest) { for (int c = -2; c <= 2; c++) AT(c, 0, c == -2 ? skin : c < 1 ? shirt : legs); return; }
    int walk = (int)((s->tick / 5 + p->look) & 1), arms = p->count || p->air || p->climb || p->ladder; bool moving = works || p->job == FLEE || p->job == HOME || p->stroll > 0;
    if (p->timer > 0 && p->job == IDLE) moving = false;
    if (p->job == DIG || p->job == BUILD) moving = false;
    if (child) { AT(0, 0, legs); AT(-1, 1, shirt); AT(0, 1, shirt); AT(1, 1, shirt); AT(0, 2, skin); AT(p->face, 2, skin); AT(0, 3, hair); AT(-p->face, 3, hair); return; }
    if (moving && walk) { AT(-1, 0, legs); AT(1, 0, legs); } else { AT(0, 0, legs); if (!moving) AT(1, 0, legs); }
    AT(0, 1, legs); if (!moving) AT(1, 1, legs);
    for (int r = 2; r <= 3; r++) for (int c = -1; c <= 1; c++) AT(c, r, shirt);
    AT(0, 4, skin); AT(p->face, 4, skin); AT(-p->face, 4, hair);
    for (int c = -1; c <= 1; c++) AT(c, 5, hair);
    if (arms) { AT(-2, 4, skin); AT(2, 4, skin); }
    else if (p->job == BUILD || p->job == DIG) AT(2 * p->face, 2 + walk * 2, rgb(200, 206, 220));     // swinging a tool
    if (p->count && !thermal) { uint32_t m = shade(p->load, 0, 12, X, Y, s->tick); for (int c = -1; c <= 1; c++) { AT(c, 6, m); if (p->count > 4) AT(c, 7, mix(m, rgb(255, 255, 255), 50)); } }
#undef AT
}
static void drawTown(Sand *s, uint32_t *px, bool thermal) {
    if (!thermal) for (int k = 0; k < s->nlots; k++) {
        const Lot *b = &s->lots[k]; int mid = b->x + 11;
        if (!b->walls) {
            if (!b->floors) {                           // smoke from the chimney
                int cx = b->x + (b->look & 1 ? 6 : 16), cy = b->base - (b->look & 2 ? 21 : 14);
                for (int q = 0; q < 3; q++) { int a = (int)((s->tick / 4 + (uint32_t)(q * 9 + b->look)) % 27); dot(s, px, cx + (a + q) / 7, cy - a / 2, rgb(108 - a * 2, 108 - a * 2, 120 - a * 2)); }
            } else {
                int y = b->base - b->floors * 8 - 1; for (int q = 0; q < 8; q++) dot(s, px, mid, y - q, rgb(150, 156, 172));
                if (s->tick / 40 % 2) { dot(s, px, mid, y - 8, rgb(255, 60, 60)); addGlow(s, mid - 1, y - 9, 14, 2, 2); }
            }
        } else if (b->floors && b->hook && b->low && b->low <= b->base - 10) {      // a crane on the unfinished floor
            int r = b->low - 1, mast = b->look & 1 ? b->x + LOT - 4 : b->x + 3, dir = b->look & 1 ? -1 : 1; uint32_t c = rgb(250, 186, 40), d = rgb(176, 122, 20);
            for (int q = 0; q < 16; q++) dot(s, px, mast, r - q, q & 1 ? c : d);
            for (int q = -5; q < 19; q++) dot(s, px, mast + dir * q, r - 13, q & 1 ? c : d);
            for (int q = 1; q < 5; q++) dot(s, px, mast - dir * 5, r - 13 + q, rgb(120, 124, 140));
            int reach = (b->hookX - mast) * dir; if (reach < 3) reach = 3; if (reach > 18) reach = 18;
            int drop = 4 + abs((int)(s->tick / 2 % 60) - 30) * (b->base - r + 6) / 30;
            for (int q = 0; q < drop; q++) dot(s, px, mast + dir * reach, r - 12 + q, rgb(150, 152, 166));
            uint32_t m = shade(b->theme ? b->theme : M_STONE, 0, 12, 1, 1, 0); for (int q = -1; q <= 1; q++) for (int u = 0; u < 2; u++) dot(s, px, mast + dir * reach + q, r - 12 + drop + u, m);
        }
    }
    for (int k = 0; k < s->nfolk; k++) {
        const Folk *p = &s->folk[k]; if (p->inside || !(p->ladder || p->climb) || !p->foot) continue;
        for (int y = (int)p->y; y <= p->foot; y++) { dot(s, px, (int)p->x - 1, y, rgb(134, 92, 48)); dot(s, px, (int)p->x + 1, y, rgb(134, 92, 48)); if (y % 3 == 0) dot(s, px, (int)p->x, y, rgb(170, 122, 66)); }
    }
    for (int k = 0; k < s->nfolk; k++) if (!s->folk[k].inside) drawPerson(s, px, &s->folk[k], thermal);
    if (s->mood == TOWN_HUNGRY && !thermal) for (int k = 0; k < s->nfolk; k++) {        // "bricks, please"
        const Folk *p = &s->folk[k]; if (p->inside || p->job != IDLE || (s->tick + (uint32_t)p->look * 37 + (uint32_t)k * 211) % 900 > 150) continue;
        int X = (int)p->x + 2, Y = (int)p->y - 14; uint32_t w = rgb(240, 242, 250);
        for (int y = 0; y < 6; y++) for (int x = 0; x < 8; x++) if ((x > 0 && x < 7) || (y > 0 && y < 5)) dot(s, px, X + x, Y + y, y >= 1 && y <= 4 && x >= 1 && x <= 6 ? ((y == 1 || y == 3) ? (x == 3 ? w : rgb(206, 74, 56)) : y == 2 || y == 4 ? (x == 5 || x == 2 ? w : rgb(178, 56, 44)) : w) : w);
        dot(s, px, X + 1, Y + 6, w); dot(s, px, X, Y + 7, w);
    }
    for (int k = 0; k < s->npuffs; k++) {
        static const char *ART[2][5] = {{".#.#.", "#####", "#####", ".###.", "..#.."}, {".###.", "#o#o#", "#####", "#####", "#.#.#"}};
        const Puff *q = &s->puffs[k]; uint32_t c = q->kind == HEART ? rgb(255, 84, 120) : rgb(224, 232, 250); if (q->life < 25 && q->life & 1) continue;
        for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) if (ART[q->kind][y][x] != '.') dot(s, px, (int)q->x + x - 2, (int)q->y + y - 2, ART[q->kind][y][x] == 'o' ? rgb(40, 44, 70) : c);
    }
}
