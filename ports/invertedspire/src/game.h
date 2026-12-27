#ifndef GAME_H
#define GAME_H
#include <stdint.h>
#include <stdbool.h>

#ifdef ARM9
#include <nds.h>
#define HOT ITCM_CODE __attribute__((target("arm"), noinline))
#else
#define HOT
#endif

#define WW 256          /* one chamber: 32 x 24 tiles of 8 cells */
#define WH 192
#define VW 128          /* view in cells, shown at 2x */
#define VH 96
#define SW 256
#define SH 192
#define CHUNK 16
#define CW (WW / CHUNK)
#define CH (WH / CHUNK)

enum {
    M_EMPTY, M_ROCK, M_BEDROCK, M_BRICK, M_DIRT, M_WOOD, M_GOLD, M_GHOST,     /* stay put */
    M_VEIL,                                                                   /* a wall that can be talked round */
    M_MOSS, M_FIRE, M_SMOKE, M_STEAM,
    M_SAND, M_SALT, M_ASH,                                                    /* powders */
    M_WATER, M_OIL, M_BLOOD, M_SLUDGE, M_VITRIOL, M_LAVA, M_MOON, M_QUICK, M_HONEY, M_INK,
    M_BRINE, M_WINE, M_DREAM, M_THIMBLE, M_COUNT                              /* liquids */
};
/* a bit per material: these tests run many thousands of times a frame */
#define SOLID_SET (1u << M_ROCK | 1u << M_BEDROCK | 1u << M_BRICK | 1u << M_DIRT | 1u << M_WOOD | 1u << M_GOLD | \
                   1u << M_GHOST | 1u << M_VEIL | 1u << M_SAND | 1u << M_SALT | 1u << M_ASH)
static inline bool is_solid(int m) { return SOLID_SET >> (m & 31) & 1; }
static inline bool is_liquid(int m) { return m >= M_WATER && m < M_COUNT; }
static inline bool is_powder(int m) { return m >= M_SAND && m <= M_ASH; }
static inline bool holdable(int m) { return m >= M_SAND && m < M_COUNT; }

enum {
    B_LEFT = 1, B_RIGHT = 2, B_UP = 4, B_DOWN = 8, B_JUMP = 16, B_USE = 32, B_POUR = 64,
    B_SCOOP = 128, B_DRINK = 256, B_SWAP = 512, B_START = 1024, B_TOUCH = 2048
};
typedef struct { int held, down, tx, ty; } Input;

/* sim.c */
extern uint8_t mat[WH][WW];
extern uint8_t life[WH][WW];
void sim_clear(void);
void sim_set(int x, int y, int m);
void sim_wake(int x, int y);
void sim_step(int x0, int y0, int x1, int y1);
void sim_blob(int x, int y, int r, int m);
uint32_t rnd(void);
void rnd_seed(uint32_t s);
static inline int rndn(int n) { return (int)(((rnd() >> 16) * (uint32_t)n) >> 16); }
static inline bool inside(int x, int y) { return x >= 0 && y >= 0 && x < WW && y < WH; }

/* sound, provided by the platform layer */
enum {
    SFX_SPARK, SFX_EMBER, SFX_WATER, SFX_ACID, SFX_ZAP, SFX_BOOM, SFX_HIT, SFX_KILL,
    SFX_HURT, SFX_JUMP, SFX_BORE, SFX_SPLASH, SFX_DIE, SFX_UI, SFX_COUNT
};
void sfx(int id);

