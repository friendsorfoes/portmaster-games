/* The rules: moving about, flasks and what drinking them does, the people and oddities of the Well, and
 * moving between its chambers. 60 updates a second. Positions are 8.8 fixed point cells. */
#include <string.h>
#include "game.h"

#define FX(v) ((v) * 256)
#define RUN_SPEED   360
#define JUMP_SPEED  820
#define GRAVITY     48
#define FALL_MAX    900
#define LIFT_FRAMES 45
#define DRAUGHT_TIME (60 * 30)
#define MAGIC 0x43574C32u       /* "CWL2" */

Save S;
Player P;
Item items[NITEM];
Bit bits[NBIT];
int state, camx, camy, shake, frames, travel, near_item = -1, pick = -1, tab, page, bell_step, repaint, message_t;
const char *message, *story;
bool night, save_wanted;

static int next_bit, story_x, story_y, gutter_t, end_t, bell_rung;
static const uint8_t relic_wonder[R_COUNT] = { 3, 21, 23, 29, 42, 31 };

static void say(const char *s) { if (s) { message = s; message_t = 210; } }

/* every so often, when nothing else is being said, the Spire says something */
static void murmur(void)
{
    static const char *const lines[] = {
        "Something below says your name", "The stair was shorter yesterday", "You have been here. Not yet.",
        "Do not count the bells", "Your shadow arrived first", "Someone is sleeping upward",
        "The stone is warm, like a cheek", "You left a lamp on somewhere", "It is still the same evening",
        "Who is carrying the flask?", "Listen: you are not breathing", "The floor remembers rain",
    };
    static int wait = 1500;
    if (message_t || story) return;
    if (--wait > 0) return;
    say(lines[rndn(12)]);
    wait = 2400 + rndn(2400);
}
static void tell(const char *s)
{
    story = s;
    story_x = P.x >> 8;
    story_y = P.y >> 8;
    sfx(SFX_UI);
}
static int iabs(int v) { return v < 0 ? -v : v; }
static int isqrt(int v)
{
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}
static void debris(int x, int y, int color, int n, int force)
{
    for (int i = 0; i < n; i++)
        bits[next_bit++ % NBIT] = (Bit){ FX(x), FX(y), rndn(force * 2 + 1) - force, rndn(force * 2 + 1) - force - 200,
                                         12 + rndn(14), color };
}

/* ------------------------------------------------------------------ wonders and memory */
static void wonder(int w)
{
    if (w <= 0 || w >= NWONDER || found_wonder(w)) return;
    S.wonders[w >> 5] |= 1u << (w & 31);
    static char line[64];
    strcpy(line, "~ ");
    strncat(line, wonder_name[w], sizeof line - 8);
    strcat(line, " ~");
    say(line);
    sfx(SFX_ZAP);
    save_wanted = true;
}
int wonder_count(void)
{
    int n = 0;
    for (int i = 1; i < NWONDER; i++) n += found_wonder(i);
    return n;
}
static bool remembered(int bit) { return S.taken[bit >> 5] >> (bit & 31) & 1; }
static void remember(int bit) { S.taken[bit >> 5] |= 1u << (bit & 31); save_wanted = true; }

/* ------------------------------------------------------------------ chambers */
static Item *add_item(int type, int x, int y, int arg, const Thing *th, int bit)
{
    for (int i = 0; i < NITEM; i++)
        if (!items[i].on) {
            items[i] = (Item){ .x = x, .y = y, .type = type, .arg = arg, .bit = bit, .on = true, .th = th };
            return &items[i];
        }
    return 0;
}

static void fill(int x, int y, int w, int h, int m)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (inside(i, j)) mat[j][i] = m;
}

static bool pickup_type(int type) { return type == T_RELIC || type == T_FLASK || type == T_PAGE || type == T_FLAME; }

