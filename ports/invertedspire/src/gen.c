/* Grows a Well from a number. The hand-laid chambers are pieces of it: shuffled, sometimes mirrored, among
 * freshly dug ones. Recipes, what people want, where the flames lie and how the bells go all change.
 * The same number always gives the same Well, so only the number is kept in the save. */
#include <stdio.h>
#include <string.h>
#include "game.h"

Room rooms[NROOM];
Recipe recipes[NRECIPE];
uint8_t bell_order[3];
int start_room;

static uint32_t g;                              /* the generator's own dice, apart from the game's */
static int pick_n(int n)
{
    g ^= g << 13; g ^= g >> 17; g ^= g << 5;
    return (int)(((g >> 16) * (uint32_t)n) >> 16);
}

static char words[6000];
static int used_words;
static const char *keep(const char *s)
{
    int n = strlen(s) + 1;
    if (used_words + n > (int)sizeof words) return "...";
    char *at = words + used_words;
    memcpy(at, s, n);
    used_words += n;
    return at;
}
#define SAY(...) (snprintf(line, sizeof line, __VA_ARGS__), keep(line))

static const uint8_t bases[9] = { M_SAND, M_SALT, M_ASH, M_WATER, M_OIL, M_BLOOD, M_VITRIOL, M_MOON, M_HONEY };

/* ------------------------------------------------------------------ alchemy */
static void brew(void)
{
    static const uint8_t made[NRECIPE] = { M_BRINE, M_INK, M_WINE, M_DREAM, M_THIMBLE, M_SLUDGE, M_QUICK, M_LAVA };
    for (int i = 0; i < NRECIPE; i++)
        for (;;) {
            int a = bases[pick_n(9)], b = bases[pick_n(9)];
            if (a == b || (is_powder(a) && is_powder(b))) continue;
            bool taken = false;
            for (int k = 0; k < i; k++)
                if ((recipes[k].a == a && recipes[k].b == b) || (recipes[k].a == b && recipes[k].b == a)) taken = true;
            if (taken) continue;
            recipes[i] = (Recipe){ a, b, made[i] };
            break;
        }
}
const char *hint(int i)
{
    static char line[96];
    const Recipe *r = &recipes[i % NRECIPE];
    static const char *const how[4] = { "Scratched here: %s and %s make %s.", "A stain and a note: %s, then %s. It was %s.",
        "Someone wrote: never again mix %s with %s. (%s.)", "A child's rhyme: %s weds %s, and their child is %s." };
    snprintf(line, sizeof line, how[i % 4], material_name[r->a], material_name[r->b], material_name[r->out]);
    return line;
}
/* something a resident might ask for: anything that can be had or brewed */
static int craving(const Room *r)                   /* never for what already lies beside the asker */
{
    static const uint8_t c[10] = { M_SALT, M_HONEY, M_OIL, M_MOON, M_BLOOD, M_SAND, M_INK, M_BRINE, M_SLUDGE, M_WINE };
    static const char ch[10] = { 'S', 'h', 'o', 'm', 'b', 's', 'i', 0, 't', 0 };
    for (;;) {
        int k = pick_n(10);
        bool here = false;
        for (int y = 0; ch[k] && y < 24; y++) here |= strchr(r->map[y], ch[k]) != 0;
        if (!here) return c[k];
    }
}

/* ------------------------------------------------------------------ the shape of the Well */
static uint8_t links[NROOM];
static void join(int a, int b, bool on)
{
    int bit = b == a + 1 ? EX_R : b == a - 1 ? EX_L : b > a ? EX_D : EX_U;
    int back = bit == EX_R ? EX_L : bit == EX_L ? EX_R : bit == EX_D ? EX_U : EX_D;
    if (on) { links[a] |= bit; links[b] |= back; }
    else { links[a] &= ~bit; links[b] &= ~back; }
}
static bool whole(void)
{
    uint32_t seen = 1, grew = 1;
    while (grew) {
        grew = 0;
        for (int i = 0; i < NROOM; i++) {
            if (!(seen >> i & 1)) continue;
            const int to[4] = { i - 1, i + 1, i - MAPW, i + MAPW };
            for (int k = 0; k < 4; k++)
                if (links[i] >> k & 1 && !(seen >> to[k] & 1)) { seen |= 1u << to[k]; grew = 1; }
        }
    }
    return seen == (1u << NROOM) - 1;
}
static void maze(void)
{
    memset(links, 0, sizeof links);
    for (int r = 0; r < MAPH; r++)
        for (int c = 0; c < MAPW - 1; c++) join(r * MAPW + c, r * MAPW + c + 1, true);
    for (int r = 0; r < MAPH - 1; r++) {                  /* one or two ways down from each level */
        int a = pick_n(MAPW);
        join(r * MAPW + a, (r + 1) * MAPW + a, true);
        if (pick_n(3)) {
            int b = (a + 2 + pick_n(MAPW - 3)) % MAPW;
            join(r * MAPW + b, (r + 1) * MAPW + b, true);
        }
    }
    for (int t = 0; t < 12; t++) {                        /* a few walls, where there is another way round */
        int r = pick_n(MAPH), c = pick_n(MAPW - 1), a = r * MAPW + c;
        if (!(links[a] & EX_R)) continue;
        join(a, a + 1, false);
        if (!whole()) join(a, a + 1, true);
    }
}

