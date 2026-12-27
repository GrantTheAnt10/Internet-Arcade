// Things that happen to a world: meteors, rain, tornadoes, visitors and a monster. Included by sand.c after folkart.inc.
// They are kept in ents[] with the bombs and black holes, and saved with a scene as an
// optional block at its very end: the records, how many, and "ENT1". The UFO somebody is flying is left to the app.
#define ENT_BYTES 42
static int entCount(const Sand *s) { int n = 0; for (int e = 0; e < s->nents; e++) n += !s->ents[e].mine; return n; }
static size_t entSize(const Sand *s) { int n = entCount(s); return n ? (size_t)n * ENT_BYTES + 5 : 0; }
static void putFix(uint8_t **o, float v) { int q = (int)(fmaxf(-30000, fminf(30000, v)) * 256); put16(o, (int16_t)(q & 0xffff)); put16(o, q >> 16); }
static float getFix(const uint8_t **p) { int lo = get16(p) & 0xffff, hi = get16(p); return (float)(hi * 65536 + lo) / 256; }
static void saveEnts(const Sand *s, uint8_t *o) {
    int n = entCount(s); if (!n) return;
    for (int e = 0; e < s->nents; e++) {
        const Ent *b = &s->ents[e]; if (b->mine) continue;
        put16(&o, b->kind); put16(&o, b->life); put16(&o, b->dir); put16(&o, b->act); put16(&o, b->got); put16(&o, b->clan); put16(&o, b->stuck);
        putFix(&o, b->x); putFix(&o, b->y); putFix(&o, b->v); putFix(&o, b->vx); putFix(&o, b->vy); putFix(&o, b->hp); putFix(&o, b->most);
    }
    put8(&o, n); memcpy(o, "ENT1", 4);
}
static size_t entsAt(const uint8_t *p, size_t len) {     // the length of the block at the end of p, 0 without one
    if (len < 5 || memcmp(p + len - 4, "ENT1", 4)) return 0;
    size_t size = (size_t)p[len - 5] * ENT_BYTES + 5; return p[len - 5] && p[len - 5] <= MAX_ENTS && size <= len ? size : 0;
}
static float within(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void loadEnts(Sand *s, const uint8_t *p, size_t size, int ox, int oy) {       // untrusted: everything is clamped or dropped
    for (int n = size ? (int)((size - 5) / ENT_BYTES) : 0; n > 0; n--) {
        Ent b = {0}; b.kind = get16(&p); b.life = clamp(get16(&p), -3000, 5000); b.dir = get16(&p) < 0 ? -1 : 1; b.act = clamp(get16(&p), 0, 100); b.got = clamp(get16(&p), 0, 700); b.clan = get16(&p); b.stuck = clamp(get16(&p), -240, 240);
        b.x = getFix(&p) + (float)ox; b.y = getFix(&p) + (float)oy; b.v = within(getFix(&p), -20, 20); b.vx = within(getFix(&p), -8, 8); b.vy = getFix(&p); b.hp = within(getFix(&p), -100, 4200); b.most = within(getFix(&p), 1, 4200);
        if (b.clan < 0 || b.clan >= SAND_CLANS) b.clan = -1;
        if (b.kind == T_UFO) { b.vy = within(b.vy + (float)oy, 8, (float)s->h); if (b.act == 2) b.act = 0; } else b.vy = within(b.vy, -8, 8);
        if (b.kind == T_METEOR) b.vy = within(b.vy, .2f, 4);
        if (b.kind == T_UFO) b.y = fmaxf(b.y, -10); if (b.kind == T_CLOUD) b.y = fmaxf(b.y, 12);       // into view, if the world got smaller
        bool known = b.kind == T_BOMB || b.kind == T_NUKE || b.kind == T_HOLE || b.kind == T_VORTEX || (b.kind >= T_METEOR && b.kind <= T_MONSTER);
        if (known && s->nents < MAX_ENTS && b.x > -60 && b.y > -60 && b.x < (float)s->w + 60 && b.y < (float)s->h + 60) s->ents[s->nents++] = b;
    }
}

static bool upright(const Sand *s) { return s->g == 0 || s->g == 1 || s->g == 7; }
static bool solidAt(const Sand *s, int x, int y) { if (x < 1 || x > s->w || y > s->h) return true; if (y < 1) return false; int c = cls(s, y * s->stride + x); return c == STATIC || c == POWDER; }
static int big(const Sand *s) { return s->w >= 180 ? 2 : 1; }       // the monster is drawn twice as large in a roomy world

#define MON_W 26
#define MON_H 28
static const char *const MONSTER[24] = {        // facing right: green, belly, spikes, white of the eye, pupil, teeth, mouth, claws
    "..................gggggg..", ".................ggggggggg", ".................gggwkgggg", "................sggggggggg",
    "................gggggggggg", "...............sggggtgtgt.", "...............ggggggrrr..", "..............sgggggtgtg..",
    "..............ggggggggg...", ".............sggggllg.....", ".............gggglll......", "............sgggggllggg...",
    "............gggggglllggc..", "...........sggggggllll....", "...........gggggglllll....", "..........sggggggllllgg...",
    "..........gggggglllllggc..", ".........sggggggglllll....", "........sgggggggglllll....", "s......sgggggggggllll.....",
    "gs...ssgggggggggggll......", ".ggssgggggggggggggg.......", "..gggggggggggggggg........", "...ggggggggd.ggggd........"};
static const char *const LEGS[2][4] = {
    {"....ggg.gggd..gggd........", "........gggd...ggd........", "........gggd...gggg.......", "........ggggc..ggggc......"},
    {"....ggg..ggd.gggd.........", ".........ggd.ggd..........", ".........gggggg...........", ".........ggggcgc.........."}};
static char monsterAt(int c, int r, int step) { return r < 0 || c < 0 || c >= MON_W || r >= MON_H ? '.' : r < 24 ? MONSTER[r][c] : LEGS[step & 1][r - 24][c]; }
static uint32_t monsterColor(char c, int x, int y) {
    int v = (int)(hash((uint32_t)(x * 7 + y * 131)) & 15) - 8;
    return c == 'l' ? rgb(190 + v, 206 + v, 120 + v) : c == 's' ? rgb(255, 150 + v, 50) : c == 'w' ? rgb(255, 240, 90) : c == 'k' ? rgb(120, 10, 10) : c == 't' || c == 'c' ? rgb(250, 246, 226) : c == 'r' ? rgb(190, 40, 50) : c == 'd' ? rgb(34, 84 + v, 62) : rgb(58 + v, 132 + v, 84 + v);
}

static void startEvent(Sand *s, int kind, int x, int y) {
    Ent *b = &s->ents[s->nents++]; *b = (Ent){.kind = kind, .life = 60, .x = (float)x + .5f, .y = (float)y + .5f, .dir = rnd(s) & 1024 ? 1 : -1, .clan = -1};
    switch (kind) {
    case T_METEOR: {                                    // comes in at an angle and passes through the point that was touched
        float back = fminf((float)y, (float)(y + 30)) * .55f; if (x < s->w / 3) b->dir = -1; else if (x > s->w * 2 / 3) b->dir = 1;
        b->life = 600; b->vx = .55f * (float)b->dir; b->vy = 1; b->x -= back * (float)b->dir; b->y = 2.5f;
        if (b->x < 2) { b->x = 2; b->vx = ((float)x - 2) / (float)(y > 1 ? y : 1); } if (b->x > (float)s->w) { b->x = (float)s->w; b->vx = ((float)x - b->x) / (float)(y > 1 ? y : 1); }
        break;
    }
    case T_CLOUD: b->life = 60 * 24; b->vx = .1f * (float)b->dir; break;
    case T_TORNADO: b->life = 60 * 16; break;
    case T_PILOT: for (int e = 0; e < s->nents - 1; e++) if (s->ents[e].mine) { s->ents[e].mine = false; s->ents[e].life = 150; }      // one at a time
        s->driven = 0; s->pad = 0; s->padX = s->padY = 0; b->kind = T_UFO; b->mine = true; b->hp = 300; b->life = 600; b->vy = b->y; break;
    case T_UFO: b->life = 60 * 26; b->hp = 100; b->vy = b->y; b->y = -10; break;       // vy: the height it hovers at
    case T_MONSTER: b->life = 60 * 80; { static const float HP[AGE_COUNT] = {700, 800, 1200, 1900, 3200, 4200}; int age = 0; for (int k = 0; k < SAND_CLANS; k++) if (s->clans[k].used && s->clans[k].pop && s->clans[k].age > age) age = s->clans[k].age; b->hp = b->most = HP[age]; }      // tougher when it faces rifles
        b->got = 240; if (x < s->w / 3) b->dir = 1; else if (x > s->w * 2 / 3) b->dir = -1; if (quietFor(s, NEWS_FIGHT, 300) && s->nfolk) tell(s, NEWS_WAR, s->folk[0].clan, "A monster is coming!"); break;
    }
}
static void blastEvents(Sand *s, Boom b) {
    for (int e = 0; e < s->nents; e++) {
        Ent *q = &s->ents[e]; if (q->kind != T_UFO && q->kind != T_MONSTER) continue;
        if (q->mine && b.r <= 5) continue;               // its own laser
        float dx = q->x - (float)b.x, dy = q->y - (q->kind == T_MONSTER ? 14.0f * (float)big(s) : 0) - (float)b.y, f = 1 - (sqrtf(dx * dx + dy * dy) - 10) / (b.r * 1.4f); if (f <= 0) continue;
        q->hp -= fminf(1, f) * (q->kind == T_MONSTER ? b.r * 9 : q->mine ? 150 : 400);
    }
}

/* ---------- each of them for one tick; true = it is over ---------- */
static bool stepMeteor(Sand *s, Ent *b) {
    for (int k = 0; k < 4; k++) {
        b->x += b->vx; b->y += b->vy; int x = (int)b->x, y = (int)b->y;
        bool out = x < 1 || x > s->w || y > s->h || b->life <= 0; if (y < 1) continue;
        if (out || !isOpen(s, y * s->stride + x)) {
            x = clamp((int)(b->x - b->vx), 1, s->w); y = clamp((int)(b->y - b->vy), 1, s->h); queueBoom(s, y * s->stride + x, 38);
            for (int q = 0; q < 46 && s->ndebris < MAX_DEBRIS; q++) { float a = 3.14159f * (1 + frnd(s)), v = 1.4f + frnd(s) * 2.6f; bool hot = q % 3 != 0; s->debris[s->ndebris++] = (Debris){(float)x + .5f, (float)y + .5f, cosf(a) * v, sinf(a) * v, hot ? 1450 : 500, {(uint8_t)(hot ? M_LAVA : M_GRAVEL), 0, (uint8_t)(rnd(s) >> 11 & 31), 0}}; }
            return true;
        }
        for (int q = 0; q < 3; q++) { int xx = x + (int)(rnd(s) >> 11) % 5 - 2, yy = y - 2 - (int)(rnd(s) >> 11) % 4; if (xx < 1 || yy < 1 || xx > s->w) continue; int i = yy * s->stride + xx; if (s->cells[i].type == M_EMPTY) spawn(s, i, chance(s, 700) ? M_FIRE : M_SMOKE); }
    }
    return false;
}
static bool stepCloud(Sand *s, Ent *b) {
    b->x += b->vx; if (b->x < 14) b->vx = fabsf(b->vx); if (b->x > (float)s->w - 14) b->vx = -fabsf(b->vx);
    if (b->life > 90 && b->life < 60 * 24 - 60) {
        if (chance(s, 760)) { int x = (int)b->x + (int)(rnd(s) >> 9) % 33 - 16, y = (int)b->y + 5; if (x >= 1 && y >= 1 && x <= s->w && y <= s->h && s->cells[y * s->stride + x].type == M_EMPTY) { bool cold = s->temp[y * s->stride + x] < -5; spawn(s, y * s->stride + x, cold ? M_SNOW : M_WATER); } }
        if (chance(s, 2) && inside(s, (int)b->x - 1, (int)b->y + 6)) lightning(s, (int)b->x - 1, (int)b->y + 6);
    }
    return b->life <= 0;
}
static bool stepTornado(Sand *s, Ent *b) {
    b->vx += ((float)b->dir * .55f - b->vx) * .02f; b->x += b->vx + sinf((float)s->tick * .05f) * .25f; if (chance(s, 4)) b->dir = -b->dir;
    if (b->x < 8) b->dir = 1; if (b->x > (float)s->w - 8) b->dir = -1; b->x = fmaxf(2, fminf((float)s->w - 1, b->x));
    int x = (int)b->x, y = clamp((int)b->y, 1, s->h);   // it follows the ground, but does not climb what it can tear down
    if (!solidAt(s, x, y + 1) && !(y < s->h && cls(s, (y + 1) * s->stride + x) == LIQUID)) b->y += 1; else if (solidAt(s, x, y) && !s->plan[y * s->stride + x] && y > 2) b->y -= 1;
    for (int k = 0; k < 260; k++) {
        float up = frnd(s) * FUNNEL, wide = 4 + up * .24f; int xx = (int)(b->x + (frnd(s) * 2 - 1) * wide), yy = (int)(b->y + 2 - up); if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) continue;
        int i = yy * s->stride + xx, t = s->cells[i].type; if (t == M_EMPTY || MAT[t].cls == GASEOUS) continue;
        if (MAT[t].cls == STATIC && (t == M_CLONER || t == M_DRAIN || !chance(s, (uint32_t)(110 / (1 + MAT[t].strength * 2))))) continue;
        fling(s, i, b->vx + (frnd(s) - .5f) * 2, -1.2f - frnd(s));
    }
    return b->life <= 0;
}
static void flyUfo(Sand *s, Ent *b);
static bool stepUfo(Sand *s, Ent *b) {
    if (b->hp <= 0) {                                   // shot down
        b->act = 0; b->v += .08f; b->y += b->v; b->x += b->vx; int x = clamp((int)b->x, 1, s->w), y = clamp((int)b->y, 1, s->h);
        if (chance(s, 500) && s->cells[y * s->stride + x].type == M_EMPTY) spawn(s, y * s->stride + x, M_GREEN_FIRE);
        if (b->y > 1 && (b->y >= (float)s->h || !isOpen(s, y * s->stride + x))) { queueBoom(s, y * s->stride + x, 24); for (int q = 0; q < 30 && s->ndebris < MAX_DEBRIS; q++) { float a = 3.14159f * (1 + frnd(s)), v = 1 + frnd(s) * 2; s->debris[s->ndebris++] = (Debris){(float)x + .5f, (float)y + .5f, cosf(a) * v, sinf(a) * v, 300, {M_METAL, 0, (uint8_t)q, 0}}; } return true; }
        return b->life < -900;
    }
    if (b->mine) { flyUfo(s, b); return false; }
    bool leaving = b->life < 150 || b->got >= 6; if (leaving && b->life > 150) b->life = 150;
    if (leaving) {
        if (b->act != 3 && b->got && b->clan >= 0 && s->clans[b->clan].used) { char n[24]; tell(s, NEWS_TOWN, b->clan, b->got == 1 ? "A flying saucer leaves with one of the %s" : "A flying saucer leaves with some of the %s", clanName(&s->clans[b->clan], n)); }
        b->act = 3; b->v -= .06f; b->y += b->v; b->x += b->vx; return b->y < -12;
    }
    b->y += (fmaxf(8, b->vy) + sinf((float)s->tick * .06f) * 1.5f - b->y) * .04f;
    {                                                   // somebody out in the open
        const Folk *best = NULL; float near = 1e9f;
        for (int k = 0; k < s->nfolk; k++) { const Folk *p = &s->folk[k]; float d = fabsf(p->x - b->x); if (p->inside || p->veil || p->y < b->y + 6 || d > near) continue; near = d; best = p; }
        // if nobody comes up for a while (a roof is in the way), it looks elsewhere
        if (best && near < 6 && ++b->stuck > 200) b->stuck = -240; if (b->stuck < 0) { b->stuck++; best = NULL; }
        float want = best ? best->x - b->x : (float)b->dir * 30; b->act = best && near < 6 ? 1 : 0;
        b->v = fmaxf(-1.1f, fminf(1.1f, want * .06f)); if (!best && (b->x < 14 || b->x > (float)s->w - 14)) b->dir = b->x < 14 ? 1 : -1;
    }
    b->vx += ((b->act == 1 ? b->v * .3f : b->v) - b->vx) * .08f; b->x = fmaxf(4, fminf((float)s->w - 3, b->x + b->vx)); b->v *= .98f;
    return false;
}
// What the beam does to somebody: 0 nothing, 1 has them, 2 they are aboard.
static int beamUp(Sand *s, Ent *b, Folk *p) {
    if (b->act != 1 || fabsf(p->x - b->x) > (b->mine ? 7 : 5) || p->y < b->y) return 0;
    if (p->y - b->y < 9) { b->got++; b->stuck = 0; b->clan = p->clan; puff(s, p->x, p->y - 4, STAR); return 2; }
    for (int y = (int)p->y - 6; y > (int)b->y + 3 && y >= 1; y--) if (solidAt(s, (int)p->x, y)) return 0;       // a roof helps
    p->air = true; p->ladder = p->climb = false; p->job = FLEE; p->timer = 60; p->vx = (b->mine ? b->vx : 0) + (b->x - p->x) * .12f; p->vy += (-.75f - p->vy) * .2f; return 1;
}