/* Lays out a chamber from its drawing and opens the ways to its neighbours. */
static void build(int room)
{
    const Room *r = &rooms[room];
    sim_clear();
    memset(items, 0, sizeof items);
    memset(bits, 0, sizeof bits);
    int lock_open = 0;
    for (int d = 0; d < 9; d++)
        if (r->thing[d].type == T_LEVER && remembered(room * 20 + d)) lock_open = 1;
    for (int ty = 0; ty < 24; ty++)
        for (int tx = 0; tx < 32; tx++) {
            char c = r->map[ty][tx];
            int x = tx * 8, y = ty * 8, m = M_EMPTY;
            switch (c) {
            case '#': m = M_ROCK; break;
            case 'B': m = M_BRICK; break;
            case 'd': m = M_DIRT; break;
            case 'w': m = M_WOOD; break;
            case 'M': m = M_MOSS; break;
            case 'X': m = remembered(room * 20 + 19) ? M_EMPTY : M_VEIL; break;
            case 'G': m = M_GHOST; break;
            case 'K': m = lock_open ? M_EMPTY : M_BRICK; break;
            case 's': m = M_SAND; break;
            case 'S': m = M_SALT; break;
            case 'a': m = M_ASH; break;
            case '~': m = M_WATER; break;
            case 'o': m = M_OIL; break;
            case 'b': m = M_BLOOD; break;
            case 't': m = M_SLUDGE; break;
            case 'v': m = M_VITRIOL; break;
            case 'L': m = M_LAVA; break;
            case 'm': m = M_MOON; break;
            case 'q': m = M_QUICK; break;
            case 'h': m = M_HONEY; break;
            case 'i': m = M_INK; break;
            case '=': fill(x, y, 8, 3, M_WOOD); break;
            case 'n': fill(x, y, 8, 4, M_ROCK); break;              /* a mouse's way */
            case 'g': fill(x + 3, y + 3, 2, 2, M_GOLD); break;
            default: break;
            }
            if (m != M_EMPTY) fill(x, y, 8, 8, m);
        }
    /* the ways out: sideways at floor height, up and down through the middle */
    if (r->exits & EX_L) fill(0, 136, 24, 24, M_EMPTY);
    if (r->exits & EX_R) fill(WW - 24, 136, 24, 24, M_EMPTY);
    for (int side = 0; side < 2; side++) {
        if (!(r->exits & (side ? EX_R : EX_L))) continue;
        for (int x = 24; x < 72; x++) {
            int cx = side ? WW - 1 - x : x, solid = 0;
            for (int y = 136; y < 160; y++) solid += mat[y][cx] == M_ROCK;
            if (!solid) break;
            for (int y = 136; y < 160; y++)
                if (mat[y][cx] == M_ROCK) mat[y][cx] = M_EMPTY;
        }
    }
    if (r->exits & EX_D) fill(104, 160, 48, WH - 160, M_EMPTY);
    if (r->exits & EX_U) {
        fill(100, 0, 56, 150, M_EMPTY);
        for (int y = 144, side = 0; y > 8; y -= 24, side ^= 1) {     /* a stair of planks */
            int x = side ? 130 : 102;
            fill(x, y - 6, 24, 6, M_EMPTY);
            fill(x, y, 24, 3, M_WOOD);
        }
    }
    /* the rock is not as tidy as the drawing: teeth under ceilings, the same every visit */
    rnd_seed((room + S.seed * 31u) * 2654435761u + 99);
    for (int y = 8; y < 118; y++)
        for (int x = 2; x < WW - 2; x++)
            if (mat[y][x] == M_ROCK && mat[y + 1][x] == M_EMPTY && mat[y - 1][x] == M_ROCK && rndn(7) == 0 &&
                !(x >= 96 && x < 160)) {
                int len = 2 + rndn(4);
                for (int k = 1; k <= len && mat[y + k][x] == M_EMPTY; k++) {
                    mat[y + k][x] = M_ROCK;
                    if (k <= len / 2 && mat[y + k][x + 1] == M_EMPTY) mat[y + k][x + 1] = M_ROCK;
                }
            }

    for (int ty = 0; ty < 24; ty++)
        for (int tx = 0; tx < 32; tx++) {
            int d = r->map[ty][tx] - '1';
            if (d < 0 || d > 8) continue;
            const Thing *t = &r->thing[d];
            if (!t->type) continue;
            int x = tx * 8 + 4, y = ty * 8 + 7, bit = room * 20 + d;
            if (pickup_type(t->type) && remembered(bit)) continue;
            Item *it = add_item(t->type, x, y, t->arg, t, bit);
            if (!it) continue;
            it->done = remembered(bit);
            if (it->done && t->gift && !remembered(bit + 10))         /* a gift left lying */
                add_item(t->gift, x + 12, y, t->gift_arg, t, bit + 10);
        }
    rnd_seed(frames * 7919u + room + 1);
    repaint = 1;
}

static void move_camera(bool at_once)
{
    int tx = (P.x >> 8) - VW / 2 + P.face * 10, ty = (P.y >> 8) - VH / 2 - 5 + P.aimy / 8;
    if (at_once) { camx = tx; camy = ty; }
    else { camx += (tx - camx) / 6; camy += (ty - camy) / 4; }
    camx = camx < 0 ? 0 : camx > WW - VW ? WW - VW : camx;
    camy = camy < 0 ? 0 : camy > WH - VH ? WH - VH : camy;
}

void enter_room(int room, int x, int y)
{
    S.room = room;
    S.visited |= 1u << room;
    build(room);
    P.x = FX(x);
    P.y = FX(y);
    story = 0;
    near_item = -1;
    bell_step = 0;
    travel = 100;
    move_camera(true);
    say(rooms[room].name);
    save_wanted = true;
}

/* ------------------------------------------------------------------ the body */
static int body_w(void) { return drunk(M_THIMBLE) ? 0 : 1; }
static int body_h(void) { return drunk(M_THIMBLE) ? 3 : 7; }