/* ------------------------------------------------------------------ laying the hand-made pieces */
enum { P_LOFT, P_LIP, P_MOTH, P_CHAPEL, P_CHOIR, P_SHAFT, P_LIBRARY, P_CRYPT, P_GIANT, P_CLOCK, P_MIRROR,
       P_STATUE, P_SPORE, P_OSSUARY, P_RELIQUARY, P_ASCENT, P_SALT, P_HEART, P_CEILING, P_STARS };
static int8_t where[NPIECE];

static bool fits(int piece, int cell)
{
    int need = links[cell] & (EX_U | EX_D);
    return !(need & ~pieces[piece].exits);
}
static bool place_piece(int piece, int row_lo, int row_hi)
{
    int open[NROOM], n = 0;
    for (int i = row_lo * MAPW; i < (row_hi + 1) * MAPW; i++)
        if (!rooms[i].name && fits(piece, i)) open[n++] = i;
    if (!n) return false;
    int cell = open[pick_n(n)];
    const Piece *p = &pieces[piece];
    Room *r = &rooms[cell];
    bool mirror = pick_n(2) && piece != P_LIP;
    r->name = p->name;
    r->dark = p->dark;
    r->sky = p->sky;
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 32; x++) r->map[y][x] = p->map[y][mirror ? 31 - x : x];
        r->map[y][32] = 0;
    }
    for (int x = 0; x < 32; x++)                /* only the maze opens floors: fill the drawn way down */
        if (r->map[23][x] == '.')
            for (int y = 23; y >= 20 && r->map[y][x] == '.'; y--) r->map[y][x] = '#';
    memcpy(r->thing, p->thing, sizeof r->thing);
    where[piece] = cell;
    return true;
}

/* ------------------------------------------------------------------ freshly dug chambers */
static void put(Room *r, int x, int y, const char *s)
{
    for (; *s; s++, x++)
        if (x >= 0 && x < 32 && y >= 0 && y < 24) r->map[y][x] = *s;
}
static void dig(Room *r)
{
    static const char *const adj[14] = { "Weeping", "Crooked", "Hollow", "Patient", "Salted", "Whispering", "Gilded",
        "Sunless", "Moth-eaten", "Kneeling", "Forgotten", "Breathing", "Borrowed", "Upturned" };
    static const char *const noun[14] = { "Belfry", "Gallery", "Vestry", "Larder", "Nave", "Undercroft", "Stair",
        "Refectory", "Cellar", "Orrery", "Cloister", "Clerestory", "Nursery", "Transept" };
    static char names[NROOM][32];
    int id = r - rooms;
    snprintf(names[id], sizeof names[id], "The %s %s", adj[pick_n(14)], noun[pick_n(14)]);
    r->name = names[id];
    r->dark = pick_n(4) == 0;
    r->sky = pick_n(7);
    memset(r->thing, 0, sizeof r->thing);
    char stone = pick_n(3) ? '#' : 'B', floor = "#Bdd"[pick_n(4)];
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 32; x++) r->map[y][x] = x < 2 || x >= 30 || y < 2 ? stone : y >= 20 ? floor : '.';
        r->map[y][32] = 0;
    }
    /* a ragged roof and shoulders */
    int drop = 1 + pick_n(3);
    for (int x = 2; x < 30; x++) {
        if (!pick_n(3)) drop += pick_n(3) - 1;
        drop = drop < 0 ? 0 : drop > 4 ? 4 : drop;
        for (int y = 2; y < 2 + drop; y++) r->map[y][x] = stone;
    }
    for (int side = 0; side < 2; side++) {
        int deep = pick_n(4);
        for (int y = 8; y < 15 - pick_n(3); y++)
            for (int k = 0; k < deep; k++) r->map[y][side ? 29 - k : 2 + k] = stone;
    }
    for (int tier = 8; tier <= 14; tier += 3) {                 /* ledges, each within a jump of the last */
        int x = 4 + pick_n(5);
        while (x < 26) {
            put(r, x, tier, pick_n(5) ? "===" : "====");
            x += 8 + pick_n(7);
        }
    }
    for (int y = 3; y < 7; y++)
        if (pick_n(3) == 0) put(r, 5 + pick_n(20), y, pick_n(2) ? "M" : "g");
    r->map[19][31] = r->map[18][31] = r->map[17][31] = '#';
    r->map[19][0] = r->map[18][0] = r->map[17][0] = '#';
}

