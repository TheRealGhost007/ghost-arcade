#include "ai.h"

/* How each difficulty plays. Reaction times are in ticks (60 a second).
 * Easy is meant to be beaten by someone new to the game; normal to give a
 * decent game; hard to be a real fight. */
typedef struct {
    int reactMin, reactRand;  /* between decisions: shoot, pass, check */
    int checkPct;             /* chance of going for a check when in range */
    int shootPct, passPct;    /* chance of taking a good shot / an open pass */
    int slapPct;              /* chance a shot with time to spare is a slapshot (rinks) */
    fx shootRange;            /* from the goal line */
    fx speed;                 /* top-speed factor */
    int faceoffMin, faceoffRand;
    int scatter;              /* extra shot spread, world units */
    fx zone;                  /* a support skater steps out to a carrier this close to his spot */
    int holdMin, holdRand;    /* ticks the team's goalie holds a puck before playing it out */
    int formBack;             /* how far (world units) the attacking formation stands back from where it would like to */
} AiLevel;

static const AiLevel kLevels[DIFF_COUNT] = {
    /* easy   */ {30, 20, 25, 40, 45, 20, FX_INT(180), FX_RATIO(84, 100), 28, 16, 10, FX_INT(60), 150, 60, 40},
    /* normal */ {18, 12, 45, 55, 60, 40, FX_INT(215), FX_RATIO(92, 100), 15, 10, 5, FX_INT(85), 90, 45, 15},
    /* hard   */ {7, 6, 65, 78, 75, 55, FX_INT(240), FX_ONE, 8, 6, 2, FX_INT(110), 50, 30, 0},
};

static const AiLevel *Level(int level) { return &kLevels[(level >= 0 && level < DIFF_COUNT) ? level : DIFF_NORMAL]; }
static const AiLevel *TeamLevel(const Game *g, int team) { return Level(g->setup.teamLevel[team]); }

fx Ai_SpeedFactor(int level) { return Level(level)->speed; }
int Ai_ShotScatter(int level) { return Level(level)->scatter; }
int Ai_FaceoffReaction(Game *g, int team) {
    const AiLevel *L = TeamLevel(g, team);
    return L->faceoffMin + (int)Rng_Range(&g->rng, (uint32_t)L->faceoffRand);
}
int Ai_GoalieHold(Game *g, int team) {
    const AiLevel *L = TeamLevel(g, team);
    return L->holdMin + (int)Rng_Range(&g->rng, (uint32_t)L->holdRand);
}

