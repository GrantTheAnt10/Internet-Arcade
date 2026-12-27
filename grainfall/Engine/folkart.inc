// Drawing the people, their buildings and their wars. Included by sand.c after people.inc.
static inline uint32_t mix(uint32_t a, uint32_t b, int f) {     // f of 256 toward b
    uint32_t rb = ((a & 0xff00ff) * (uint32_t)(256 - f) + (b & 0xff00ff) * (uint32_t)f) >> 8 & 0xff00ff, g = ((a & 0xff00) * (uint32_t)(256 - f) + (b & 0xff00) * (uint32_t)f) >> 8 & 0xff00;
    return rb | g | 0xff000000u;
}
static void dot(Sand *s, uint32_t *px, int x, int y, uint32_t c) { if (x >= 1 && y >= 1 && x <= s->w && y <= s->h) px[(y - 1) * s->w + x - 1] = c; }
static uint32_t flagOf(const Sand *s, int clan) { return clan < RUIN ? colorOf(s, clan) : rgb(120, 120, 128); }
static bool standing(const Lot *b, int y) { return !b->walls || y > b->low || y > b->base - b->up * 8; }     // is this row up yet?

// A door on its way open: flaps and lift doors part in the middle, the others swing aside. Behind it is a lit room.
static uint32_t doorway(const Lot *b, int dx, int up) {
    bool parts = b->floors || b->stage == AGE_CAMP; int half = b->floors ? 2 : 1, wide = parts ? half + 1 : 3, gone = (b->door * wide + DOOR_OPEN / 2) / DOOR_OPEN;
    int from = parts ? abs(dx) : (b->look & 1 ? 1 - dx : dx + 1);            // columns from where the gap starts
    if (from >= gone) return b->stage == AGE_CAMP ? rgb(74, 48, 46) : b->stage == AGE_FUTURE ? rgb(96, 214, 236) : from == gone ? rgb(176, 122, 76) : rgb(122, 78, 48);
    return b->stage == AGE_FUTURE ? rgb(206 + up * 6, 236, 255) : b->stage == AGE_CAMP ? rgb(214 - up * 14, 128 - up * 10, 60) : rgb(255, 196 + up * 5, 104 + up * 9);
}
// One cell of a building or of a blueprint that has yet to be built. `c` is the colour it would have had.
static uint32_t planColor(const Sand *s, int i, int x, int y, int t, uint32_t c) {      // x, y in stride space
    int p = s->plan[i], kind = p & 7; bool lit = ((uint32_t)(p >> 3) * 7 + s->tick / 900 + (uint32_t)x / 23 * 5) % 8 < (s->daylit ? 1 : 5);      // lamps go on in the evening
    if (kind == P_FOOT || !kind || !s->lotOf[x] || t == M_VIRUS) return c;
    const Lot *b = &s->lots[s->lotOf[x] - 1]; bool up = standing(b, y); if (b->clan == RUIN) lit = false;
    bool shop = b->floors && y > b->base - 7;               // kept dim, so that people in the street stand out
    if (kind == P_GLASS && fits(p, t)) {
        if (!up) return c;
        if (shop) return lit ? rgb(150, 108, 62) : rgb(38, 54, 78);
        if (b->stage == AGE_FUTURE) return lit ? rgb(255, 236 - (p >> 5) * 8, 196 - (p >> 5) * 18) : rgb(40, 84, 128);
        return b->floors && y % 8 == b->base % 8 && x % 4 == 0 ? rgb(120, 96, 70) : lit ? rgb(255, 212 - (p >> 5) * 4, 122 - (p >> 5) * 6) : rgb(58, 84, 116);
    }
    if (openType(t)) {
        if (t) return c;
        if (kind == P_DOOR && b->door && up) return doorway(b, x - doorOf(b), b->base - y);
        if (kind == P_DOOR) return b->stage == AGE_CAMP ? (up ? rgb(44, 28, 30) : c) : up && b->low < b->base - 5 ? (b->floors ? rgb(96, 62, 46) : rgb(96, 58, 34)) : up && !b->walls ? rgb(96, 58, 34) : c;
        if (kind == P_GLASS && up) return shop ? rgb(30, 28, 40) : lit ? b->stage == AGE_FUTURE ? rgb(150, 130, 120) : rgb(150, 112, 58) : rgb(26, 28, 40);
        return (x + y) & 1 && y > b->low - 26 ? mix(c, rgb(96, 156, 235), 50) : c;          // the next floors, as a blueprint
    }
    if (MAT[t].cls != STATIC || (MAT[t].fuel && s->cells[i].aux)) return c;
    switch (kind) {
    case P_CLOTH: {                                     // canvas in the clan's colour, with a pale stripe
        int dx = x - b->x - (b->look & 1 ? 14 : 8), up2 = b->base - y; uint32_t q = (dx + 40 + (dx < 0 ? -up2 / 2 : up2 / 2)) % 5 < 2 ? rgb(236, 222, 190) : flagOf(s, b->clan);
        return mix(mix(q, c, 50), rgb(20, 12, 20), dx > 1 ? 76 : dx == 0 ? 0 : 20);
    }
    case P_ROOF: return b->stage == AGE_VILLAGE ? mix(rgb(206 - (int)(hash((uint32_t)(x * 5 + y)) & 31), 160 - (int)(hash((uint32_t)(x * 5 + y)) & 31), 78), y % 2 ? c : rgb(80, 50, 20), 70) : mix(c, y % 3 == 0 ? rgb(20, 8, 16) : rgb(70, 24, 40), 110);
    case P_TRIM: return up ? mix(flagOf(s, b->clan), rgb(255, 255, 255), (s->tick / 8 + (uint32_t)y) % 24 < 3 ? 170 : 40) : c;
    case P_WALL: if (shop) c = mix(c, rgb(16, 14, 26), 90); return b->stage == AGE_FUTURE ? mix(c, rgb(38, 52, 92), 190) : b->stage == AGE_METROPOLIS ? mix(c, rgb(150, 160, 186), 84) : c;
    }
    return c;
}

