// Grainfall simulation core. Plain C with no platform dependencies, so it can be tested off-device.
#ifndef SAND_H
#define SAND_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Saved scenes store these numbers. Only ever add new ones at the end.
enum {
    M_EMPTY = 0, M_SAND, M_WATER, M_STONE, M_BRICK, M_STEAM, M_FIRE, M_SMOKE, M_LAVA, M_GUNPOWDER,
    M_ICE, M_SNOW, M_WOOD, M_COAL, M_METAL, M_ACID, M_OIL, M_PLANT, M_GLASS, M_SALT,
    M_BRINE, M_ASH, M_FUSE, M_TNT, M_GAS, M_NITRO, M_CRYO, M_GRAVEL, M_MOLTEN_GLASS, M_MOLTEN_METAL,
    M_CLONER, M_DRAIN, M_EDGE,
    M_BLOCK,        // masonry people make out of a powder, which `aux` remembers
    M_VIRUS, M_SEED, M_SOIL, M_LEAF, M_BAMBOO, M_SAWDUST, M_MAHOGANY, M_BIRCH, M_CEMENT, M_WAX, M_MOLTEN_WAX,
    M_VAPOR, M_BOUNCY, M_FIREWORK,
    M_BLUE_FIRE, M_VIOLET_FIRE, M_GREEN_FIRE,       // keep these together, see fiery()
    M_ANT, M_FISH, M_THERMITE, M_MIDAS, M_GOLD,
    M_COUNT,
    // tools that are not cells
    T_LIGHTNING = 64, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK,
    T_RAGE,         // everybody nearby loses their temper
    T_PEACE,        // everybody nearby calms down, and wars there end
    T_HEAT, T_COOL, // painted with a brush like a material, but they only change the temperature
    T_METEOR, T_CLOUD, T_TORNADO, T_UFO, T_MONSTER,     // see events.inc
    T_PLAY,         // takes control of the nearest person, see sand_drive()
    T_PILOT,        // a UFO to fly yourself
    T_PUMP = 128    // T_PUMP + a material that flows: a tap that never runs dry
};

typedef struct Sand Sand;

Sand *sand_create(int w, int h, uint32_t seed);
void sand_free(Sand *s);
int sand_width(const Sand *s);
int sand_height(const Sand *s);
void sand_clear(Sand *s);
void sand_step(Sand *s);

/// Gravity as one of 8 directions: 0 = down the screen, then clockwise in 45 degree steps (2 = left, 4 = up, 6 = right).
void sand_set_gravity(Sand *s, int dir);
/// Paint a line of `tool` between two cells. Returns the number of cells placed.
int sand_paint(Sand *s, int x0, int y0, int x1, int y1, int radius, int tool);
/// How thickly loose materials are painted: 0 = a sprinkle, 1 = normal, 2 = solid.
void sand_set_flow(Sand *s, int flow);
/// The sky: 0 = days and nights take turns (four minutes for both, starting in the morning), 1 = always day, 2 = always night.
/// Always night by default and in levels. Not part of a saved scene, kept by sand_clear.
void sand_set_sky(Sand *s, int mode);
/// 0 at night to 1 in daylight.
float sand_daylight(const Sand *s);

/// RGBA8 pixels, w*h. `glow` is RGBA8 at sand_glow_width x sand_glow_height and is added on top, blurred.
void sand_render(Sand *s, uint32_t *pixels, uint32_t *glow, bool thermal);
int sand_glow_width(const Sand *s);
int sand_glow_height(const Sand *s);
/// Preview of a material or tool, n*n RGBA8.
void sand_swatch(int tool, uint32_t *pixels, int n);
const char *sand_name(int tool);

int sand_type_at(const Sand *s, int x, int y);
float sand_temp_at(const Sand *s, int x, int y);
int sand_count(const Sand *s, int type);
int sand_awake_chunks(const Sand *s);

/// Effects since the last call; reading resets them.
typedef struct { float boom; int zaps, built, born, died, hits, shots; } SandEvents;   // hits: blows landed, shots: arrows and bullets fired
SandEvents sand_take_events(Sand *s);
float sand_shake(const Sand *s);
float sand_flash(const Sand *s);