static int Clamp100(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
static bool Roll(Game *g, int pct) { return (int)Rng_Range(&g->rng, 100) < Clamp100(pct); }

/* One skater on a team is active: the one with the puck, or the one going
 * for it. The other four are support, and hold a formation. */
typedef enum { ROLE_CARRY, ROLE_CHASE, ROLE_PRESSURE, ROLE_RECEIVE, ROLE_FORM, ROLE_GUARD } Role;
typedef enum { FORM_ATTACK, FORM_DEFEND, FORM_BREAKOUT } Formation;

static int Sign(int team) { return team == 0 ? 1 : -1; }
static fx AttackX(const Game *g, int team) { return team == 0 ? g->ice.goalX : -g->ice.goalX; }
static fx DefendX(const Game *g, int team) { return team == 0 ? -g->ice.goalX : g->ice.goalX; }
static int64_t D2(V2 a, V2 b) { return V2_Len2(V2_Sub(a, b)); }

static V2 PuckSoon(const Game *g, V2 from) {
    const Puck *p = &g->puck;
    fx t = Fx_Min(Fx_Div(V2_Dist(from, p->pos), FX_INT(4)), FX_INT(30));
    V2 at = V2_Add(p->pos, V2_Scale(p->vel, Fx_Mul(t, FX_RATIO(7, 10))));
    if (!Game_OnIce(g, at, FX_INT(20))) at = p->pos;
    return at;
}

/* The formations, by roster place (left wing, centre, left defence, right
 * wing, right defence), in world units from the net they're about:
 * attacking, from the net they shoot at; defending and breaking out, from
 * their own. For team 0 (shooting right); team 1 is the mirror image. */
static const int kAttackSpot[TEAM_SIZE][2] = {{-125, -95}, {-95, 0}, {-235, -75}, {-125, 95}, {-235, 75}};
static const int kDefendSpot[TEAM_SIZE][2] = {{190, -100}, {150, 0}, {70, -60}, {190, 100}, {70, 60}};
static const int kBreakoutSpot[TEAM_SIZE][2] = {{200, -125}, {150, 0}, {85, -95}, {200, 125}, {85, 95}};

/* Where skater i stands in formation f. The centre's attacking spot is the
 * side of the slot the puck isn't on; the defence shades toward the puck. */
static V2 FormSpot(const Game *g, int i, Formation f) {
    const Skater *s = &g->sk[i];
    int place = i % TEAM_SIZE, sign = Sign(s->team);
    const Puck *p = &g->puck;
    V2 at;
    if (f == FORM_ATTACK) {
        fx back = FX_INT(TeamLevel(g, s->team)->formBack);
        at = V2_Make(AttackX(g, s->team) + (FX_INT(kAttackSpot[place][0]) - back) * sign, FX_INT(kAttackSpot[place][1]));
        if (place == 1) at.y = p->pos.y > 0 ? FX_INT(-50) : FX_INT(50);
    } else {
        const int (*spots)[2] = f == FORM_DEFEND ? kDefendSpot : kBreakoutSpot;
        at = V2_Make(DefendX(g, s->team) + FX_INT(spots[place][0]) * sign, FX_INT(spots[place][1]));
        if (f == FORM_DEFEND) {
            /* the formation leans toward the puck: a third of the way across
             * to it, and back toward the net as the puck comes in */
            at.y += Fx_Mul(p->pos.y - at.y, FX_RATIO(1, 3));
            fx depth = Fx_Mul(p->pos.x, FX_INT(sign)), mine = Fx_Mul(at.x, FX_INT(sign));
            if (depth < mine) at.x += Fx_Mul(depth - mine, FX_RATIO(1, 2)) * sign;
        }
    }
    return Game_ClampToIce(g, at, SKATER_R + FX_INT(6));
}

/* The team's roles this tick, worked out the same way for every member.
 * With the puck: the carrier is active, the rest attack in formation.
 * Without it: the nearest to the puck (or to its carrier) is active and goes
 * for it; the rest hold the defending formation when the other side has it,
 * and the attacking one when it's loose in their end. A team with a player
 * on it leaves the going-for-it to him unless a computer teammate is far
 * closer to a loose puck than any player is. */
static void TeamRoles(const Game *g, int team, Role roles[SKATERS], Formation *form) {
    int first = team * TEAM_SIZE;
    const Puck *p = &g->puck;
    int carrier = p->carrier;
    bool ours = carrier >= 0 && Game_TeamOf(carrier) == team;
    bool theirs = carrier >= 0 && !ours;
    bool free[SKATERS] = {false};
    for (int i = first; i < first + TEAM_SIZE; i++) {
        free[i] = !g->sk[i].benched;
        roles[i] = ROLE_FORM;
    }
    if (!g->gk[team].present) {
        /* no goalie (the pond): one kid stays home in the mouth of the net
         * whatever the rest are doing, the right defence by choice, else the
         * left, else whoever is nearest the net */
        V2 mouth = V2_Make(DefendX(g, team), 0);
        int guard = -1;
        int want[2] = {first + 4, first + 2};
        for (int w = 0; w < 2 && guard < 0; w++)
            if (free[want[w]] && want[w] != carrier && g->sk[want[w]].player < 0) guard = want[w];
        for (int i = first; guard < 0 && i < first + TEAM_SIZE; i++) {
            if (!free[i] || i == carrier || g->sk[i].player >= 0) continue;
            if (guard < 0 || D2(g->sk[i].pos, mouth) < D2(g->sk[guard].pos, mouth)) guard = i;
        }
        if (guard >= 0) { roles[guard] = ROLE_GUARD; free[guard] = false; }
    }
    if (ours) {
        roles[carrier] = ROLE_CARRY;
        *form = FORM_ATTACK;
        return;
    }
    fx depth = Fx_Mul(p->pos.x, FX_INT(Sign(team)));
    *form = theirs || depth < 0 ? FORM_DEFEND : FORM_ATTACK;
    if (!theirs && p->flight == FLIGHT_PASS && p->passTo >= 0 && Game_TeamOf(p->passTo) == team) {
        roles[p->passTo] = ROLE_RECEIVE;
        free[p->passTo] = false;
    }
    V2 target = theirs ? g->sk[carrier].pos : p->pos;
    int chaser = -1;
    int64_t humanD = -1;
    for (int i = first; i < first + TEAM_SIZE; i++) {
        if (!free[i]) continue;
        int64_t d = D2(g->sk[i].pos, target);
        if (g->sk[i].player >= 0) {
            if (humanD < 0 || d < humanD) humanD = d;
            continue;
        }
        if (chaser < 0 || d < D2(g->sk[chaser].pos, target)) chaser = i;
    }
    if (chaser < 0) return;
    if (humanD >= 0) {
        /* a player's team: his teammates leave the carrier to him, and only
         * fetch a loose puck they're well over half again as close to */
        if (theirs) return;
        int64_t d = D2(g->sk[chaser].pos, target);
        if (d * 9 >= humanD * 4) return;
    }
    roles[chaser] = theirs ? ROLE_PRESSURE : ROLE_CHASE;
}

static bool LaneClear(const Game *g, int team, V2 a, V2 b, fx margin) {
    V2 ab = V2_Sub(b, a);
    int64_t len2 = V2_Len2(ab);
    fx lenAb = V2_Len(ab);
    if (len2 == 0 || lenAb == 0) return true;
    for (int j = 0; j < SKATERS; j++) {
        if (Game_TeamOf(j) == team || g->sk[j].benched) continue;
        V2 ap = V2_Sub(g->sk[j].pos, a);
        int64_t along = (int64_t)ap.x * ab.x + (int64_t)ap.y * ab.y;
        if (along <= 0 || along >= len2) continue;
        int64_t cross = ((int64_t)ap.x * ab.y - (int64_t)ap.y * ab.x) / 65536;
        fx dist = (fx)((cross < 0 ? -cross : cross) * 65536 / lenAb);
        if (dist < margin) return false;
    }
    return true;
}

static fx NearestOpponent(const Game *g, int team, V2 at) {
    fx best = FX_INT(9999);
    for (int j = 0; j < SKATERS; j++) {
        if (Game_TeamOf(j) == team || g->sk[j].benched) continue;
        fx d = V2_Dist(g->sk[j].pos, at);
        if (d < best) best = d;
    }
    return best;
}

/* A pass from a to b that would cross the passer's own goal line inside the
 * mouth: one miss and it's in his own net. */
static bool ThroughOwnMouth(const Game *g, int team, V2 a, V2 b) {
    fx gx = Game_GoalLineX(g, team);
    fx da = a.x - gx, db = b.x - gx;
    if ((da > 0) == (db > 0) || da == db) return false;
    fx y = a.y + Fx_Mul(b.y - a.y, Fx_Div(-da, db - da));
    return Fx_Abs(y) < g->ice.netHalfW + PUCK_R;
}

/* The ice round net n that a skater's middle can't reach (KeepOffNets keeps
 * it out of the frame grown by his radius): x0..x1 by -y..y. */
typedef struct { fx x0, x1, y; } NetBox;

static NetBox BoxOf(const Game *g, int n) {
    fx gx = n == 0 ? -g->ice.goalX : g->ice.goalX;
    fx back = n == 0 ? gx - g->ice.netDepth : gx + g->ice.netDepth;
    return (NetBox){Fx_Min(gx, back) - SKATER_R, Fx_Max(gx, back) + SKATER_R, g->ice.netHalfW + SKATER_R};
}

static bool InBox(V2 p, NetBox k) { return p.x > k.x0 && p.x < k.x1 && p.y > -k.y && p.y < k.y; }

/* Whether the straight line a-b goes through box k shrunk by `in` on every
 * side (so a line along an edge, or round a corner, is clear). A slab test
 * in 64 bits: a nearly flat line can't overflow it. */
static bool HitsBox(V2 a, V2 b, NetBox k, fx in) {
    int64_t lo[2] = {(int64_t)k.x0 + in, (int64_t)-k.y + in}, hi[2] = {(int64_t)k.x1 - in, (int64_t)k.y - in};
    int64_t o[2] = {a.x, a.y}, d[2] = {(int64_t)b.x - a.x, (int64_t)b.y - a.y};
    int64_t t0 = 0, t1 = 65536;
    for (int c = 0; c < 2; c++) {
        if (d[c] == 0) {
            if (o[c] <= lo[c] || o[c] >= hi[c]) return false;
            continue;
        }
        int64_t ta = (lo[c] - o[c]) * 65536 / d[c], tb = (hi[c] - o[c]) * 65536 / d[c];
        if (ta > tb) { int64_t t = ta; ta = tb; tb = t; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 >= t1) return false;
    }
    return true;
}

/* A puck inside box k (tight to the frame) is taken from just outside its
 * nearest side: the blade reaches in from there. */
static V2 OutsideOf(V2 p, NetBox k) {
    fx dl = p.x - k.x0, dr = k.x1 - p.x, dd = p.y + k.y, du = k.y - p.y;
    fx m = Fx_Min(Fx_Min(dl, dr), Fx_Min(dd, du));
    if (m == dl) return V2_Make(k.x0 - FX_ONE, p.y);
    if (m == dr) return V2_Make(k.x1 + FX_ONE, p.y);
    if (m == dd) return V2_Make(p.x, -k.y - FX_ONE);
    return V2_Make(p.x, k.y + FX_ONE);
}

#define ROUND_MARGIN FX_INT(8) /* how wide of the frame he goes round it */
#define AT_POINT FX_INT(12)    /* this close to a corner, it's behind him */

/* The way round box k from `from` to `to` (both outside it): the shortest
 * path along its corners, a little wide of them. Returns the first corner. */
static V2 RoundBox(V2 from, V2 to, NetBox k) {
    fx X0 = k.x0 - ROUND_MARGIN, X1 = k.x1 + ROUND_MARGIN, Y = k.y + ROUND_MARGIN;
    V2 c[4] = {V2_Make(X0, -Y), V2_Make(X1, -Y), V2_Make(X1, Y), V2_Make(X0, Y)}; /* in order round the box */
    V2 best = to;
    int64_t bestLen = -1;
    for (int first = 0; first < 4; first++) {
        if (V2_Within(c[first], from, AT_POINT) || HitsBox(from, c[first], k, FX_ONE)) continue;
        for (int dir = 1; dir <= 3; dir += 2) { /* one way round, then the other */
            int64_t len = V2_Dist(from, c[first]);
            int at = first;
            for (int corners = 1; corners <= 3; corners++) {
                if (!HitsBox(c[at], to, k, FX_ONE)) {
                    int64_t total = len + V2_Dist(c[at], to);
                    if (bestLen < 0 || total < bestLen) { bestLen = total; best = c[first]; }
                    break;
                }
                int next = (at + dir) % 4;
                len += V2_Dist(c[at], c[next]);
                at = next;
            }
        }
    }
    return best;
}

/* A skater heading for target goes round any net in his way, instead of
 * pushing at its frame. A puck tight to a net is taken from outside its
 * nearest side; a puck whose path ends inside a net's mouth is going in,
 * so he meets it at the mouth, from in front. */
static V2 AroundNets(const Game *g, V2 from, V2 target) {
    V2 aim = target, pushIn = target;
    bool tight = false;
    int box = -1;
    for (int n = 0; n < 2; n++) {
        NetBox k = BoxOf(g, n);
        fx gx = n == 0 ? -g->ice.goalX : g->ice.goalX, into = n == 0 ? -FX_ONE : FX_ONE;
        fx past = Fx_Mul(target.x - gx, into);
        if (past > 0 && past < g->ice.netDepth && Fx_Abs(target.y) < g->ice.netHalfW) {
            /* in the mouth: up to the frame from in front, facing in, so his stick reaches it */
            aim = V2_Make(gx - Fx_Mul(into, SKATER_R + FX_ONE), target.y);
            pushIn = V2_Make(gx + Fx_Mul(into, FX_INT(12)), target.y);
            tight = true;
            box = n;
            break;
        }
        if (InBox(target, k)) {
            aim = OutsideOf(target, k);
            pushIn = V2_Add(target, V2_Scale(V2_Norm(V2_Sub(target, aim)), FX_INT(12)));
            tight = true;
            box = n;
            break;
        }
    }
    /* the net nearest him that's in the way, if any */
    int in = -1;
    for (int n = 0; n < 2; n++) {
        NetBox k = BoxOf(g, n);
        if (!HitsBox(from, aim, k, FX_ONE)) continue;
        if (in < 0 || Fx_Abs(from.x - (k.x0 + k.x1) / 2) < Fx_Abs(from.x - (BoxOf(g, in).x0 + BoxOf(g, in).x1) / 2)) in = n;
    }
    if (in >= 0) return RoundBox(from, aim, BoxOf(g, in));
    if (tight && box >= 0 && V2_Within(from, aim, AT_POINT)) return pushIn; /* there: press in, the frame stops him */
    return aim;
}

static V2 Steer(const Game *g, int i, V2 target) {
    const Skater *s = &g->sk[i];
    target = AroundNets(g, s->pos, target);
    V2 to = V2_Sub(target, s->pos);
    if (V2_Len2(to) < (int64_t)FX_INT(8) * FX_INT(8)) return V2_Make(0, 0);
    V2 dir = V2_Norm(to);
    for (int j = s->team * TEAM_SIZE; j < (s->team + 1) * TEAM_SIZE; j++) {
        if (j == i || g->sk[j].benched) continue;
        V2 away = V2_Sub(s->pos, g->sk[j].pos);
        fx d = V2_Len(away);
        if (d >= FX_INT(40) || d == 0) continue;
        fx w = Fx_Div(FX_INT(40) - d, FX_INT(40));
        dir = V2_Add(dir, V2_Scale(V2_Norm(away), w));
    }
    return V2_Norm(dir);
}

static V2 Clamp(const Game *g, V2 p) { return Game_ClampToIce(g, p, SKATER_R); }

/* Where to put a shot: the side of the mouth the goalie isn't covering (or
 * the team's favourite side), else the middle. */
static V2 ShotTarget(const Game *g, int team) {
    fx gx = AttackX(g, team);
    fx inside = g->ice.netHalfW - FX_INT(6);
    const Goalie *k = &g->gk[1 - team];
    int side = g->setup.lean[team].side;
    if (k->present) {
        if (side == 0) side = k->pos.y > 0 ? -1 : 1;
        return V2_Make(gx, inside * side);
    }
    return V2_Make(gx, side == 0 ? 0 : (inside / 2) * side);
}

static void Carry(Game *g, int i, Cmd *out) {
    Skater *s = &g->sk[i];
    const AiLevel *L = TeamLevel(g, s->team);
    const AiLean *lean = &g->setup.lean[s->team];
    int sign = Sign(s->team);
    V2 mouth = V2_Make(AttackX(g, s->team), 0);
    V2 aimAt = ShotTarget(g, s->team);
    V2 toNet = V2_Sub(mouth, s->pos);
    fx d = V2_Len(toNet);
    fx depth = Fx_Mul(s->pos.x, FX_INT(sign));
    bool inFront = depth < g->ice.goalX - FX_INT(16);
    V2 aimDir = V2_Norm(V2_Sub(aimAt, g->puck.pos));

    /* winding up a slapshot: hold until it's charged, or someone closes in */
    if (s->charge > 0) {
        bool threat = NearestOpponent(g, s->team, s->pos) < FX_INT(30);
        out->move = aimDir;
        if (s->charge < s->aiCharge && !threat) out->hold = BTN_SHOOT;
        return;
    }

    bool keeper = Game_KeeperShootout(g); /* In goal: the town's kids show off their moves */
    fx range = L->shootRange + (s->trait == TRAIT_SNIPER ? FX_INT(30) : 0) + (keeper && s->trait == TRAIT_CANNON ? FX_INT(40) : 0);
    if (s->aiWait == 0) {
        s->aiWait = (int16_t)(L->reactMin + (int)Rng_Range(&g->rng, (uint32_t)L->reactRand));
        bool lane = LaneClear(g, s->team, g->puck.pos, mouth, FX_INT(13));
        bool angle = Fx_Abs(s->pos.y) < Fx_Mul(Fx_Abs(mouth.x - s->pos.x), FX_RATIO(9, 10)) + FX_INT(20);
        if (inFront && angle && d < range && (lane || d < FX_INT(90)) && Roll(g, L->shootPct + lean->shoot)) {
            out->move = aimDir;
            out->press = BTN_SHOOT;
            bool time = NearestOpponent(g, s->team, s->pos) > FX_INT(60);
            int slap = L->slapPct + (s->trait == TRAIT_CANNON ? 30 : 0);
            if (g->ice.slapshots && time && d > FX_INT(110) && Roll(g, slap)) {
                s->aiCharge = (int16_t)(22 + Rng_Range(&g->rng, 16));
                out->hold = BTN_SHOOT;
            } else {
                s->aiCharge = 0; /* on a rink this starts a wind-up that is let go next tick: a wrist shot */
            }
            return;
        }
        fx pressure = NearestOpponent(g, s->team, s->pos);
        int passPct = L->passPct + lean->pass + (s->trait == TRAIT_PLAYMAKER ? 15 : 0);
        if (pressure < FX_INT(55) || (s->trait == TRAIT_PLAYMAKER && pressure < FX_INT(90))) {
            int best = -1;
            fx bestScore = 0;
            for (int j = s->team * TEAM_SIZE; j < (s->team + 1) * TEAM_SIZE; j++) {
                if (j == i || g->sk[j].benched) continue;
                Skater *t = &g->sk[j];
                if (t->stun > 0 || t->noPickup > 8) continue; /* down, or not allowed the puck yet: no use passing to him */
                /* never across our own open net, nor at a teammate in front of it: one miss and it's in */
                V2 past = V2_Add(t->pos, V2_Scale(V2_Norm(V2_Sub(t->pos, g->puck.pos)), FX_INT(120)));
                if (ThroughOwnMouth(g, s->team, g->puck.pos, past)) continue;
                if (!LaneClear(g, s->team, g->puck.pos, t->pos, FX_INT(12))) continue;
                fx open = Fx_Min(NearestOpponent(g, s->team, t->pos), FX_INT(120));
                fx ahead = Fx_Mul(t->pos.x - s->pos.x, FX_INT(sign));
                fx score = open + ahead / 2 + (t->player >= 0 ? FX_INT(40) : 0);
                if (best < 0 || score > bestScore) { best = j; bestScore = score; }
            }
            if (best >= 0 && Roll(g, passPct)) {
                out->move = V2_Norm(V2_Sub(g->sk[best].pos, s->pos));
                out->press = BTN_PASS;
                return;
            }
        }
    }
    V2 target = V2_Make(AttackX(g, s->team) - FX_INT(85) * sign, Fx_Mul(s->pos.y, FX_RATIO(3, 10)));
    if (!inFront) target = V2_Make(AttackX(g, s->team) - FX_INT(90) * sign, s->pos.y > 0 ? FX_INT(60) : FX_INT(-60));
    V2 dir = V2_Norm(V2_Sub(target, s->pos));
    for (int j = 0; j < SKATERS; j++) {
        if (Game_TeamOf(j) == s->team || g->sk[j].benched) continue;
        V2 v = V2_Sub(s->pos, g->sk[j].pos);
        fx dist = V2_Len(v);
        if (dist >= FX_INT(70) || dist == 0) continue;
        if (V2_Dot(V2_Norm(v), dir) > 0) continue;
        V2 side = V2_Perp(dir);
        if (V2_Dot(side, v) < 0) side = V2_Neg(side);
        dir = V2_Add(dir, V2_Scale(side, Fx_Div(FX_INT(70) - dist, FX_INT(70))));
    }
    /* in a shootout, cut across in front of the goalie before shooting (a Dangler wider, In goal) */
    if (g->setup.mode == MODE_SHOOTOUT && d < FX_INT(160) && d > FX_INT(70)) {
        fx wide = keeper && s->trait == TRAIT_DANGLER ? FX_INT(75) : FX_INT(50);
        fx cut = g->gk[1].pos.y > 0 ? -wide : wide;
        dir = V2_Norm(V2_Sub(V2_Make(AttackX(g, s->team) - FX_INT(70) * sign, cut), s->pos));
    }
    out->move = V2_Norm(dir);
}

/* A goalie holds the puck: his team spreads for the pass out (the
 * breakout formation), the other team stands goal side of the kid it marks
 * (the one in the same place on the roster). */
static void GoalieHasIt(Game *g, int i, Cmd *out) {
    const Skater *s = &g->sk[i];
    int holder = g->puck.heldBy, k = i % TEAM_SIZE;
    V2 target;
    if (s->team == holder) {
        target = FormSpot(g, i, FORM_BREAKOUT);
    } else {
        const Skater *m = &g->sk[holder * TEAM_SIZE + k];
        target = V2_Add(m->pos, V2_Scale(V2_Norm(V2_Sub(g->gk[holder].pos, m->pos)), FX_INT(28)));
    }
    out->move = Steer(g, i, Clamp(g, target));
}

/* --- Keep-away (a drill): the town's three hunt the player's puck, and
 * with it they keep it from him. --- */

/* Open ice for a carrier: away from the player, and back toward the middle
 * so the edges don't trap him. */
static V2 OpenIce(const Game *g, V2 from, V2 threat) {
    V2 away = V2_Norm(V2_Sub(from, threat));
    if (V2_IsZero(away)) away = V2_Make(from.x > 0 ? FX_ONE : -FX_ONE, 0);
    V2 t = V2_Scale(V2_Add(from, V2_Scale(away, FX_INT(110))), FX_RATIO(75, 100));
    return Game_ClampToIce(g, t, FX_INT(70));
}

static void KeepAwayCarry(Game *g, int i, Cmd *out) {
    Skater *s = &g->sk[i];
    const AiLevel *L = TeamLevel(g, s->team);
    const Skater *you = &g->sk[0];
    if (s->aiWait == 0 && s->actCool == 0 && V2_Within(you->pos, s->pos, FX_INT(50))) {
        /* he's close: to whoever is furthest from him, with the lane clear */
        s->aiWait = (int16_t)(L->reactMin + (int)Rng_Range(&g->rng, (uint32_t)L->reactRand));
        int best = -1;
        fx bestOpen = 0;
        for (int j = s->team * TEAM_SIZE; j < (s->team + 1) * TEAM_SIZE; j++) {
            if (j == i || g->sk[j].benched || !LaneClear(g, s->team, g->puck.pos, g->sk[j].pos, FX_INT(14))) continue;
            fx open = V2_Dist(g->sk[j].pos, you->pos);
            if (best < 0 || open > bestOpen) { best = j; bestOpen = open; }
        }
        if (best >= 0 && Roll(g, L->passPct)) {
            out->move = V2_Norm(V2_Sub(g->sk[best].pos, s->pos));
            out->press = BTN_PASS;
            return;
        }
    }
    out->move = Steer(g, i, OpenIce(g, s->pos, you->pos));
}

/* A teammate has it: one each side of him, a little further from the player. */
static void KeepAwayOpen(Game *g, int i, int carrier, Cmd *out) {
    const Skater *c = &g->sk[carrier];
    V2 away = V2_Norm(V2_Sub(c->pos, g->sk[0].pos));
    if (V2_IsZero(away)) away = V2_Make(FX_ONE, 0);
    bool first = true;
    for (int j = g->sk[i].team * TEAM_SIZE; j < i; j++) if (j != carrier && !g->sk[j].benched) first = false;
    V2 t = V2_Add(V2_Add(c->pos, V2_Scale(away, FX_INT(40))), V2_Scale(V2_Perp(away), first ? FX_INT(110) : FX_INT(-110)));
    out->move = Steer(g, i, Game_ClampToIce(g, V2_Scale(t, FX_RATIO(85, 100)), FX_INT(50)));
}

/* Hunting: the nearest goes straight at the puck, the other two cut off
 * where it's going, one each side; anyone in reach of the carrier checks. */
static void KeepAwayHunt(Game *g, int i, Cmd *out) {
    Skater *s = &g->sk[i];
    const AiLevel *L = TeamLevel(g, s->team);
    const Puck *p = &g->puck;
    int c = p->carrier;
    V2 prey = c >= 0 ? g->sk[c].pos : p->pos, run = c >= 0 ? g->sk[c].vel : p->vel;
    int rank = 0;
    int64_t mine = D2(s->pos, prey);
    for (int j = s->team * TEAM_SIZE; j < (s->team + 1) * TEAM_SIZE; j++) {
        if (j == i || g->sk[j].benched) continue;
        int64_t dj = D2(g->sk[j].pos, prey);
        if (dj < mine || (dj == mine && j < i)) rank++;
    }
    V2 target;
    if (rank == 0) {
        target = c >= 0 ? V2_Add(prey, V2_Scale(run, FX_INT(4))) : PuckSoon(g, s->pos);
    } else {
        V2 dir = V2_Norm(run);
        if (V2_IsZero(dir)) dir = V2_Norm(V2_Sub(prey, s->pos));
        V2 ahead = V2_Add(prey, V2_Scale(run, FX_INT(rank == 1 ? 16 : 8)));
        target = V2_Add(ahead, V2_Scale(V2_Perp(dir), rank == 1 ? FX_INT(35) : FX_INT(-35)));
    }
    out->move = Steer(g, i, Clamp(g, target));
    if (c >= 0 && Game_TeamOf(c) != s->team && s->aiWait == 0 && s->actCool == 0) {
        fx reach = FX_INT(26) + (s->trait == TRAIT_PEST ? FX_INT(6) : 0);
        if (V2_Within(g->sk[c].pos, Game_StickPoint(s), reach)) {
            s->aiWait = (int16_t)(L->reactMin + (int)Rng_Range(&g->rng, (uint32_t)L->reactRand));
            if (Roll(g, L->checkPct)) out->press = BTN_CHECK;
        }
    }
}

static void KeepAway(Game *g, int i, Cmd *out) {
    int c = g->puck.carrier;
    if (c == i) KeepAwayCarry(g, i, out);
    else if (c >= 0 && Game_TeamOf(c) == g->sk[i].team) KeepAwayOpen(g, i, c, out);
    else KeepAwayHunt(g, i, out);
}

void Ai_Command(Game *g, int i, Cmd *out) {
    out->move = V2_Make(0, 0);
    out->press = 0;
    out->hold = 0;
    Skater *s = &g->sk[i];
    if (s->stun > 0 || s->benched) return;
    if (g->setup.mode == MODE_DRILL) {
        /* keep-away's chasers; the one-timers' feeder just stands (the drill passes for him) */
        if (g->setup.drill == DRILL_KEEPAWAY && s->team == 1) KeepAway(g, i, out);
        return;
    }
    if (g->puck.heldBy >= 0) { GoalieHasIt(g, i, out); return; }
    const AiLevel *L = TeamLevel(g, s->team);
    Role roles[SKATERS];
    Formation form = FORM_DEFEND;
    for (int k = 0; k < SKATERS; k++) roles[k] = ROLE_FORM;
    TeamRoles(g, s->team, roles, &form);
    const Puck *p = &g->puck;
    int sign = Sign(s->team);
    V2 ownMouth = V2_Make(DefendX(g, s->team), 0);
    V2 target = s->pos;

    switch (roles[i]) {
        case ROLE_CARRY:
            Carry(g, i, out);
            return;
        case ROLE_CHASE:
            target = p->buried > 0 ? Clamp(g, p->pos) : PuckSoon(g, s->pos);
            break;
        case ROLE_RECEIVE: {
            target = PuckSoon(g, s->pos);
            fx depth = Fx_Mul(s->pos.x, FX_INT(sign));
            if (depth > FX_INT(120) && depth < g->ice.goalX - FX_INT(30) && V2_Within(p->pos, s->pos, FX_INT(60)) && s->shootBuf == 0 &&
                Roll(g, L->shootPct + g->setup.lean[s->team].shoot))
                out->press = BTN_SHOOT;
            break;
        }
        case ROLE_PRESSURE: {
            Skater *c = &g->sk[p->carrier];
            target = V2_Add(c->pos, V2_Scale(V2_Norm(V2_Sub(ownMouth, c->pos)), FX_INT(20)));
            fx reach = FX_INT(26) + (s->trait == TRAIT_PEST ? FX_INT(6) : 0);
            if (s->aiWait == 0 && s->actCool == 0 && V2_Within(c->pos, Game_StickPoint(s), reach)) {
                s->aiWait = (int16_t)(L->reactMin + (int)Rng_Range(&g->rng, (uint32_t)L->reactRand));
                int pct = L->checkPct + g->setup.lean[s->team].check + (s->trait == TRAIT_PEST ? 20 : 0);
                if (Roll(g, pct)) out->press = BTN_CHECK;
            }
            break;
        }
        case ROLE_GUARD: {
            /* a step out from the goal line, between the puck and the net */
            V2 toPuck = V2_Norm(V2_Sub(p->pos, ownMouth));
            if (Fx_Mul(toPuck.x, FX_INT(sign)) < FX_RATIO(2, 10)) toPuck = V2_Make(FX_INT(sign), 0);
            target = V2_Add(ownMouth, V2_Scale(toPuck, FX_INT(42)));
            if (p->carrier < 0 && p->heldBy < 0 && V2_Within(p->pos, target, FX_INT(60)) && s->noPickup == 0) target = PuckSoon(g, s->pos);
            break;
        }
        case ROLE_FORM:
        default: {
            target = FormSpot(g, i, form);
            if (form == FORM_DEFEND && p->carrier >= 0 && Game_TeamOf(p->carrier) != s->team) {
                /* zone: a carrier who comes to his spot is his to take */
                Skater *c = &g->sk[p->carrier];
                if (V2_Within(c->pos, target, L->zone)) {
                    target = V2_Add(c->pos, V2_Scale(V2_Norm(V2_Sub(ownMouth, c->pos)), FX_INT(18)));
                    fx reach = FX_INT(26) + (s->trait == TRAIT_PEST ? FX_INT(6) : 0);
                    if (s->aiWait == 0 && s->actCool == 0 && V2_Within(c->pos, Game_StickPoint(s), reach)) {
                        s->aiWait = (int16_t)(L->reactMin + (int)Rng_Range(&g->rng, (uint32_t)L->reactRand));
                        int pct = L->checkPct + g->setup.lean[s->team].check + (s->trait == TRAIT_PEST ? 20 : 0);
                        if (Roll(g, pct)) out->press = BTN_CHECK;
                    }
                }
            } else if (p->carrier < 0 && p->heldBy < 0 && V2_Within(p->pos, target, FX_INT(70)) && s->noPickup == 0) {
                target = PuckSoon(g, s->pos); /* a loose puck at his spot is his */
            }
            break;
        }
    }
    out->move = Steer(g, i, Clamp(g, target));
}