static void drawWeapon(Sand *s, uint32_t *px, const Folk *p, int X, int Y) {
    int age = s->clans[p->clan].age, f = p->face; bool gun = shoots(s, p), swing = p->swing > 4;
#define W(a, b, col) dot(s, px, X + f * (a), Y - (b), col)
    uint32_t wood = rgb(190, 132, 70), steel = rgb(222, 232, 248), dark = rgb(96, 100, 118);
    if (gun && age < AGE_CITY) { W(2, 5, wood); W(3, 4, wood); W(3, 3, wood); W(2, 2, wood); if (p->swing) W(1, 3, steel); else { W(1, 4, steel); } return; }
    switch (age) {
    case AGE_CAMP: if (swing) { W(2, 3, wood); W(3, 3, wood); W(4, 3, wood); W(4, 4, wood); } else { W(2, 4, wood); W(2, 5, wood); W(2, 6, wood); W(3, 6, wood); } break;
    case AGE_VILLAGE: for (int k = swing ? 2 : 0; k < (swing ? 7 : 5); k++) W(k, 3, k == (swing ? 6 : 4) ? steel : wood); break;
    case AGE_TOWN: if (swing) { for (int k = 2; k < 6; k++) W(k, 3, k == 2 ? wood : steel); } else { W(2, 3, wood); W(2, 4, steel); W(3, 5, steel); W(3, 6, steel); } break;
    default:
        for (int k = 1; k < 5; k++) W(k, 3, age == AGE_FUTURE ? (k > 2 ? rgb(130, 250, 255) : rgb(236, 240, 250)) : age == AGE_CITY && k < 3 ? wood : dark);
        if (age != AGE_FUTURE) W(1, 2, wood);
        if (p->swing > 5) { W(5, 3, rgb(255, 250, 200)); W(6, 3, rgb(255, 200, 80)); W(6, 4, rgb(255, 160, 60)); addGlow(s, X + f * 6 - 1, Y - 4, 40, 28, 12); }
    }
#undef W
}
static void drawPerson(Sand *s, uint32_t *px, const Folk *p, bool thermal) {
    static const uint8_t SKIN[4][3] = {{255, 220, 185}, {234, 182, 134}, {176, 118, 76}, {112, 72, 48}}, HAIR[4][3] = {{88, 56, 36}, {206, 154, 66}, {62, 54, 66}, {170, 82, 40}};
    const uint8_t *b = SKIN[p->look >> 3 & 3], *h = HAIR[p->look >> 5 & 3]; const Clan *cl = &s->clans[p->clan];
    int age = cl->age, act = p->job == ACT ? p->act : -1; bool works = p->job >= FETCH && p->job <= BUILD, child = p->age < GROWN, boss = leads(s, p);
    uint32_t shirt = colorOf(s, p->clan), skin = rgb(b[0], b[1], b[2]), hair = elder(p) ? rgb(206, 208, 216) : rgb(h[0], h[1], h[2]), legs = age == AGE_CAMP ? skin : age == AGE_VILLAGE ? rgb(120, 86, 58) : age == AGE_FUTURE ? rgb(214, 222, 238) : rgb(66, 78, 128), hem = age == AGE_CAMP ? mix(shirt, rgb(60, 30, 24), 90) : shirt, hat = hair;
    if (!child) switch (age) {
        case AGE_VILLAGE: if (works) hat = rgb(238, 206, 116); break;
        case AGE_TOWN: hat = works ? rgb(238, 206, 116) : p->look & 1 ? rgb(116, 84, 62) : hair; break;
        case AGE_CITY: case AGE_METROPOLIS: hat = works ? rgb(255, 206, 40) : p->warrior ? rgb(86, 104, 84) : p->look & 1 ? mix(shirt, rgb(0, 0, 0), 70) : hair; break;
        case AGE_FUTURE: hat = works ? rgb(255, 206, 40) : p->warrior || p->look & 1 ? rgb(238, 242, 250) : hair;
    }
    if (p->job == DOUSE) hat = rgb(226, 44, 34);
    if (p->hurt > 6) shirt = skin = rgb(255, 255, 255);
    else if (p->rage || p->anger > 70) skin = mix(skin, rgb(255, 40, 30), 130);
    else if (p->sick) skin = mix(skin, rgb(140, 220, 60), 150);
    if (thermal) shirt = skin = hair = legs = hem = hat = rgb(255, 170, 60);
    int g = s->g == 1 || s->g == 7 ? 0 : s->g & 6, ux = -DX[g], uy = -DY[g], rx = -uy, ry = ux, X = (int)p->x, Y = (int)p->y, beat = (int)(s->tick / 7 + (uint32_t)p->id);
    if (!thermal && !g && !(p->ladder || p->climb)) for (int r = 0; r < (p->rest ? 3 : child ? 5 : 7); r++) for (int c = p->rest ? -4 : -2; c <= (p->rest ? 3 : 2); c++) {     // a soft shadow lifts them off whatever is behind
        int x = X + c, y = Y - r; if (x < 1 || y < 1 || x > s->w || y > s->h) continue;
        uint32_t *o = &px[(y - 1) * s->w + x - 1]; *o = mix(*o, rgb(10, 8, 18), abs(c) == 2 ? 70 : 130);
    }
    if (p->rest) {                                      // flat out, seeing stars
        for (int c = -3; c <= 2; c++) dot(s, px, X + c, Y, c == -3 ? hair : c == -2 ? skin : c < 1 ? shirt : legs); dot(s, px, X - 2, Y - 1, skin); dot(s, px, X - 1, Y - 1, shirt); dot(s, px, X, Y - 1, shirt);
        if (p->rest > 40 && !thermal) for (int k = 0; k < 3; k++) { float a = (float)s->tick * .12f + (float)k * 2.1f; dot(s, px, X - 2 + (int)lrintf(cosf(a) * 3), Y - 4 + (int)lrintf(sinf(a) * 1.3f), rgb(255, 230, 90)); }
        return;
    }
    if ((act == DANCE || act == PLAY) && beat % 3 == 0 && !p->air) Y--;
#define AT(c, r, col) dot(s, px, X + rx * (c) + ux * (r), Y + ry * (c) + uy * (r), col)
    int walk = (int)((s->tick / 5 + p->look) & 1); bool there = abs(p->tx - (int)p->x) <= 1, moving = works || p->job == FLEE || (p->job == DOUSE && !there) || p->job == HOME || (p->job == ENTER && !there) || p->job == MOVE || p->job == TRADE || (p->job == ACT && !there && act != YIELD) || (p->job == IDLE && p->stroll > 0 && !there);
    bool arms = (p->count && !p->warrior) || p->air || p->climb || p->ladder || act == YIELD || (act == DANCE && beat & 1);
    if (p->timer > 0 && p->job == IDLE) moving = false;
    if (p->job == MARCH || p->job == FIGHT) moving = !p->swing && !(p->foe && p->job == MARCH);
    if (p->job == DIG || p->job == BUILD) moving = false;
    if (child) { int big = p->age > GROWN / 2; AT(0, 0, legs); if (big && !walk) AT(1, 0, legs); for (int c = -1; c <= 1; c++) AT(c, 1, shirt); if (big) for (int c = -1; c <= 1; c++) AT(c, 2, shirt); AT(0, 2 + big, skin); AT(p->face, 2 + big, skin); AT(0, 3 + big, hair); AT(-p->face, 3 + big, hair); if (arms || (act == PLAY && walk)) { AT(-2, 2 + big, skin); AT(2, 2 + big, skin); } return; }
    if (act == SIT || (act == MOURN && there)) { if (act == SIT && there) Y++, AT(p->face, 1, legs), AT(2 * p->face, 1, legs); else if (act == MOURN) AT(0, 0, legs), AT(-p->face, 0, legs); if (Y > (int)p->y && firm(s, X, Y)) Y--; }
    if (moving && walk) { AT(-1, 0, legs); AT(1, 0, legs); } else { AT(0, 0, legs); if (!moving) AT(1, 0, legs); }
    AT(0, 1, legs); if (!moving) AT(1, 1, legs);
    for (int c = -1; c <= 1; c++) { AT(c, 2, hem); AT(c, 3, shirt); }
    int head = act == MOURN && there ? p->face : 0;
    AT(head, 4, skin); AT(head + p->face, 4, age == AGE_FUTURE && hat != hair && !works && !thermal ? rgb(70, 214, 246) : skin); AT(head - p->face, 4, hair);
    for (int c = -1; c <= 1; c++) AT(head + c, 5, hat);
    if (thermal) return;
    if (hat != hair && age >= AGE_VILLAGE && age < AGE_FUTURE) AT(head + 2 * p->face, 5, hat);         // a brim
    if (age == AGE_CAMP && p->look & 1) AT(-p->face, 3, rgb(140, 94, 56));
    if (elder(p)) { AT(2 * p->face, 3, skin); for (int r = 0; r < 3; r++) AT(3 * p->face, r, rgb(150, 104, 62)); }     // a walking stick
    if (boss) { uint32_t gold = rgb(255, 214, 60); if (age == AGE_CAMP) { AT(-p->face, 6, rgb(255, 80, 60)); AT(-p->face, 7, rgb(255, 80, 60)); AT(0, 6, rgb(255, 240, 220)); } else { for (int c = -1; c <= 1; c++) AT(c, 6, gold); AT(-1, 7, gold); AT(1, 7, gold); } }
    if (p->warrior || p->job == FIGHT) {
        if (p->warrior) { AT(p->face, 3, skin); drawWeapon(s, px, p, X, Y); }
        else { int fist = p->swing > 5 ? 3 : 2; for (int c = 2; c <= fist; c++) AT(p->face * c, 3, skin); AT(p->face * fist, 4, skin); if (!p->swing) AT(-p->face * 2, 4, skin); if (p->swing > 6) dot(s, px, X + p->face * 4, Y - 5, rgb(255, 240, 120)); }
    } else if (act == YIELD) { AT(-2, 4, skin); AT(-2, 5, skin); AT(2, 4, skin); AT(2, 5, skin); if (p->id % 3 == 0) { for (int r = 4; r < 9; r++) AT(3, r, rgb(170, 130, 90)); for (int r = 7; r < 9; r++) for (int c = 4; c < 7; c++) AT(c, r + ((c + beat) & 1), rgb(250, 250, 255)); } }
    else if (arms) { AT(-2, 4, skin); AT(2, 4, skin); }
    else if (act == WAVE) { AT(2, beat & 1 ? 5 : 4, skin); AT(3, beat & 1 ? 6 : 5, skin); }
    else if (p->job == DOUSE) { if (hoses(s, p)) { AT(2 * p->face, 3, skin); AT(3 * p->face, 3, rgb(255, 210, 60)); AT(4 * p->face, 4, rgb(200, 206, 220)); } else { AT(2 * p->face, 3 + (p->swing > 2), skin); for (int c = 2; c < 5; c++) AT(c * p->face, 2 + (p->swing > 2) * 3, rgb(150, 160, 180)); } }
    else if (p->job == BUILD || p->job == DIG) { AT(2 * p->face, 2 + walk * 2, rgb(200, 206, 220)); AT(3 * p->face, 2 + walk * 3, rgb(200, 206, 220)); }     // swinging a tool
    if (p->count && !p->warrior) { uint32_t m = shade(p->load, 0, 12, X, Y, s->tick); int top = boss ? 8 : 6; for (int c = -1; c <= 1; c++) { AT(c, top, m); if (p->count > 5) AT(c, top + 1, mix(m, rgb(255, 255, 255), 50)); } }
#undef AT
}