static bool solid_to_me(int x, int y)
{
    if (!inside(x, y)) return true;
    int m = mat[y][x];
    if (m == M_GHOST && drunk(M_DREAM)) return false;
    return is_solid(m);
}
static bool blocked(int x, int y, int hw, int h)
{
    for (int j = 0; j < h; j++)
        for (int i = -hw; i <= hw; i++)
            if (solid_to_me(x + i, y - j)) return true;
    return false;
}

/* slides round small snags: up over ledges, sideways past corners */
static int move(int vx, int vy, int step_up)
{
    int hw = body_w(), h = body_h(), hit = 0, nx = P.x + vx;
    while ((P.x >> 8) != (nx >> 8)) {
        int step = nx > P.x ? 1 : -1, x = (P.x >> 8) + step, y = P.y >> 8;
        int k = 0;
        while (k <= step_up && blocked(x, y - k, hw, h)) k++;
        if (k > step_up) { hit |= 1; nx = P.x; break; }
        P.x += step * 256;
        P.y -= k * 256;
    }
    P.x = nx;
    int ny = P.y + vy;
    while ((P.y >> 8) != (ny >> 8)) {
        int step = ny > P.y ? 1 : -1, x = P.x >> 8, y = (P.y >> 8) + step;
        if (blocked(x, y, hw, h)) {
            int nudge = 0;
            for (int d = 1; d <= 3 && !nudge; d++) {
                if (!blocked(x - d, y, hw, h)) nudge = -d;
                else if (!blocked(x + d, y, hw, h)) nudge = d;
            }
            if (!nudge) { hit |= 2; ny = P.y; break; }
            P.x += nudge * 256;
        }
        P.y += step * 256;
    }
    P.y = ny;
    return hit;
}

/* ------------------------------------------------------------------ flasks */
static Flask *held(void) { return &S.flask[S.cur]; }

static void scoop(void)
{
    Flask *f = held();
    int reach = has(R_LENS) ? 14 : 9, gulp = has(R_LENS) ? 4 : 2;
    int cx = (P.x >> 8) + P.aimx * 6 / 100, cy = (P.y >> 8) - body_h() / 2 + P.aimy * 8 / 100;
    int got = 0;
    /* from the nearest outward, one substance at a time */
    for (int r = 0; r <= reach && got < gulp && f->n < FLASK_FULL; r++)
        for (int j = -r; j <= r && got < gulp; j++)
            for (int i = -r; i <= r && got < gulp; i++) {
                if (iabs(i) != r && iabs(j) != r) continue;
                int x = cx + i, y = cy + j;
                if (!inside(x, y)) continue;
                int m = mat[y][x];
                if (!holdable(m) || (f->n && m != f->mat) || f->n >= FLASK_FULL) continue;
                f->mat = m;
                f->n++;
                got++;
                sim_set(x, y, M_EMPTY);
            }
    if (got && frames % 8 == 0) sfx(SFX_SPLASH);
}

static void pour(void)
{
    Flask *f = held();
    if (!f->n) return;
    int len = isqrt(P.aimx * P.aimx + P.aimy * P.aimy);
    if (!len) return;
    for (int k = 0; k < 2 && f->n; k++) {
        int d = 4 + k * 2 + rndn(3);
        int x = (P.x >> 8) + P.aimx * d / len, y = (P.y >> 8) - body_h() + 2 + P.aimy * d / len + rndn(3) - 1;
        if (!inside(x, y) || mat[y][x] != M_EMPTY) continue;
        sim_set(x, y, f->mat);
        f->n--;
    }
    if (frames % 10 == 0) sfx(SFX_WATER);
}

static void drink(void)
{
    Flask *f = held();
    if (!f->n) { say("The flask is empty"); return; }
    if (P.draught == M_THIMBLE && P.draught_t && blocked(P.x >> 8, P.y >> 8, 1, 7)) { say("No room to change in here"); return; }
    int m = f->mat;
    f->n = f->n > 12 ? f->n - 12 : 0;
    P.draught = m;
    P.draught_t = DRAUGHT_TIME;
    S.known_draughts |= 1u << m;
    say(draught_lore[m]);
    sfx(SFX_ACID);
    debris(P.x >> 8, (P.y >> 8) - 8, 16, 10, 300);
    if (m == M_WATER) gutter_t = 0;
    if (m == M_VITRIOL && !has(R_MASK)) P.hp -= 30;
    if (m == M_SLUDGE && !has(R_MASK)) P.hp -= 15;
    save_wanted = true;
}

/* tap one flask, then another: the second is poured into the first */
static void mix(int into, int from)
{
    Flask *a = &S.flask[into], *b = &S.flask[from];
    if (!a->n || !b->n) {                           /* just move it over */
        if (b->n) { *a = *b; b->n = 0; S.cur = into; }
        return;
    }
    if (a->mat == b->mat) {
        int room = FLASK_FULL - a->n, n = b->n < room ? b->n : room;
        a->n += n;
        b->n -= n;
        return;
    }
    for (int i = 0; i < NRECIPE; i++) {
        const Recipe *r = &recipes[i];
        if (!((r->a == a->mat && r->b == b->mat) || (r->b == a->mat && r->a == b->mat))) continue;
        int n = a->n + b->n;
        a->mat = r->out;
        a->n = n > FLASK_FULL ? FLASK_FULL : n;
        b->n = 0;
        S.cur = into;
        S.known_recipes |= 1u << i;
        static char line[48];
        strcpy(line, "It becomes ");
        strcat(line, material_name[r->out]);
        say(line);
        sfx(SFX_ZAP);
        save_wanted = true;
        return;
    }
    say("They will not marry");
}

