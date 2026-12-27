#include "sand.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define CH 16               // chunk size in cells
#define STAMP(s) ((uint8_t)(((s)->tick % 7 + 1) << 5))   // top 3 bits of tag: the tick that last moved this cell, 0 = spent
#define MAX_DEBRIS 6000
#define MAX_BOOMS 256
#define MAX_ENTS 16
#define MAX_BOLT 512
#define MAX_FOLK 300
#define MAX_LOTS 40
#define MAX_PUFFS 220
#define MAX_SHOTS 64
#define MAX_GRAVES 14
#define MAX_NEWS 16
#define DAY (60 * 240)
#define ROOM 20.0f          // resting temperature
#ifndef LAVA_MASS
#define LAVA_MASS 4.0f      // how many times more heat lava holds than anything else, so it stays molten long enough to flow
#endif
#define LAVA_HOLD 300       // seconds before lava can set, unless something wet touches it
#ifndef LAVA_KEEP
#define LAVA_KEEP 900.0f    // how hot it stays until then: enough to flow, burn wood and melt sand, not enough to eat through glass or metal
#endif

typedef struct { uint8_t type, aux, tag, vel; } Cell;   // aux: fuel, life or glow, depending on type
typedef struct { float x, y, vx, vy, temp; Cell c; } Debris;
typedef struct { int x, y; float r; } Boom;
typedef struct { int kind, life; float x, y, v; float vx, vy, hp, most; int dir, act, got, clan, stuck; bool mine; } Ent;     // the second half is for events.inc
typedef struct { int x0, y0, x1, y1; } Rect;
typedef struct {                    // a person; see people.inc
    float x, y, vx, vy, hp, anger;  // x, y: feet
    int16_t tx, ty, timer, foot;    // column and row being worked on, time left for it, row the ladder stands on
    int age, span, id, foe, mate, by;       // ticks lived, ticks to live, then ids: opponent, partner, who struck last
    uint16_t sick, immune;          // ticks left with the virus, and safe from it
    uint16_t kills, rage, sad;      // the last two run down by themselves
    uint8_t job, act, load, count, lot;     // what they are doing, what is in their hands, whose building (number + 1)
    uint8_t clan, name, trait, look, rest, stroll, inside, veil, swing, hurt, reload;    // veil: how far gone into a doorway, see comeOut()
    int8_t face;
    bool air, climb, ladder, pane, eaten, warrior, mine;     // mine: under the player's control
} Folk;
typedef struct {                    // a building and its strip of land
    int16_t x, base, top;           // first column, ground floor row, highest planned row
    int16_t low, lowGlass, hookX, hook, adrift, gap;
    int walls, glass, have, want;   // cells missing, cells standing, cells in the plan
    int hurt;                       // it lost walls a moment ago: looks at what still holds it up, and no repairs yet
    uint8_t door, ajar;             // how far open, 0 to DOOR_OPEN, and ticks until it swings shut
    uint8_t clan, stage, floors, up, keep, look, theme;     // stage: the age it is built for; up: floors standing; keep: homes it offered before
    bool done;
} Lot;
typedef struct {
    bool used, attacker;
    uint8_t first, second, age; int8_t enemy;
    int mood, time, extra;          // time: ticks of peaceful progress, extra: floors added since the last age
    int pop, adults, homes, lots, kills, leader, homeX;     // the first four are recounted by countClans()
    int warTime, start, razed, lull;                        // of the war going on: ticks, adults at the outset, damage taken, ticks without a defender
    int party, nap, turn, hungry, split, calm;
    int poor; bool bare;            // ticks without anything to build with, and whether that is so right now
} Clan;
typedef struct { float x, y, vx, vy; int kind, life; uint32_t color; } Puff;
typedef struct { float x, y, vx, vy, dmg; int life, from; uint8_t kind, clan; bool wild; } Shot;       // wild: hits anybody
typedef struct { int16_t x, y; int life; uint8_t clan; } Grave;

enum { NONE, POWDER, LIQUID, GASEOUS, STATIC };
enum { ACIDPROOF = 1, CONDUCTS = 2, EXPLOSIVE = 4 };

typedef struct {
    const char *name;
    uint8_t cls, density, spread, flags;
    float strength;         // blast energy absorbed per cell
    float k, relax;         // heat conduction, drift back to resting temperature
    float start;            // temperature when painted
    float ignite; uint8_t fuel; float burn;     // 0 = does not burn
    uint8_t r, g, b, vary;
} Mat;

static const Mat MAT[M_COUNT] = {
//                    name          class    dens spr flags                     str    k     relax   start  ign fuel burn   colour
    [M_EMPTY]        = {"Eraser",    NONE,    0,  0,  ACIDPROOF,               0,    .0015f,.03f,  ROOM,  0,   0,   0,    10, 10, 16, 0},
    [M_SAND]         = {"Sand",      POWDER,  90, 0,  ACIDPROOF,               .25f, .11f, .002f,  ROOM,  0,   0,   0,    240,196,62, 34},
    [M_WATER]        = {"Water",     LIQUID,  50, 120,ACIDPROOF|CONDUCTS,      .3f,  .15f, .002f,  ROOM,  0,   0,   0,    34, 104,236,22},
    [M_STONE]        = {"Stone",     STATIC,  0,  0,  0,                       2.5f, .025f,.002f,  ROOM,  0,   0,   0,    128,128,134,12},
    [M_BRICK]        = {"Brick",     STATIC,  0,  0,  0,                       6,    .006f,.004f,  ROOM,  0,   0,   0,    176,58, 44, 16},
    [M_STEAM]        = {"Steam",     GASEOUS, 2,  0,  ACIDPROOF,               0,    .03f, .004f,  140,   0,   0,   0,    176,196,214,20},
    [M_FIRE]         = {"Fire",      GASEOUS, 1,  0,  ACIDPROOF,               0,    .2f,  0,      900,   0,   0,   0,    255,120,20, 0},
    [M_SMOKE]        = {"Smoke",     GASEOUS, 1,  0,  ACIDPROOF,               0,    .02f, .02f,   80,    0,   0,   0,    70, 70, 76, 16},
    [M_LAVA]         = {"Lava",      LIQUID,  95, 8,  ACIDPROOF,               1,    .18f, .00004f,1450,  0,   0,   0,    246,84, 14, 40},
    [M_GUNPOWDER]    = {"Gunpowder", POWDER,  80, 0,  EXPLOSIVE,               .2f,  .1f,  .002f,  ROOM,  220, 1,   0,    74, 72, 84, 26},
    [M_ICE]          = {"Ice",       STATIC,  0,  0,  0,                       .8f,  .1f,  .004f,  -10,   0,   0,   0,    150,214,250,16},
    [M_SNOW]         = {"Snow",      POWDER,  30, 0,  0,                       .1f,  .1f,  .004f,  -10,   0,   0,   0,    232,242,252,12},
    [M_WOOD]         = {"Wood",      STATIC,  0,  0,  0,                       1,    .07f, .003f,  ROOM,  230, 180, 1000,  128,82, 42, 12},
    [M_COAL]         = {"Coal",      POWDER,  85, 0,  0,                       .4f,  .1f,  .002f,  ROOM,  420, 250, 1350, 44, 42, 48, 18},
    [M_METAL]        = {"Metal",     STATIC,  0,  0,  CONDUCTS,                4,    .24f, .002f,  ROOM,  0,   0,   0,    134,152,176,10},
    [M_ACID]         = {"Acid",      LIQUID,  55, 60, ACIDPROOF,               .3f,  .12f, .002f,  ROOM,  0,   0,   0,    140,244,40, 26},
    [M_OIL]          = {"Oil",       LIQUID,  40, 120, 0,                       .3f,  .1f,  .002f,  ROOM,  180, 90,  900,  92, 62, 32, 12},
    [M_PLANT]        = {"Plant",     STATIC,  0,  0,  0,                       .4f,  .08f, .004f,  ROOM,  230, 50,  800,  44, 164,56, 34},
    [M_GLASS]        = {"Glass",     STATIC,  0,  0,  ACIDPROOF,               .5f,  .07f, .004f,  ROOM,  0,   0,   0,    108,160,172,8},
    [M_SALT]         = {"Salt",      POWDER,  88, 0,  0,                       .2f,  .08f, .002f,  ROOM,  0,   0,   0,    236,230,226,20},
    [M_BRINE]        = {"Brine",     LIQUID,  58, 120,ACIDPROOF|CONDUCTS,      .3f,  .15f, .002f,  ROOM,  0,   0,   0,    64, 140,214,20},
    [M_ASH]          = {"Ash",       POWDER,  60, 0,  0,                       .1f,  .04f, .004f,  ROOM,  0,   0,   0,    112,106,104,20},
    [M_FUSE]         = {"Fuse",      STATIC,  0,  0,  0,                       .4f,  .1f,  .003f,  ROOM,  150, 14,  900,  172,142,84, 24},
    [M_TNT]          = {"TNT",       STATIC,  0,  0,  EXPLOSIVE,               .5f,  .1f,  .003f,  ROOM,  200, 1,   0,    204,32, 34, 14},
    [M_GAS]          = {"Gas",       GASEOUS, 1,  0,  ACIDPROOF,               0,    .1f,  .01f,   ROOM,  160, 12,  1100, 116,92, 150,18},
    [M_NITRO]        = {"Nitro",     LIQUID,  60, 50, EXPLOSIVE,               .2f,  .1f,  .002f,  ROOM,  150, 1,   0,    196,226,70, 20},
    [M_CRYO]         = {"Cryo",      LIQUID,  45, 90, ACIDPROOF,               .2f,  .16f, 0,      -195,  0,   0,   0,    142,226,255,26},
    [M_GRAVEL]       = {"Gravel",    POWDER,  92, 0,  0,                       .5f,  .06f, .002f,  ROOM,  0,   0,   0,    118,114,112,34},
    [M_MOLTEN_GLASS] = {"Hot glass", LIQUID,  91, 5,  ACIDPROOF,               1,    .14f, .001f,  1300,  0,   0,   0,    250,170,70, 24},
    [M_MOLTEN_METAL] = {"Hot metal", LIQUID,  98, 14, CONDUCTS,                1,    .2f,  .0005f, 1500,  0,   0,   0,    255,150,60, 24},
    [M_CLONER]       = {"Cloner",    STATIC,  0,  0,  ACIDPROOF,               8,    .01f, .01f,   ROOM,  0,   0,   0,    204,162,20, 10},
    [M_DRAIN]        = {"Drain",     STATIC,  0,  0,  ACIDPROOF,               8,    .01f, .01f,   ROOM,  0,   0,   0,    92, 40, 128,10},
    [M_BLOCK]        = {"Masonry",   STATIC,  0,  0,  0,                       3,    .02f, .003f,  ROOM,  0,   0,   0,    200,170,90, 0},
    [M_VIRUS]        = {"Virus",     POWDER,  78, 0,  ACIDPROOF,               .3f,  .08f, .004f,  ROOM,  140, 30,  900,  150,92, 226,40},
    [M_SEED]         = {"Seeds",     POWDER,  60, 0,  0,                       .1f,  .08f, .004f,  ROOM,  0,   0,   0,    206,150,84, 44},
    [M_SOIL]         = {"Soil",      POWDER,  84, 0,  0,                       .3f,  .06f, .002f,  ROOM,  0,   0,   0,    104,68, 42, 26},
    [M_LEAF]         = {"Leaves",    POWDER,  8,  0,  0,                       .05f, .06f, .004f,  ROOM,  200, 16,  750,  122,196,58, 60},
    [M_BAMBOO]       = {"Bamboo",    STATIC,  0,  0,  0,                       .6f,  .07f, .003f,  ROOM,  230, 70,  900,  126,176,74, 14},
    [M_SAWDUST]      = {"Sawdust",   POWDER,  34, 0,  0,                       .1f,  .09f, .003f,  ROOM,  190, 26,  950,  214,160,98, 30},
    [M_MAHOGANY]     = {"Mahogany",  STATIC,  0,  0,  0,                       1.6f, .06f, .003f,  ROOM,  280, 250, 1050, 112,44, 34, 12},
    [M_BIRCH]        = {"Birch",     STATIC,  0,  0,  0,                       .8f,  .07f, .003f,  ROOM,  210, 110, 950,  222,212,190,10},
    [M_CEMENT]       = {"Cement",    POWDER,  82, 0,  0,                       .4f,  .05f, .002f,  ROOM,  0,   0,   0,    176,174,168,18},
    [M_WAX]          = {"Wax",       STATIC,  0,  0,  0,                       .4f,  .16f, .003f,  ROOM,  0,   0,   0,    240,228,196,8},
    [M_MOLTEN_WAX]   = {"Hot wax",   LIQUID,  42, 30, 0,                       .3f,  .14f, .002f,  95,    260, 250, 620,  250,214,132,18},
    [M_VAPOR]        = {"Acid fumes",GASEOUS, 1,  0,  ACIDPROOF,               0,    .03f, .004f,  120,   0,   0,   0,    132,206,74, 26},
    [M_BOUNCY]       = {"Bouncy",    POWDER,  70, 0,  0,                       .3f,  .05f, .003f,  ROOM,  230, 240, 950,   238,52, 146,40},
    [M_FIREWORK]     = {"Fireworks", POWDER,  72, 0,  0,                       .1f,  .1f,  .002f,  ROOM,  0,   0,   0,    232,64, 110,0},
    [M_BLUE_FIRE]    = {"Blue flame",GASEOUS, 1,  0,  ACIDPROOF,               0,    .24f, 0,      1800,  0,   0,   0,    60, 130,255,0},
    [M_VIOLET_FIRE]  = {"Violet fire",GASEOUS,1,  0,  ACIDPROOF,               0,    .2f,  0,      900,   0,   0,   0,    190,60, 255,0},
    [M_GREEN_FIRE]   = {"Green fire",GASEOUS, 1,  0,  ACIDPROOF,               0,    .2f,  0,      900,   0,   0,   0,    70, 230,60, 0},
    [M_ANT]          = {"Ants",      POWDER,  30, 0,  0,                       .1f,  .06f, .003f,  ROOM,  0,   0,   0,    150,44, 30, 20},
    [M_FISH]         = {"Fish",      POWDER,  49, 0,  0,                       .1f,  .1f,  .003f,  ROOM,  0,   0,   0,    255,140,50, 0},
    [M_THERMITE]     = {"Thermite",  POWDER,  86, 0,  0,                       .4f,  .2f,  .002f,  ROOM,  240, 220, 2700, 150,84, 70, 40},
    [M_MIDAS]        = {"Midas dust",POWDER,  88, 0,  ACIDPROOF,               .3f,  .05f, .002f,  ROOM,  0,   0,   0,    255,224,110,60},
    [M_GOLD]         = {"Gold",      STATIC,  0,  0,  CONDUCTS|ACIDPROOF,      3.5f, .2f,  .002f,  ROOM,  0,   0,   0,    246,190,52, 10},
    [M_EDGE]         = {"Edge",      STATIC,  0,  0,  ACIDPROOF,               1e9f, 0,    0,      ROOM,  0,   0,   0,    0,  0,  0,  0},
};

