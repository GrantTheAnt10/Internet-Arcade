// Campaign levels. Included by sand.c. Every one has a scripted solution in Tests/test.c.
enum { COLLECT, DESTROY, MAKE };
typedef struct {
    SandLevel info;
    int kind, mat, target;
    Rect paint, goal;           // where you may draw, and (COLLECT) where the material has to end up
    void (*build)(Sand *);
} Level;

static void box(Sand *s, int x0, int y0, int x1, int y1, int t) {
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (inside(s, x, y)) spawn(s, at(s, x, y), t);
}
static void beam(Sand *s, int x0, int y0, int x1, int y1, int r, int t) {
    int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    for (int k = 0; k <= n; k++) { int x = x0 + (x1 - x0) * k / n, y = y0 + (y1 - y0) * k / n; box(s, x, y, x + r, y + r, t); }
}
// open-topped container; x0..y1 is the inside
static void cup(Sand *s, int x0, int y0, int x1, int y1, int t) {
    box(s, x0 - 3, y0, x0 - 1, y1 + 3, t); box(s, x1 + 1, y0, x1 + 3, y1 + 3, t); box(s, x0, y1 + 1, x1, y1 + 3, t);
}

static void lvPour(Sand *s) { beam(s, 4, 60, 100, 166, 3, M_STONE); cup(s, 106, 185, 146, 230, M_BRICK); }
static void lvBurn(Sand *s) {
    box(s, 74, 120, 86, 205, M_WOOD); box(s, 46, 78, 114, 122, M_WOOD); box(s, 58, 60, 102, 78, M_WOOD);
    beam(s, 30, 150, 74, 165, 4, M_WOOD); box(s, 20, 236, 140, 239, M_STONE);
}
static void lvCool(Sand *s) { cup(s, 50, 170, 110, 215, M_BRICK); box(s, 50, 204, 110, 215, M_LAVA); }
static void lvIce(Sand *s) {
    cup(s, 40, 50, 100, 90, M_BRICK); box(s, 62, 91, 78, 93, M_ICE); box(s, 40, 62, 100, 90, M_WATER);
    beam(s, 40, 140, 90, 172, 3, M_STONE); box(s, 37, 128, 40, 143, M_STONE); cup(s, 92, 190, 145, 230, M_BRICK);
}
static void lvAcid(Sand *s) {
    // the sand rests on a stone slab; its end pokes into the acid pocket, whose own floor is glass
    box(s, 50, 50, 53, 141, M_GLASS); box(s, 96, 50, 99, 137, M_GLASS); box(s, 54, 70, 95, 137, M_SAND);
    box(s, 54, 138, 99, 138, M_STONE); box(s, 96, 139, 126, 141, M_GLASS); box(s, 123, 90, 126, 141, M_GLASS);
    cup(s, 40, 180, 120, 230, M_GLASS);
}
static void lvFuse(Sand *s) {
    cup(s, 20, 70, 70, 120, M_BRICK); box(s, 71, 104, 73, 120, M_STONE); box(s, 20, 80, 70, 120, M_WATER);
    box(s, 74, 108, 81, 116, M_TNT); beam(s, 82, 112, 110, 112, 1, M_FUSE); beam(s, 110, 112, 110, 50, 1, M_FUSE);
    beam(s, 110, 50, 138, 50, 1, M_FUSE); beam(s, 138, 50, 138, 30, 1, M_FUSE); cup(s, 40, 180, 130, 232, M_BRICK);
}
static void lvWire(Sand *s) {
    beam(s, 30, 40, 30, 120, 2, M_METAL); beam(s, 30, 120, 62, 120, 2, M_METAL); cup(s, 60, 112, 100, 135, M_GLASS);
    box(s, 57, 118, 61, 124, M_METAL); box(s, 99, 118, 103, 124, M_METAL); beam(s, 100, 120, 128, 120, 2, M_METAL);
    beam(s, 128, 120, 128, 196, 2, M_METAL); box(s, 118, 199, 140, 212, M_TNT); box(s, 110, 213, 148, 216, M_STONE);
}
static void lvGlass(Sand *s) { cup(s, 45, 160, 115, 225, M_BRICK); box(s, 45, 200, 115, 225, M_SAND); }
static void lvGrow(Sand *s) { cup(s, 60, 200, 100, 225, M_BRICK); box(s, 60, 218, 100, 225, M_SAND); box(s, 78, 206, 82, 217, M_PLANT); }
static void lvRain(Sand *s) {
    box(s, 30, 60, 33, 200, M_BRICK); box(s, 126, 60, 129, 200, M_BRICK); box(s, 30, 57, 129, 60, M_BRICK);
    box(s, 34, 173, 125, 173, M_METAL); box(s, 34, 165, 125, 172, M_WATER);
    cup(s, 50, 105, 109, 125, M_GLASS);
}
static void lvOil(Sand *s) {
    cup(s, 30, 90, 80, 190, M_BRICK); box(s, 81, 90, 83, 109, M_EMPTY); box(s, 30, 150, 80, 190, M_OIL);
    beam(s, 81, 110, 100, 130, 2, M_STONE); cup(s, 100, 160, 140, 225, M_BRICK);
}
static void lvBlast(Sand *s) {
    for (int k = 0; k < 3; k++) {
        int x = 12 + k * 54;
        for (int f = 0; f < 3; f++) { box(s, x, 140 + f * 30, x + 27, 143 + f * 30, M_WOOD); box(s, x + 2, 144 + f * 30, x + 5, 169 + f * 30, M_WOOD); box(s, x + 22, 144 + f * 30, x + 25, 169 + f * 30, M_WOOD); }
        box(s, x + 4, 230, x + 24, 239, M_STONE);
    }
    box(s, 0, 236, 159, 239, M_STONE);
}