/* a heap or pool sunk into the floor, clear of the way down and of the doorways */
static void pour_floor(Room *r, int m)
{
    static const char ch[M_COUNT] = { [M_SAND] = 's', [M_SALT] = 'S', [M_ASH] = 'a', [M_WATER] = '~', [M_OIL] = 'o',
        [M_BLOOD] = 'b', [M_VITRIOL] = 'v', [M_MOON] = 'm', [M_HONEY] = 'h' };
    for (int tries = 0; tries < 8; tries++) {
        int w = 3 + pick_n(4), x = pick_n(2) ? 3 + pick_n(8 - w + 1) : 21 + pick_n(8 - w + 1);
        bool free = true;
        for (int i = x - 1; i <= x + w; i++)            /* never under a wall or a thing */
            if (strchr("sSa~obvmh", r->map[20][i]) || r->map[19][i] != '.') free = false;
        if (!free) continue;
        for (int i = x; i < x + w; i++) r->map[20][i] = ch[m];
        if (w > 4) for (int i = x + 1; i < x + w - 1; i++) r->map[21][i] = ch[m];
        return;
    }
}

static int add_thing(Room *r, Thing t)          /* returns its digit, or 0 */
{
    for (int d = 0; d < 9; d++)
        if (!r->thing[d].type) { r->thing[d] = t; return '1' + d; }
    return 0;
}
/* a small sealed box on the floor with something in it */
static bool vault(Room *r, Thing prize)
{
    for (int side = pick_n(2), k = 0; k < 2; k++, side ^= 1) {
        int x = side ? 23 : 5;
        bool clear = true;                                      /* never built over anything */
        for (int i = x; i < x + 4; i++) clear &= r->map[18][i] == '.' && r->map[19][i] == '.';
        if (!clear) continue;
        bool wet = false;
        for (int i = x - 1; i <= x + 4; i++) wet |= strchr("sSa~obvmh", r->map[20][i]) != 0;
        if (wet) continue;
        static const char gates[4] = { 'X', 'G', 'n', 'X' };
        char gate = gates[pick_n(4)];
        int d = add_thing(r, prize);
        if (!d) return false;
        put(r, x, 18, "BBBB");
        put(r, x, 19, "B..B");
        r->map[19][side ? x : x + 3] = gate;                    /* the gate faces the middle of the room */
        r->map[19][side ? x + 2 : x + 1] = d;
        return true;
    }
    return false;
}
static bool stand_thing(Room *r, Thing t)
{
    for (int tries = 0; tries < 30; tries++) {
        int x = 4 + pick_n(24);
        if (x >= 11 && x <= 20) continue;
        if (r->map[19][x] != '.' || r->map[19][x - 1] != '.' || r->map[19][x + 1] != '.' || r->map[18][x] != '.') continue;
        if (strchr("sSa~obvmh", r->map[20][x])) continue;
        int d = add_thing(r, t);
        if (!d) return false;
        r->map[19][x] = d;
        return true;
    }
    return false;
}

static const char *const murmurs[20] = {
    "HERE LIES A CANDLE WHO ASKED TOO MANY QUESTIONS.", "Do not wake the stones. They are only resting their eyes.",
    "Tally marks, thousands of them, and then a drawing of a fish.", "The Spire is longer on the way back.",
    "I left my name here so I could find it later.", "Third door on the left. There are no doors.",
    "If you hear humming, hum back. It is polite.", "The moths were here before the wicks.",
    "Somebody's laundry list: one hat, one shroud, one hat.", "BELOW: everything. ABOVE: the bill.",
    "A map of this room, drawn inside this room, with you on it.", "Praise the Snuffer, who lets us sleep.",
    "Wax footprints lead into the wall and stop.", "We counted eight flames. We were asked to stop.",
    "This stone is warm on one side only.", "Turn back. Then turn back again, and you will be facing the right way.",
    "Do not feed the wall.", "Here the bell-ringer lost an argument with a frog.",
    "The dark is not empty. It is merely shy.", "You again." };

