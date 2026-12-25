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
    M_COUNT,
    // tools that are not cells
    T_LIGHTNING = 64, T_BOMB, T_NUKE, T_HOLE, T_VORTEX, T_FOLK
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
typedef struct { float boom; int zaps, built, born, died; } SandEvents;
SandEvents sand_take_events(Sand *s);
float sand_shake(const Sand *s);
float sand_flash(const Sand *s);

// ---- people ----
enum { TOWN_NONE, TOWN_SETTLING, TOWN_BUILDING, TOWN_HUNGRY, TOWN_NO_ROOM, TOWN_FINISHED };
typedef struct { int people, homes, houses, towers, tallest, status; } SandTown;
/// `homes` is how many people the finished buildings can hold, `tallest` the floors of the highest tower.
SandTown sand_town(const Sand *s);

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