/* ------------------------------------------------------------------ things */
static void reward(Item *it)
{
    const Thing *t = it->th;
    it->done = true;
    remember(it->bit);
    wonder(t->wonder);
    if (t->after) tell(t->after);
    if (t->gift) add_item(t->gift, it->x + 12, it->y - 1, t->gift_arg, t, it->bit + 10);
    debris(it->x, it->y - 8, 8, 20, 500);
    sfx(SFX_KILL);
}

static void take(Item *it)
{
    const Thing *t = it->th;
    bool gift = t->type != it->type;
    it->on = false;
    remember(it->bit);
    debris(it->x, it->y - 6, 8, 14, 400);
    sfx(SFX_KILL);
    switch (it->type) {
    case T_RELIC:
        S.relics |= 1u << it->arg;
        tell(relic_lore[it->arg]);
        wonder(relic_wonder[it->arg]);
        say(relic_name[it->arg]);
        if (it->arg == R_EYE) repaint = 1;
        break;
    case T_FLASK:
        if (S.nflask < NFLASK) { S.nflask++; say("An empty flask"); }
        else say("You cannot carry another flask");
        if (!gift) wonder(t->wonder);
        break;
    case T_PAGE: {
        const char *text = gift || !t->text ? hint(it->bit) : t->text;
        tell(text);
        if (!gift) wonder(t->wonder);
        page++;
        if (page >= 7) wonder(57);
        break;
    }
    case T_FLAME:
        S.flames++;
        if (!gift) wonder(t->wonder);
        if (S.flames <= NFLAME) wonder(46 + S.flames);
        tell("An elder flame. It is warm, and it remembers being part of something larger.");
        break;
    default:
        break;
    }
}

static const char *sexton_line(void)
{
    if (S.ended) return "Look at that. Morning, or near it. I had forgotten the colour.";
    if (S.flames >= NFLAME) return "Seven. Carry them down, past the salt and the bone, to the Finial, at the very point.";
    if (S.flames >= 4) return "More than half. The old things below are stirring. Some of them are glad.";
    if (S.flames >= 1) return "You have one. I can smell it. The others are not all lying about: some must be asked for.";
    return 0;
}

static void use(Item *it)
{
    const Thing *t = it->th;
    switch (it->type) {
    case T_SIGN:
        tell(t->text);
        break;
    case T_LANTERN:
        tell("The lantern will keep your place. Open the map with Select while you stand here to walk the light to another.");
        break;
    case T_BELL: {
        const uint8_t *order = bell_order;
        sfx(it->arg == 0 ? SFX_UI : it->arg == 1 ? SFX_ZAP : SFX_DIE);
        it->t = 30;
        debris(it->x, it->y - 14, 8, 8, 300);
        wonder(t->wonder);
        if (order[bell_step] == it->arg) bell_step++;
        else bell_step = order[0] == it->arg;
        if (bell_step == 3) {
            bell_step = 0;
            if (!remembered(it->bit + 10)) add_item(T_FLASK, it->x + 20, it->y, 0, t, it->bit + 10);
            wonder(14);
        } else tell(t->text);
        bell_rung++;
        break;
    }
    case T_LEVER:
        if (it->done) tell(t->after);
        else if (has(t->need)) {
            reward(it);
            const Room *r = &rooms[S.room];
            for (int ty = 0; ty < 24; ty++)
                for (int tx = 0; tx < 32; tx++)
                    if (r->map[ty][tx] == 'K') fill(tx * 8, ty * 8, 8, 8, M_EMPTY);
            repaint = 1;
            shake = 12;
        } else tell(t->text);
        break;
    case T_BASIN:
        if (t->arg == 1) {                                   /* the Heart itself */
            if (S.flames >= NFLAME) {
                state = ST_END;
                end_t = 0;
                S.ended = remembered(S.room * 20) ? 2 : 1;          /* did the sleeper get its rest first */
                wonder(54);
            } else tell("Seven empty sockets. You do not yet carry seven flames.");
        } else tell(it->done ? t->after : t->text);
        break;
    case T_NPC: {
        if (it->arg == N_SEXTON) {
            const char *line = sexton_line();
            tell(line ? line : found_wonder(2) ? t->after : t->text);
            wonder(2);
            break;
        }
        if (it->done) { tell(t->after); break; }
        if (it->arg == N_GHOST) {
            if (drunk(M_BLOOD)) reward(it);
            else tell(t->text);
            break;
        }
        Flask *f = held();
        if (t->need && f->n >= 6 && f->mat == t->need) {
            f->n = f->n > 20 ? f->n - 20 : 0;
            reward(it);
        } else {
            tell(t->text);
            if (!t->need) wonder(t->wonder);
        }
        break;
    }
    default:
        break;
    }
}