/* ---------------------------------------------------------------- the world */
#define MAPW 5
#define MAPH 6
#define NROOM (MAPW * MAPH)
enum {
    T_NONE, T_LANTERN, T_SIGN, T_NPC, T_RELIC, T_FLASK, T_PAGE, T_FLAME, T_BASIN, T_BELL, T_LEVER,
    T_SECRET            /* an unseen spot: being there in the right way does something */
};
enum { R_SPADE, R_EYE, R_LENS, R_KEY, R_MASK, R_FEATHER, R_COUNT };
enum {
    N_SEXTON, N_MOTH, N_CLERK, N_FROG, N_GIANT, N_CLOCK, N_MIRROR, N_GHOST, N_SPORE, N_SNUFFER, N_STARS, N_COUNT
};
enum { C_STAND, C_DARK, C_NIGHT, C_UPSIDE, C_SMALL };
typedef struct {
    uint8_t type, arg;
    uint8_t need;               /* a material to give, or a condition */
    uint8_t wonder;             /* which wonder this records, 0 for none */
    uint8_t gift, gift_arg;     /* a thing that appears when satisfied */
    const char *text, *after;
} Thing;
typedef struct {
    const char *name;
    uint8_t exits;              /* EX_ bits */
    bool dark;
    uint8_t sky;                /* colour of the stone, 0..6 */
    const char *map[24];
    Thing thing[9];             /* the digits 1..9 in the map */
} Piece;                        /* a hand-laid chamber */
typedef struct {
    const char *name;
    uint8_t exits;
    bool dark;
    uint8_t sky;
    char map[24][33];
    Thing thing[9];
} Room;                         /* a chamber of this particular Well */
enum { EX_L = 1, EX_R = 2, EX_U = 4, EX_D = 8 };
#define NPIECE 20
extern const Piece pieces[NPIECE];
extern Room rooms[NROOM];
extern uint8_t bell_order[3];
extern int start_room;
void gen_world(uint32_t number);
const char *hint(int recipe);
extern const char *const relic_name[R_COUNT], *const relic_lore[R_COUNT];
extern const char *const material_name[M_COUNT];
extern const char *const draught_lore[M_COUNT];
typedef struct { uint8_t a, b, out; } Recipe;
#define NRECIPE 8
extern Recipe recipes[NRECIPE];
#define NWONDER 60
extern const char *const wonder_name[NWONDER];
#define NFLAME 7

/* ---------------------------------------------------------------- state */
#define NFLASK 4
#define FLASK_FULL 60
#define NITEM 16
#define NBIT 80
typedef struct { uint8_t mat, n; } Flask;
typedef struct { int x, y, type, arg, t, bit; bool on, done; const Thing *th; } Item;   /* bit: where it is remembered */
typedef struct { int x, y, vx, vy, t, color; } Bit;

/* everything that is kept */
typedef struct {
    uint32_t magic;
    uint32_t seed, wells;           /* which Well this is, and how many have been relit */
    uint8_t room, lamp_room;
    int16_t lamp_x, lamp_y;
    Flask flask[NFLASK];
    uint8_t nflask, cur;
    uint32_t relics;
    uint32_t wonders[2], taken[20], visited, lit;
    uint32_t known_recipes, known_draughts;
    uint8_t flames, ended;
    uint32_t frames;
} Save;
extern Save S;

typedef struct {
    int x, y, vx, vy, hp, face, aimx, aimy, coyote, jbuf, walk, wall, wall_lock, lift;
    int draught, draught_t;         /* what is in you and for how much longer */
    bool ground, digging;
} Player;

extern Player P;
extern Item items[NITEM];
extern Bit bits[NBIT];
extern int state, camx, camy, shake, frames, travel, near_item, pick, tab, page, bell_step;
extern const char *message, *story;          /* a short banner above; a longer text below */
extern int message_t;
extern bool night;                           /* by the clock of the machine */
extern int repaint;                          /* the chamber changed wholesale */
enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_END };
enum { TAB_FLASKS, TAB_MAP, TAB_BOOK, TAB_WONDERS, TAB_COUNT };

static inline bool has(int relic) { return S.relics >> relic & 1; }
static inline bool drunk(int m) { return P.draught == m && P.draught_t > 0; }
static inline bool found_wonder(int w) { return S.wonders[w >> 5] >> (w & 31) & 1; }

void game_init(uint32_t seed, bool have_save);
void game_update(const Input *in);
void game_touch(int tx, int ty);             /* a press on the book, in its old 256x192 layout */
int game_intensity(void);
int game_light(void);                       /* radius of the lantern in pixels */
extern bool save_wanted;                    /* the platform layer writes S out and clears this */

void enter_room(int room, int x, int y);
int wonder_count(void);

/* lower screen layout, shared by drawing and touch */
#define TABS_H 20
#define FLASK_Y 30
#define FLASK_H 58
#define FLASK_W 56
#define FLASK_X 16

/* draw.c */
#define WORLD_W 512
#define WORLD_H 512
#define OV_ROWS 12
extern uint8_t top_fb[SW * SH];
extern uint16_t ov_dirty[OV_ROWS];
extern uint16_t *world_px;
extern int view_x, view_y, lamp_x, lamp_y;
void draw_init(uint16_t *world);
extern uint8_t bot_fb[256 * 192];
extern bool bot_dirty;
void game_render(void);
uint16_t color15(int i, int t);
uint16_t color15_sub(int i);
void show_ms(int ms);
#endif
