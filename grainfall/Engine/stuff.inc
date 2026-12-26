// Materials with a life of their own. Included by sand.c just before updateCell(), which calls these.

/* Seeds fall like sand. On soil they sprout by themselves, anywhere else they need water. The energy a stem has left is
   kept in `vel`, which nothing else uses for a cell that does not move. */
static bool opening(const Sand *s, int i) { int t = s->cells[i].type; return t == M_EMPTY || t == M_WATER || t == M_STEAM; }
static bool sprout(Sand *s, int i) {
    const int dg = s->d[s->g], up = i - dg; int t = s->cells[i + dg].type, water = 0;
    if (t == M_EMPTY) return false;
    for (int k = 0; k < 8; k++) if (s->cells[i + s->d[k]].type == M_WATER) water = i + s->d[k];
    if (!opening(s, up)) { if (!water) return false; wake(s, i); if (!chance(s, 120)) return false; put(s, water, M_EMPTY); put(s, i, M_PLANT); return true; }
    if ((!water && t != M_SOIL) || MAT[t].cls == LIQUID || MAT[t].cls == GASEOUS) return false;
    wake(s, i); if (!chance(s, water ? 300 : 40)) return false;
    int side = s->d[(s->g + 2) & 7];
    for (int k = -2; k <= 2; k++) { int j = up + side * k; if (j > 0 && j < s->n && s->cells[j].type == M_PLANT) { if (water) { put(s, water, M_EMPTY); put(s, i, M_PLANT); } return water != 0; } }       // too close to another stem: just a bit of green
    if (water) put(s, water, M_EMPTY);
    put(s, i, M_PLANT); s->cells[i].vel = (uint8_t)((water ? 16 : 10) + (rnd(s) >> 11) % 22); return true;
}
static void growStem(Sand *s, int i) {
    wake(s, i); if (!chance(s, 260)) return;
    int left = s->cells[i].vel, bend = chance(s, 260) ? (rnd(s) & 1024 ? 1 : 7) : 0, m = i + s->d[(s->g + 4 + bend) & 7]; s->cells[i].vel = 0;
    if (!opening(s, m)) { m = i - s->d[s->g]; if (!opening(s, m)) return; }
    if (left > 1) {
        put(s, m, M_PLANT); s->cells[m].vel = (uint8_t)(left - 1);
        if (left % 5 == 0) for (int q = 2; q <= 6; q += 4) if (chance(s, 640)) { int j = m; for (int k = 0; k < 2; k++) { j += s->d[(s->g + (k ? (q == 2 ? 3 : 5) : q)) & 7]; if (!opening(s, j)) break; put(s, j, M_PLANT); } }
        return;
    }
    int x = m % s->stride, y = m / s->stride;           // the crown
    for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
        if (dx * dx + dy * dy > 10 || x + dx < 1 || y + dy < 1 || x + dx > s->w || y + dy > s->h) continue;
        int j = (y + dy) * s->stride + x + dx; if (opening(s, j) && chance(s, 840)) put(s, j, M_PLANT);
    }
}

/* The virus falls and piles up like sand. It turns whatever it touches into more of itself, soft things sooner than hard
   ones, and every grain with room beside it splits in two. Glass, metal, hot things and acid stop it, frost puts it to
   sleep, fire runs through it faster than it can grow. */