/* offerings poured near a waiting thing count as much as ones held out */
static bool sees(const Item *it, int m)
{
    int n = 0;
    for (int j = -10; j <= 2; j++)
        for (int i = -7; i <= 7; i++)
            if (inside(it->x + i, it->y + j) && mat[it->y + j][it->x + i] == m) n++;
    return n >= 6;
}

/* press against the stone and see what it says */
static void examine(void)
{
    int x = P.x >> 8, y = (P.y >> 8) - body_h() / 2;
    int len = isqrt(P.aimx * P.aimx + P.aimy * P.aimy);
    for (int d = 1; len && d <= 7; d++) {
        int cx = x + P.aimx * d / len, cy = y + P.aimy * d / len;
        if (!inside(cx, cy) || !is_solid(mat[cy][cx])) continue;
        int m = mat[cy][cx];
        if (m == M_VEIL) {                                        /* it grinds aside */
            for (int j = 0; j < WH; j++)
                for (int i = 0; i < WW; i++)
                    if (mat[j][i] == M_VEIL) sim_set(i, j, M_EMPTY);
            remember(S.room * 20 + 19);
            debris(cx, cy, 4, 24, 400);
            shake = 20;
            sfx(SFX_BOOM);
            say("The wall was never there");
        } else if (m == M_ROCK || m == M_BRICK) {
            static const char *const line[6] = { "Cold stone.", "It does not answer.", "Scratches. Someone counted days.",
                "You hear water, far off.", "A warm patch, the shape of a hand.", "Nothing. Still, you wait a while." };
            tell(line[(cx / 11 + cy / 7 + S.room) % 6]);
            sfx(SFX_HIT);
        }
        return;
    }
}

static void update_items(const Input *in)
{
    near_item = -1;
    int px = P.x >> 8, py = P.y >> 8, best = 1000;
    for (int i = 0; i < NITEM; i++) {
        Item *it = &items[i];
        if (!it->on) continue;
        const Thing *t = it->th;
        if (it->t > 0) it->t--;
        int dx = iabs(it->x - px), dy = iabs(it->y - py);
        if (pickup_type(it->type)) {
            if (dx <= 6 && dy <= 9 && travel < 70) take(it);
            continue;
        }
        if (it->type == T_SECRET) {
            if (it->done) continue;
            bool near = dx <= 9 && dy <= 12, met = false;
            if (t->need == C_STAND) met = dx <= 4 && dy <= 6;
            else if (t->need == C_DARK) met = dx <= 30 && dy <= 24 && drunk(M_INK);
            else if (t->need == C_NIGHT) met = near && night;
            if (met) reward(it);
            continue;
        }
        if (it->type == T_LANTERN && dx <= 7 && dy <= 10 && (S.lamp_room != S.room || !(S.lit >> S.room & 1) || P.hp < 60)) {
            S.lamp_room = S.room;
            S.lamp_x = it->x;
            S.lamp_y = it->y;
            S.lit |= 1u << S.room;
            P.hp = 100;
            say("The lantern takes your flame");
            wonder(1);
            sfx(SFX_UI);
            save_wanted = true;
        }
        if ((it->type == T_BASIN || it->type == T_NPC) && !it->done && t->need && it->arg != N_GHOST &&
            !(it->type == T_BASIN && t->arg == 1) && (frames & 31) == 0 && sees(it, t->need))
            reward(it);
        int reach = it->type == T_NPC && (it->arg == N_GIANT || it->arg == N_SNUFFER) ? 16 : 9;
        if (dx <= reach && dy <= 14 && dx + dy < best) {
            near_item = i;
            best = dx + dy;
        }
    }
    if (in->down & B_USE) {
        if (near_item >= 0) use(&items[near_item]);
        else examine();
    }
}

/* ------------------------------------------------------------------ player */
static void gutter(void)
{
    say("Your flame gutters...");
    sfx(SFX_DIE);
    P.hp = 100;
    P.draught_t = 0;
    P.draught = 0;
    P.vx = P.vy = 0;
    enter_room(S.lamp_room, S.lamp_x, S.lamp_y);
    message = "You wake by the last lantern";
    message_t = 210;
}

static void harms(void)
{
    int x = P.x >> 8, y = P.y >> 8;
    int burn = 0;
    for (int j = 0; j < body_h() + 1; j += 2)
        for (int i = -1; i <= 1; i++) {
            if (!inside(x + i, y - j)) continue;
            int m = mat[y - j][x + i];
            if (m == M_LAVA && !drunk(M_LAVA)) burn |= 4;
            else if (m == M_FIRE && !drunk(M_LAVA) && !drunk(M_WATER)) burn |= 2;
            else if (m == M_VITRIOL && !has(R_MASK)) burn |= 1;
            else if (m == M_SLUDGE && !has(R_MASK)) burn |= 8;
        }
    if (burn & 4) P.hp -= frames & 1 ? 1 : 2;
    else if (burn & 2) P.hp -= frames % 4 == 0;
    else if (burn & 1) P.hp -= frames % 8 == 0;
    else if (burn & 8) P.hp -= frames % 20 == 0;
    else if (P.hp < 100 && frames % 20 == 0) P.hp++;
    if (burn && frames % 6 == 0) debris(x, y - 5, 7, 2, 160);
    if (burn && frames % 20 == 0) sfx(SFX_HURT);
    if (P.hp <= 0) gutter();
}