static const Level LEVELS[] = {
    {{"First pour", "Get 400 sand into the cup", "Pour from inside the blue box. The ramp does the rest.", {M_SAND}, {900}}, COLLECT, M_SAND, 400, {10, 10, 60, 40}, {106, 185, 146, 230}, lvPour},
    {{"Kindling", "Burn down every bit of the tree", "Fire climbs. Start low.", {M_FIRE}, {250}}, DESTROY, M_WOOD, 0, {20, 160, 140, 234}, {0, 0, 0, 0}, lvBurn},
    {{"Cool it", "Turn all the lava to stone", "Each splash boils away and takes some heat with it.", {M_WATER}, {1800}}, DESTROY, M_LAVA, 0, {50, 60, 110, 110}, {0, 0, 0, 0}, lvCool},
    {{"Ice dam", "Get 350 water into the cup", "Something is plugging the bottom of the tank.", {M_FIRE}, {300}}, COLLECT, M_WATER, 350, {52, 95, 88, 120}, {92, 190, 145, 230}, lvIce},
    {{"Acid test", "Get 700 sand into the glass", "Acid eats stone. It leaves glass alone.", {M_ACID}, {900}}, COLLECT, M_SAND, 700, {100, 92, 122, 135}, {40, 180, 120, 230}, lvAcid},
    {{"Short fuse", "Get 700 water into the basin", "Light the end of the fuse and stand back.", {M_FIRE}, {40}}, COLLECT, M_WATER, 700, {125, 16, 152, 42}, {40, 180, 130, 232}, lvFuse},
    {{"Live wire", "Set off all the TNT", "There is a gap in the wire. Water conducts.", {M_WATER, T_LIGHTNING}, {900, 3}}, DESTROY, M_TNT, 0, {20, 10, 105, 100}, {0, 0, 0, 0}, lvWire},
    {{"Glassblower", "Make 25 glass", "Hot enough sand melts, then sets as it cools.", {M_LAVA}, {900}}, MAKE, M_GLASS, 25, {45, 80, 115, 140}, {0, 0, 0, 0}, lvGlass},
    {{"Overgrown", "Grow the plant to 350", "It drinks water and climbs.", {M_WATER}, {700}}, MAKE, M_PLANT, 350, {50, 60, 110, 120}, {0, 0, 0, 0}, lvGrow},
    {{"Rainmaker", "Catch 70 water in the high glass", "Boil it from below. Steam turns to rain when it cools.", {M_FIRE}, {60000}}, COLLECT, M_WATER, 70, {34, 174, 125, 215}, {50, 105, 109, 125}, lvRain},
    {{"Oil lift", "Get 500 oil into the cup", "Oil floats, and the tank has a low side.", {M_WATER}, {4000}}, COLLECT, M_OIL, 500, {30, 20, 80, 70}, {100, 160, 140, 225}, lvOil},
    {{"Demolition", "Leave no wood standing", "Three towers, three bombs. Fire finishes what they start.", {T_BOMB}, {3}}, DESTROY, M_WOOD, 0, {5, 10, 154, 60}, {0, 0, 0, 0}, lvBlast},
};

int sand_level_count(void) { return (int)(sizeof LEVELS / sizeof *LEVELS); }
const SandLevel *sand_level_info(int i) { return i >= 0 && i < sand_level_count() ? &LEVELS[i].info : NULL; }
void sand_level_end(Sand *s) { s->level = -1; }
void sand_level_start(Sand *s, int i) {
    if (i < 0 || i >= sand_level_count() || s->w != LEVEL_W || s->h != LEVEL_H) return;
    sand_clear(s); s->g = 0; s->level = -1; LEVELS[i].build(s); s->level = i;
    memcpy(s->left, LEVELS[i].info.budget, sizeof s->left);
    s->progress = 0; s->winTicks = 0; s->levelBase = sand_count(s, LEVELS[i].mat);
}
int sand_level_left(const Sand *s, int slot) { return s->level >= 0 && slot >= 0 && slot < LEVEL_TOOLS ? s->left[slot] : 0; }
float sand_level_progress(const Sand *s) { return s->level >= 0 ? s->progress : 0; }
bool sand_level_won(const Sand *s) { return s->level >= 0 && s->winTicks >= 5; }

static int levelSlot(const Sand *s, int tool) {
    for (int k = 0; k < LEVEL_TOOLS; k++) if (tool && LEVELS[s->level].info.tools[k] == tool) return k;
    return -1;
}
static bool levelAllows(const Sand *s, int x, int y) {
    if (s->level < 0) return true;
    const Rect *r = &LEVELS[s->level].paint; return x >= r->x0 && x <= r->x1 && y >= r->y0 && y <= r->y1;
}
static bool levelRects(const Sand *s, Rect *paint, Rect *goal) {
    if (s->level < 0) return false;
    *paint = LEVELS[s->level].paint; *goal = LEVELS[s->level].goal; return true;
}
static void stepLevel(Sand *s) {
    if (s->tick % 6) return;
    const Level *l = &LEVELS[s->level]; int n = 0;
    if (l->kind == COLLECT) { for (int y = l->goal.y0; y <= l->goal.y1; y++) for (int x = l->goal.x0; x <= l->goal.x1; x++) n += sand_type_at(s, x, y) == l->mat; }
    else n = sand_count(s, l->mat);
    float p = l->kind == DESTROY ? 1 - (float)n / (float)(s->levelBase ? s->levelBase : 1) : (float)n / (float)l->target;
    s->progress = p < 0 ? 0 : p > 1 ? 1 : p;
    s->winTicks = p >= 1 ? s->winTicks + 1 : 0;
}