static bool virusProof(int t) { return t == M_GLASS || t == M_METAL || t == M_GOLD || t == M_EDGE || t == M_CLONER || t == M_DRAIN || t == M_ACID || t == M_CRYO; }
static bool prey(const Sand *s, int j) {
    const Cell *c = &s->cells[j]; int t = c->type;
    if (t == M_EMPTY || t == M_VIRUS || s->temp[j] > 90) return false;
    return !virusProof(t) && MAT[t].cls != GASEOUS && !(MAT[t].fuel && c->aux);
}
// `vel` counts how worn out it is: a little more each time it is passed on, a lot more each time it splits. So a speck
// swells into a heap and digs a crater, but does not take the whole world. With nothing left to do it withers.
#define VIRUS_REACH 48
#define VIRUS_SPLIT 8
static bool infect(Sand *s, int i, int nb) {            // true = it is gone
    Cell *c = &s->cells[i]; bool food = false; const bool worn = c->vel >= VIRUS_REACH; if (!worn) for (int k = 0; k < 8 && !food; k += 2) food = prey(s, i + s->d[k]);
    wake(s, i); if (!food && chance(s, 3) && (worn || chance(s, 200))) { put(s, i, chance(s, 200) ? M_ASH : M_EMPTY); return true; }
    if (worn || s->temp[i] < -25) return false;
    if (c->vel + VIRUS_SPLIT <= VIRUS_REACH && chance(s, 16)) {         // a buried one pushes its twin out at the top of the heap
        int j = nb; if (s->cells[j].type == M_VIRUS) { j = i; for (int k = 0; k < 48 && s->cells[j].type == M_VIRUS; k++) j -= s->d[s->g]; }
        if (s->cells[j].type == M_EMPTY && s->temp[j] < 90) { c->vel += VIRUS_SPLIT; put(s, j, M_VIRUS); s->cells[j].vel = c->vel; }
    } else if (prey(s, nb) && chance(s, (uint32_t)(60 / (1 + MAT[s->cells[nb].type].strength * .8f)))) { int worse = c->vel + (cls(s, nb) == LIQUID ? 4 : 2); if (worse > VIRUS_REACH) worse = VIRUS_REACH;      // liquids thin it out
        put(s, nb, M_VIRUS); s->cells[nb].vel = (uint8_t)worse; }
    return false;
}
static void siftVirus(Sand *s, int i) {                 // movePowder() at a steady speed: `vel` is taken
    const int dg = s->d[s->g]; int j = i;
    for (int n = 3; n && isOpen(s, j + dg) && !squeezes(s, j, s->g); n--) j += dg;
    if (j != i) { swapCells(s, i, j); return; }
    if (canEnter(s, M_VIRUS, i + dg) && !squeezes(s, i, s->g)) { if (chance(s, 600)) swapCells(s, i, i + dg); else wake(s, i); return; }
    int side = rnd(s) & 1024 ? 1 : 7; if (!tryStep(s, i, M_VIRUS, (s->g + side) & 7)) tryStep(s, i, M_VIRUS, (s->g + 8 - side) & 7);
}