static void furnish(void)
{
    static char line[200];
    int wild[NROOM], n = 0;
    for (int i = 0; i < NROOM; i++)
        if (where[P_LIP] != i) {
            bool piece = false;
            for (int p = 0; p < NPIECE; p++) piece |= where[p] == i;
            if (!piece) wild[n++] = i;
        }
    for (int i = n - 1; i > 0; i--) { int k = pick_n(i + 1), t = wild[i]; wild[i] = wild[k]; wild[k] = t; }
    if (!n) return;

    /* the seven flames: some stay with their keepers, the rest are hidden afresh */
    static const struct { uint8_t piece, thing, gift; } nest[7] = {
        { P_LOFT, 4, 0 }, { P_CHOIR, 0, 1 }, { P_GIANT, 0, 1 }, { P_MIRROR, 1, 1 }, { P_OSSUARY, 4, 0 },
        { P_RELIQUARY, 1, 0 }, { P_SALT, 1, 0 } };
    int loose = 0;
    for (int k = 0; k < 7; k++) {
        if (where[nest[k].piece] < 0) { loose++; continue; }
        if (pick_n(5) >= 2) continue;
        Thing *t = &rooms[(int)where[nest[k].piece]].thing[nest[k].thing];
        if (nest[k].gift) t->gift = T_PAGE;
        else *t = (Thing){ T_PAGE, 0, 0, 0, 0, 0, keep(hint(pick_n(NRECIPE))), 0 };
        loose++;
    }
    int w = 0;
    for (int tries = 0; loose && tries < 200; tries++, w = (w + 1) % n) {
        Thing flame = { T_FLAME, 0, 0, 0, 0, 0, 0, 0 };
        if (vault(&rooms[wild[w]], flame)) loose--;
    }
    for (; loose && w < NROOM * 4; w++) {                    /* never lose one */
        Thing flame = { T_FLAME, 0, 0, 0, 0, 0, 0, 0 };
        if (stand_thing(&rooms[wild[w % n]], flame)) loose--;
    }

    /* every raw stuff lies somewhere, twice over */
    for (int i = 0; i < 18; i++) pour_floor(&rooms[wild[i % n]], bases[i % 9]);
    for (int i = 0; i < n; i++)
        if (pick_n(2)) pour_floor(&rooms[wild[i]], bases[pick_n(9)]);

    /* every recipe is written down somewhere */
    int at = pick_n(n);
    for (int i = 0; i < NRECIPE; i++)
        for (int tries = 0; tries < n; tries++, at++) {
            Thing sign = { T_SIGN, 0, 0, 0, 0, 0, keep(hint(i)), 0 };
            if (stand_thing(&rooms[wild[at % n]], sign)) { at++; break; }
        }

    /* lanterns, murmurs, and things that want things */
    for (int i = 0; i < n; i++) {
        Room *r = &rooms[wild[i]];
        if (i % 3 == 0) stand_thing(r, (Thing){ T_LANTERN, 0, 0, 0, 0, 0, 0, 0 });
        if (pick_n(2)) stand_thing(r, (Thing){ T_SIGN, 0, 0, 0, 0, 0, murmurs[pick_n(20)], 0 });
        int roll = pick_n(10);
        if (roll < 3) {
            int m = craving(r), flask = pick_n(2);
            static const char *const shrine[4] = { "A stone mouth, open. It is shaped to take %s.",
                "A little altar. Someone has painted on it: %s, PLEASE.", "A dry basin that smells faintly of %s.",
                "A statue with its tongue out, waiting for %s." };
            Thing t = { T_BASIN, 0, m, 0, flask ? T_FLASK : T_PAGE, 0, SAY(shrine[pick_n(4)], material_name[m]),
                        "It is satisfied. For now." };
            stand_thing(r, t);
        } else if (roll < 6) {
            vault(r, (Thing){ pick_n(3) ? T_PAGE : T_FLASK, 0, 0, 0, 0, 0, keep(hint(pick_n(NRECIPE))), 0 });
        }
    }
}