// Loosen a cell the way a blast would, and send it flying.
static void smash(Sand *s, int i, float vx, float vy) {
    int t = s->cells[i].type; if (t == M_EDGE || t == M_DRAIN || t == M_CLONER) return;
    if (t == M_STONE || t == M_BRICK) s->cells[i].type = M_GRAVEL; else if (t == M_ICE) s->cells[i].type = M_SNOW;
    else if (t == M_BLOCK) s->cells[i] = (Cell){(uint8_t)blockOf(s->cells[i].aux), 0, s->cells[i].tag, 0};
    else if (MAT[t].cls == STATIC && chance(s, 500)) { put(s, i, M_EMPTY); return; }
    if (!fling(s, i, vx, vy)) wake(s, i);
}
static bool stepMonster(Sand *s, Ent *b) {
    const int k = big(s), tall = MON_H * k, half = 9 * k; int x = (int)b->x, y = (int)b->y;
    if (b->hp <= 0) {
        int cl = b->clan; queueBoom(s, clamp(y - tall / 2, 1, s->h) * s->stride + clamp(x, 1, s->w), 16);
        for (int q = 0; q < 60 && s->ndebris < MAX_DEBRIS; q++) s->debris[s->ndebris++] = (Debris){fmaxf(1, fminf((float)s->w, b->x + (frnd(s) - .5f) * (float)half)), fmaxf(1, fminf((float)s->h, b->y - frnd(s) * (float)tall)), frnd(s) - .5f, -1, ROOM, {M_SALT, 0, (uint8_t)(q & 31), 0}};
        if (cl >= 0 && s->clans[cl].used) { char n[24]; tell(s, NEWS_PEACE, cl, "The %s have slain the monster!", clanName(&s->clans[cl], n)); celebrate(s, cl, 900); }
        return true;
    }
    if (!upright(s)) return b->life <= 0;
    // feet on the ground: over rubble and low hills, through buildings
    int under = 0, in = 0;
    for (int c = -4 * k; c <= 4 * k; c++) { int xx = x + c; if (xx < 1 || xx > s->w) continue; under += y >= s->h || solidAt(s, xx, y + 1); in += y >= 1 && y <= s->h && solidAt(s, xx, y) && !s->plan[y * s->stride + xx]; }
    if (in > 3 * k && y > tall / 2) b->y -= 1; else if (under < 3 * k && y < s->h) b->y += y < tall ? 2 : 1; if (b->y > (float)s->h) b->y = (float)s->h + .5f;
    bool leaving = b->life < 0; b->act = b->act > 0 ? b->act - 1 : 0;       // act: ticks left of breathing fire
    if (!leaving && s->tick % 40 == 0) {                // somewhere to be
        float near = 1e9f, to = 0; for (int q = 0; q < s->nlots; q++) { const Lot *l = &s->lots[q]; float d = (float)(l->x + 11) - b->x; if (l->have > 20 && fabsf(d) < near) { near = fabsf(d); to = d; } }
        if (near > 1e8f) for (int q = 0; q < s->nfolk; q++) { float d = s->folk[q].x - b->x; if (fabsf(d) < near) { near = fabsf(d); to = d; } }
        if (near < 1e8f && fabsf(to) > 6) b->dir = to > 0 ? 1 : -1; else if (near > 1e8f && (x < half + 4 || x > s->w - half - 4)) b->dir = x < s->w / 2 ? 1 : -1;
    }
    if (leaving) b->dir = x < s->w / 2 ? -1 : 1;
    if (!b->act) { b->x += (float)b->dir * .16f * (float)k; b->v += .16f * (float)k; }
    if (!leaving) b->x = fmaxf((float)(4 * k), fminf((float)(s->w - 4 * k), b->x)); else if (b->x < (float)-half || b->x > (float)(s->w + half) || b->life < -3000) return true;
    if (b->v > 5.0f * (float)k) {                       // a footstep
        b->v = 0; s->shake = fmaxf(s->shake, .16f * (float)k); s->ev.boom = fmaxf(s->ev.boom, 7);
        for (int q = 0; q < s->nfolk; q++) { Folk *p = &s->folk[q]; if (p->inside || fabsf(p->x - b->x) > (float)(5 * k) || fabsf(p->y - b->y) > 7) continue; p->hp -= 60; p->hurt = 12; p->by = 0; p->air = true; p->vx = p->x > b->x ? 1.4f : -1.4f; p->vy = -1.2f; }
    }
    for (int q = 0; q < 110 * k; q++) {                 // whatever stands where the body is
        int c = (int)(rnd(s) >> 9) % MON_W, r = (int)(rnd(s) >> 9) % MON_H; if (monsterAt(c, r, 0) == '.') continue;
        int xx = x + (c - 13) * k * b->dir + (int)(rnd(s) >> 11 & 1), yy = y - (MON_H - 1 - r) * k; if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) continue;
        int i = yy * s->stride + xx, u = cls(s, i); if ((u != STATIC && u != POWDER) || (!s->plan[i] && yy > y - 7)) continue;
        smash(s, i, (float)b->dir * (.6f + frnd(s) * 1.6f), -.6f - frnd(s) * 1.4f);
    }
    if (--b->got <= 0) { b->got = 420 + (int)(rnd(s) >> 9) % 200; b->act = 100; }
    if (b->act > 0 && b->act < 84) {                    // fire
        float mx = b->x + (float)(12 * k * b->dir), my = b->y - (float)(21 * k);
        for (int q = 0; q < 5 * k; q++) {
            float a = .05f + frnd(s) * .5f, dx = cosf(a) * (float)b->dir, dy = sinf(a);
            for (int d = 0; d < 34 * k; d++) {
                int xx = (int)(mx + dx * (float)d), yy = (int)(my + dy * (float)d); if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) break;
                int i = yy * s->stride + xx, t = s->cells[i].type;
                if (t == M_EMPTY) { if (chance(s, 110)) spawn(s, i, M_FIRE); continue; }
                if (isOpen(s, i)) continue;
                if (s->temp[i] < 900) { s->temp[i] += 260; heatUp(s, i); wake(s, i); } break;
            }
        }
    }
    return false;
}
// Most people run. Grown-ups with something to throw or shoot keep their distance and use it.
static void faceMonster(Sand *s, Ent *b, Folk *p) {
    float dx = p->x - b->x, far = fabsf(dx); int age = s->clans[p->clan].age; const float k = (float)big(s);
    if (p->inside || p->air || p->rest || far > 60 * k || b->hp <= 0) return;
    bool fights = p->age >= GROWN && age >= AGE_VILLAGE && p->trait != COWARD && far > 14 * k; if (p->id == s->driven) return;
    if (!fights) { if (far < 32 * k && p->job != ENTER) { p->job = FLEE; p->timer = 50; p->ladder = p->climb = false; p->face = dx > 0 ? 1 : -1; } return; }
    if (!chance(s, 11) || s->nfolk == 0) return;
    static const float HIT[AGE_COUNT] = {0, 5, 6, 9, 11, 14}; static const uint8_t C[AGE_COUNT][3] = {{0}, {200, 150, 90}, {220, 220, 230}, {255, 230, 140}, {255, 220, 120}, {130, 250, 255}};
    b->hp -= HIT[age] * (float)(s->nfolk > 40 ? 40.0f / (float)s->nfolk : 1) * .55f; b->clan = p->clan; p->face = dx > 0 ? -1 : 1; p->swing = 8; s->ev.shots++;
    float ty = b->y - 16 * k; spark(s, p->x, p->y - 3, -dx / 14, (ty - p->y) / 14, 13, rgb(C[age][0], C[age][1], C[age][2]));
}
static bool stepEvent(Sand *s, Ent *b) {
    switch (b->kind) {
    case T_METEOR: return stepMeteor(s, b);
    case T_CLOUD: return stepCloud(s, b);
    case T_TORNADO: return stepTornado(s, b);
    case T_UFO: return stepUfo(s, b);
    default: return stepMonster(s, b);
    }
}