static inline bool fiery(int t) { return t == M_FIRE || (t >= M_BLUE_FIRE && t <= M_GREEN_FIRE); }
_Static_assert(M_COUNT <= T_LIGHTNING, "materials and tools share one range of numbers");
static inline bool woody(int t) { return t == M_WOOD || t == M_MAHOGANY || t == M_BIRCH; }
static inline bool pours(int t) { return t > M_EMPTY && t < M_COUNT && MAT[t].cls != STATIC; }     // what a cloner can copy and a tap can give

struct Sand {
    int driven, pad; float padX, padY;  // id of the person under the player's control, and the controls
    bool daylit; int skyMode, clock, skyAt;          // see sand_set_sky(); skyAt: the time the sky was last drawn for
    int flow;                           // see sand_set_flow()
    int w, h, stride, rows, n;
    int cw, ch;                         // size in chunks
    Cell *cells;                        // stride*rows, with a one-cell M_EDGE border
    float *temp, *temp2;
    uint8_t *awake, *next, *hot, *hotNext;  // one byte per chunk
    uint8_t *ripple;                    // one byte per chunk row (or column when gravity is sideways), see ripple()
    uint32_t *seen; uint32_t seenId; float *seenCost;   // blast bookkeeping
    int *queue;
    uint32_t rng, tick;
    int g, d[8];                        // gravity direction, cell offset for each direction
    Debris *debris; int ndebris;
    Boom booms[MAX_BOOMS]; int nbooms;
    Ent ents[MAX_ENTS]; int nents;
    int bolt[MAX_BOLT], nbolt, boltLife;
    float shake, flash; SandEvents ev;
    float *glowA, *glowB; int gw, gh;
    uint8_t *plan, *lotOf, *wet, *shun, *owner;     // blueprint per cell, then per column: lot number + 1, deep water, bad luck there lately, clan + 1 whose land it is
    int16_t *street, *above, *dig, *level0, *near, *pickY, *pickCost; uint16_t *claims; int lo, hi, sweep, desperate;
    Folk folk[MAX_FOLK]; int nfolk; Lot lots[MAX_LOTS]; int nlots; Puff puffs[MAX_PUFFS]; int npuffs;
    Clan clans[SAND_CLANS]; float tension[SAND_CLANS][SAND_CLANS]; int truce[SAND_CLANS][SAND_CLANS]; uint8_t cause[SAND_CLANS][SAND_CLANS]; int whose, nextId, outside;
    Shot shots[MAX_SHOTS]; int nshots; Grave graves[MAX_GRAVES]; int ngraves;
    SandNews news[MAX_NEWS]; int nnews; uint32_t lastSmall[5]; bool peaceful;
    uint32_t *sky;
    int level, left[LEVEL_TOOLS], winTicks; float progress; int levelBase;
};

static const int DX[8] = {0, -1, -1, -1, 0, 1, 1, 1};
static const int DY[8] = {1, 1, 0, -1, -1, -1, 0, 1};

static inline uint32_t rnd(Sand *s) { uint32_t x = s->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return s->rng = x; }
static inline bool chance(Sand *s, uint32_t in1024) { return (rnd(s) >> 7 & 1023) < in1024; }
static inline float frnd(Sand *s) { return (float)(rnd(s) >> 8) * (1.0f / 16777216.0f); }
static inline int cls(const Sand *s, int i) { return MAT[s->cells[i].type].cls; }
static inline bool isOpen(const Sand *s, int i) { int c = cls(s, i); return c == NONE || c == GASEOUS; }
static inline float resting(int t) { return t == M_ICE || t == M_SNOW ? -10.0f : ROOM; }

static inline void wake(Sand *s, int i) {
    int x = i % s->stride, y = i / s->stride;
    int x0 = (x - 1) / CH, x1 = (x + 1) / CH, y0 = (y - 1) / CH, y1 = (y + 1) / CH;
    s->next[y0 * s->cw + x0] = 1; s->next[y0 * s->cw + x1] = 1;
    s->next[y1 * s->cw + x0] = 1; s->next[y1 * s->cw + x1] = 1;
}
static void heatUp(Sand *s, int i) { s->hotNext[i / s->stride / CH * s->cw + i % s->stride / CH] = 1; }

// A liquid cell can react to a drop far along its own surface, beyond the chunks wake() reaches. So when liquid
// shifts, everything level with it gets another look next tick. Without this, pools freeze into staircases.
static inline void ripple(Sand *s, int i) {
    int up = i - s->d[s->g], x = i % s->stride / CH, y = i / s->stride / CH;
    if (s->g == 2 || s->g == 6) { s->ripple[x] = 1; s->ripple[up % s->stride / CH] = 1; }
    else if (s->g == 0 || s->g == 4) { s->ripple[y] = 1; s->ripple[up / s->stride / CH] = 1; }
    else for (int yy = y - 1; yy <= y + 1; yy++) for (int xx = x - 1; xx <= x + 1; xx++)
        if (xx >= 0 && yy >= 0 && xx < s->cw && yy < s->ch) s->next[yy * s->cw + xx] = 1;
}

static inline void put(Sand *s, int i, int type) {     // change material, keep temperature
    Cell *c = &s->cells[i];
    c->type = (uint8_t)type; c->aux = 0; c->vel = 0;
    c->tag = (uint8_t)((rnd(s) >> 9 & 31) | STAMP(s));
    if (fiery(type)) c->aux = (uint8_t)(18 + (rnd(s) >> 11 & 31));
    else if (type == M_SMOKE) c->aux = (uint8_t)(90 + (rnd(s) >> 11 & 127));
    wake(s, i);
}
static inline void spawn(Sand *s, int i, int type) { put(s, i, type); s->temp[i] = MAT[type].start; if (type != M_EMPTY) heatUp(s, i); }

static inline void swapCells(Sand *s, int a, int b) {
    Cell c = s->cells[a]; s->cells[a] = s->cells[b]; s->cells[b] = c;
    float t = s->temp[a]; s->temp[a] = s->temp[b]; s->temp[b] = t;
    uint8_t m = STAMP(s);
    s->cells[b].tag = (uint8_t)((s->cells[b].tag & 31) | m);
    s->cells[a].tag = (uint8_t)((s->cells[a].tag & 31) | m);
    wake(s, a); wake(s, b);
}

/* ---------- setup ---------- */
static void clearTown(Sand *s);
static void makeSky(Sand *s);
static void setEdges(Sand *s) {
    for (int y = 0; y < s->rows; y++) for (int x = 0; x < s->stride; x++)
        if (!x || !y || x == s->stride - 1 || y == s->rows - 1) s->cells[y * s->stride + x] = (Cell){M_EDGE, 0, 0, 0};
}
void sand_set_gravity(Sand *s, int dir) {
    dir &= 7; if (dir == s->g) return;
    s->g = dir; memset(s->next, 1, (size_t)(s->cw * s->ch));
}
void sand_clear(Sand *s) {
    memset(s->cells, 0, (size_t)s->n * sizeof(Cell)); setEdges(s);
    for (int i = 0; i < s->n; i++) s->temp[i] = s->temp2[i] = ROOM;
    size_t c = (size_t)(s->cw * s->ch);
    memset(s->next, 1, c); memset(s->awake, 0, c); memset(s->hot, 0, c); memset(s->hotNext, 0, c);
    s->driven = 0; s->ndebris = s->nbooms = s->nents = s->nbolt = s->boltLife = 0; s->shake = s->flash = 0;
    clearTown(s);
}
Sand *sand_create(int w, int h, uint32_t seed) {
    Sand *s = calloc(1, sizeof *s);
    s->w = w; s->h = h; s->stride = w + 2; s->rows = h + 2; s->n = s->stride * s->rows;
    s->cw = (s->stride + CH - 1) / CH; s->ch = (s->rows + CH - 1) / CH;
    size_t n = (size_t)s->n, c = (size_t)(s->cw * s->ch);
    s->cells = calloc(n, sizeof(Cell)); s->temp = calloc(n, 4); s->temp2 = calloc(n, 4);
    s->awake = calloc(c, 1); s->next = calloc(c, 1); s->hot = calloc(c, 1); s->hotNext = calloc(c, 1);
    s->ripple = calloc((size_t)(s->cw + s->ch), 1); s->seen = calloc(n, 4); s->seenCost = calloc(n, 4); s->queue = calloc(n, sizeof(int));
    s->debris = calloc(MAX_DEBRIS, sizeof(Debris));
    s->gw = (w + 3) / 4; s->gh = (h + 3) / 4;
    s->glowA = calloc((size_t)(s->gw * s->gh * 3), 4); s->glowB = calloc((size_t)(s->gw * s->gh * 3), 4);
    s->plan = calloc(n, 1); s->sky = calloc((size_t)(w * h), 4);
    size_t c2 = (size_t)s->stride; s->lotOf = calloc(c2 * 4, 1); s->wet = s->lotOf + c2; s->shun = s->wet + c2; s->owner = s->shun + c2;
    s->street = calloc(c2 * 8, 2); s->above = s->street + c2; s->dig = s->above + c2; s->level0 = s->dig + c2; s->near = s->level0 + c2; s->pickY = s->near + c2; s->pickCost = s->pickY + c2; s->claims = (uint16_t *)(s->pickCost + c2);
    s->skyMode = 2; s->clock = DAY / 12; s->level = -1; makeSky(s);
    s->rng = seed ? seed : 1; s->level = -1;
    for (int k = 0; k < 8; k++) s->d[k] = DY[k] * s->stride + DX[k];
    sand_clear(s);
    return s;
}
void sand_free(Sand *s) {
    if (!s) return;
    free(s->cells); free(s->temp); free(s->temp2); free(s->awake); free(s->next); free(s->hot); free(s->hotNext);
    free(s->ripple); free(s->seen); free(s->seenCost); free(s->queue); free(s->debris); free(s->glowA); free(s->glowB);
    free(s->plan); free(s->sky); free(s->lotOf); free(s->street); free(s);
}
int sand_width(const Sand *s) { return s->w; }
int sand_height(const Sand *s) { return s->h; }
int sand_glow_width(const Sand *s) { return s->gw; }
int sand_glow_height(const Sand *s) { return s->gh; }
static int at(const Sand *s, int x, int y) { return (y + 1) * s->stride + x + 1; }
static bool inside(const Sand *s, int x, int y) { return x >= 0 && y >= 0 && x < s->w && y < s->h; }
int sand_type_at(const Sand *s, int x, int y) { return inside(s, x, y) ? s->cells[at(s, x, y)].type : M_EDGE; }
float sand_temp_at(const Sand *s, int x, int y) { return inside(s, x, y) ? s->temp[at(s, x, y)] : ROOM; }
int sand_count(const Sand *s, int type) { int c = 0; for (int i = 0; i < s->n; i++) c += s->cells[i].type == type; return c; }
int sand_awake_chunks(const Sand *s) { int c = 0; for (int i = 0; i < s->cw * s->ch; i++) c += s->awake[i]; return c; }
SandEvents sand_take_events(Sand *s) { SandEvents e = s->ev; s->ev = (SandEvents){0}; return e; }
float sand_shake(const Sand *s) { return s->shake; }
float sand_flash(const Sand *s) { return s->flash; }

static uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x45d9f3bu; x ^= x >> 16; x *= 0x45d9f3bu; return x ^ x >> 16; }
static inline uint32_t rgb(int r, int g, int b) {
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | 0xff000000u;
}
#define SUNSET .6f          // the part of a day that has passed when the sun goes down
static float smooth(float a, float b, float x) { x = fmaxf(0, fminf(1, (x - a) / (b - a))); return x * x * (3 - 2 * x); }
static int skyMode(const Sand *s) { return s->level >= 0 ? 2 : s->skyMode; }
// How high the sun is: 1 at noon, 0 when it rises or sets, -1 at midnight.
static float sunHeight(const Sand *s) {
    int m = skyMode(s); if (m) return m == 1 ? 1 : -1;
    float p = (float)s->clock / DAY; return p < SUNSET ? sinf(3.14159f * p / SUNSET) : -sinf(3.14159f * (p - SUNSET) / (1 - SUNSET));
}
float sand_daylight(const Sand *s) { return smooth(-.2f, .3f, sunHeight(s)); }
static bool bedtime(const Sand *s) { return !skyMode(s) && sunHeight(s) < -.15f; }
void sand_set_sky(Sand *s, int mode) { s->skyMode = mode < 0 ? 0 : mode > 2 ? 2 : mode; if (s->level < 0) makeSky(s); }
static void makeSky(Sand *s) {                          // redrawn as the hours go by, see sand_render()
    const float day = sand_daylight(s), high = sunHeight(s), low = skyMode(s) ? 0 : fmaxf(0, 1 - fabsf(high - .04f) / .4f), p = (float)s->clock / DAY; const int w = s->w, h = s->h, mode = skyMode(s);
    s->skyAt = mode ? -mode : s->clock / 40;
    // the sun crosses the sky by day, and the moon by night
    bool sun = mode == 1 || (!mode && p < SUNSET); float way = mode ? .7f : sun ? p / SUNSET : (p - SUNSET) / (1 - SUNSET); int R = w > 200 ? 9 : 6, cx = (int)((float)w * way), cy = (int)((float)h * (.5f - .38f * sinf(3.14159f * way)));
    for (int y = 0; y < h; y++) {
        float f = (float)y / (float)h, c[3] = {7 + 13 * f * f, 9 + 8 * f, 20 + 20 * f}; const float noon[3] = {58 + 92 * f, 118 + 76 * f, 196 + 36 * f}, dusk[3] = {74 + 176 * f, 46 + 84 * f, 98 - 24 * f};
        for (int k = 0; k < 3; k++) { c[k] += (noon[k] - c[k]) * day; c[k] += (dusk[k] - c[k]) * low * (.25f + .55f * f); }
        for (int x = 0; x < w; x++) {
            uint32_t q = hash((uint32_t)(y * 4099 + x)); int d = (int)(q & 1);
            if (q % 700 == 0 && (float)(q >> 12 & 255) / 255 > f * 1.3f) d += (int)((float)(40 + (int)(q >> 20 & 63)) * (1 - day) * (1 - day));
            float r = c[0], g = c[1], b = c[2]; int dx = x - cx, dy = y - cy;
            if (mode < 2 && abs(dx) < R * 5 && abs(dy) < R * 5) {
                float at = sqrtf((float)(dx * dx + dy * dy)) / (float)R;
                if (sun) { float halo = fmaxf(0, 1 - at / 4.5f) * .4f; if (at <= 1) halo = 1; r += (255 - r) * halo; g += ((at <= 1 ? 238 - 70 * low : 214) - g) * halo; b += ((at <= 1 ? 160 - 90 * low : 130) - b) * halo; }
                else if (at <= 1) { float ex = (float)(dx - R / 2), ey = (float)(dy + R / 3); if (ex * ex + ey * ey > (float)(R * R) * .8f) { float up = 1 - day; r += (232 - r) * up; g += (234 - g) * up; b += (214 - b) * up; d = 0; } }
            }
            s->sky[y * w + x] = rgb((int)r + d, (int)g + d, (int)b + d);
        }
    }
}

/* ---------- blasts ---------- */
static void blastEvents(Sand *s, Boom b);
static void blastFolk(Sand *s, Boom b);
static void eraseFolk(Sand *s, int x, int y, int r);
static bool dropFolk(Sand *s, int x, int y);
static void moodTool(Sand *s, int x, int y, bool rage);
static int blockOf(int aux);
static void queueBoom(Sand *s, int i, float r) {
    if (s->nbooms < MAX_BOOMS) s->booms[s->nbooms++] = (Boom){i % s->stride, i / s->stride, r};
}
// Only some cells of an explosive become a full blast; the rest burn up in it. Bigger charge, more blasts.
static void detonate(Sand *s, int i) {
    int t = s->cells[i].type;
    spawn(s, i, M_FIRE); s->temp[i] = 1200;
    if (t == M_TNT) { if (!s->nbooms || chance(s, 60)) queueBoom(s, i, 17); }
    else if (t == M_NITRO) { if (!s->nbooms || chance(s, 60)) queueBoom(s, i, 13); }
    else if (chance(s, 50)) queueBoom(s, i, 7);
}
static bool fling(Sand *s, int i, float vx, float vy) {
    if (s->ndebris >= MAX_DEBRIS) return false;
    s->debris[s->ndebris++] = (Debris){(float)(i % s->stride) + .5f, (float)(i / s->stride) + .5f, vx, vy, s->temp[i], s->cells[i]};
    put(s, i, M_EMPTY); s->temp[i] = ROOM;
    return true;
}
static void ignite(Sand *s, int i);
static int blockOf(int aux);
static inline float toughness(const Cell *c);
static void crumble(Sand *s, int i);
static void explode(Sand *s, Boom b) {
    int rays = (int)(b.r * 8);
    uint32_t id = ++s->seenId;
    for (int a = 0; a < rays; a++) {
        float an = 6.2831853f * (float)a / (float)rays, dx = cosf(an), dy = sinf(an), e = b.r;
        for (float d = 0; d < b.r && e > 0; d += 1, e -= 1) {
            int x = (int)((float)b.x + .5f + dx * d), y = (int)((float)b.y + .5f + dy * d);
            if (x < 1 || y < 1 || x > s->w || y > s->h) break;
            int i = y * s->stride + x, t = s->cells[i].type;
            if (s->seen[i] == id) { e -= s->seenCost[i]; continue; }
            float cost = toughness(&s->cells[i]) * (b.r > 60 && t != M_EDGE ? .35f : 1);
            s->seen[i] = id; s->seenCost[i] = cost; e -= cost;
            if (e <= 0) { s->temp[i] += 150; heatUp(s, i); if (chance(s, 500)) ignite(s, i); break; }
            float f = 1 - d / b.r;
            s->temp[i] += 900 * f; heatUp(s, i);
            if (t == M_EMPTY || MAT[t].cls == GASEOUS) {
                if (t == M_GAS) detonate(s, i);
                else if (frnd(s) < f * .7f) { spawn(s, i, frnd(s) < .82f ? M_FIRE : M_SMOKE); }
                continue;
            }
            if (t == M_BLOCK && MAT[blockOf(s->cells[i].aux)].flags & EXPLOSIVE) { crumble(s, i); t = s->cells[i].type; }
            if (MAT[t].flags & EXPLOSIVE) { detonate(s, i); continue; }
            if (d < b.r * .4f) { if (frnd(s) < .6f) spawn(s, i, M_FIRE); else put(s, i, M_EMPTY); continue; }
            if (t == M_CLONER || t == M_DRAIN) { put(s, i, M_EMPTY); continue; }
            if (t == M_STONE || t == M_BRICK) s->cells[i].type = M_GRAVEL;
            else if (t == M_BLOCK) crumble(s, i);
            else if (MAT[t].cls == STATIC) {
                if (t == M_ICE) s->cells[i].type = M_SNOW;
                else { put(s, i, woody(t) && chance(s, 300) ? M_ASH : M_EMPTY); continue; }
            }
            float v = 1.5f + f * (3 + b.r * .05f);
            if (!fling(s, i, (dx + frnd(s) * .5f - .25f) * v - (float)DX[s->g], (dy + frnd(s) * .5f - .25f) * v - (float)DY[s->g])) wake(s, i);
        }
    }
    blastFolk(s, b); blastEvents(s, b);
    s->shake = fmaxf(s->shake, fminf(1, b.r / 70)); if (b.r > 60) s->flash = 1; else s->flash = fmaxf(s->flash, b.r / 200);
    s->ev.boom = fmaxf(s->ev.boom, b.r);
}
// Walls made of something loose behave like what they are made of: masonry of coal burns, of gunpowder blows up, of sand
// melts into glass and does not mind acid, of salt dissolves.
static int blockOf(int aux) { return aux < M_COUNT && MAT[aux].cls == POWDER ? aux : M_SAND; }
static inline int stuffOf(const Cell *c) { return c->type == M_BLOCK ? blockOf(c->aux) : c->type; }
static inline float toughness(const Cell *c) { return c->type == M_BLOCK ? 1 + MAT[blockOf(c->aux)].strength * 2 : MAT[c->type].strength; }
static void crumble(Sand *s, int i) { s->cells[i] = (Cell){(uint8_t)blockOf(s->cells[i].aux), 0, s->cells[i].tag, 0}; wake(s, i); }
static void ignite(Sand *s, int i) {
    if (s->cells[i].type == M_BLOCK && MAT[blockOf(s->cells[i].aux)].fuel) crumble(s, i);
    int t = s->cells[i].type;
    if (!MAT[t].fuel || s->cells[i].aux) return;
    if (MAT[t].flags & EXPLOSIVE) { detonate(s, i); return; }
    s->cells[i].aux = (uint8_t)(MAT[t].fuel - (rnd(s) >> 9) % (uint32_t)(MAT[t].fuel / 3 + 1));
    s->temp[i] = fmaxf(s->temp[i], MAT[t].burn); heatUp(s, i); wake(s, i);
}

static void lightning(Sand *s, int x, int y) {
    int i = at(s, x, y); s->nbolt = 0; s->boltLife = 7;
    while (s->nbolt < MAX_BOLT && isOpen(s, i)) {
        s->bolt[s->nbolt++] = i;
        if (s->cells[i].type == M_GAS) ignite(s, i);
        int k = (int)(rnd(s) >> 9 & 7), dir = k < 3 ? (s->g + 7) & 7 : k < 6 ? (s->g + 1) & 7 : s->g;
        int j = i + s->d[dir];
        i = s->cells[j].type == M_EDGE ? i + s->d[s->g] : j;
    }
    s->ev.zaps++; s->flash = fmaxf(s->flash, .25f);
    if (s->cells[i].type == M_EDGE) return;
    // charge runs through everything conductive that touches the strike point
    uint32_t id = ++s->seenId; int head = 0, tail = 0;
    for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
        int px = i % s->stride + dx, py = i / s->stride + dy;
        if (px < 1 || py < 1 || px > s->w || py > s->h) continue;
        int j = py * s->stride + px, t = s->cells[j].type;
        if (MAT[t].flags & CONDUCTS) { if (s->seen[j] != id) { s->seen[j] = id; s->queue[tail++] = j; } }
        else if (t != M_EMPTY) { s->temp[j] = fmaxf(s->temp[j], 2200); heatUp(s, j); ignite(s, j); }
    }
    while (head < tail && head < 20000) {
        int j = s->queue[head++];
        s->cells[j].aux = (uint8_t)(8 + (rnd(s) >> 9 & 7)); s->temp[j] += 12; heatUp(s, j); wake(s, j);
        for (int k = 0; k < 8; k += 2) {
            int m = j + s->d[k];
            if (s->seen[m] == id) continue;
            s->seen[m] = id;
            int t = s->cells[m].type;
            if (MAT[t].flags & CONDUCTS) s->queue[tail++] = m; else ignite(s, m);
        }
    }
}

/* ---------- painting ---------- */
static bool levelAllows(const Sand *s, int x, int y);
static int levelSlot(const Sand *s, int tool);