static void update_player(const Input *in)
{
    int dir = (in->held & B_RIGHT ? 1 : 0) - (in->held & B_LEFT ? 1 : 0);
    int up = (in->held & B_DOWN ? 1 : 0) - (in->held & B_UP ? 1 : 0);
    int flip = drunk(M_WINE) ? -1 : 1;
    if (P.wall_lock) P.wall_lock--;
    if (dir && !P.wall_lock) P.face = dir;
    if ((in->down & B_SWAP) && S.nflask > 1) {
        S.cur = (S.cur + 1) % S.nflask;
        sfx(SFX_UI);
    }
    if (in->down & B_DRINK) drink();

    P.aimx = up && !dir ? 0 : P.face * 100;
    P.aimy = up * 100;

    int x = P.x >> 8, y = P.y >> 8, h = body_h();
    int chest = y - h / 2;
    bool swim = inside(x, chest) && is_liquid(mat[chest][x]);
    int speed = drunk(M_THIMBLE) ? RUN_SPEED * 2 / 3 : RUN_SPEED;
    if (!P.wall_lock) P.vx += (dir * speed - P.vx) * (P.ground ? 2 : 1) / 3;
    if (dir && P.ground) P.walk++;

    P.wall = 0;
    if (!P.ground) {
        if (blocked(x + 1, y - 2, body_w(), 3)) P.wall = 1;
        else if (blocked(x - 1, y - 2, body_w(), 3)) P.wall = -1;
    }

    if (in->down & B_JUMP) P.jbuf = 8;
    else if (P.jbuf) P.jbuf--;
    int hover = has(R_FEATHER) ? LIFT_FRAMES * 4 : LIFT_FRAMES;
    if (P.ground) { P.coyote = 8; P.lift = hover; }
    else if (P.coyote) P.coyote--;
    int leap = drunk(M_THIMBLE) ? JUMP_SPEED * 3 / 4 : JUMP_SPEED;
    if (P.jbuf && (P.coyote || swim)) {
        P.vy = -leap * flip;
        P.jbuf = P.coyote = 0;
        sfx(SFX_JUMP);
        debris(x, y, 4, 4, 200);
    } else if (P.jbuf && P.wall) {
        P.vy = -leap * 15 / 16 * flip;
        P.vx = -P.wall * RUN_SPEED * 5 / 4;
        P.face = -P.wall;
        P.wall_lock = 9;
        P.jbuf = 0;
        P.lift = hover;
        sfx(SFX_JUMP);
        debris(x + P.wall * 2, y - 4, 4, 6, 220);
    }

    int g = drunk(M_MOON) ? GRAVITY * 2 / 5 : GRAVITY;
    if (swim && drunk(M_BRINE)) { P.vy += g / 2; if (P.vy > 260) P.vy = 260; }
    else if (swim) {                                          /* liquids bear you up */
        P.vy -= 22;
        if (P.vy < -280 && !(in->held & B_JUMP)) P.vy = -280;
        P.vy = P.vy * 15 / 16;
        if (in->held & B_DOWN) P.vy += 40;
    } else P.vy += g * flip;
    if (!(in->held & B_JUMP) && P.vy * flip < -300 && !P.wall_lock && !swim) P.vy = -300 * flip;   /* short hop */

    if (drunk(M_HONEY) && P.wall && !P.wall_lock) {                                   /* cling and climb */
        P.vy = up * 220;
        P.lift = hover;
    } else if (P.wall && dir == P.wall && P.vy * flip > 0) {
        if (P.vy * flip > 150) P.vy = 150 * flip;
        if (frames % 5 == 0) debris(x + P.wall * 2, y - 2, 4, 1, 90);
    } else if ((in->held & B_JUMP) && P.vy * flip > 0 && P.lift && !swim) {
        P.lift--;
        P.vy = 40 * flip;
        if (frames & 2) debris(x, flip > 0 ? y : y - h, 7, 1, 80);
    }
    if (P.vy > FALL_MAX) P.vy = FALL_MAX;
    if (P.vy < -FALL_MAX) P.vy = -FALL_MAX;

    bool was_air = !P.ground;
    int fall = P.vy * flip;
    int hit = move(P.vx, P.vy, flip > 0 && (P.ground || P.vy > -200) ? (drunk(M_THIMBLE) ? 2 : 4) : 0);
    if (hit & 1) P.vx = 0;
    if (hit & 2) P.vy = 0;
    x = P.x >> 8;
    y = P.y >> 8;

    /* quicksilver in the belly: the surface of anything holds you */
    if (drunk(M_QUICK) && flip > 0 && P.vy >= 0 && inside(x, y + 1) && is_liquid(mat[y + 1][x]) && !is_liquid(mat[y][x])) {
        P.vy = 0;
        P.y = FX(y);
        P.ground = true;
        P.coyote = 8;
    } else
        P.ground = flip > 0 ? blocked(x, y + 1, body_w(), 1) : blocked(x, y - h, body_w(), 1);
    if (was_air && P.ground && fall > 500) debris(x, y, 4, 6, 250);

    if (P.draught_t) {
        /* a draught will not wear off while that would wall you in */
        bool trapped = (P.draught == M_THIMBLE && blocked(x, y, 1, 7)) ||
                       (P.draught == M_DREAM && mat[chest][x] == M_GHOST);
        if (P.draught_t > 1 || !trapped) {
            if (!--P.draught_t) { say("The draught wears off"); P.draught = 0; }
        }
    }

    P.digging = false;
    if (in->held & B_SCOOP) scoop();
    else if (in->held & B_POUR) pour();
    else if ((in->held & B_USE) && near_item < 0 && has(R_SPADE)) {
        P.digging = true;
        int len = isqrt(P.aimx * P.aimx + P.aimy * P.aimy);
        for (int d = 4; len && d <= 14; d += 3) {
            int cx = x + P.aimx * d / len, cy = y - 4 + P.aimy * d / len;
            for (int j = -4; j <= 4; j++)
                for (int i = -4; i <= 4; i++) {
                    if (i * i + j * j > 18 || !inside(cx + i, cy + j)) continue;
                    int m = mat[cy + j][cx + i];
                    if (m == M_DIRT || m == M_SAND || m == M_MOSS || m == M_WOOD || m == M_ASH || m == M_SALT) {
                        sim_set(cx + i, cy + j, M_EMPTY);
                        if (frames % 6 == 0) { sfx(SFX_BORE); debris(cx, cy, 5, 2, 250); }
                    }
                }
        }
    }
    harms();
}