/* ---------- drawing ---------- */
static void tint(Sand *s, uint32_t *px, int x, int y, uint32_t c, int f) { if (x >= 1 && y >= 1 && x <= s->w && y <= s->h) { uint32_t *o = &px[(y - 1) * s->w + x - 1]; *o = mix(*o, c, f); } }
static void glowAt(Sand *s, int x, int y, float r, float g, float b) { if (x >= 1 && y >= 1 && x <= s->w && y <= s->h) addGlow(s, x - 1, y - 1, r, g, b); }
static const char *const SAUCER[8] = {".......bbbbb.......", "......bbwbbbb......", "......bbbbbbb......", "...mmmmmmmmmmmmm...", ".mmmmmmmmmmmmmmmmm.", "mmLmmmLmmmLmmmLmmmm", ".ddddddddddddddddd.", "......ddddddd......"};
static uint32_t saucerColor(char c, int x, uint32_t tick) { return c == 'b' ? rgb(110, 230, 220) : c == 'w' ? rgb(240, 255, 255) : c == 'm' ? rgb(176, 184, 206) : c == 'd' ? rgb(92, 98, 126) : (tick / 8 + (uint32_t)x / 4) % 3 ? rgb(255, 210, 70) : rgb(255, 90, 90); }
static void drawEvent(Sand *s, uint32_t *px, const Ent *b, bool thermal) {
    int X = (int)b->x, Y = (int)b->y;
    if (b->kind == T_METEOR) {
        for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) { int d = x * x + y * y; if (d < 18) dot(s, px, X + x, Y + y, d < 5 ? rgb(255, 250, 200) : (hash((uint32_t)(x * 9 + y * 31)) & 3) ? rgb(255, 150, 50) : rgb(120, 60, 40)); }
        glowAt(s, X, Y, 500, 240, 80);
    } else if (b->kind == T_CLOUD) {
        int f = b->life < 90 ? b->life * 2 : b->life > 60 * 24 - 60 ? (60 * 24 - b->life) * 3 : 200; static const int8_t P[6][3] = {{-11, 1, 5}, {-5, -2, 6}, {2, -4, 7}, {9, -1, 6}, {14, 2, 4}, {0, 2, 6}};
        for (int y = -11; y <= 7; y++) for (int x = -17; x <= 19; x++) { bool in = false; for (int q = 0; q < 6 && !in; q++) { int dx = x - P[q][0], dy = y - P[q][1]; in = dx * dx + dy * dy <= P[q][2] * P[q][2]; } if (in && y < 6) { int v = 150 - y * 7; tint(s, px, X + x, Y + y, rgb(v, v + 6, v + 22), f); } }
    } else if (b->kind == T_TORNADO) {
        int fade = b->life < 60 ? b->life * 3 : 180;
        for (int up = 0; up < FUNNEL; up++) {
            float wide = 2 + (float)up * .24f, sway = sinf((float)s->tick * .07f + (float)up * .06f) * (float)up * .05f;
            for (int c = -(int)wide; c <= (int)wide; c++) { float a = (float)c / (wide + .5f), stripe = sinf(asinf(a) * 2 + (float)s->tick * .35f + (float)up * .5f); int v = 120 + (int)(stripe * 46) - (int)(fabsf(a) * 30); tint(s, px, X + c + (int)sway, Y - up, rgb(v, v, v + 14), fade * (stripe > .1f ? 200 : 110) / 200 * (FUNNEL - up / 2) / FUNNEL); }
        }
    } else if (b->kind == T_UFO) {
        if (b->act == 2) for (int y = Y + 4; y < b->dir; y++) { tint(s, px, X, y, rgb(255, 250, 220), 230); tint(s, px, X - 1, y, rgb(255, 70, 60), 150); tint(s, px, X + 1, y, rgb(255, 70, 60), 150); glowAt(s, X, y, 26, 6, 4); }
        if (b->act == 1) for (int y = Y + 5; y <= s->h && !(y > 0 && solidAt(s, X, y)); y++) { int half = 2 + (y - Y) / 9; if (half > 6) half = 6; half += b->mine; for (int c = -half; c <= half; c++) tint(s, px, X + c, y, rgb(150, 255, 190), 60 + ((y + (int)(s->tick / 2)) % 6 < 2 ? 40 : 0)); if (y % 4 == 0) glowAt(s, X, y, 6, 20, 10); }
        for (int r = 0; r < 8; r++) for (int c = 0; c < 19; c++) if (SAUCER[r][c] != '.') dot(s, px, X + c - 9, Y + r - 4, thermal ? rgb(255, 200, 90) : b->hp <= 0 && s->tick & 4 ? rgb(255, 120, 60) : saucerColor(SAUCER[r][c], c, s->tick));
        glowAt(s, X, Y + 2, 30, 60, 60);
    } else if (b->kind == T_MONSTER) {
        const int k = big(s), step = b->act ? 0 : b->v > 2.5f * (float)k; bool breath = b->act > 0 && b->act < 90;
        for (int r = 0; r < MON_H * k; r++) for (int c = 0; c < MON_W * k; c++) {
            char q = monsterAt(c / k, r / k, step); if (q == '.') continue; if (q == 's' && breath && (s->tick / 3 + (uint32_t)r) % 4 < 2) q = 'w';
            int x = X + (c - 13 * k) * b->dir, y = Y - (MON_H * k - 1 - r); bool rim = monsterAt((c - 1 + k) / k - (c % k == 0), r / k, step) == '.' || monsterAt(c / k, r / k - (r % k == 0), step) == '.';
            uint32_t v = thermal ? rgb(255, 150, 60) : monsterColor(q, c, r); if (rim && q == 'g' && !thermal) v = mix(v, rgb(160, 240, 150), 80);
            dot(s, px, x, y, v);
        }
        if (breath) glowAt(s, X + 13 * k * b->dir, Y - 21 * k, 160, 80, 20);
        if (b->hp < b->most && !thermal) for (int c = -10 * k; c <= 10 * k; c++) for (int r = 0; r < 2; r++) dot(s, px, X + c, Y - MON_H * k - 4 + r, (float)(c + 10 * k) / (float)(20 * k) <= b->hp / b->most ? rgb(240, 70, 60) : rgb(50, 26, 40));
    }
}
static uint32_t eventSwatch(int tool, int x, int y, int n) {
    int c = x * 16 / n, r = y * 16 / n; float fx = ((float)x + .5f) / (float)n - .5f, fy = ((float)y + .5f) / (float)n - .5f;
    switch (tool) {
    case T_HEAT: {                                      // a flame over something red hot
        static const char *A[16] = {"................", ".......o........", ".......oo.......", "......ooo..o....", "...o..oyoo.o....", "...oo.oyyooo....", "...oooyyyyoo....", "..ooyyywwyyoo...", "..ooyywwwwyoo...", "..ooyywwwwyoo...", "...ooyywwyoo....", "....oooooooo....", "................", ".rrrrRRRRRRrrrr.", ".rrRRRRRRRRRRrr.", "................"}; char q = A[r][c];
        return q == 'o' ? rgb(255, 110, 30) : q == 'y' ? rgb(255, 196, 50) : q == 'w' ? rgb(255, 250, 210) : q == 'R' ? rgb(255, 120, 70) : q == 'r' ? rgb(200, 50, 40) : rgb(54 + r * 4, 20, 26);
    }
    case T_COOL: {
        static const char *A[16] = {"................", ".......ww.......", ".....w.ww.w.....", "......wwww......", "..w....ww....w..", "..ww...ww...ww..", ".wwwww.ww.wwwww.", "....wwwwwwww....", "....wwwwwwww....", ".wwwww.ww.wwwww.", "..ww...ww...ww..", "..w....ww....w..", "......wwww......", ".....w.ww.w.....", ".......ww.......", "................"};
        return A[r][c] == 'w' ? rgb(236, 250, 255) : rgb(30 + r * 3, 96 + r * 5, 176 + r * 4);
    }
    case T_METEOR: { float mx = fx - .14f, my = fy - .16f, m = sqrtf(mx * mx + my * my), along = -(mx + my) * .707f, off = fabsf(mx - my) * .707f; return m < .13f ? rgb(255, 246, 190) : m < .2f ? rgb(150, 82, 52) : along > 0 && off < .2f - along * .22f ? (off < .09f - along * .08f ? rgb(255, 214, 90) : rgb(250, 110, 30)) : rgb(20, 16, 44); }
    case T_CLOUD: { static const char *A[16] = {"................", "................", "......wwww......", "....wwwwwwww....", "...wwwwwwwwwww..", "..wwwwwwwwwwwww.", "..gwwwwwwwwwwwg.", "...ggggggggggg..", "................", "...b..b..b..b...", "..b..b..b..b....", "................", "....b..b..b..b..", "...b..b..b..b...", "................", "................"}; char q = A[r][c]; return q == 'w' ? rgb(236, 242, 252) : q == 'g' ? rgb(164, 176, 204) : q == 'b' ? rgb(90, 170, 255) : rgb(34, 50, 92); }
    case T_TORNADO: { float wide = .05f + (.46f - fy) * .36f, off = fx - sinf(fy * 9) * .04f; return fabsf(off) < wide && fy > -.44f && fy < .44f ? (sinf(fy * 46 + off * 9) > 0 ? rgb(206, 212, 228) : rgb(136, 144, 170)) : fy > .4f ? rgb(120, 92, 60) : rgb(48, 60, 84); }
    case T_UFO: { int cc = x * 21 / n - 1, rr = y * 21 / n - 4; if (cc >= 0 && cc < 19 && rr >= 0 && rr < 8 && SAUCER[rr][cc] != '.') return saucerColor(SAUCER[rr][cc], cc, 0); return rr >= 8 && abs(cc - 9) < 3 + (rr - 8) / 2 ? rgb(120, 230, 160) : rgb(18, 22, 54); }
    case T_PLAY: {                                      // somebody with an arrow over them
        static const char *A[16] = {"................", "....yyyyyyyy....", ".....yyyyyy.....", "......yyyy......", ".......yy.......", "................", "......hhhh......", "......ssss......", "......skks......", "......ssss......", "....rrrrrrrr....", "....s.rrrr.s....", "....s.rrrr.s....", "......bbbb......", "......b..b......", ".....bb..bb....."}; char q = A[r][c];
        return q == 'y' ? rgb(255, 224, 90) : q == 'h' ? rgb(96, 58, 34) : q == 's' ? rgb(250, 200, 160) : q == 'k' ? rgb(40, 30, 50) : q == 'r' ? rgb(238, 66, 62) : q == 'b' ? rgb(70, 90, 170) : rgb(34, 42, 74);
    }
    case T_PILOT: { int cc = x * 21 / n - 1, rr = y * 21 / n - 9; if (cc >= 0 && cc < 19 && rr >= 0 && rr < 8 && SAUCER[rr][cc] != '.') return SAUCER[rr][cc] == 'b' ? rgb(255, 224, 90) : saucerColor(SAUCER[rr][cc], cc, 0); return r >= 1 && r < 5 && abs(c * 2 - 15) < (5 - r) * 2 ? rgb(255, 224, 90) : rgb(42, 24, 72); }
    default: { char q = monsterAt(x * 17 / n + 9, y * 17 / n - 1, 0); return q == '.' ? rgb(110 - r * 3, 40, 60) : monsterColor(q, x, y); }
    }
}
