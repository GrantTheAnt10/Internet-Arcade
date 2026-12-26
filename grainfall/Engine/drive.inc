// A person or a UFO under the player's control. Included by sand.c last.

static Ent *myUfo(const Sand *s) { for (int e = 0; e < s->nents; e++) if (s->ents[e].mine && s->ents[e].hp > 0) return (Ent *)&s->ents[e]; return NULL; }
void sand_drive(Sand *s, float dx, float dy, int buttons) {
    s->padX = dx > -1 ? fminf(1, dx) : -1; s->padY = dy > -1 ? fminf(1, dy) : -1; s->pad = buttons & 7;     // written so that NaN ends up as a number
}
void sand_drive_end(Sand *s) {
    Folk *p = byId(s, s->driven); if (p) { p->mine = false; if (!p->inside && p->job != ENTER) letGo(p, IDLE, 30); }
    s->driven = 0; sand_drive(s, 0, 0, 0);
    for (int e = 0; e < s->nents; e++) if (s->ents[e].mine) { Ent *b = &s->ents[e]; b->mine = false; b->life = 150; b->v = 0; }
}
int sand_driver(const Sand *s, SandDriver *o) {
    SandDriver d = {0}; const Ent *b = myUfo(s);
    if (b) { d.kind = DRIVE_UFO; d.x = b->x - 1; d.y = b->y - 1; d.health = b->hp / 300; d.cargo = b->got; }
    else if (s->driven) for (int k = 0; k < s->nfolk; k++) if (s->folk[k].id == s->driven) {
        const Folk *p = &s->folk[k]; d.kind = DRIVE_PERSON; d.id = p->id; d.x = p->x - 1; d.y = p->y - 4; d.health = fmaxf(0, fminf(1, p->hp / 100)); d.cargo = p->count; if (p->count) matName(d.load, p->load);
    }
    if (o) *o = d;
    return d.kind;
}
static bool possess(Sand *s, int x, int y) {
    int id = sand_person_near(s, x, y, 20); Folk *p = byId(s, id); if (!p) return false;
    if (id == s->driven) return true;
    sand_drive_end(s); s->driven = id; p->mine = true; letGo(p, MOVE, 60); p->warrior = false; p->rage = 0; ring(s, p->x, p->y - 3, rgb(255, 224, 90)); return true;
}
static uint64_t keyOf(const Folk *p) { return (uint64_t)(uint32_t)p->span << 32 | 1u << 31 | (uint32_t)(p->trait & 127) << 16 | (uint32_t)p->look << 8 | p->name; }
uint64_t sand_driver_key(const Sand *s) { const Folk *p = byId((Sand *)s, s->driven); return p ? keyOf(p) : 0; }
bool sand_drive_again(Sand *s, uint64_t key) {
    for (int k = 0; key && k < s->nfolk; k++) { Folk *p = &s->folk[k]; if (keyOf(p) != key) continue; sand_drive_end(s); s->driven = p->id; p->mine = true; p->warrior = false; if (!p->inside) letGo(p, MOVE, 60); return true; }
    return false;
}
// Shots fired by the player also hurt what is in ents[].
static bool hitEvent(Sand *s, float x, float y, float dmg, int clan) {
    for (int e = 0; e < s->nents; e++) {
        Ent *b = &s->ents[e]; if (b->hp <= 0 || b->mine) continue;
        if (b->kind == T_MONSTER) { const int k = big(s); int c = (int)((x - b->x) / (float)k * (float)b->dir) + 13, r = MON_H - 1 - (int)((b->y - y) / (float)k); if (monsterAt(c, r, 0) == '.') continue; b->hp -= dmg * 2; b->clan = clan; }
        else if (b->kind == T_UFO) { if (fabsf(x - b->x) > 9 || fabsf(y - b->y) > 4) continue; b->hp -= dmg; }
        else continue;
        spark(s, x, y, 0, -.4f, 14, rgb(255, 200, 120)); return true;
    }
    return false;
}
static void attack(Sand *s, Folk *p) {
    const int age = s->clans[p->clan].age; const Weapon *w = &WEAPON[age]; Folk *f = NULL; float near = 1e9f; const float my = fabsf(s->padY) > .4f && fabsf(s->padX) < .4f ? s->padY : 0;
    const float reach = w->speed > 0 ? (float)w->range : (float)w->reach + 1;
    for (int k = 0; k < s->nfolk; k++) {                // the nearest one on the side they face
        Folk *q = &s->folk[k]; float dx = (q->x - p->x) * (float)p->face, dy = q->y - p->y, d = fabsf(dx) + fabsf(dy) * 1.5f;
        if (q == p || q->inside || dx < -2 || fabsf(dx) > reach || fabsf(dy) > (w->speed > 0 ? 30 : 7) || d > near || (fabsf(dx) > (float)w->reach + 1 && !clearShot(s, p->x, p->y - 3, q->x, q->y - 3))) continue;
        near = d; f = q;
    }
    p->swing = 10; p->reload = 22;
    if (f) offend(s, f->clan, p->clan, 6, INSULT);
    if (f && fabsf(f->x - p->x) <= (float)w->reach + 1 && fabsf(f->y - p->y) <= 7) { strike(s, p, f, w->dmg * 1.8f, .6f); return; }
    if (w->speed <= 0) { hitEvent(s, p->x + (float)(p->face * 3), p->y - 3, w->dmg, p->clan); return; }
    if (s->nshots >= MAX_SHOTS) return;
    float vx = w->speed * (float)p->face, vy = 0; if (my != 0) { vx *= .35f; vy = w->speed * my; }
    if (f && my == 0) { float dx = f->x - p->x, dy = f->y - p->y, t = sqrtf(dx * dx + dy * dy) / w->speed + .1f; vx = dx / t; vy = dy / t; if (age < AGE_CITY) vy -= .025f * t; }
    p->swing = 8; p->reload = (uint8_t)(age >= AGE_METROPOLIS ? 10 : 24); s->ev.shots++;
    s->shots[s->nshots++] = (Shot){p->x + (float)p->face * 2, p->y - 3, vx, vy, w->gun * 1.5f, (int)((float)w->range * 1.4f / w->speed) + 2, p->id, (uint8_t)age, p->clan, true};
}
static void dig(Sand *s, Folk *p, int x, int y) {
    const bool side = fabsf(s->padX) > .4f || fabsf(s->padY) < .5f; int x0 = x - 2, x1 = x + 2, y0 = y - 9, y1 = y - 6;
    if (side) { x0 = p->face > 0 ? x : x - 3; x1 = p->face > 0 ? x + 3 : x; y0 = y - 6; y1 = y; } else if (s->padY > 0) { y0 = y + 1; y1 = y + 2; }
    bool any = false;
    for (int yy = y0; yy <= y1; yy++) for (int xx = x0; xx <= x1; xx++) {
        if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) continue;
        int i = yy * s->stride + xx, raw = rawOf(&s->cells[i]); if (!raw) continue;
        int own = s->owner[xx]; if (own && own != p->clan + 1 && s->plan[i]) offend(s, own - 1, p->clan, .03f, THEFT);
        if ((!p->count || raw == p->load) && p->count < 24) { p->load = (uint8_t)raw; p->count++; }        // hands full: it is just gone
        put(s, i, M_EMPTY); s->temp[i] = ROOM; any = true;
    }
    if (any) { p->swing = 6; p->reload = 7; }
}
static void place(Sand *s, Folk *p, int x, int y) {       // a wall in front, a pillar underfoot, or a bridge ahead
    if (!p->count) return;
    int cx = x + p->face * 2, cy = 0; const bool down = s->padY > .5f && fabsf(s->padX) < .4f;
    if (down) { if (y < 6 || firm(s, x, y - 5) || !isOpen(s, y * s->stride + x)) return; cx = x; cy = y; }
    else if (cx < 1 || cx > s->w) return;
    else if (fabsf(s->padX) > .4f) { cx = x + p->face; cy = y + 1; if (cx < 1 || cx > s->w || cy > s->h) return; if (!isOpen(s, cy * s->stride + cx)) { cx += p->face; if (cx < 1 || cx > s->w) return; } if (!isOpen(s, cy * s->stride + cx)) return; }
    else { for (int k = 0; k < 9 && !cy && y - k >= 1; k++) if (isOpen(s, (y - k) * s->stride + cx)) cy = y - k; if (!cy) return; }
    int i = cy * s->stride + cx, t = p->load; if (MAT[t].cls == STATIC) put(s, i, t); else { put(s, i, M_BLOCK); s->cells[i].aux = (uint8_t)t; }
    s->temp[i] = MAT[t].start; p->count--; p->reload = 3; if (down) p->y -= 1;
}
static void driveFolk(Sand *s, Folk *p, int x, int y, bool stands, float v) {
    const float mx = s->padX, my = s->padY; p->job = MOVE; p->timer = 60; p->foe = 0; p->tx = (int16_t)x; if (stands) p->foot = 0;
    if (!p->reload) { if (s->pad & 1) attack(s, p); else if (s->pad & 2) dig(s, p, x, y); else if (s->pad & 4) place(s, p, x, y); }
    y = (int)p->y;
    if (my > .6f && fabsf(mx) < .5f && !s->pad && s->lotOf[x]) {        // in through a door
        const Lot *b = &s->lots[s->lotOf[x] - 1]; if (homes(b) && abs(doorOf(b) - x) <= 4 && abs(b->base - y) < 5) { p->lot = s->lotOf[x]; p->tx = (int16_t)doorOf(b); p->job = ENTER; p->timer = 160; return; }
    }
    if (my < -.5f && !(s->pad & 3) && stands && y > 6 && !firm(s, x, y - 6)) { p->air = true; p->vy = -1.55f; p->vx = mx * .8f; return; }
    if (fabsf(mx) > .25f && !((s->pad & 4) && s->tick % 3)) advance(s, p, mx > 0 ? 1 : -1, v * 1.5f * fminf(1, fabsf(mx) * 1.2f));      // walls are climbed by walking into them
    x = (int)p->x; y = (int)p->y; if (!p->climb && cls(s, y * s->stride + x) != LIQUID && !firm(s, x, y + 1) && !firm(s, x, y)) p->air = true;
}