static void startEvent(Sand *s, int kind, int x, int y);
static bool possess(Sand *s, int x, int y);
static bool stepEvent(Sand *s, Ent *b);
static void blastEvents(Sand *s, Boom b);
// The heat and cold tools. Holding still for a second melts brick or turns lava to stone.
static int warmUp(Sand *s, int x0, int y0, int x1, int y1, int r, bool hot) {
    int steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0), n = 0; if (steps > 4096) return 0;
    int from = steps ? 1 : 0;                           // the first point was done at the end of the last stroke
    for (int k = from; k <= steps; k++) {
        int cx = steps ? x0 + (x1 - x0) * k / steps : x1, cy = steps ? y0 + (y1 - y0) * k / steps : y1; float by = 55.0f / (float)(steps ? steps < 2 * r + 1 ? steps : 2 * r + 1 : 1);
        for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
            int x = cx + dx, y = cy + dy; if (dx * dx + dy * dy > r * r + r / 2 || !inside(s, x, y)) continue;
            int i = at(s, x, y), t = s->cells[i].type; float *T = &s->temp[i];
            if (hot) { float most = t ? 2700 : 700; if (*T < most) *T = fminf(most, *T + by); }
            else {
                if (*T > -190) *T = fmaxf(-190, *T - by);
                if (fiery(t)) { if (chance(s, 400)) put(s, i, M_SMOKE); }       // what burns keeps itself hot, so that is put out first
                else if (MAT[t].fuel && s->cells[i].aux && chance(s, 400)) { s->cells[i].aux = 0; *T = fminf(*T, MAT[t].ignite * .5f); }
            }
            heatUp(s, i); if (t) wake(s, i); n++;
        }
    }
    return n;
}
void sand_set_flow(Sand *s, int flow) { s->flow = flow < 0 ? -1 : flow > 1 ? 1 : flow - 1; }       // kept as -1, 0, 1
int sand_paint(Sand *s, int x0, int y0, int x1, int y1, int r, int tool) {
    int slot = -1, placed = 0;
    if (s->level >= 0) {
        slot = levelSlot(s, tool);
        if (slot < 0 || s->left[slot] <= 0) return 0;
    }
    if (tool >= T_PUMP) {               // a tap, three cells wide
        if (!pours(tool - T_PUMP) || !inside(s, x1, y1) || s->level >= 0) return 0;
        for (int y = y1 - 1; y <= y1 + 1; y++) for (int x = x1 - 1; x <= x1 + 1; x++) if (inside(s, x, y)) { int i = at(s, x, y); put(s, i, M_CLONER); s->cells[i].aux = (uint8_t)(tool - T_PUMP); s->temp[i] = ROOM; placed++; }
        return placed;
    }
    if (tool == T_HEAT || tool == T_COOL) return s->level >= 0 ? 0 : warmUp(s, x0, y0, x1, y1, r, tool == T_HEAT);
    if (tool >= T_LIGHTNING) {
        if (!inside(s, x1, y1) || !levelAllows(s, x1, y1)) return 0;
        if (tool == T_LIGHTNING) lightning(s, x1, y1);
        else if (tool == T_FOLK) return dropFolk(s, x1 + 1, y1 + 1);
        else if (tool == T_RAGE || tool == T_PEACE) { moodTool(s, x1 + 1, y1 + 1, tool == T_RAGE); if (slot >= 0) s->left[slot]--; return 1; }
        else if (tool == T_PLAY) return s->level < 0 && possess(s, x1, y1);
        else if (tool >= T_METEOR) { if (tool > T_PILOT || s->nents >= MAX_ENTS) return 0; startEvent(s, tool, x1 + 1, y1 + 1); }
        else if (s->nents < MAX_ENTS) s->ents[s->nents++] = (Ent){tool, tool == T_HOLE ? 420 : tool == T_VORTEX ? 480 : 240, (float)x1 + 1.5f, (float)y1 + 1.5f, 0};
        else return 0;
        if (slot >= 0) s->left[slot]--;
        return 1;
    }
    if (tool < 0 || tool == M_EDGE || tool >= M_COUNT) return 0;
    int c = MAT[tool].cls, steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    int density = c == STATIC || tool == M_EMPTY ? 1024 : c == GASEOUS ? 220 : 330;
    if (density < 1024 && s->flow) density = s->flow < 0 ? density / 6 : 1024;
    if (steps > 4096) return 0;
    for (int k = 0; k <= steps; k++) {
        int cx = steps ? x0 + (x1 - x0) * k / steps : x1, cy = steps ? y0 + (y1 - y0) * k / steps : y1;
        if (tool == M_EMPTY && s->nfolk) eraseFolk(s, cx + 1, cy + 1, r);
        for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
            int x = cx + dx, y = cy + dy;
            if (dx * dx + dy * dy > r * r + r / 2 || !inside(s, x, y)) continue;
            int i = at(s, x, y), t = s->cells[i].type;
            if (tool == M_EMPTY ? t == M_EMPTY : (!isOpen(s, i) || t == tool)) continue;
            if (density < 1024 && !chance(s, (uint32_t)density)) continue;
            if (slot >= 0) { if (s->left[slot] <= 0 || !levelAllows(s, x, y)) continue; s->left[slot]--; }
            spawn(s, i, tool); placed++;
        }
    }
    return placed;
}

/* ---------- per-cell rules ---------- */
static inline bool canEnter(const Sand *s, int t, int j) {
    const Mat *m = &MAT[s->cells[j].type];
    return m->cls == NONE || m->cls == GASEOUS || (m->cls == LIQUID && m->density < MAT[t].density);
}
// a diagonal step may not squeeze between two touching solids
static inline bool squeezes(const Sand *s, int i, int dir) {
    return (dir & 1) && cls(s, i + s->d[(dir + 7) & 7]) == STATIC && cls(s, i + s->d[(dir + 1) & 7]) == STATIC;
}
static bool tryStep(Sand *s, int i, int t, int dir) {
    int j = i + s->d[dir & 7];
    if (!canEnter(s, t, j) || squeezes(s, i, dir & 7)) return false;
    swapCells(s, i, j); return true;
}
static void movePowder(Sand *s, int i, bool liquid) {
    Cell *c = &s->cells[i]; int t = c->type, g = s->g, dg = s->d[g];
    int n = 1 + (c->vel >> 3), j = i;
    while (n-- && isOpen(s, j + dg) && !squeezes(s, j, g)) j += dg;
    if (j != i) { if (c->vel < 56) c->vel += 2; swapCells(s, i, j); return; }
    if (t == M_NITRO && c->vel > 40) { detonate(s, i); return; }
    c->vel = 0;
    int below = i + dg;
    if (canEnter(s, t, below) && !squeezes(s, i, g)) {           // sinking through a lighter liquid
        if (chance(s, 600)) swapCells(s, i, below); else wake(s, i);
        return;
    }
    int side = rnd(s) & 1024 ? 1 : -1;
    for (int q = 0; q < 2; q++, side = -side) {
        int dir = (g + side) & 7;
        if (liquid && MAT[t].spread > 20) {                       // thin liquids run several cells down a slope
            int p = i;
            for (int k = 0; k < 4 && isOpen(s, p + s->d[dir]) && !squeezes(s, p, dir); k++) p += s->d[dir];
            if (p != i) { swapCells(s, i, p); ripple(s, i); return; }
        }
        if (tryStep(s, i, t, dir)) { if (liquid) ripple(s, i); return; }
    }
    if (!liquid) return;
    // Liquids look along the surface for the nearest place to drop into and creep toward it; if there is
    // none they stay put, which is what lets a settled pool go to sleep.
    int best = 0, bestDir = 0, reach = MAT[t].spread;
    for (int q = 0; q < 2; q++, side = -side) {
        int dir = (g + 2 * side) & 7, dl = s->d[dir], p = i, lim = best ? best - 1 : reach;
        for (int k = 1; k <= lim; k++) {
            if (!canEnter(s, t, p + dl) || squeezes(s, p, dir)) break;
            p += dl;
            if (canEnter(s, t, p + dg) && !squeezes(s, p, g)) { best = k; bestDir = dir; break; }
        }
    }
    if (!best) {
        // pressure: with liquid on top, push sideways into a gap even when it leads nowhere lower
        // (under a ceiling the push comes from the liquid behind instead)
        int up = cls(s, i - dg);
        if (up == LIQUID || (up == STATIC && chance(s, 300))) for (int q = 0; q < 2; q++, side = -side) {
            int dir = (g + 2 * side) & 7;
            if (isOpen(s, i + s->d[dir]) && !squeezes(s, i, dir) && (up == LIQUID || cls(s, i - s->d[dir]) == LIQUID)) { swapCells(s, i, i + s->d[dir]); return; }
        }
        if (up == STATIC && (isOpen(s, i + s->d[(g + 2) & 7]) != isOpen(s, i + s->d[(g + 6) & 7])) && cls(s, i + s->d[(g + 2) & 7]) != STATIC && cls(s, i + s->d[(g + 6) & 7]) != STATIC) wake(s, i);
        return;
    }
    ripple(s, i);
    int dl = s->d[bestDir], fast = MAT[t].spread > 20 ? 5 : 1, p = i;
    if (!isOpen(s, i + dl)) {                                    // pushing through a lighter liquid
        for (int k = 0; k < fast && k < best && canEnter(s, t, p + dl); k++, p += dl) swapCells(s, p, p + dl);
        return;
    }
    for (int k = 0; k < fast && k < best && isOpen(s, p + dl); k++) p += dl;
    swapCells(s, i, p);
}
static void moveGas(Sand *s, int i) {
    static const int8_t turn[8] = {4, 4, 3, 5, 4, 2, 6, 4};
    int j = i + s->d[(s->g + turn[rnd(s) >> 10 & 7]) & 7];
    if (s->cells[j].type == M_EMPTY) swapCells(s, i, j); else wake(s, i);
}

static void growPlant(Sand *s, int i, int water) {
    int j = i;
    for (int k = 0; k < 60; k++) {
        int r = (int)(rnd(s) >> 9 & 7), dir = s->g + 4 + (r < 3 ? 0 : r < 5 ? 1 : r < 7 ? -1 : (rnd(s) & 512 ? 2 : -2));
        int m = j + s->d[dir & 7], t = s->cells[m].type;
        if (t == M_PLANT) { j = m; continue; }
        if (t != M_EMPTY && t != M_WATER) continue;
        int near = 0; for (int q = 0; q < 8; q++) near += s->cells[m + s->d[q]].type == M_PLANT;
        if (near > 2) continue;
        if (m != water) put(s, water, M_EMPTY);
        spawn(s, m, M_PLANT); return;
    }
    put(s, water, M_EMPTY);             // no room to grow, but still thirsty
}