// ---- people ----
// People belong to clans. A clan starts with tents and works its way up through the ages; clans can quarrel and go to war.
#define SAND_CLANS 4
enum { TOWN_NONE, TOWN_SETTLING, TOWN_BUILDING, TOWN_HUNGRY, TOWN_NO_ROOM, TOWN_FINISHED, TOWN_WAR };
enum { AGE_CAMP, AGE_VILLAGE, AGE_TOWN, AGE_CITY, AGE_METROPOLIS, AGE_FUTURE, AGE_COUNT };
/// Everybody together. `homes` is how many people the finished buildings can hold, `houses` counts tents, huts and houses,
/// `tallest` is the floors of the highest tower, `age` that of the most advanced clan.
typedef struct { int people, homes, houses, towers, tallest, status, clans, wars, age; } SandTown;
SandTown sand_town(const Sand *s);
const char *sand_age_name(int age);

typedef struct { char name[24]; uint8_t r, g, b; int people, fighters, buildings, age, kills, enemy; } SandClan;     // enemy: index in the same list, -1 at peace
/// Fills `out` with the living clans, biggest first, and returns how many there are.
int sand_clans(const Sand *s, SandClan *out, int max);
/// With peace enforced nobody fights, whatever happens. Off by default; not part of a saved scene, kept by sand_clear.
void sand_set_peaceful(Sand *s, bool on);

/// Things worth telling the player, oldest first. Returns false when there is nothing new.
enum { NEWS_TOWN, NEWS_AGE, NEWS_FIGHT, NEWS_WAR, NEWS_PEACE };
typedef struct { int kind; uint8_t r, g, b; char text[96]; } SandNews;
bool sand_take_news(Sand *s, SandNews *out);

/// One person. Ids are never 0, and are not reused while the scene is open.
typedef struct { char name[16], clan[24], trait[24], mood[24], doing[48]; uint8_t r, g, b; int years, kills, health; float x, y; } SandPerson;    // health 0-100; x, y are cells, at the chest
int sand_person_near(const Sand *s, int x, int y, int reach);
bool sand_person(const Sand *s, int id, SandPerson *out);

// ---- somebody, or something, under the player's control ----
enum { DRIVE_NOTHING, DRIVE_PERSON, DRIVE_UFO };
typedef struct {
    int kind; float x, y, health;       // x, y: a grid cell in the middle of them; health from 0 to 1
    int id;                             // of the person
    int cargo; char load[16];           // what a person carries, or how many people are aboard
} SandDriver;
int sand_driver(const Sand *s, SandDriver *out);        // out may be NULL
/// The stick, from -1 to 1 each way (dy grows downwards), and buttons held: 1, 2 and 4.
/// A person attacks, digs and builds; a UFO has a beam, a laser and bombs. Stays in force until the next call.
void sand_drive(Sand *s, float dx, float dy, int buttons);
/// Loading a scene renumbers everybody. This number stays with the person under control (0 = nobody), to take them over again.
uint64_t sand_driver_key(const Sand *s);
bool sand_drive_again(Sand *s, uint64_t key);
/// A person goes back to their own life, a UFO flies off.
void sand_drive_end(Sand *s);

size_t sand_save_size(const Sand *s);
void sand_save(const Sand *s, uint8_t *out);
/// Accepts a scene of another size and lines it up bottom-centre. Returns false, changing nothing, if the data is not a scene.
bool sand_load(Sand *s, const uint8_t *data, size_t len);

// ---- campaign ----
#define LEVEL_W 160
#define LEVEL_H 240
#define LEVEL_TOOLS 3
typedef struct {
    const char *title, *goal, *hint;
    int tools[LEVEL_TOOLS], budget[LEVEL_TOOLS]; // tool 0 = unused slot
} SandLevel;
int sand_level_count(void);
const SandLevel *sand_level_info(int index);
/// The Sand must be LEVEL_W x LEVEL_H.
void sand_level_start(Sand *s, int index);
void sand_level_end(Sand *s);
int sand_level_left(const Sand *s, int slot);
float sand_level_progress(const Sand *s);
bool sand_level_won(const Sand *s);
#endif