// Bamboo shoots straight up in stalks two cells wide, each to a height of its own.
static void growBamboo(Sand *s, int i) {
    const int dg = s->d[s->g], lane = s->g == 2 || s->g == 6 ? i / s->stride : i % s->stride;
    if (s->cells[i - dg].type != M_EMPTY || lane % 4 > 1) return;
    int most = 26 + (int)(hash((uint32_t)(lane / 4) * 71) % 50), tall = 0;
    for (int j = i; tall < most && s->cells[j].type == M_BAMBOO; j += dg) tall++;
    if (tall >= most) return;
    wake(s, i); if (!chance(s, 170)) return;
    put(s, i - dg, M_BAMBOO); if (tall % 9 == 8) { int j = i + s->d[(s->g + (lane % 4 ? 6 : 2)) & 7]; if (s->cells[j].type == M_EMPTY) put(s, j, M_LEAF); }
}
static bool flutter(Sand *s, int i) {                   // leaves take their time and drift about; true = done for this tick
    if (s->cells[i + s->d[s->g]].type != M_EMPTY) return false;
    s->cells[i].vel = 0; wake(s, i); if (chance(s, 700)) return true;
    int j = i + s->d[(s->g + (s->tick / 24 + s->cells[i].tag % 32u) % 4 / 2 * 2 + 7) & 7];
    if (chance(s, 640) && s->cells[j].type == M_EMPTY) { swapCells(s, i, j); return true; }
    return false;
}
// Rubber: `vel` counts the cells fallen, or with the top bit set the cells still to rise. (`aux` is for burning.)
static void bounce(Sand *s, int i) {
    Cell *c = &s->cells[i]; const int dg = s->d[s->g]; int h = c->vel & 127, j = i;
    if (c->vel & 128) {
        for (int n = 1 + h / 9; n && h && isOpen(s, j - dg); n--, h--) j -= dg;
        if (chance(s, 300)) { int q = j + s->d[(s->g + (c->tag & 1 ? 2 : 6)) & 7]; if (isOpen(s, q)) j = q; else c->tag ^= 1; }
        c->vel = j != i && h ? (uint8_t)(128 | h) : 0; if (j != i) swapCells(s, i, j); else wake(s, i);
        return;
    }
    for (int n = 1 + h / 9; n && isOpen(s, j + dg); n--) { j += dg; if (h < 120) h++; }
    if (j != i) { c->vel = (uint8_t)h; swapCells(s, i, j); return; }
    c->vel = 0; if (!isOpen(s, i - dg)) { movePowder(s, i, false); return; }
    wake(s, i); h = h * 7 / 8; if (h < 14) h = 12 + (int)(rnd(s) >> 11) % 22;      // it never sits still
    c->vel = (uint8_t)(128 | h);
}
static void flyRocket(Sand *s, int i) {                 // `aux`: ticks until it bursts
    static const uint8_t COLOR[4] = {M_FIRE, M_BLUE_FIRE, M_VIOLET_FIRE, M_GREEN_FIRE};
    Cell *c = &s->cells[i]; const int up = -s->d[s->g]; int j = i; wake(s, i);
    for (int n = 0; n < 2 && isOpen(s, j + up); n++) j += up;
    if (chance(s, 200)) { int q = j + s->d[(s->g + (c->tag & 1 ? 2 : 6)) & 7]; if (isOpen(s, q)) j = q; }
    if (--c->aux && j != i) { swapCells(s, i, j); spawn(s, i, chance(s, 500) ? M_FIRE : M_SMOKE); return; }
    if (c->aux && c->aux > 20 && !isOpen(s, i + up)) { c->aux -= 4; return; }                      // stuck under something: fizzes, then goes off
    int color = COLOR[c->tag >> 1 & 3], other = COLOR[(c->tag >> 3) & 3]; put(s, i, M_EMPTY);
    for (int k = 0; k < 44; k++) {
        float a = (float)k * .1428f * 2, v = (k & 1 ? 1.1f : 2.1f) * (.85f + frnd(s) * .3f);
        Cell spark = {(uint8_t)(k & 1 ? other : color), (uint8_t)(12 + (rnd(s) >> 11 & 15)), (uint8_t)(rnd(s) >> 11 & 31), 0};
        if (s->ndebris < MAX_DEBRIS) s->debris[s->ndebris++] = (Debris){(float)(i % s->stride) + .5f, (float)(i / s->stride) + .5f, cosf(a) * v, sinf(a) * v - (float)DY[s->g] * .4f, 700, spark};
    }
    s->ev.boom = fmaxf(s->ev.boom, 9);
}
static bool setCement(Sand *s, int i, int nb) {         // wet cement is stone a few seconds later
    Cell *c = &s->cells[i], *n = &s->cells[nb];
    for (int k = 0; k < 8 && !c->aux; k += 2) if (s->cells[i + s->d[k]].type == M_WATER) wake(s, i);
    if (!c->aux) { if (n->type == M_WATER && chance(s, 400)) { put(s, nb, M_EMPTY); c->aux = 200; wake(s, i); } return false; }
    wake(s, i); if (n->type == M_CEMENT && !n->aux && c->aux > 60 && chance(s, 300)) { n->aux = (uint8_t)(c->aux - 14); wake(s, nb); }     // damp creeps through the heap
    if (--c->aux) return false;
    put(s, i, M_STONE); return true;
}

/* Ants walk along anything they can hold on to, and dig through whatever is loose. They pack the earth beside a tunnel
   so that it stays open. What grows, they eat, and there are more of them afterwards. `aux`: the way they are going. */