#include "stuff.inc"
static void catchFire(Sand *s, int i) {                 // masonry next to a flame, sawdust sooner than coal
    const Mat *m = &MAT[blockOf(s->cells[i].aux)]; if (m->fuel && chance(s, (uint32_t)(250 - m->ignite * .5f))) ignite(s, i);
}
static void updateCell(Sand *s, int i) {
    Cell *c = &s->cells[i]; int t = c->type; const Mat *m = &MAT[t];
    int nb = i + s->d[(rnd(s) >> 9 & 3) * 2], nt = s->cells[nb].type;     // one random side neighbour

    if (m->fuel && c->aux) {                                              // burning
        wake(s, i); heatUp(s, i); if (nt == M_BLOCK) catchFire(s, nb);
        s->temp[i] = fmaxf(s->temp[i], m->burn);
        if (nt == M_WATER || nt == M_BRINE) { c->aux = 0; s->temp[i] = 60; s->temp[nb] += 60; heatUp(s, nb); return; }
        if (nt == M_EMPTY && chance(s, t == M_COAL ? 120 : 260)) spawn(s, nb, M_FIRE);
        if (t == M_FUSE && c->aux < 9) for (int k = 0; k < 8; k++) if (s->cells[i + s->d[k]].type == M_FUSE) ignite(s, i + s->d[k]);
        if (t == M_VIRUS || t == M_SAWDUST || t == M_THERMITE || t == M_BOUNCY) for (int k = 0; k < 8; k++) if (s->cells[i + s->d[k]].type == t && chance(s, 160)) ignite(s, i + s->d[k]);
        if (--c->aux == 0) {
            if (t == M_COAL || (woody(t) && chance(s, 250))) put(s, i, M_ASH);
            else spawn(s, i, chance(s, 400) ? M_SMOKE : M_FIRE);
            return;
        }
    }
    switch (t) {
    case M_FIRE: case M_BLUE_FIRE: case M_VIOLET_FIRE: case M_GREEN_FIRE:
        if (c->aux <= 1) { if (chance(s, 200)) put(s, i, M_SMOKE); else put(s, i, M_EMPTY); return; }
        c->aux--; if (nt == M_BLOCK) catchFire(s, nb);
        if (nt == M_WATER && chance(s, 500)) { put(s, i, M_EMPTY); return; }
        break;
    case M_SMOKE:
        if (c->aux <= 1) { put(s, i, M_EMPTY); return; }
        c->aux--; break;
    case M_WATER: case M_BRINE: case M_METAL: case M_MOLTEN_METAL: case M_GOLD:
        if (c->aux) { c->aux--; wake(s, i); }
        break;
    case M_ACID:
        for (int k = 0; k < 8; k += 2) if (!(MAT[stuffOf(&s->cells[i + s->d[k]])].flags & ACIDPROOF)) { wake(s, i); break; }
        if (!(MAT[stuffOf(&s->cells[nb])].flags & ACIDPROOF) && chance(s, (uint32_t)(140 / (1 + toughness(&s->cells[nb]))))) {
            put(s, nb, chance(s, 100) ? M_SMOKE : M_EMPTY);
            if (chance(s, 380)) { put(s, i, M_EMPTY); return; }
        }
        break;
    case M_SALT:
        for (int k = 0; k < 8; k += 2) { int q = s->cells[i + s->d[k]].type; if (q == M_WATER || q == M_ICE || q == M_SNOW) { wake(s, i); break; } }
        if ((nt == M_WATER && chance(s, 50)) || ((nt == M_ICE || nt == M_SNOW) && chance(s, 20))) { spawn(s, nb, M_BRINE); put(s, i, M_EMPTY); return; }
        break;
    case M_BLOCK:
        if (c->aux != M_SALT) return;
        for (int k = 0; k < 8; k += 2) if (s->cells[i + s->d[k]].type == M_WATER) { wake(s, i); break; }
        if (nt == M_WATER && chance(s, 25)) { spawn(s, nb, M_BRINE); put(s, i, M_EMPTY); }
        return;
    case M_PLANT:
        for (int k = 0; k < 8; k += 2) if (s->cells[i + s->d[k]].type == M_WATER) { wake(s, i); break; }
        if (c->vel) growStem(s, i);
        if (!isOpen(s, i + s->d[s->g])) for (int q = 2; q <= 6; q += 4) {        // roots reach for a puddle nearby
            int d = s->d[(s->g + q) & 7], j = i + d; for (int k = 0; k < 6 && s->cells[j].type == M_EMPTY; k++) j += d;
            if (s->cells[j].type == M_WATER) { wake(s, i); if (chance(s, 300)) growPlant(s, i, j); break; }
        }
        if (nt == M_WATER && chance(s, 700)) { growPlant(s, i, nb); for (int k = 0; k < 8; k++) if (s->cells[i + s->d[k]].type == M_WATER && chance(s, 300)) { growPlant(s, i, i + s->d[k]); break; } }
        return;
    case M_VIRUS: if (!c->aux) infect(s, i, nb); siftVirus(s, i); return;
    case M_BAMBOO: if (!c->aux) growBamboo(s, i); return;
    case M_SEED: if (sprout(s, i)) return; break;
    case M_LEAF: if (flutter(s, i)) return; break;
    case M_BOUNCY: bounce(s, i); return;
    case M_ANT: crawl(s, i); return;
    case M_FISH: swim(s, i); return;
    case M_MIDAS: if (gild(s, i, nb)) return; break;
    case M_FIREWORK: if (c->aux) { flyRocket(s, i); return; } break;
    case M_CEMENT: if (setCement(s, i, nb)) return; break;
    case M_VAPOR:
        if (!(MAT[stuffOf(&s->cells[nb])].flags & ACIDPROOF) && chance(s, (uint32_t)(50 / (1 + toughness(&s->cells[nb]))))) { put(s, nb, M_EMPTY); if (chance(s, 300)) { put(s, i, M_EMPTY); return; } }
        break;
    case M_CLONER:
        if (!c->aux) { if (pours(nt)) { c->aux = (uint8_t)nt; wake(s, i); } return; }
        wake(s, i); if (nt == M_EMPTY && pours(c->aux) && chance(s, 420)) spawn(s, nb, c->aux);
        return;
    case M_DRAIN:
        for (int k = 0; k < 8; k++) { int j = i + s->d[k], q = cls(s, j); if (q != NONE && q != STATIC && !(s->cells[j].type == M_VIRUS && s->cells[j].vel)) put(s, j, M_EMPTY); }
        return;
    }
    if (m->cls == POWDER) movePowder(s, i, false);
    else if (m->cls == LIQUID) {
        if ((t == M_LAVA || t == M_MOLTEN_GLASS) && chance(s, 300)) wake(s, i);     // thick: moves on some ticks only
        else movePowder(s, i, true);
    }
    else if (m->cls == GASEOUS) moveGas(s, i);
}

/* ---------- heat ---------- */
static void phaseChange(Sand *s, int i, float T) {
    int t = s->cells[i].type;
    if (t == M_BLOCK) {
        const int raw = blockOf(s->cells[i].aux);
        if (MAT[raw].fuel && T > MAT[raw].ignite) ignite(s, i); else if (raw == M_SAND && T > 500) put(s, i, M_MOLTEN_GLASS); else if (T > 1500) put(s, i, M_LAVA);
        return;
    }
    if (MAT[t].fuel && T > MAT[t].ignite && !s->cells[i].aux) { ignite(s, i); return; }
    switch (t) {
    case M_WATER: if (T > 130) { put(s, i, M_STEAM); s->temp[i] = 120; } else if (T < -12) put(s, i, M_ICE); break;
    case M_BRINE: if (T > 150) { if (chance(s, 300)) put(s, i, M_SALT); else put(s, i, M_STEAM); s->temp[i] = 140; } else if (T < -60) put(s, i, M_ICE); break;
    case M_STEAM: if (T < 70 && chance(s, 20)) put(s, i, M_WATER); break;
    case M_ICE: case M_SNOW: if (T > 25) put(s, i, M_WATER); break;
    case M_LAVA: if (T < 650) put(s, i, M_STONE); break;
    case M_STONE: case M_GRAVEL: case M_BRICK: if (T > (t == M_BRICK ? 2400 : 1500)) put(s, i, M_LAVA); break;
    case M_SAND: if (T > 500) put(s, i, M_MOLTEN_GLASS); break;
    case M_GLASS: if (T > 900) put(s, i, M_MOLTEN_GLASS); break;
    case M_MOLTEN_GLASS: if (T < 420) put(s, i, M_GLASS); break;
    case M_METAL: if (T > 1200) put(s, i, M_MOLTEN_METAL); break;
    case M_MOLTEN_METAL: if (T < 1000) put(s, i, M_METAL); break;
    case M_ACID: if (T > 150) { put(s, i, M_VAPOR); s->temp[i] = 130; } break;
    case M_VAPOR: if (T < 40 && chance(s, 12)) put(s, i, M_ACID); break;
    case M_WAX: if (T > 70) put(s, i, M_MOLTEN_WAX); break;
    case M_MOLTEN_WAX: if (T < 48 && !s->cells[i].aux) put(s, i, M_WAX); break;
    case M_ANT: if (T > 110) put(s, i, M_ASH); break;
    case M_FISH: if (T > 90) put(s, i, M_ASH); break;
    case M_SEED: if (T > 230) spawn(s, i, M_FIRE); break;
    case M_FIREWORK: if (T > 150 && !s->cells[i].aux) { s->cells[i].aux = (uint8_t)(34 + (rnd(s) >> 11 & 31)); wake(s, i); } break;
    case M_CRYO: if (T > -110) { put(s, i, M_EMPTY); } break;
    }
}
static inline float flux(float a, float b, float ka, float kb) {
    float d = b - a, k = ka < kb ? ka : kb;             // differences under 30 degrees do not flow, so scenes settle
    float c = d > 30 ? 30 : d < -30 ? -30 : d;
    return k * (d - c);
}
// Lava keeps its age in `aux`, and until that reaches 255 it gets no colder than LAVA_KEEP. Water and steam end that
// where they touch it and a little way in. Puzzles have lava that cools from the start.
static float lavaFloor(Sand *s, int i, float *T) {
    Cell *c = &s->cells[i]; if (s->level >= 0) return -1e9f;
    for (int k = 0; k < 8; k += 2) {
        int t = s->cells[i + s->d[k]].type, x = i % s->stride, y = i / s->stride; if (t != M_WATER && t != M_BRINE && t != M_STEAM && t != M_ICE && t != M_SNOW && t != M_CRYO) continue;
        *T -= 40; if (c->aux == 255) return -1e9f;
        for (int dy = -5; dy <= 5; dy++) for (int dx = -5; dx <= 5; dx++) if (dx * dx + dy * dy < 30 && inside(s, x + dx - 1, y + dy - 1)) { Cell *q = c + dy * s->stride + dx; if (q->type == M_LAVA) q->aux = 255; }
        return -1e9f;
    }
    if (c->aux == 255) return -1e9f;
    if (s->tick % (LAVA_HOLD * 60 / 255) == 0) c->aux++;
    return fminf(s->temp[i], LAVA_KEEP);
}
static void stepHeat(Sand *s) {
    uint8_t *t8 = s->hot; s->hot = s->hotNext; s->hotNext = t8;
    memset(s->hotNext, 0, (size_t)(s->cw * s->ch));
    int st = s->stride;
    for (int cy = 0; cy < s->ch; cy++) for (int cx = 0; cx < s->cw; cx++) {
        if (!s->hot[cy * s->cw + cx]) continue;
        int x0 = cx ? cx * CH : 1, x1 = cx * CH + CH, y0 = cy ? cy * CH : 1, y1 = cy * CH + CH;
        if (x1 > s->w + 1) x1 = s->w + 1;
        if (y1 > s->h + 1) y1 = s->h + 1;
        int n = x1 - x0; if (n <= 0) continue;
        float ku[CH], kc[CH + 2], kd[CH];
        for (int x = 0; x < n; x++) ku[x] = MAT[s->cells[(y0 - 1) * st + x0 + x].type].k;
        for (int x = -1; x <= n; x++) kc[x + 1] = MAT[s->cells[y0 * st + x0 + x].type].k;
        for (int y = y0; y < y1; y++) {
            const Cell *below = &s->cells[(y + 1) * st + x0];
            const float *T = &s->temp[y * st + x0]; float *out = &s->temp2[y * st + x0];
            float next[CH + 2];
            for (int x = -1; x <= n; x++) next[x + 1] = MAT[below[x].type].k;
            memcpy(kd, next + 1, sizeof kd);
            for (int x = 0; x < n; x++)
                out[x] = T[x] + flux(T[x], T[x - 1], kc[x + 1], kc[x]) + flux(T[x], T[x + 1], kc[x + 1], kc[x + 2])
                              + flux(T[x], T[x - st], kc[x + 1], ku[x]) + flux(T[x], T[x + st], kc[x + 1], kd[x]);
            memcpy(ku, kc + 1, sizeof ku); memcpy(kc, next, sizeof next);
        }
    }
    for (int cy = 0; cy < s->ch; cy++) for (int cx = 0; cx < s->cw; cx++) {
        if (!s->hot[cy * s->cw + cx]) continue;
        int x0 = cx ? cx * CH : 1, x1 = cx * CH + CH, y0 = cy ? cy * CH : 1, y1 = cy * CH + CH;
        if (x1 > s->w + 1) x1 = s->w + 1;
        if (y1 > s->h + 1) y1 = s->h + 1;
        bool active = false;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            int i = y * st + x, t = s->cells[i].type; float T = s->temp2[i], rest = resting(t);
            float least = -1e9f; if (t == M_LAVA) { T = s->temp[i] + (T - s->temp[i]) * (1 / LAVA_MASS); least = lavaFloor(s, i, &T); }
            float d = T - rest;
            float e = d < 0 ? -d : d, back = e * MAT[t].relax + (MAT[t].relax > .001f ? .02f : 0);
            T = back >= e ? rest : d > 0 ? T - back : T + back;
            if (T < least) T = least;
            s->temp[i] = T;
            if (e > 2) { active = true; if (t) phaseChange(s, i, T); }
        }
        if (active) for (int yy = cy - 1; yy <= cy + 1; yy++) for (int xx = cx - 1; xx <= cx + 1; xx++)
            if (xx >= 0 && yy >= 0 && xx < s->cw && yy < s->ch) s->hotNext[yy * s->cw + xx] = 1;
    }
}