static void drawVeiled(Sand *s, uint32_t *px, const Folk *p, bool thermal) {        // somebody in a doorway, half gone already
    uint32_t was[16][13]; int X = (int)p->x - 6, Y = (int)p->y - 13;
#define CELLS for (int r = 0; r < 16; r++) for (int c = 0; c < 13; c++) if (X + c >= 1 && X + c <= s->w && Y + r >= 1 && Y + r <= s->h)
    CELLS was[r][c] = px[(Y + r - 1) * s->w + X + c - 1];
    drawPerson(s, px, p, thermal);
    CELLS { uint32_t *o = &px[(Y + r - 1) * s->w + X + c - 1]; *o = mix(*o, was[r][c], p->veil * 256 / VEIL); }
#undef CELLS
}
static void drawFlag(Sand *s, uint32_t *px, int x, int y, int pole, uint32_t c) {       // (x, y) is the foot of the pole
    for (int q = 0; q < pole; q++) dot(s, px, x, y - q, rgb(170, 160, 160));
    for (int k = 1; k <= 5; k++) { int wave = (int)((s->tick / 9 + (uint32_t)(10 - k)) % 4) == 0; for (int r = 0; r < 3; r++) if (k < 5 || r != 1) dot(s, px, x + k, y - pole + 1 + r + wave, r == 2 ? mix(c, 0xff000000u, 70) : c); }
}
static void drawLot(Sand *s, uint32_t *px, const Lot *b) {
    int mid = b->x + 11; uint32_t flag = flagOf(s, b->clan);
    if (b->door > 4) { float f = (float)b->door / DOOR_OPEN; addGlow(s, doorOf(b) - 1, b->base - 3, 60 * f, 40 * f, 16 * f); }
    if (!b->floors) {
        if (b->walls && b->have * 4 < b->want * 3) return;
        if (b->stage == AGE_CAMP) {
            int fx = fireOf(b), fy = b->base; drawFlag(s, px, b->x + (b->look & 1 ? 14 : 8), b->base - 9, 5, flag);
            while (fy < s->h && fy < b->base + UNEVEN && !firm(s, fx, fy + 1)) fy++;
            for (int k = -2; k <= 2; k++) dot(s, px, fx + k, fy, k & 1 ? rgb(116, 74, 40) : rgb(84, 52, 32));
            for (int k = -1; k <= 1; k++) { int tall = (k ? 2 : 4) + (int)(hash((uint32_t)(k * 31 + fx) + s->tick / 6) & 1); for (int q = 0; q < tall; q++) dot(s, px, fx + k, fy - 1 - q, q == tall - 1 ? rgb(250, 96, 30) : q ? rgb(255, 180, 50) : rgb(255, 240, 150)); }
            addGlow(s, fx - 1, fy - 3, 90, 48, 12);
        } else if (b->stage == AGE_VILLAGE) drawFlag(s, px, mid, b->base - 12, 6, flag);
        else {                                          // smoke from the chimney, a banner from the gable
            int cx = b->x + (b->look & 1 ? 6 : 16), cy = b->base - (b->look & 2 ? 21 : 14);
            for (int q = 0; q < 3; q++) { int a = (int)((s->tick / 4 + (uint32_t)(q * 9 + b->look)) % 27); dot(s, px, cx + (a + q) / 7, cy - a / 2, rgb(108 - a * 2, 108 - a * 2, 120 - a * 2)); }
            drawFlag(s, px, mid, b->base - (b->look & 2 ? 21 : 14), 6, flag);
        }
        return;
    }
    if (b->up > 1) for (int r = 0; r < 7; r++) for (int c = -1; c <= 1; c++) if (r < 6 || !c) dot(s, px, mid + 7 + c, b->base - 13 + r, r == 0 ? rgb(230, 220, 200) : !c && r > 1 && r < 5 ? rgb(255, 250, 240) : flag);      // a banner on the wall
    if (!b->walls) {
        int y = b->base - b->floors * 8 - 1, step = 6 + (b->look >> 4 & 3) * 2, half = b->floors <= step ? 11 : b->floors <= step * 2 ? 8 : 5;
        if (b->stage == AGE_CITY) {                     // a water tank
            int tx = b->look & 1 ? mid - 6 : mid + 5; for (int q = 0; q < 5; q++) for (int c = -2; c <= 2; c++) if (q > 1 || c == -2 || c == 2) dot(s, px, tx + c, y - q, q == 4 ? rgb(92, 62, 44) : q > 1 ? rgb(150, 104, 66) : rgb(100, 92, 90));
            drawFlag(s, px, mid + (b->look & 1 ? 4 : -7), y, 7, flag);
        } else if (b->stage == AGE_METROPOLIS) {
            for (int q = 0; q < 10; q++) dot(s, px, mid, y - q, rgb(150, 156, 172)); drawFlag(s, px, mid - half + 1, y, 6, flag);
            if (s->tick / 40 % 2) { dot(s, px, mid, y - 10, rgb(255, 60, 60)); addGlow(s, mid - 1, y - 11, 14, 2, 2); }
        } else {                                        // a glass crown and a lit spire
            for (int q = 0; q < 5; q++) for (int c = -4 + q; c <= 4 - q; c++) dot(s, px, mid + c, y - q, abs(c) == 4 - q ? flag : rgb(90, 150, 190));
            for (int q = 5; q < 20; q++) dot(s, px, mid, y - q, (s->tick / 5 + 40 - (uint32_t)q) % 15 < 3 ? rgb(255, 255, 255) : mix(flag, rgb(200, 210, 230), 90));
            addGlow(s, mid - 1, y - 18, (float)(flag & 255) * .14f, (float)(flag >> 8 & 255) * .14f, (float)(flag >> 16 & 255) * .14f);
            if (b->floors >= 14 && b->up > 9) for (int r = 0; r < 26; r++) {        // a neon sign down the side
                uint32_t c = s->tick / 30 % 5 == 0 && (r / 6 + (int)(s->tick / 6)) % 4 == 0 ? rgb(50, 20, 60) : b->look & 1 ? rgb(255, 80, 200) : rgb(80, 250, 255); int sx = b->x + (b->look & 2 ? 1 : 20), sy = b->base - 76 + r;
                if (r % 6 < 5) for (int k = 0; k < 3; k++) if (k == 1 || r % 6 == 0 || r % 6 == 4 || (k == 0) == (r / 6 % 2)) dot(s, px, sx + k - 1, sy, c);
                if (r % 6 == 2) addGlow(s, sx - 1, sy - 1, (float)(c & 255) * .05f, (float)(c >> 8 & 255) * .05f, (float)(c >> 16 & 255) * .05f);
            }
        }
    } else if (b->hook && b->low && b->low <= b->base - 10 && b->low <= b->base - b->up * 8) {      // a crane on the unfinished floor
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
static void drawShot(Sand *s, uint32_t *px, const Shot *q) {
    int X = (int)q->x, Y = (int)q->y; uint32_t tail = q->kind < AGE_CITY ? rgb(200, 150, 90) : rgb(255, 214, 120); int len = q->kind < AGE_CITY ? 3 : q->kind == AGE_FUTURE ? 11 : 4;
    float v = sqrtf(q->vx * q->vx + q->vy * q->vy) + .01f;
    for (int k = 1; k <= len; k++) { int x = (int)(q->x - q->vx / v * (float)k), y = (int)(q->y - q->vy / v * (float)k); dot(s, px, x, y, q->kind == AGE_FUTURE ? (k < 9 ? mix(colorOf(s, q->clan), rgb(255, 255, 255), 120) : colorOf(s, q->clan)) : mix(tail, 0xff000000u, k * 30)); }
    dot(s, px, X, Y, rgb(255, 255, 240));
    if (q->kind == AGE_FUTURE) { uint32_t c = colorOf(s, q->clan); addGlow(s, X - 1, Y - 1, (float)(c & 255) * .2f, (float)(c >> 8 & 255) * .2f, (float)(c >> 16 & 255) * .2f); } else if (q->kind >= AGE_CITY) addGlow(s, X - 1, Y - 1, 14, 10, 4);
}
static void drawPuff(Sand *s, uint32_t *px, const Puff *q) {
    static const char *ART[][5] = {
        [HEART] = {".#.#.", "#####", "#####", ".###.", "..#.."}, [GHOST] = {".###.", "#o#o#", "#####", "#####", "#.#.#"}, [ANGER] = {"#..#.", "##.##", ".....", "##.##", ".#..#"}, [STAR] = {"..#..", ".###.", "#####", ".###.", "#...#"},
        [NOTE] = {"..##.", "..#.#", "..#..", "###..", "##..."}, [SPEECH] = {"#####", "#o#o#", "#####", ".#...", "#...."}, [TEAR] = {"..#..", "..#..", ".###.", ".###.", "..#.."}, [SKULL] = {".###.", "#o#o#", "#####", ".###.", ".#.#."}};
    if (q->kind == SPARK) { int f = q->life < 16 ? 256 - q->life * 16 : 0, x = (int)q->x, y = (int)q->y; if (x < 1 || y < 1 || x > s->w || y > s->h) return; uint32_t *o = &px[(y - 1) * s->w + x - 1]; *o = mix(q->color, *o, f); addGlow(s, x - 1, y - 1, (float)(q->color & 255) * .04f, (float)(q->color >> 8 & 255) * .04f, (float)(q->color >> 16 & 255) * .04f); return; }
    if (q->kind == RING) {
        float r = 31 * (1 - (float)(q->life * q->life) / 2025); int f = q->life < 20 ? 256 - q->life * 12 : 20;
        for (int k = 0; k < 150; k++) { float a = (float)k * .04189f; for (int j = 0; j < 2; j++) { int x = (int)(q->x + cosf(a) * (r - (float)j)), y = (int)(q->y + sinf(a) * (r - (float)j)); if (x < 1 || y < 1 || x > s->w || y > s->h) continue; uint32_t *o = &px[(y - 1) * s->w + x - 1]; *o = mix(q->color, *o, j ? (f + 256) / 2 : f); if (k % 6 == 0) addGlow(s, x - 1, y - 1, (float)(q->color & 255) * .05f, (float)(q->color >> 8 & 255) * .05f, (float)(q->color >> 16 & 255) * .05f); } }
        return;
    }
    if (q->life < 20 && q->life & 2) return;
    uint32_t c = q->kind == SKULL ? rgb(236, 236, 226) : q->color;
    for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) if (ART[q->kind][y][x] != '.') dot(s, px, (int)q->x + x - 2, (int)q->y + y - 2, ART[q->kind][y][x] == 'o' ? rgb(40, 44, 70) : c);
}
static void drawTown(Sand *s, uint32_t *px, bool thermal) {
    if (!thermal) for (int k = 0; k < s->nlots; k++) drawLot(s, px, &s->lots[k]);
    if (!thermal) for (int k = 0; k < s->ngraves; k++) {
        const Grave *g = &s->graves[k]; if (g->life < 200 && g->life & 4) continue;
        for (int r = 0; r < 5; r++) for (int c = -1; c <= 1; c++) if (r < 4 || !c) dot(s, px, g->x + c, g->y - r, r == 2 || (!c && r > 0 && r < 4) ? rgb(96, 100, 114) : rgb(170, 176, 190));
        dot(s, px, g->x - 2, g->y, rgb(90, 170, 80)); dot(s, px, g->x + 2, g->y, flagOf(s, s->clans[g->clan].used ? g->clan : RUIN));
    }
    for (int k = 0; k < s->nfolk; k++) {
        const Folk *p = &s->folk[k]; if (p->inside || !(p->ladder || p->climb) || !p->foot) continue;
        for (int y = (int)p->y, top = y; y <= p->foot; y++) for (int c = -1; c <= 1; c++) {
            int x = (int)p->x + c; if ((!c && y % 3) || x < 1 || y < 1 || x > s->w || y > s->h) continue;
            uint32_t *o = &px[(y - 1) * s->w + x - 1]; *o = mix(c ? rgb(134, 92, 48) : rgb(170, 122, 66), *o, p->foot - top > 40 && y > top + 12 ? 170 : 0);      // a very long one would hide the town
        }
    }
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < s->nfolk; k++) {
        const Folk *p = &s->folk[k]; if (p->inside || p->veil >= VEIL || p->warrior != pass) continue;
        if (p->veil) drawVeiled(s, px, p, thermal); else drawPerson(s, px, p, thermal);
    }
    if (thermal) return;
    for (int k = 0; k < s->nfolk; k++) {                // "bricks, please"
        const Folk *p = &s->folk[k]; if (s->clans[p->clan].mood != TOWN_HUNGRY || p->inside || p->job != IDLE || (s->tick + (uint32_t)p->id * 211) % 900 > 150) continue;
        int X = (int)p->x + 2, Y = (int)p->y - 14; uint32_t w = rgb(240, 242, 250);
        for (int y = 0; y < 6; y++) for (int x = 0; x < 8; x++) if ((x > 0 && x < 7) || (y > 0 && y < 5)) dot(s, px, X + x, Y + y, y >= 1 && y <= 4 && x >= 1 && x <= 6 ? ((y == 1 || y == 3) ? (x == 3 ? w : rgb(206, 74, 56)) : (x == 5 || x == 2) ? w : rgb(178, 56, 44)) : w);
        dot(s, px, X + 1, Y + 6, w); dot(s, px, X, Y + 7, w);
    }
    for (int k = 0; k < s->nshots; k++) drawShot(s, px, &s->shots[k]);
    for (int k = 0; k < s->npuffs; k++) drawPuff(s, px, &s->puffs[k]);
}