/* oddities that notice what you are doing */
static void watch(void)
{
    int x = P.x >> 8, y = P.y >> 8;
    if (story && (iabs(x - story_x) > 22 || iabs(y - story_y) > 22)) story = 0;
}

static void leave(void)
{
    int x = P.x >> 8, y = P.y >> 8, col = S.room % MAPW, row = S.room / MAPW;
    const Room *r = &rooms[S.room];
    if (x <= 2 && (r->exits & EX_L) && col > 0) enter_room(S.room - 1, WW - 6, y);
    else if (x >= WW - 3 && (r->exits & EX_R) && col < MAPW - 1) enter_room(S.room + 1, 6, y);
    else if (y <= 9 && (r->exits & EX_U) && row > 0) {
        enter_room(S.room - MAPW, 146, 164);                    /* climb out of the hole and clear it */
        P.vy = -1000;
        P.vx = RUN_SPEED;
        P.wall_lock = 34;
        P.lift = LIFT_FRAMES;
    } else if (y >= WH - 2 && (r->exits & EX_D) && row < MAPH - 1) enter_room(S.room + MAPW, x, 12);
}

/* ------------------------------------------------------------------ the lower screen */
void game_touch(int tx, int ty)
{
    if (ty < TABS_H) {
        tab = tx / 64;
        pick = -1;
        sfx(SFX_UI);
        return;
    }
    if (tab == TAB_FLASKS) {
        int i = (tx - FLASK_X) / FLASK_W;
        if (ty >= 92 && ty < 116) {                               /* the relics, for their stories */
            int k = (tx - 74) / 20;
            pick = k >= 0 && k < R_COUNT && has(k) ? 10 + k : -1;
            story = 0;
            return;
        }
        if (ty < FLASK_Y || ty >= FLASK_Y + FLASK_H || tx < FLASK_X || i >= S.nflask) { pick = -1; return; }
        story = 0;
        if (pick < 0 || pick >= NFLASK) { pick = i; S.cur = i; }
        else if (pick == i) pick = -1;
        else { mix(pick, i); pick = -1; }
        sfx(SFX_UI);
    } else if (tab == TAB_MAP && state == ST_PLAY) {             /* walk the light between lit lanterns */
        int col = (tx - 28) / 40, row = (ty - 24) / 15;
        if (tx < 28 || ty < 24 || col >= MAPW || row >= MAPH) return;
        int room = row * MAPW + col;
        if (!(S.lit >> room & 1) || room == S.room) return;
        if (!(S.lit >> S.room & 1)) { say("Stand by a lantern first"); return; }
        bool at = false;
        for (int i = 0; i < NITEM; i++)
            if (items[i].on && items[i].type == T_LANTERN && iabs(items[i].x - (P.x >> 8)) < 16 &&
                iabs(items[i].y - (P.y >> 8)) < 16)
                at = true;
        if (!at) { say("Stand by the lantern first"); return; }
        for (int ty2 = 0; ty2 < 24; ty2++)
            for (int tx2 = 0; tx2 < 32; tx2++) {
                int d = rooms[room].map[ty2][tx2] - '1';
                if (d >= 0 && d < 9 && rooms[room].thing[d].type == T_LANTERN) {
                    sfx(SFX_ZAP);
                    enter_room(room, tx2 * 8 + 4, ty2 * 8 + 7);
                    return;
                }
            }
    } else if (tab == TAB_WONDERS) {
        pick = pick < 0 ? 8 : pick + 8;                          /* leaf through the list */
        if (pick >= wonder_count()) pick = -1;
        sfx(SFX_UI);
    }
}