/* ---------- flying debris, bombs, black holes ---------- */
// Settle a flying grain at the nearest free cell: straight up from where it hit, then in the columns beside it.
static void land(Sand *s, const Debris *p, int start) {
    int up = -s->d[s->g], side = s->d[(s->g + 2) & 7];
    for (int k = 0; k < 41; k++) {
        int i = start + (k & 1 ? -(k + 1) / 2 : k / 2) * side;
        if (i < 0 || i >= s->n) continue;
        for (; s->cells[i].type != M_EDGE; i += up) if (isOpen(s, i)) {
            s->cells[i] = p->c; if (p->c.type != M_VIRUS) s->cells[i].vel = 0; s->temp[i] = p->temp; wake(s, i); heatUp(s, i); return;
        }
    }
}
static void stepDebris(Sand *s) {
    float gx = (float)DX[s->g] * .13f, gy = (float)DY[s->g] * .13f;
    for (int k = 0; k < s->ndebris; ) {
        Debris *p = &s->debris[k]; bool gone = false, held = false;
        for (int e = 0; e < s->nents && !gone; e++) if (s->ents[e].kind == T_HOLE) {
            float dx = s->ents[e].x - p->x, dy = s->ents[e].y - p->y, d = sqrtf(dx * dx + dy * dy) + .1f;
            if (d < 6) gone = true;
            else if (d < 90) { float a = 26 / (d + 12); held = true; p->vx = p->vx * .92f + (dx - dy * .15f) / d * a; p->vy = p->vy * .92f + (dy + dx * .15f) / d * a; }
        } else if (s->ents[e].kind == T_VORTEX) {
            // spin around the eye, easing toward a ring whose size differs per grain; nothing is eaten
            float dx = s->ents[e].x - p->x, dy = s->ents[e].y - p->y, d = sqrtf(dx * dx + dy * dy) + .1f;
            if (d < 75) {
                float ring = 10 + (float)(p->c.tag & 31) * 1.4f, in = (d - ring) * .05f, v = 2.2f;
                if (in > 1.5f) in = 1.5f;
                held = true;
                p->vx += ((-dy * v + dx * in) / d - p->vx) * .15f; p->vy += ((dx * v + dy * in) / d - p->vy) * .15f;
            }
        } else if (s->ents[e].kind == T_TORNADO && funnel(&s->ents[e], p->x, p->y, &p->vx, &p->vy, p->c.tag & 31, s->tick)) held = true;
        if (!held) { p->vx += gx; p->vy += gy; }
        p->vx *= .995f; p->vy *= .995f;
        int n = (int)ceilf(fmaxf(fabsf(p->vx), fabsf(p->vy))); if (n < 1) n = 1;
        for (int q = 0; q < n && !gone; q++) {
            float nx = p->x + p->vx / (float)n, ny = p->y + p->vy / (float)n;
            int j = (int)ny * s->stride + (int)nx;
            if (nx < 1 || ny < 1 || nx >= (float)(s->w + 1) || ny >= (float)(s->h + 1) || !isOpen(s, j)) {
                if (held && nx >= 1 && ny >= 1 && nx < (float)(s->w + 1) && ny < (float)(s->h + 1) && cls(s, j) != STATIC) { p->x = nx; p->y = ny; continue; }
                land(s, p, (int)p->y * s->stride + (int)p->x); gone = true;
            } else { p->x = nx; p->y = ny; }
        }
        if (gone) s->debris[k] = s->debris[--s->ndebris]; else k++;
    }
}
static void stepEnts(Sand *s) {
    for (int e = 0; e < s->nents; ) {
        Ent *b = &s->ents[e]; bool done = --b->life <= 0;
        if (b->kind >= T_METEOR) done = stepEvent(s, b);
        else if (b->kind == T_HOLE || b->kind == T_VORTEX) {
            bool eats = b->kind == T_HOLE;
            for (int k = 0; k < (eats ? 900 : 500); k++) {
                float a = frnd(s) * 6.2831853f, d = frnd(s) * (eats ? 80 : 65); int x = (int)(b->x + cosf(a) * d), y = (int)(b->y + sinf(a) * d);
                if (x < 1 || y < 1 || x > s->w || y > s->h) continue;
                int i = y * s->stride + x, t = s->cells[i].type;
                if (t == M_EMPTY) continue;
                if (eats && d < 6) { put(s, i, M_EMPTY); continue; }
                if (MAT[t].cls == STATIC && (!eats || d > 45 || !chance(s, 200))) continue;
                fling(s, i, 0, 0);
            }
            if (done && eats) s->flash = fmaxf(s->flash, .5f);
        } else {
            b->v = fminf(b->v + .15f, 4);
            for (int k = (int)ceilf(b->v); k > 0 && !done; k--) {
                for (int q = -1; q <= 1; q++) {
                    int x = (int)b->x + DX[(s->g + q) & 7] * 4, y = (int)b->y + DY[(s->g + q) & 7] * 4;
                    if (x < 1 || y < 1 || x > s->w || y > s->h || !isOpen(s, y * s->stride + x)) done = true;
                }
                if (!done) { b->x += (float)DX[s->g]; b->y += (float)DY[s->g]; }
            }
            if (b->x < 1) b->x = 1; if (b->x > (float)s->w) b->x = (float)s->w;
            if (b->y < 1) b->y = 1; if (b->y > (float)s->h) b->y = (float)s->h;
            if (done) queueBoom(s, (int)b->y * s->stride + (int)b->x, b->kind == T_NUKE ? 95 : 28);
        }
        if (done) s->ents[e] = s->ents[--s->nents]; else e++;
    }
}

static void stepLevel(Sand *s);
static void stepTown(Sand *s);
static int alive(const Sand *s);

void sand_step(Sand *s) {
    s->tick++; if (!s->skyMode && ++s->clock >= DAY) s->clock = 0;
    uint8_t *t = s->awake; s->awake = s->next; s->next = t;
    memset(s->next, 0, (size_t)(s->cw * s->ch));
    memset(s->ripple, 0, (size_t)(s->cw + s->ch));
    // Visit cells from the "floor" up so a falling column moves together. The stamp stops a cell going twice.
    int gx = DX[s->g], gy = DY[s->g];
    bool up = gy ? gy > 0 : (s->tick & 1), right = gx ? gx > 0 : (rnd(s) & 1024) != 0;
    uint8_t m = STAMP(s);
    for (int a = 0; a < s->ch; a++) {
        int cy = up ? s->ch - 1 - a : a;
        const uint8_t *row = s->awake + cy * s->cw;
        if (!memchr(row, 1, (size_t)s->cw)) continue;
        for (int b = 0; b < CH; b++) {
            int y = cy * CH + (up ? CH - 1 - b : b);
            if (y < 1 || y > s->h) continue;
            for (int c = 0; c < s->cw; c++) {
                int cx = right ? s->cw - 1 - c : c;
                if (!row[cx]) continue;
                int x0 = cx ? cx * CH : 1, x1 = cx * CH + CH - 1; if (x1 > s->w) x1 = s->w;
                int i = y * s->stride + (right ? x1 : x0), inc = right ? -1 : 1;
                for (int k = x1 - x0; k >= 0; k--, i += inc) {
                    Cell q = s->cells[i];
                    if (!q.type) continue;
                    if ((q.tag & 0xe0) == m && MAT[q.type].cls != STATIC) { s->cells[i].tag &= 31; wake(s, i); continue; }
                    updateCell(s, i);
                }
            }
        }
    }
    if (s->g == 0 || s->g == 4) { for (int y = 0; y < s->ch; y++) if (s->ripple[y]) memset(s->next + y * s->cw, 1, (size_t)s->cw); }
    else if (s->g == 2 || s->g == 6) for (int x = 0; x < s->cw; x++) if (s->ripple[x]) for (int y = 0; y < s->ch; y++) s->next[y * s->cw + x] = 1;
    stepHeat(s);
    if (s->nents) stepEnts(s);
    if (s->nbooms) {
        Boom now[MAX_BOOMS]; int n = s->nbooms; memcpy(now, s->booms, sizeof(Boom) * (size_t)n); s->nbooms = 0;
        int run = n > 24 ? 24 : n;
        for (int k = 0; k < run; k++) explode(s, now[k]);
        for (int k = run; k < n && s->nbooms < MAX_BOOMS; k++) s->booms[s->nbooms++] = now[k];
    }
    if (s->ndebris) stepDebris(s);
    if (s->nfolk || s->nlots || s->npuffs || s->ngraves || alive(s)) stepTown(s);
    if (s->boltLife) s->boltLife--;
    s->shake *= .92f; s->flash *= .88f;
    if (s->shake < .01f) s->shake = 0;
    if (s->flash < .01f) s->flash = 0;
    if (s->level >= 0) stepLevel(s);
}

/* ---------- saving ---------- */
static const char MAGIC[4] = {'G', 'F', '0', '1'};
static size_t townSize(const Sand *s);
static void saveTown(const Sand *s, uint8_t *o);
static bool townValid(const uint8_t *p, size_t len);
static void loadTown(Sand *s, const uint8_t *p, size_t len, int ox, int oy);
static size_t entSize(const Sand *s);
static void saveEnts(const Sand *s, uint8_t *o);
static size_t entsAt(const uint8_t *p, size_t len);
static void loadEnts(Sand *s, const uint8_t *p, size_t size, int ox, int oy);
size_t sand_save_size(const Sand *s) { return 8 + (size_t)(s->w * s->h) * 5 + townSize(s) + entSize(s); }
void sand_save(const Sand *s, uint8_t *o) {
    memcpy(o, MAGIC, 4); o[4] = (uint8_t)s->w; o[5] = (uint8_t)(s->w >> 8); o[6] = (uint8_t)s->h; o[7] = (uint8_t)(s->h >> 8); o += 8;
    size_t n = (size_t)(s->w * s->h), k = 0; saveTown(s, o + n * 5); saveEnts(s, o + n * 5 + townSize(s));        // one plane per field, which compresses far better
    for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++, k++) {
        int i = at(s, x, y); int T = (int)lrintf(fmaxf(-300, fminf(8000, s->temp[i])));
        o[k] = s->cells[i].type; o[n + k] = s->cells[i].aux; o[2 * n + k] = s->cells[i].tag & 31;
        if (s->cells[i].type == M_BOUNCY ? s->cells[i].aux : s->cells[i].type == M_VIRUS && s->cells[i].vel) o[2 * n + k] |= 32;       // rubber that really burns (older scenes kept its bounce in aux), or mutated virus
        o[3 * n + k] = (uint8_t)T; o[4 * n + k] = (uint8_t)((unsigned)T >> 8);
    }
    // grains in mid-air (a blast, a vortex) are saved in the nearest free cell
    for (int q = 0; q < s->ndebris; q++) {
        const Debris *p = &s->debris[q]; int cx = (int)p->x - 1, cy = (int)p->y - 1; bool done = false;
        for (int r = 0; r < (s->w > s->h ? s->w : s->h) && !done; r++)
            for (int y = cy - r; y <= cy + r && !done; y++) for (int x = cx - r; x <= cx + r; x += (y == cy - r || y == cy + r || !r) ? 1 : 2 * r) {
                if (!inside(s, x, y)) continue;
                size_t j = (size_t)(y * s->w + x);
                if (o[j] != M_EMPTY) continue;
                int T = (int)lrintf(fmaxf(-300, fminf(8000, p->temp)));
                o[j] = p->c.type; o[n + j] = p->c.aux; o[2 * n + j] = (uint8_t)((p->c.tag & 31) | ((p->c.type == M_BOUNCY && p->c.aux) || (p->c.type == M_VIRUS && p->c.vel) ? 32 : 0));
                o[3 * n + j] = (uint8_t)T; o[4 * n + j] = (uint8_t)((unsigned)T >> 8);
                done = true; break;
            }
    }
}
bool sand_load(Sand *s, const uint8_t *p, size_t len) {
    if (len < 8 || memcmp(p, MAGIC, 4)) return false;
    int w = p[4] | p[5] << 8, h = p[6] | p[7] << 8; size_t n = (size_t)w * (size_t)h;
    if (!w || !h || len < 8 + n * 5) return false;
    const size_t ents = entsAt(p + 8 + n * 5, len - 8 - n * 5); len -= ents; if (!townValid(p + 8 + n * 5, len - 8 - n * 5)) return false;
    p += 8; sand_clear(s);
    int ox = (s->w - w) / 2, oy = s->h - h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t k = (size_t)y * (size_t)w + (size_t)x;
        if (!inside(s, x + ox, y + oy) || p[k] == M_EDGE || p[k] >= M_COUNT) continue;
        int i = at(s, x + ox, y + oy);
        s->cells[i] = (Cell){p[k], p[n + k], p[2 * n + k] & 31, 0};
        if (p[k] == M_BOUNCY && !(p[2 * n + k] & 32)) s->cells[i].aux = 0;
        if (p[k] == M_VIRUS && p[2 * n + k] & 32) s->cells[i].vel = 1;
        s->temp[i] = (float)(int16_t)(p[3 * n + k] | p[4 * n + k] << 8);
    }
    loadTown(s, p + n * 5, len - 8 - n * 5, ox, oy); loadEnts(s, p + len - 8, ents, ox, oy);
    memset(s->hotNext, 1, (size_t)(s->cw * s->ch));
    return true;
}

