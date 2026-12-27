// People and towns in saved scenes. Included by sand.c after people.inc.
//
// The chunk follows the cells. "CLN1" is the current one; "TOWN" was written before there were clans, and becomes one.
// Everything read here is untrusted: counts are checked against the length, every index and enum is clamped or dropped.
#define CLAN_BYTES 27
#define PAIR_BYTES 4
#define FOLK_BYTES 25
#define LOT_BYTES 11
#define PAIRS (SAND_CLANS * (SAND_CLANS - 1) / 2)
#define HEAD 8
static size_t townSize(const Sand *s) { return s->nfolk || s->nlots ? HEAD + SAND_CLANS * CLAN_BYTES + PAIRS * PAIR_BYTES + (size_t)s->nfolk * FOLK_BYTES + (size_t)s->nlots * LOT_BYTES : 0; }
static void put8(uint8_t **o, int v) { *(*o)++ = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static void put16(uint8_t **o, int v) { v = v < -32768 ? -32768 : v > 32767 ? 32767 : v; *(*o)++ = (uint8_t)v; *(*o)++ = (uint8_t)((unsigned)v >> 8); }
static void put24(uint8_t **o, int v) { for (int k = 0; k < 3; k++) *(*o)++ = (uint8_t)((unsigned)v >> (8 * k)); }
static int get16(const uint8_t **p) { int v = (*p)[0] | (*p)[1] << 8; *p += 2; return (int16_t)v; }
static int get24(const uint8_t **p) { int v = (*p)[0] | (*p)[1] << 8 | (*p)[2] << 16; *p += 3; return v; }
static int placeOf(const Sand *s, int id) { if (id) for (int k = 0; k < s->nfolk; k++) if (s->folk[k].id == id) return k; return -1; }

static void saveTown(const Sand *s, uint8_t *o) {
    if (!townSize(s)) return;
    memcpy(o, "CLN1", 4); o += 4; put16(&o, s->nfolk); put16(&o, s->nlots);
    for (int k = 0; k < SAND_CLANS; k++) {
        const Clan *c = &s->clans[k]; put8(&o, c->used); put8(&o, c->first); put8(&o, c->second); put8(&o, c->age); put8(&o, c->enemy + 1); put8(&o, c->attacker);
        put24(&o, c->time); put8(&o, c->extra); put16(&o, c->kills); put16(&o, placeOf(s, c->leader)); put16(&o, c->homeX); put16(&o, c->warTime); put16(&o, c->start); put16(&o, c->razed); put16(&o, c->split); put16(&o, c->calm); put8(&o, c->lull / 30);
    }
    for (int a = 0; a < SAND_CLANS; a++) for (int b = a + 1; b < SAND_CLANS; b++) { put8(&o, (int)s->tension[a][b]); put16(&o, s->truce[a][b]); put8(&o, s->cause[a][b]); }
    for (int k = 0; k < s->nfolk; k++) {
        const Folk *p = &s->folk[k]; put16(&o, (int)p->x); put16(&o, (int)p->y); put24(&o, p->age); put24(&o, p->span); put8(&o, p->clan); put8(&o, p->name); put8(&o, p->trait); put8(&o, p->look); put8(&o, p->load); put8(&o, p->count);
        put8(&o, (int)p->hp); put8(&o, (int)p->anger); put16(&o, p->kills); put16(&o, placeOf(s, p->mate)); put8(&o, p->warrior); put8(&o, p->rage / 4); put8(&o, p->sad / 10);
    }
    for (int k = 0; k < s->nlots; k++) { const Lot *b = &s->lots[k]; put16(&o, b->x); put16(&o, b->base); put8(&o, b->clan); put8(&o, b->stage); put8(&o, b->floors); put8(&o, b->look); put8(&o, b->theme); put8(&o, b->keep); put8(&o, b->done | (b->hurt ? 2 : 0)); }
}
static bool townValid(const uint8_t *p, size_t len) {
    if (!len) return true;
    if (len < HEAD) return false;
    bool old = !memcmp(p, "TOWN", 4); if (!old && memcmp(p, "CLN1", 4)) return false;
    p += 4; int nf = get16(&p), nl = get16(&p);
    if (nf < 0 || nl < 0 || nf > MAX_FOLK || nl > MAX_LOTS) return false;
    if (old) return len == 10 + (size_t)nf * 9 + (size_t)nl * 7;
    if (len != HEAD + SAND_CLANS * CLAN_BYTES + PAIRS * PAIR_BYTES + (size_t)nf * FOLK_BYTES + (size_t)nl * LOT_BYTES) return false;
    for (int k = 0; k < SAND_CLANS; k++) { const uint8_t *c = p + k * CLAN_BYTES; if (c[0] > 1 || c[1] >= 24 || c[2] >= 16 || c[3] >= AGE_COUNT || c[4] > SAND_CLANS || c[5] > 1) return false; }
    p += SAND_CLANS * CLAN_BYTES + PAIRS * PAIR_BYTES;
    for (int k = 0; k < nf; k++, p += FOLK_BYTES) if (p[10] >= SAND_CLANS || p[12] >= TRAITS) return false;
    for (int k = 0; k < nl; k++, p += LOT_BYTES) if (p[4] > RUIN || p[5] >= AGE_COUNT) return false;
    return true;
}
static void loadLot(Sand *s, int x, int base, int clan, int stage, int floors, int look, int theme, int keep, bool done) {
    if (x < 1 || x + LOT - 1 > s->w || base < 26 || base > s->h || s->nlots >= MAX_LOTS) return;
    for (int q = 0; q < LOT; q++) if (s->lotOf[x + q]) return;
    Lot *b = &s->lots[s->nlots++]; *b = (Lot){.x = (int16_t)x, .base = (int16_t)base, .clan = (uint8_t)clan, .look = (uint8_t)look, .theme = (uint8_t)(theme < M_COUNT ? theme : 0), .keep = (uint8_t)clamp(keep, 0, 120)};
    int most = maxFloors(b); if (floors > most) floors = most;
    if (floors <= 0 || stage <= AGE_TOWN) { floors = 0; if (stage > AGE_TOWN) stage = AGE_TOWN; }
    b->stage = (uint8_t)stage; b->floors = (uint8_t)floors; b->top = (int16_t)lotTop(b); drawPlan(s, b, false); b->done = true; inspect(s, b); b->done = done || !b->walls; b->hurt = b->done;       // it may have been cut a moment before
}
static Folk *loadFolk(Sand *s, int x, int y, int look, int load, int count) {
    if (x < 1 || y < 1 || x > s->w || y > s->h || s->nfolk >= MAX_FOLK) return NULL;
    Folk *f = &s->folk[s->nfolk++]; Cell c = {(uint8_t)(load < M_COUNT ? load : 0), 0, 0, 0};
    *f = (Folk){.x = (float)x + .5f, .y = (float)y + .5f, .hp = 100, .id = ++s->nextId, .look = (uint8_t)look, .face = look & 1 ? 1 : -1, .tx = (int16_t)x, .timer = 30};
    if (rawOf(&c) == load && load) { f->load = (uint8_t)load; f->count = (uint8_t)(count > 24 ? 24 : count); }
    return f;
}
static void loadTown(Sand *s, const uint8_t *p, size_t len, int ox, int oy) {       // after the cells; p has passed townValid
    if (!len) return;
    bool old = p[0] == 'T'; p += 4; int nf = get16(&p), nl = get16(&p);
    if (old) {
        p += 2; int c = newClan(s, s->w / 2), age = AGE_TOWN;
        for (int k = 0; k < nf; k++) {
            int x = get16(&p) + ox, y = get16(&p) + oy, ticks = get16(&p), look = *p++, load = *p++, count = *p++; Folk *f = loadFolk(s, x, y, look, load, count); if (!f) continue;
            uint32_t r = rnd(s) >> 9; f->clan = (uint8_t)c; f->name = r & 63; f->trait = (uint8_t)((r >> 6) % TRAITS); f->age = ticks < 0 || ticks >= GROWN ? GROWN + (int)(rnd(s) >> 9) % (YEAR * 25) : ticks; f->span = GROWN + YEAR * (54 + (int)(rnd(s) >> 9) % 26);
        }
        for (int k = 0; k < nl; k++) {
            int x = get16(&p) + ox, base = get16(&p) + oy, floors = *p++, look = *p++, theme = *p++, stage = !floors ? AGE_TOWN : floors < 6 ? AGE_CITY : floors < 14 ? AGE_METROPOLIS : AGE_FUTURE;
            int had = s->nlots; loadLot(s, x, base, s->nfolk ? c : RUIN, stage, floors, look, theme, 0, false); if (s->nlots > had && s->lots[had].stage > age) age = s->lots[had].stage;
        }
        s->clans[c].age = (uint8_t)age; s->clans[c].time = SINCE[age]; if (!s->nfolk) s->clans[c] = (Clan){.enemy = -1};
        countClans(s); digLines(s); return;
    }
    int leader[SAND_CLANS], idAt[MAX_FOLK], mate[MAX_FOLK];
    for (int k = 0; k < SAND_CLANS; k++) {
        Clan *c = &s->clans[k]; bool used = *p++; *c = (Clan){.used = used, .first = p[0], .second = p[1], .age = p[2], .enemy = (int8_t)(p[3] - 1), .attacker = p[4], .mood = TOWN_SETTLING}; p += 5;
        c->time = clamp(get24(&p), 0, 1 << 23); c->extra = clamp(*p++, 0, 42); c->kills = clamp(get16(&p), 0, 32767); leader[k] = get16(&p); c->homeX = clamp(get16(&p) + ox, 1, s->w); c->warTime = clamp(get16(&p), 0, WAR_LIMIT); c->start = clamp(get16(&p), 0, MAX_FOLK);
        c->razed = clamp(get16(&p), 0, 32767); c->split = clamp(get16(&p), -240, 2000); c->calm = clamp(get16(&p), 0, 32767); c->lull = clamp(*p++, 0, 60) * 30;
    }
    for (int k = 0; k < SAND_CLANS; k++) {              // a war needs two sides, and exactly one that started it
        Clan *c = &s->clans[k]; if (!c->used) { *c = (Clan){.enemy = -1}; continue; }
        if (c->enemy >= 0 && (c->enemy == k || !s->clans[c->enemy].used || s->clans[c->enemy].enemy != k || s->clans[c->enemy].attacker == c->attacker || s->peaceful)) c->enemy = -1;
    }
    for (int k = 0; k < SAND_CLANS; k++) { Clan *c = &s->clans[k]; if (c->enemy >= 0 && s->clans[c->enemy].enemy != k) c->enemy = -1; if (c->enemy < 0) c->attacker = false, c->warTime = 0; }
    for (int a = 0; a < SAND_CLANS; a++) for (int b = a + 1; b < SAND_CLANS; b++) { setTension(s, a, b, s->peaceful ? 0 : *p); p++; s->truce[a][b] = s->truce[b][a] = clamp(get16(&p), 0, TRUCE); s->cause[a][b] = s->cause[b][a] = *p++ % CAUSES; }
    for (int k = 0; k < nf; k++) {
        int x = get16(&p) + ox, y = get16(&p) + oy, age = get24(&p), span = get24(&p); const uint8_t *q = p; p += FOLK_BYTES - 10; idAt[k] = 0;
        if (!s->clans[q[0]].used) continue;
        Folk *f = loadFolk(s, x, y, q[3], q[4], q[5]); if (!f) continue;
        idAt[k] = f->id; f->clan = q[0]; f->name = q[1] & 63; f->trait = q[2]; f->span = clamp(span, GROWN + YEAR * 30, GROWN + YEAR * 90); f->age = clamp(age, 0, f->span - 1);
        f->hp = (float)clamp(q[6], 1, 100); f->anger = (float)clamp(q[7], 0, 100); q += 8; f->kills = (uint16_t)clamp(get16(&q), 0, 9999); mate[s->nfolk - 1] = get16(&q);
        f->warrior = *q++ && s->clans[f->clan].enemy >= 0 && f->age >= GROWN; f->rage = s->peaceful ? 0 : (uint16_t)(*q * 4); f->sad = (uint16_t)(q[1] * 10); if (f->warrior) f->job = MARCH, f->tx = 0;
    }
    for (int k = 0; k < s->nfolk; k++) { int m = mate[k]; if (m >= 0 && m < nf && idAt[m] != s->folk[k].id) s->folk[k].mate = idAt[m]; }
    for (int k = 0; k < SAND_CLANS; k++) if (leader[k] >= 0 && leader[k] < nf) { const Folk *f = byId(s, idAt[leader[k]]); if (f && f->clan == k) s->clans[k].leader = f->id; }
    for (int k = 0; k < nl; k++) { int x = get16(&p) + ox, base = get16(&p) + oy, had = s->nlots; loadLot(s, x, base, p[0] < RUIN && s->clans[p[0]].used ? p[0] : RUIN, p[1], p[2], p[3], p[4], p[5], p[6] & 1); if (s->nlots > had && p[6] & 2) s->lots[had].hurt = 1; p += LOT_BYTES - 4; }
    countClans(s); digLines(s);
    for (int k = 0; k < SAND_CLANS; k++) if (s->clans[k].used && !s->clans[k].pop) vanish(s, k);      // everybody fell off the edge of a smaller world
    s->nnews = 0;
}
static void clearTown(Sand *s) {
    s->nfolk = s->nlots = s->npuffs = s->nshots = s->ngraves = s->nnews = s->whose = s->sweep = s->desperate = 0;
    for (int k = 0; k < SAND_CLANS; k++) s->clans[k] = (Clan){.enemy = -1};
    memset(s->tension, 0, sizeof s->tension); memset(s->truce, 0, sizeof s->truce); memset(s->cause, 0, sizeof s->cause); memset(s->lastSmall, 0, sizeof s->lastSmall);
    memset(s->plan, 0, (size_t)s->n); memset(s->lotOf, 0, (size_t)s->stride); memset(s->shun, 0, (size_t)s->stride); memset(s->street, 0, (size_t)s->stride * 4); digLines(s);
}