static bool tasty(int t) { return t == M_PLANT || t == M_LEAF || t == M_SEED || t == M_SAWDUST || t == M_BAMBOO; }
static bool loose(int t) { return t == M_SOIL || t == M_SAND || t == M_ASH || t == M_SNOW || t == M_SALT || t == M_GRAVEL; }
static void crawl(Sand *s, int i) {
    Cell *c = &s->cells[i]; wake(s, i); bool hold = false, wet = false;
    for (int k = 0; k < 8; k++) { int j = i + s->d[k], t = s->cells[j].type; if (t && t != M_ANT && MAT[t].cls != GASEOUS) { if (MAT[t].cls == LIQUID) wet = true; else hold = true; } }
    if (!hold || wet) { movePowder(s, i, false); return; }
    if (!chance(s, 380)) return;
    int way = c->aux & 7; if (chance(s, 110)) way = (way + (rnd(s) & 1024 ? 1 : 7)) & 7;
    int j = i + s->d[way], t = s->cells[j].type; c->aux = (uint8_t)way;
    if (t == M_EMPTY) {
        bool grip = false; for (int k = 0; k < 8; k++) { int q = j + s->d[k], u = s->cells[q].type; if (q != i && u && u != M_ANT && MAT[u].cls != GASEOUS && MAT[u].cls != LIQUID) grip = true; }
        if (grip) swapCells(s, i, j); else c->aux = (uint8_t)((way + (rnd(s) & 1024 ? 2 : 6)) & 7);
        return;
    }
    bool wall = t == M_BLOCK && s->cells[j].aux == M_SOIL;
    if (tasty(t) && !(MAT[t].fuel && s->cells[j].aux)) { if (chance(s, 300)) { put(s, j, M_ANT); s->cells[j].aux = (uint8_t)way; if (!chance(s, 260)) put(s, i, M_EMPTY); } return; }
    if ((!loose(t) && !wall) || !chance(s, wall ? 40 : 420)) { if (!loose(t)) c->aux = (uint8_t)(rnd(s) >> 11 & 7); return; }
    for (int k = 2; k <= 6; k++) if (k != 4) { int q = j + s->d[(way + k) & 7]; if (loose(s->cells[q].type)) { put(s, q, M_BLOCK); s->cells[q].aux = M_SOIL; } }
    put(s, j, M_ANT); s->cells[j].aux = (uint8_t)way; put(s, i, M_EMPTY);
}
// Fish. `aux`: the top bit is the way they face (set = left), the rest is how long they can still do without water.
static void swim(Sand *s, int i) {
    Cell *c = &s->cells[i]; const int dg = s->d[s->g]; int side = s->d[(s->g + (c->aux & 128 ? 2 : 6)) & 7], water = 0; wake(s, i);
    for (int k = 0; k < 8; k++) { int t = s->cells[i + s->d[k]].type; water += t == M_WATER || t == M_BRINE; if (tasty(t) && t != M_SAWDUST && water && chance(s, 60)) { put(s, i + s->d[k], chance(s, 200) ? M_FISH : M_WATER); if (s->cells[i + s->d[k]].type == M_FISH) s->cells[i + s->d[k]].aux = 100; return; } if (t == M_ANT && water) { put(s, i + s->d[k], M_WATER); return; } }
    if (water < 2) {                                    // on dry land it flops about, and then no more
        if (!(c->aux & 127)) c->aux |= 100;             // just put there
        if (s->tick % 6 == 0 && (--c->aux & 127) == 0) { put(s, i, M_ASH); return; }
        if (!isOpen(s, i + dg) && isOpen(s, i - dg) && chance(s, 60)) { int q = i - dg + (chance(s, 512) ? side : -side); swapCells(s, i, isOpen(s, q) ? q : i - dg); return; }
        movePowder(s, i, false); return;
    }
    c->aux |= 127; if (!chance(s, 420)) return;
    const int way = (s->g + (c->aux & 128 ? 2 : 6)) & 7; int j = i + side;
    if (chance(s, 200)) j = i + s->d[(way + (chance(s, 512) ? 1 : 7) * (chance(s, 512) ? 1 : 2)) & 7];       // up or down, slanting or straight
    int t = s->cells[j].type; if (t == M_WATER || t == M_BRINE) swapCells(s, i, j); else if (j == i + side || chance(s, 20)) c->aux ^= 128;
}
// Midas dust turns a dozen neighbours to gold and then itself. `aux` counts them.
static bool gildable(int u) { return u && u != M_MIDAS && u != M_GOLD && u != M_EDGE && MAT[u].cls != GASEOUS; }
static bool gild(Sand *s, int i, int nb) {
    bool can = false; for (int k = 0; k < 8 && !can; k += 2) can = gildable(s->cells[i + s->d[k]].type);
    const int down = i + s->d[s->g];
    if (!can) { if (s->cells[down].type != M_GOLD) return false; wake(s, i); if (!chance(s, 200)) return false; Cell c = s->cells[i]; s->cells[i] = s->cells[down]; s->cells[down] = c; wake(s, down); return true; }      // sinks through what it has made
    wake(s, i); if (!gildable(s->cells[nb].type) || !chance(s, 240)) return false;
    put(s, nb, M_GOLD); if (++s->cells[i].aux < 12) return false;
    put(s, i, M_GOLD); return true;
}

// The pull of a tornado on something flying, true if it has it. (x, y) of the event is where it touches the ground.
#define FUNNEL 84
static bool funnel(const Ent *b, float x, float y, float *vx, float *vy, int seed, uint32_t tick) {
    float up = b->y - y, dx = x - b->x, wide = 5 + up * .24f; if (up < -4 || up > FUNNEL || fabsf(dx) > wide + 4) return false;
    float spin = sinf((float)tick * .16f + (float)seed * .7f); if (up > FUNNEL - 8) { *vx += spin * .9f; return false; }        // thrown out at the top
    *vx += (spin * wide * .16f + b->vx - dx * .05f - *vx) * .2f; *vy += (-1.3f - (float)(seed & 7) * .12f - *vy) * .14f; return true;
}