/* ---------- drawing ---------- */
static uint32_t lut[M_COUNT][32], thermalLut[256];
static int8_t cobble[64][64];
static bool drawReady;
static void drawInit(void) {
    if (drawReady) return;
    for (int t = 0; t < M_COUNT; t++) for (int k = 0; k < 32; k++) {
        int v = (k * 2 - 31) * MAT[t].vary / 31; lut[t][k] = rgb(MAT[t].r + v, MAT[t].g + v, MAT[t].b + v);
    }
    static const uint8_t stop[8][4] = {{0, 200, 250, 255}, {20, 40, 90, 230}, {31, 14, 10, 54}, {70, 90, 14, 130}, {110, 200, 20, 90}, {160, 250, 110, 10}, {210, 255, 220, 50}, {255, 255, 255, 255}};
    for (int k = 0, q = 0; k < 256; k++) {
        while (q < 6 && k > stop[q + 1][0]) q++;
        int a = stop[q][0], b = stop[q + 1][0], f = k - a, n = b - a;
        thermalLut[k] = rgb(stop[q][1] + (stop[q + 1][1] - stop[q][1]) * f / n, stop[q][2] + (stop[q + 1][2] - stop[q][2]) * f / n, stop[q][3] + (stop[q + 1][3] - stop[q][3]) * f / n);
    }
    // stones: one jittered point per 8x8 tile, dark where two are equally near
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int d1 = 9999, d2 = 9999, who = 0;
        for (int cy = y / 8 - 1; cy <= y / 8 + 1; cy++) for (int cx = x / 8 - 1; cx <= x / 8 + 1; cx++) {
            uint32_t h = hash((uint32_t)((cy & 7) * 8 + (cx & 7)) + 77);
            int dx = cx * 8 + 1 + (int)(h % 6) - x, dy = cy * 8 + 1 + (int)(h / 6 % 6) - y, d = dx * dx + dy * dy;
            if (d < d1) { d2 = d1; d1 = d; who = (int)(h >> 12 & 31) - 16; } else if (d < d2) d2 = d;
        }
        float edge = sqrtf((float)d2) - sqrtf((float)d1);
        cobble[y][x] = (int8_t)(edge < 1.1f ? -52 : who + (int)(8 - d1 / 2));
    }
    drawReady = true;
}
static inline int thermalIndex(float T) {               // room temperature sits at 31, 1500 degrees at 255
    float v = T < ROOM ? 31 + (T - ROOM) * .145f : 31 + sqrtf((T - ROOM) * 33.9f);
    return v < 0 ? 0 : v > 255 ? 255 : (int)v;
}
static uint32_t shade(int t, int aux, int k, int x, int y, uint32_t tick) {
    const Mat *m = &MAT[t]; int v;
    switch (t) {
    case M_STONE: v = cobble[y & 63][x & 63] + (k & 7) - 4; return rgb(m->r + v, m->g + v, m->b + v);
    case M_BRICK: {
        int row = y / 5;
        if (y % 5 == 0 || (x + (row & 1) * 5) % 10 == 0) return rgb(150 + (k & 7), 140 + (k & 7), 132 + (k & 7));
        v = (int)(hash((uint32_t)(row * 131 + (x + (row & 1) * 5) / 10)) & 31) - 16 + (k & 7); return rgb(m->r + v, m->g + v / 2, m->b + v / 2);
    }
    case M_BLOCK: {
        const Mat *q = &MAT[blockOf(aux)]; int row = y / 3;
        if (aux == M_SOIL) return rgb(q->r - 26 + (k & 15), q->g - 20 + (k & 15) / 2, q->b - 12);      // packed earth, which is also what ants line their tunnels with
        v = y % 3 == 0 || (x + (row & 1) * 3) % 6 == 0 ? -34 : (int)(hash((uint32_t)(row * 57 + (x + (row & 1) * 3) / 6)) & 15) - 8; return rgb(q->r + v, q->g + v, q->b + v);
    }
    case M_WOOD: v = (int)(hash((uint32_t)(x * 7)) & 31) - 16 + ((y + (int)(hash((uint32_t)x) & 31)) % 23 == 0 ? -26 : 0) + (k & 7); return rgb(m->r + v, m->g + v, m->b + v);
    case M_MAHOGANY: v = (int)(hash((uint32_t)(x * 5 + 3)) & 31) - 14 + ((y + x / 3) % 19 == 0 ? -20 : 0) + (k & 7); return rgb(m->r + v, m->g + v / 2, m->b + v / 2);
    case M_BIRCH: if ((hash((uint32_t)(y * 131 + x / 4 * 7)) & 15) == 0) return rgb(74, 66, 62); v = (int)(hash((uint32_t)(x * 7)) & 15) - 8 + (k & 7); return rgb(m->r + v, m->g + v, m->b + v);
    case M_BAMBOO: v = y % 9 == 0 ? -44 : y % 9 == 1 ? 26 : (x % 4 == 0 ? 22 : 0) + (k & 7); return rgb(m->r + v, m->g + v, m->b + v / 2);
    case M_VIRUS: if (aux) return aux & 4 ? rgb(255, 190, 90) : rgb(255, 110, 60); v = (int)(hash((uint32_t)(k * 91 + x * 3 + y * 7) + (tick >> 4)) & 63) - 26; return (hash((uint32_t)(x / 2 * 19 + y / 2 * 61)) & 7) == 0 ? rgb(236, 190 + v / 2, 255) : rgb(m->r + v, m->g + v / 2, m->b + v / 3);
    case M_CEMENT: v = (k - 16) / 2 - (aux ? 54 : 0); return rgb(m->r + v, m->g + v, m->b + v);
    case M_FIREWORK: v = (x + y) % 6; return aux ? rgb(255, 250, 210) : v < 3 ? rgb(m->r + k, m->g, m->b) : rgb(250, 240, 246);
    case M_BLUE_FIRE: return aux > 32 ? rgb(230, 246, 255) : aux > 20 ? rgb(130, 206, 255) : aux > 9 ? rgb(52, 120, 255) : rgb(30, 44, 170);
    case M_VIOLET_FIRE: return aux > 32 ? rgb(255, 226, 255) : aux > 20 ? rgb(236, 130, 255) : aux > 9 ? rgb(176, 50, 240) : rgb(90, 24, 150);
    case M_GREEN_FIRE: return aux > 32 ? rgb(240, 255, 200) : aux > 20 ? rgb(170, 255, 90) : aux > 9 ? rgb(60, 214, 50) : rgb(20, 116, 40);
    case M_BOUNCY: return lut[t][k];
    case M_FISH: { static const uint8_t F[4][3] = {{255, 140, 50}, {255, 214, 70}, {240, 90, 120}, {120, 230, 220}}; return rgb(F[k & 3][0], F[k & 3][1], F[k & 3][2]); }
    case M_GOLD: v = ((x + y * 2) % 13 < 2) ? 56 : (k & 7) - 4 - (y % 5 == 0 ? 22 : 0); break;
    case M_MIDAS: return (hash((uint32_t)k * 31 + (tick >> 3)) & 7) == 0 ? rgb(255, 255, 230) : lut[t][k];
    case M_METAL: v = ((x + y) & 7) == 0 ? 26 : (k & 7) - 4; if (x % 12 == 2 && y % 12 == 2) v = -40; break;
    case M_GLASS: v = ((x + 2 * y) % 17 < 2) ? 60 : 0; return rgb(m->r + v, m->g + v, m->b + v);
    case M_ICE: v = ((x - y) & 15) < 2 ? 34 : (k & 7); return rgb(m->r + v, m->g + v / 2, m->b);
    case M_TNT: return y % 8 < 2 ? rgb(236, 226, 206) : lut[t][k];
    case M_CLONER: if (aux) return ((x + y) & 1) && aux < M_COUNT ? lut[aux][k] : rgb(92, 196, 74);
        return ((x + y) & 3) < 2 ? rgb(255, 208, 40) : rgb(60, 48, 10);
    case M_DRAIN: return ((x - y) & 3) < 2 ? rgb(150, 70, 200) : rgb(30, 12, 44);
    case M_LAVA: case M_MOLTEN_GLASS: case M_MOLTEN_METAL:
        v = (int)(hash((uint32_t)(k * 77) + (tick >> 4)) & 63) - 24; return rgb(m->r + v, m->g + v + (k > 24 ? 60 : 0), m->b + v / 3);
    case M_FIRE: return aux > 32 ? rgb(255, 238, 150) : aux > 20 ? rgb(255, 190, 50) : aux > 9 ? rgb(250, 110, 20) : rgb(170, 40, 16);
    case M_SMOKE: v = aux > 80 ? 0 : aux - 80; return rgb(66 + v / 2 + k / 2, 66 + v / 2 + k / 2, 72 + v / 2 + k / 2);
    default: return lut[t][k];
    }
    if (aux) return rgb(190, 220, 255);
    return rgb(m->r + v, m->g + v, m->b + v);
}
static const char *BOMB_ART[11] = {"...####....", "...#yy#....", "....##.....", "..######...", ".########..", ".##w#####..", ".#w######..", ".########..", ".########..", "..######...", "...####...."};
static const char *NUKE_ART[11] = {"yy.yyy.yy..", "yyyyyyyyy..", ".yyyyyyy...", "..yyyyy....", ".yykkkyy...", ".ykykyky...", ".yykykyy...", ".ykyyyky...", ".yyykyyy...", "..yyyyy....", "...yyy....."};
static uint32_t artColor(char c, bool nuke) {
    switch (c) { case '#': return rgb(84, 88, 104); case 'w': return rgb(214, 220, 236); case 'y': return nuke ? rgb(250, 206, 40) : rgb(255, 160, 40); case 'k': return rgb(28, 26, 24); default: return 0; }
}
static void addGlow(Sand *s, int x, int y, float r, float g, float b) {
    if (!inside(s, x, y)) return;
    float *p = &s->glowA[(y / 4 * s->gw + x / 4) * 3]; p[0] += r; p[1] += g; p[2] += b;
}
static void blur(const float *in, float *out, int n, int count, int step, int lineStep) {
    // three-box running average along one axis
    for (int l = 0; l < count; l++) for (int c = 0; c < 3; c++) {
        const float *a = in + l * lineStep * 3 + c; float *o = out + l * lineStep * 3 + c; float sum = a[0] * 2;
        for (int k = 0; k < 2 && k < n; k++) sum += a[k * step * 3];
        for (int k = 0; k < n; k++) {
            int in1 = k + 2 < n ? k + 2 : n - 1, out1 = k - 3 > 0 ? k - 3 : 0;
            sum += a[in1 * step * 3]; if (k) sum -= a[out1 * step * 3];
            o[k * step * 3] = sum * .2f;
        }
    }
}
static void outline(Sand *s, uint32_t *px, Rect r, uint32_t col, int phase) {
    for (int x = r.x0; x <= r.x1; x++) if (((x + phase) >> 2) & 1) { px[r.y0 * s->w + x] = col; px[r.y1 * s->w + x] = col; }
    for (int y = r.y0; y <= r.y1; y++) if (((y + phase) >> 2) & 1) { px[y * s->w + r.x0] = col; px[y * s->w + r.x1] = col; }
}
static bool levelRects(const Sand *s, Rect *paint, Rect *goal);
#include "town.inc"
#include "people.inc"
#include "townsave.inc"
#include "folkart.inc"
#include "events.inc"
#include "drive.inc"