static void flyUfo(Sand *s, Ent *b) {
    b->life = 600; b->hp = fminf(300, b->hp + .05f); if (b->stuck > 0) b->stuck--;
    b->vx += (s->padX * 1.9f - b->vx) * .1f; b->v += (s->padY * 1.6f - b->v) * .1f;
    float nx = fmaxf(10, fminf((float)s->w - 9, b->x + b->vx)), ny = fmaxf(6, fminf((float)s->h - 4, b->y + b->v));
    int hx = 0, hy = 0; for (int k = -8; k <= 8; k += 4) for (int q = -3; q <= 3; q += 3) { if (abs(k) > 5 && q) continue; hx += solidAt(s, (int)nx + k, (int)b->y + q) && !solidAt(s, (int)b->x + k, (int)b->y + q); hy += solidAt(s, (int)b->x + k, (int)ny + q) && !solidAt(s, (int)b->x + k, (int)b->y + q); }
    if (hx) b->vx = 0; else b->x = nx; if (hy) b->v = 0; else b->y = ny;
    b->act = s->pad & 2 ? 2 : s->pad & 1 ? 1 : 0; const int x = (int)b->x, y = (int)b->y;
    if (b->act == 1) for (int k = 0; k < 40; k++) {     // the beam stirs up whatever is loose
        int yy = y + 6 + (int)(rnd(s) >> 9) % 90, xx = x + (int)(rnd(s) >> 9) % 11 - 5; if (xx < 1 || yy < 1 || xx > s->w || yy > s->h) continue;
        int i = yy * s->stride + xx, c = cls(s, i); if ((c == POWDER || c == LIQUID) && isOpen(s, i - s->stride)) fling(s, i, (b->x - (float)xx) * .05f, -1.6f);
    }
    if (b->act == 2) {
        int yy = y + 4; while (yy < 1 || (yy <= s->h && isOpen(s, yy * s->stride + x))) yy++;
        bool stopped = false; for (int q = y + 5; q < yy && !stopped; q++) if (hitEvent(s, b->x, (float)q, 4, -1)) { stopped = true; yy = q; }
        b->dir = yy;                                    // where the beam ends, for drawing
        for (int k = 0; k < s->nfolk; k++) { Folk *p = &s->folk[k]; if (!p->inside && fabsf(p->x - b->x) < 2.5f && p->y > b->y && p->y <= (float)yy + 5) { p->hp -= 5; p->hurt = 12; } }
        if (!stopped) for (int q = -1; q <= 1; q++) for (int r = 0; r < 3; r++) { int xx = x + q, y2 = yy + r; if (xx < 1 || xx > s->w || y2 > s->h) continue; int i = y2 * s->stride + xx; if (s->temp[i] < 2700) s->temp[i] += 260; heatUp(s, i); wake(s, i); }
        if (!stopped && s->tick % 12 == 0 && yy <= s->h) queueBoom(s, yy * s->stride + x, 5);
    }
    if (s->pad & 4 && !b->stuck && s->nents < MAX_ENTS) { b->stuck = 40; s->ents[s->nents++] = (Ent){.kind = T_BOMB, .life = 240, .x = b->x, .y = fmaxf(1, b->y + 6)}; }
}
static void drawDriven(Sand *s, uint32_t *px) {
    const Folk *p = byId(s, s->driven); if (!p || p->inside) return;
    int x = (int)p->x, y = (int)p->y - 12 - (int)(s->tick / 12 & 1); for (int r = 0; r < 3; r++) for (int c = -2 + r; c <= 2 - r; c++) dot(s, px, x + c, y + r, rgb(255, 224, 90));
}