/* what the residents ask for this time round */
static void whims(void)
{
    static char line[200];
    int m;
    m = craving(&rooms[(int)where[P_MOTH]]);
    Thing *t = &rooms[(int)where[P_MOTH]].thing[0];
    t->need = m;
    t->text = SAY("Little candle! I trade. A flask of %s, and I will give you a flask of nothing.", material_name[m]);
    m = craving(&rooms[(int)where[P_CHOIR]]);
    t = &rooms[(int)where[P_CHOIR]].thing[0];
    t->need = m;
    t->text = SAY("The frogs sing flat. They are dry. Today only %s will do.", material_name[m]);
    m = craving(&rooms[(int)where[P_LIBRARY]]);
    t = &rooms[(int)where[P_LIBRARY]].thing[0];
    t->need = m;
    t->text = SAY("Glub. I am cataloguing the dark and my inkwell wants %s. Do not ask.", material_name[m]);
    m = craving(&rooms[(int)where[P_STATUE]]);
    t = &rooms[(int)where[P_STATUE]].thing[0];
    t->need = m;
    t->text = SAY("A kneeling saint cups her empty hands. '%s,' the plinth says.", material_name[m]);
    m = craving(&rooms[(int)where[P_SPORE]]);
    t = &rooms[(int)where[P_SPORE]].thing[0];
    t->need = m;
    t->text = SAY("The mother cap sighs. Her children are hungry for %s.", material_name[m]);

    rooms[(int)where[P_MOTH]].thing[4].text = keep(hint(0));
    rooms[(int)where[P_LIBRARY]].thing[1].text = keep(hint(3));
    if (where[P_CHAPEL] >= 0) rooms[(int)where[P_CHAPEL]].thing[1].text = keep(hint(1));

    static const uint8_t order[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
    memcpy(bell_order, order[pick_n(6)], 3);
    static const char *const bell[3] = { "SMALL", "MIDDLE", "GREAT" };
    rooms[(int)where[P_LOFT]].thing[3].text =
        SAY("Carved in the beam: %s WAKES, %s ANSWERS, %s LAST.", bell[bell_order[0]], bell[bell_order[1]], bell[bell_order[2]]);
    rooms[(int)where[P_CHOIR]].thing[1].text =
        SAY("Ribb. The bass says the bells like to be struck %s first.", bell[bell_order[0]]);
}

void gen_world(uint32_t number)
{
    g = number * 2654435761u + 12345;
    if (!g) g = 1;
    for (int i = 0; i < 8; i++) pick_n(2);
    used_words = 0;
    brew();
    for (;;) {
        maze();
        memset(rooms, 0, sizeof rooms);
        memset(where, -1, sizeof where);
        bool ok = place_piece(P_LIP, 0, 0) && place_piece(P_HEART, MAPH - 1, MAPH - 1);
        static const struct { uint8_t piece, lo, hi, always; } lay[] = {
            { P_LOFT, 0, 1, 1 }, { P_MOTH, 0, 2, 1 }, { P_CHOIR, 1, 3, 1 }, { P_LIBRARY, 1, 3, 1 },
            { P_GIANT, 2, 4, 1 }, { P_MIRROR, 2, 4, 1 }, { P_STATUE, 2, 4, 1 }, { P_SPORE, 2, 5, 1 },
            { P_OSSUARY, 3, 5, 1 }, { P_RELIQUARY, 3, 5, 1 }, { P_CHAPEL, 0, 2, 0 }, { P_SHAFT, 0, 3, 0 },
            { P_CRYPT, 1, 4, 0 }, { P_CLOCK, 1, 4, 0 }, { P_ASCENT, 3, 5, 0 }, { P_SALT, 3, 5, 0 },
            { P_CEILING, 3, 5, 0 }, { P_STARS, 2, 5, 0 } };
        for (int k = 0; k < (int)(sizeof lay / sizeof *lay) && ok; k++) {
            if (!lay[k].always && pick_n(5) < 2) continue;
            bool put_down = place_piece(lay[k].piece, lay[k].lo, lay[k].hi);
            if (lay[k].always && !put_down) ok = false;
        }
        if (ok) break;
    }
    for (int i = 0; i < NROOM; i++) {
        if (!rooms[i].name) dig(&rooms[i]);
        rooms[i].exits = links[i];
    }
    start_room = where[P_LIP];
    static const uint8_t stone[MAPH] = { 0, 1, 2, 3, 5, 4 };       /* each layer of the Well its own colour */
    for (int i = 0; i < NROOM; i++) rooms[i].sky = stone[i / MAPW];
    whims();
    furnish();
}