static uint32_t toxic(uint32_t v) { int r = (int)(v & 255), g = (int)(v >> 8 & 255); return rgb(r * 3 / 5 - 10, r + 30, g / 3); }      // mutated virus
void sand_render(Sand *s, uint32_t *px, uint32_t *glow, bool thermal) {
    drawInit(); if ((skyMode(s) ? -skyMode(s) : s->clock / 40) != s->skyAt) makeSky(s);
    s->daylit = sand_daylight(s) > .6f;
    int w = s->w, h = s->h; memset(s->glowA, 0, (size_t)(s->gw * s->gh * 3) * 4);
    for (int y = 0; y < h; y++) {
        const Cell *c = &s->cells[at(s, 0, y)]; const float *T = &s->temp[at(s, 0, y)]; uint32_t *o = px + y * w; const uint32_t *sky = s->sky + y * w; const uint8_t *plan = s->nlots ? s->plan + at(s, 0, y) : NULL;
        if (thermal) { for (int x = 0; x < w; x++) { uint32_t v = thermalLut[thermalIndex(T[x])]; o[x] = c[x].type ? v : (v >> 1 & 0x7f7f7f) | 0xff000000u; } continue; }
        float *gl = &s->glowA[y / 4 * s->gw * 3];
        for (int x = 0; x < w; x++) {
            int t = c[x].type;
            if (!t) { o[x] = plan && plan[x] ? planColor(s, at(s, x, y), x + 1, y + 1, 0, sky[x]) : sky[x]; continue; }
            uint32_t v = shade(t, c[x].aux, c[x].tag & 31, x, y, s->tick);
            float *q = gl + x / 4 * 3;
            if (fiery(t) || t == M_LAVA || t == M_MOLTEN_GLASS || t == M_MOLTEN_METAL) { q[0] += (float)(v & 255) * .045f; q[1] += (float)(v >> 8 & 255) * .03f; q[2] += (float)(v >> 16 & 255) * .02f; }
            else if (T[x] > 450 && MAT[t].cls != GASEOUS) {              // hot things glow
                int e = (int)((T[x] - 450) * .28f); if (e > 220) e = 220;
                v = rgb((int)(v & 255) + e, (int)(v >> 8 & 255) + e * 2 / 5, (int)(v >> 16 & 255) + e / 10); q[0] += (float)e * .035f; q[1] += (float)e * .012f;
            } else if (c[x].aux && (MAT[t].flags & CONDUCTS)) { v = rgb(170, 215, 255); q[0] += 3; q[1] += 6; q[2] += 11; }
            else if (t == M_ACID) q[1] += 1.5f;
            else if (t == M_VIRUS && c[x].vel) { if (!c[x].aux) v = toxic(v); q[0] += .5f; q[1] += 2.2f; q[2] += .2f; }
            else if (t == M_VIRUS) { q[0] += .8f; q[1] += .3f; q[2] += 1.6f; }
            if (t == M_WATER && ((c[x - 1].type == M_FISH && c[x - 1].aux & 128) || (c[x + 1].type == M_FISH && !(c[x + 1].aux & 128)))) { const Cell *f = c[x - 1].type == M_FISH && c[x - 1].aux & 128 ? &c[x - 1] : &c[x + 1]; v = mix(shade(M_FISH, 0, f->tag & 31, 0, 0, 0), v, 90); }      // its tail
            else if (T[x] < -40 && t != M_CRYO && MAT[t].cls != GASEOUS) v = mix(v, rgb(190, 226, 255), (int)fminf(170, (-40 - T[x]) * 1.6f));      // frost
            if (plan && plan[x]) { v = planColor(s, at(s, x, y), x + 1, y + 1, t, v); if ((plan[x] & 7) == P_GLASS && (v & 255) == 255) { q[0] += 1.1f; q[1] += .7f; q[2] += .2f; } else if ((plan[x] & 7) == P_TRIM) { q[0] += (float)(v & 255) * .008f; q[1] += (float)(v >> 8 & 255) * .008f; q[2] += (float)(v >> 16 & 255) * .008f; } }
            o[x] = v;
        }
    }
    if (s->nfolk || s->nlots || s->npuffs || s->ngraves) drawTown(s, px, thermal);
    if (s->driven) drawDriven(s, px);
    for (int k = 0; k < s->ndebris; k++) {
        const Debris *p = &s->debris[k]; int x = (int)p->x - 1, y = (int)p->y - 1; if (!inside(s, x, y)) continue;
        if (thermal) { px[y * w + x] = thermalLut[thermalIndex(p->temp)]; continue; }
        uint32_t v = shade(p->c.type, p->c.aux, p->c.tag & 31, x, y, s->tick); if (p->c.type == M_VIRUS && p->c.vel && !p->c.aux) v = toxic(v);
        if (p->temp > 450) { v = rgb((int)(v & 255) + 120, (int)(v >> 8 & 255) + 50, (int)(v >> 16 & 255)); addGlow(s, x, y, 9, 4, 0); }
        px[y * w + x] = v;
    }
    if (s->boltLife) for (int k = 0; k < s->nbolt; k++) {
        int x = s->bolt[k] % s->stride - 1, y = s->bolt[k] / s->stride - 1; if (!inside(s, x, y)) continue;
        px[y * w + x] = rgb(225, 238, 255); if (x + 1 < w) px[y * w + x + 1] = rgb(140, 180, 255);
        float f = (float)s->boltLife; addGlow(s, x, y, 5 * f, 8 * f, 18 * f);
    }
    for (int e = 0; e < s->nents; e++) {
        const Ent *b = &s->ents[e]; int cx = (int)b->x - 1, cy = (int)b->y - 1;
        if (b->kind >= T_METEOR) drawEvent(s, px, b, thermal);
        else if (b->kind == T_HOLE) {
            for (int dy = -9; dy <= 9; dy++) for (int dx = -9; dx <= 9; dx++) {
                int d = dx * dx + dy * dy, x = cx + dx, y = cy + dy; if (d > 81 || !inside(s, x, y)) continue;
                if (d < 36) px[y * w + x] = rgb(0, 0, 0);
                else if ((hash((uint32_t)(dx * 31 + dy + (int)(s->tick >> 1) * 7)) & 3) != 0) { px[y * w + x] = rgb(180 - d, 90, 255 - d / 2); addGlow(s, x, y, 5, 1.5f, 9); }
            }
        } else if (b->kind == T_VORTEX) {
            for (int arm = 0; arm < 3; arm++) for (int k = 0; k < 26; k++) {       // three spiral arms
                float d = 2 + (float)k * .9f, a = (float)arm * 2.0944f + (float)s->tick * .16f - d * .16f;
                int x = cx + (int)lrintf(cosf(a) * d), y = cy + (int)lrintf(sinf(a) * d);
                if (inside(s, x, y)) { px[y * w + x] = rgb(170 - k * 4, 250 - k * 5, 240 - k * 3); addGlow(s, x, y, 1, 4, 4); }
            }
        } else {
            const char **art = b->kind == T_NUKE ? NUKE_ART : BOMB_ART;
            for (int y = 0; y < 11; y++) for (int x = 0; x < 11; x++) { uint32_t v = artColor(art[y][x], b->kind == T_NUKE); if (v && inside(s, cx + x - 5, cy + y - 5)) px[(cy + y - 5) * w + cx + x - 5] = v; }
        }
    }
    Rect paint, goal;
    if (levelRects(s, &paint, &goal)) {
        outline(s, px, paint, rgb(90, 230, 255), (int)(s->tick / 8));
        if (goal.x1 > goal.x0) outline(s, px, goal, rgb(110, 255, 120), 0);
    }
    for (int pass = 0; pass < 2; pass++) {
        blur(s->glowA, s->glowB, s->gw, s->gh, 1, s->gw);
        blur(s->glowB, s->glowA, s->gh, s->gw, s->gw, 1);
    }
    for (int i = 0; i < s->gw * s->gh; i++) glow[i] = rgb((int)s->glowA[i * 3], (int)s->glowA[i * 3 + 1], (int)s->glowA[i * 3 + 2]);
}
void sand_swatch(int tool, uint32_t *px, int n) {
    drawInit();
    if (tool >= T_PUMP) {               // the material with a tap in front of it
        static const char *TAP[12] = {"............", "...wwwww....", ".....w......", "....www.....", ".wwwwwwwww..", ".wwwwwwwwww.", ".wwwwwwwwww.", "........www.", "........www.", "............", ".........d..", ".........d.."};
        sand_swatch(tool - T_PUMP, px, n);
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { int ax = x * 16 / n - 3, ay = y * 16 / n - 2; if (ax < 0 || ay < 0 || ax > 11 || ay > 11) continue; char c = TAP[ay][ax]; bool edge = false; for (int q = 0; q < 9; q++) { int bx = ax + q % 3 - 1, by = ay + q / 3 - 1; if (bx >= 0 && by >= 0 && bx < 12 && by < 12 && TAP[by][bx] == 'w') edge = true; } if (c == 'w') px[y * n + x] = ay < 5 ? rgb(236, 246, 255) : rgb(190, 208, 230); else if (edge) px[y * n + x] = rgb(18, 22, 40); else if (c == 'd') px[y * n + x] = rgb(255, 255, 255); }
        return;
    }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        uint32_t h = hash((uint32_t)(y * 97 + x * 13 + tool * 1009)), v = rgb(20, 20, 30);
        if (tool > 0 && tool < M_COUNT && tool != M_EDGE) v = shade(tool, fiery(tool) ? (int)(y * 40 / n + (int)(h & 7)) : tool == M_SMOKE ? 90 : 0, (int)(h & 31), x, y, 0);
        else if (tool == T_BOMB || tool == T_NUKE) {
            int ax = x * 13 / n - 1 - (tool == T_NUKE), ay = y * 13 / n - 1;
            if (ax >= 0 && ay >= 0 && ax < 11 && ay < 11) { uint32_t c = artColor((tool == T_NUKE ? NUKE_ART : BOMB_ART)[ay][ax], tool == T_NUKE); if (c) v = c; }
        } else if (tool == T_HOLE) {
            float dx = (float)x + .5f - (float)n / 2, dy = (float)y + .5f - (float)n / 2, d = sqrtf(dx * dx + dy * dy) / (float)n;
            v = d < .22f ? rgb(0, 0, 0) : d < .4f ? rgb(210 - (int)(h & 63), 90, 255) : rgb(20, 14, 34);
        } else if (tool == T_VORTEX) {
            float dx = (float)x + .5f - (float)n / 2, dy = (float)y + .5f - (float)n / 2, d = sqrtf(dx * dx + dy * dy) / (float)n;
            float w = sinf(atan2f(dy, dx) * 2 + d * 16);
            v = d < .46f && w > .1f ? rgb(150, 245, 235) : rgb(14, 44, 54);
        } else if (tool == T_FOLK) {        // a builder in a hard hat, holding up a brick
            static const char *ART[16] = {"................", "...bbbbbbbb.....", "...bbwbbbbb.....", "...bbbbbbbb.....", "...s.yyyy.s.....", "...syyyyyys.....", "...syyyyyyyy....", "...c.ssss.c.....", "...c.skks.c.....", "...ccssssccc....", "....cccccc......", ".....cccc.......", ".....cccc.......", ".....pppp.......", ".....p..p.......", "....pp..pp......"};
            char c = ART[y * 16 / n][x * 16 / n];
            v = c == 'b' ? rgb(206, 74, 56) : c == 'w' ? rgb(232, 120, 96) : c == 'y' ? rgb(255, 206, 40) : c == 's' ? rgb(255, 214, 176) : c == 'k' ? rgb(40, 36, 48) : c == 'c' ? rgb(70, 150, 255) : c == 'p' ? rgb(50, 58, 104) : rgb(44, 78 + y * 40 / n, 84 + y * 20 / n);
        } else if (tool == T_RAGE) {        // a face about to boil over
            static const char *ART[16] = {"..w..........w..", ".w.w...ww...w.w.", "..w...w..w...w..", "......ww.w......", "....rrrrrrrr....", "...rrrrrrrrrr...", "..rkkrrrrrrkkr..", "..rrkkkrrkkkrr..", "..rrwkkrrkkwrr..", "..rrrwwrrwwrrr..", "..orrrrrrrrrro..", "..orrkkkkkkrro..", "..orkwwkkwwkro..", "...orkkkkkkro...", "....oorrrroo....", "......oooo......"};
            char c = ART[y * 16 / n][x * 16 / n];
            v = c == 'r' ? rgb(240, 66, 48) : c == 'o' ? rgb(178, 34, 40) : c == 'k' ? rgb(46, 10, 20) : c == 'w' ? rgb(255, 240, 226) : rgb(74 + y * 40 / n, 18, 28);
        } else if (tool == T_PEACE) {       // a dove with an olive twig
            static const char *ART[16] = {"................", ".......ww.......", "......wwww......", "......wwwww.....", "..www..wwwww....", ".wkwww.wwwwww...", "ogwwwwwwwwwww...", "g..wwwwwwwwwww..", "gg..wwwwwwwwwws.", ".g...wwwwwwwsww.", "......wwwwwssww.", ".......sssss.ws.", ".........o......", "........oo......", "................", "................"};
            char c = ART[y * 16 / n][x * 16 / n];
            v = c == 'w' ? rgb(250, 252, 255) : c == 's' ? rgb(186, 206, 236) : c == 'k' ? rgb(30, 40, 70) : c == 'o' ? rgb(255, 170, 60) : c == 'g' ? rgb(96, 214, 110) : rgb(46, 120 + y * 30 / n, 190 + y * 40 / n);
        } else if (tool >= T_HEAT && tool <= T_PILOT) {
            v = eventSwatch(tool, x, y, n);
        } else if (tool == T_LIGHTNING) {
            float fy = (float)y / (float)n, cx = fy < .5f ? .66f - fy * .6f : .72f - (fy - .5f) * .8f, d = fabsf((float)x / (float)n - cx);
            v = d < .07f ? rgb(255, 255, 255) : d < .16f ? rgb(110, 170, 255) : rgb(20, 24, 52);
        }
        px[y * n + x] = v;
    }
}
const char *sand_name(int tool) {
    if (tool >= T_PUMP && tool < T_PUMP + M_COUNT) { static char n[32]; snprintf(n, sizeof n, "%s tap", MAT[tool - T_PUMP].name); return n; }
    switch (tool) { case T_LIGHTNING: return "Lightning"; case T_BOMB: return "Bomb"; case T_NUKE: return "Nuke"; case T_HOLE: return "Black hole"; case T_VORTEX: return "Vortex"; case T_FOLK: return "People"; case T_RAGE: return "Rage"; case T_PEACE: return "Peace"; case T_HEAT: return "Heat"; case T_COOL: return "Freeze"; case T_METEOR: return "Meteor"; case T_CLOUD: return "Rain cloud"; case T_TORNADO: return "Tornado"; case T_UFO: return "UFO"; case T_MONSTER: return "Monster"; case T_PLAY: return "Be someone"; case T_PILOT: return "Fly a UFO"; }
    return tool >= 0 && tool < M_COUNT ? MAT[tool].name : "";
}

#include "levels.inc"