/* ------------------------------------------------------------------ flow */
/* a fresh Well; what has been learned of wonders and tastes stays learned */
static void new_game(void)
{
    Save old = S;
    memset(&S, 0, sizeof S);
    if (old.magic == MAGIC) {
        S.wonders[0] = old.wonders[0];
        S.wonders[1] = old.wonders[1];
        S.known_draughts = old.known_draughts;
        S.wells = old.wells;
    }
    S.magic = MAGIC;
    S.seed = 1 + rnd() % 99999;
    S.nflask = 1;
    gen_world(S.seed);
    S.room = S.lamp_room = start_room;
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 32; x++) {
            int d = rooms[start_room].map[y][x] - '1';
            if (d >= 0 && d < 9 && rooms[start_room].thing[d].type == T_LANTERN) {
                S.lamp_x = x * 8 + 4;
                S.lamp_y = y * 8 + 7;
            }
        }
    S.lit = 1u << start_room;
    save_wanted = true;
}

static void begin(void)
{
    P = (Player){ .hp = 100, .face = 1, .lift = LIFT_FRAMES };
    state = ST_PLAY;
    tab = TAB_FLASKS;
    pick = -1;
    enter_room(S.lamp_room, S.lamp_x, S.lamp_y);
}

void game_init(uint32_t seed, bool have_save)
{
    rnd_seed(seed);
    if (!have_save || S.magic != MAGIC || S.room >= NROOM || S.lamp_room >= NROOM || S.nflask < 1 || S.nflask > NFLASK ||
        S.cur >= S.nflask) {
        S.magic = have_save ? S.magic : 0;
        new_game();
    } else
        gen_world(S.seed);
    for (int i = 0; i < NFLASK; i++)
        if (S.flask[i].mat >= M_COUNT || S.flask[i].n > FLASK_FULL) S.flask[i].n = 0;
    begin();
    state = ST_TITLE;
    message_t = 0;
}

int game_light(void)
{
    if (state == ST_TITLE) return 110;
    if (state == ST_END) return 40 + (end_t < 200 ? end_t : 200);
    int r = rooms[S.room].dark ? 46 : 76;
    if (drunk(M_OIL)) r += 40;
    if (drunk(M_SALT)) r += 16;
    if (drunk(M_INK)) r = 30;
    if (P.hp < 50) r -= (50 - P.hp) / 2;
    return r + ((frames >> 3) & 1);
}

int game_intensity(void)
{
    if (state == ST_END) return 2;
    if (state != ST_PLAY && state != ST_PAUSE) return 0;
    return P.hp < 45 ? 2 : P.draught_t > 0 ? 1 : 0;
}

void game_update(const Input *in)
{
    frames++;
    if (shake) shake--;
    if (message_t) message_t--;
    if (state == ST_TITLE) {
        /* L and R held with Start throws the old journey away */
        if ((in->held & (B_SWAP | B_DRINK)) == (B_SWAP | B_DRINK) && (in->down & B_START)) { new_game(); begin(); }
        else if (in->down & (B_START | B_JUMP | B_TOUCH)) begin();
        return;
    }
    if (state == ST_PAUSE) {
        if (in->down & B_START) state = ST_PLAY;
        if (in->down & B_TOUCH) game_touch(in->tx, in->ty);
        return;
    }
    if (state == ST_END) {
        ++end_t;
        if (end_t > 120 && (in->down & (B_JUMP | B_USE))) state = ST_PLAY;                  /* wander on */
        else if (end_t > 120 && (in->down & B_START)) { S.wells++; new_game(); begin(); }   /* another Well */
    } else {
        if (in->down & B_START) { state = ST_PAUSE; save_wanted = true; return; }
        S.frames++;
        if (travel) travel--;
        if (in->down & B_TOUCH) game_touch(in->tx, in->ty);
        update_player(in);
        update_items(in);
        watch();
        murmur();
        if (!travel || travel < 80) leave();
    }
    for (int i = 0; i < NBIT; i++) {
        Bit *b = &bits[i];
        if (!b->t) continue;
        b->t--;
        b->vy += 24;
        b->x += b->vx;
        b->y += b->vy;
    }
    move_camera(false);
    sim_step(camx - 8, camy - 8, camx + VW + 8, camy + VH + 8);
}
