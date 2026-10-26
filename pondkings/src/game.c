#include "game.h"
#include "ai.h"
#include "teams.h" /* In goal: the town's kids skate in */
#include <string.h>

/* ------------------------------------------------------------------ tuning */

typedef struct {
    fx maxSpeed;   /* units per tick */
    fx accel;
    fx shotSpeed;
    int checkPower; /* percent: how often a body check knocks the puck loose */
    int scatter;    /* world units of spread on a wrist shot */
} BuildStats;

static const BuildStats kBuild[BUILD_COUNT] = {
    /* quick    */ {FX_RATIO(43, 10), FX_RATIO(30, 100), FX_RATIO(96, 10), 40, 7},
    /* balanced */ {FX_RATIO(39, 10), FX_RATIO(25, 100), FX_RATIO(104, 10), 55, 6},
    /* big      */ {FX_RATIO(35, 10), FX_RATIO(20, 100), FX_RATIO(114, 10), 75, 9},
};

#define ICE_FRICTION FX_RATIO(12, 1000)  /* a gliding skater loses 1.2% a tick */
#define SNOW_FRICTION FX_RATIO(18, 1000) /* and up to 1.8% more on a snowy pond */
#define SKATE_DRAG FX_RATIO(3, 1000)     /* a little even while skating */
#define CARRY_SPEED FX_RATIO(92, 100)
#define WINDUP_SPEED FX_RATIO(45, 100)   /* winding up a slapshot, you barely move */
#define STOP_SPEED FX_RATIO(16, 10)      /* fast enough that reversing means digging in */
#define STOP_ALONG FX_RATIO(-45, 100)    /* stick pushed this far against the motion */
#define STOP_BRAKE FX_RATIO(18, 100)
#define TURN_RATE FX_RATIO(35, 100)
#define GLASS_ICE FX_RATIO(55, 100)      /* the GLASS_ICE twist: everything glides further */

#define PUCK_FRICTION FX_RATIO(6, 1000)
#define PUCK_SNOW_FRICTION FX_RATIO(10, 1000)
#define PASS_SPEED FX_RATIO(76, 10)
#define ONE_TIMER_BOOST FX_RATIO(122, 100)
#define SLAP_ONE_TIMER_BOOST FX_RATIO(135, 100) /* on a rink, a one-timer is a slapshot off the pass */
#define CHARGE_MIN 9                     /* a shorter wind-up is just a wrist shot */
#define CHARGE_FULL 40
#define CHARGE_MAX 48
#define BURY_SPEED FX_INT(5)             /* into a snowbank faster than this, and it's buried */
#define BURY_TICKS 70
#define BANK_BOUNCE FX_RATIO(25, 100)
#define BOARD_BOUNCE FX_RATIO(72, 100)
#define NET_BOUNCE FX_RATIO(30, 100)
#define POST_BOUNCE FX_RATIO(75, 100)
#define CHECK_RANGE FX_INT(26)           /* carrier's body to the checker's blade */
#define BODY_CHECK_SPEED FX_RATIO(22, 10)
#define WIND_PUSH FX_RATIO(12, 1000)

#define REBOUND_SPEED FX_INT(4)          /* slower than this at a goalie, and it's held */
#define GOALIE_RECOVER 14
#define SO_TIMEOUT 420                   /* a shootout attempt: seven seconds */

#define SHOT_COOL 20
#define PASS_COOL 12
#define CHECK_COOL 24
#define WHIFF_COOL 36
#define RELEASE_NO_PICKUP 14
#define LOOSE_NO_PICKUP 30
#define STUN_TICKS 40
#define ONE_TIMER_WINDOW 14

#define GOAL_TICKS 150
#define ARENA_GOAL_TICKS 330 /* long enough for the big screen's replay */
#define STOPPAGE_TICKS 50
#define BREAK_TICKS 240
#define SO_READY_TICKS 50
#define SO_RESULT_TICKS 70
#define DROP_MIN 50
#define DROP_RAND 46
#define FALSE_START_LOCK 24
#define FACEOFF_GIVE_UP 100

/* A player in goal (the rinks): a box to move in, the butterfly, a poke
 * check, and a puck held until he plays it out or asks for the whistle. */
#define KEEPER_SPEED FX_RATIO(24, 10)
#define KEEPER_DOWN_SPEED FX_ONE
#define KEEPER_EASE FX_RATIO(40, 100)    /* each tick the goalie's speed goes this far toward what the stick asks */
#define KEEPER_NEAR FX_INT(4)            /* the box: from this far out of the goal line... */
#define KEEPER_FAR FX_INT(64)            /* ...to this far */
#define KEEPER_WIDE FX_INT(26)           /* and this far outside the posts */
#define KEEPER_DOWN_REACH FX_INT(5)      /* the butterfly covers more of the ice */
#define POKE_TICKS 10
#define POKE_COOL 36
#define POKE_RANGE FX_INT(24)            /* past his reach */
#define POKE_PCT 55
#define KEEPER_HOLD_MAX 90               /* held this long, the whistle goes anyway */
#define KEEPER_REGRAB 20                 /* ticks before he can grab his own pass out again */
#define KEEPER_GOALS 3                   /* In goal: three goals and you're out */
#define FIRST_TO_SNOW (180 * TICK_HZ)    /* first to N snows as if the period were three minutes */

/* ------------------------------------------------------------- the ices */

void Game_IceFor(int venue, int twist, Ice *o) {
    memset(o, 0, sizeof(*o));
    if (venue == VENUE_POND) {
        o->hl = FX_INT(420); o->hw = FX_INT(210); o->r = FX_INT(110);
        o->goalX = FX_INT(350); o->netHalfW = FX_INT(30); o->netDepth = FX_INT(22);
        o->snow = 1;
        if (twist == TWIST_TINY_NETS) o->netHalfW = FX_INT(22);
    } else {
        o->hl = FX_INT(420); o->hw = FX_INT(200); o->r = FX_INT(70);
        o->goalX = FX_INT(340); o->netHalfW = FX_INT(40); o->netDepth = FX_INT(24);
        o->boards = 1;
        o->goalies = 1;
        o->slapshots = 1;
    }
}

/* ----------------------------------------------------------------- helpers */

int Game_TeamOf(int skater) { return skater < TEAM_SIZE ? 0 : 1; }
static const uint8_t kRosterBuild[TEAM_SIZE] = {BUILD_QUICK, BUILD_BALANCED, BUILD_BIG, BUILD_QUICK, BUILD_BIG};
int Game_RosterBuild(int place) { return place >= 0 && place < TEAM_SIZE ? kRosterBuild[place] : BUILD_BALANCED; }
const char *Game_RosterWords(int place) {
    static const char *const kWords[TEAM_SIZE] = {"the quick one", "the all-rounder", "the big one", "the other quick one", "the other big one"};
    return place >= 0 && place < TEAM_SIZE ? kWords[place] : "";
}
fx Game_GoalLineX(const Game *g, int defendingTeam) { return defendingTeam == 0 ? -g->ice.goalX : g->ice.goalX; }
static int AttackSign(int team) { return team == 0 ? 1 : -1; }
V2 Game_StickPoint(const Skater *s) { return V2_Add(s->pos, V2_Scale(s->face, STICK_REACH)); }

static V2 InnerPoint(const Game *g, V2 p) {
    fx hx = g->ice.hl - g->ice.r, hy = g->ice.hw - g->ice.r;
    return V2_Make(Fx_Clamp(p.x, -hx, hx), Fx_Clamp(p.y, -hy, hy));
}

bool Game_OnIce(const Game *g, V2 p, fx radius) {
    fx room = g->ice.r - radius;
    return V2_Len2(V2_Sub(p, InnerPoint(g, p))) <= (int64_t)room * room;
}

V2 Game_ClampToIce(const Game *g, V2 p, fx radius) {
    if (Game_OnIce(g, p, radius)) return p;
    V2 c = InnerPoint(g, p);
    V2 n = V2_Norm(V2_Sub(p, c));
    if (V2_IsZero(n)) n = V2_Make(0, FX_ONE);
    return V2_Add(c, V2_Scale(n, g->ice.r - radius));
}

const char *Game_BuildName(int build) {
    static const char *const kNames[BUILD_COUNT] = {"Quick", "Balanced", "Big"};
    return (build >= 0 && build < BUILD_COUNT) ? kNames[build] : "?";
}
const char *Game_TraitName(int t) {
    static const char *const kNames[TRAIT_COUNT] = {"", "Cannon", "Sniper", "Dangler", "Pest", "Playmaker", "Wall"};
    return (t >= 0 && t < TRAIT_COUNT) ? kNames[t] : "";
}
const char *Game_TraitWords(int t) {
    static const char *const kWords[TRAIT_COUNT] = {
        "", "The hardest shot on the ice", "Puts it where they aim", "Carries the puck at full speed",
        "A poke check that never stops", "Passes that find you", "Bounces checks off, blocks everything",
    };
    return (t >= 0 && t < TRAIT_COUNT) ? kWords[t] : "";
}
const char *Game_VenueName(int v) {
    static const char *const kNames[VENUE_COUNT] = {"The pond", "The town rink", "The arena"};
    return (v >= 0 && v < VENUE_COUNT) ? kNames[v] : "?";
}
const char *Game_TwistName(int t) {
    static const char *const kNames[TWIST_COUNT] = {"", "Wind", "Blizzard", "Glass ice", "Tiny nets"};
    return (t >= 0 && t < TWIST_COUNT) ? kNames[t] : "";
}

/* The drills with a clock running down (the slalom's runs up, the faceoffs have none). */
static bool DrillCountsDown(const Game *g) {
    int d = g->setup.drill;
    return g->setup.mode == MODE_DRILL && (d == DRILL_CANS || d == DRILL_KEEPAWAY || d == DRILL_ONETIMER);
}

int Game_ClockSeconds(const Game *g) {
    if (g->setup.mode == MODE_DRILL) return DrillCountsDown(g) ? (g->drill.clock + TICK_HZ - 1) / TICK_HZ : 0;
    if (Game_SuddenDeath(g) || g->setup.mode == MODE_SHOOTOUT || g->setup.goalsToWin > 0) return 0;
    return (g->clock + TICK_HZ - 1) / TICK_HZ;
}
bool Game_SuddenDeath(const Game *g) { return g->setup.mode == MODE_MATCH && g->setup.goalsToWin == 0 && g->period > g->setup.periods; }
bool Game_PuckDropped(const Game *g) {
    if (g->phase == PH_READY) return g->setup.drill != DRILL_FACEOFF; /* a drill's puck is on the stick already */
    return g->phase != PH_FACEOFF || g->phaseTicks >= g->dropAt;
}

static fx Friction(const Game *g, fx base, fx snowExtra) {
    fx f = base + Fx_Mul(g->snow, snowExtra);
    if (g->setup.twist == TWIST_GLASS_ICE) f = Fx_Mul(f, GLASS_ICE);
    return f;
}

/* Players steering a skater on the team (a player in goal steers none). */
static int HumansOnTeam(const Game *g, int team) {
    int n = 0;
    for (int s = 0; s < MAX_PLAYERS; s++) if (g->slotSkater[s] >= 0 && Game_TeamOf(g->slotSkater[s]) == team) n++;
    return n;
}

static void GiveControl(Game *g, int slot, int skater) {
    int old = g->slotSkater[slot];
    if (old == skater) return;
    if (old >= 0) g->sk[old].player = -1;
    g->sk[skater].player = (int8_t)slot;
    g->slotSkater[slot] = (int8_t)skater;
    g->events |= EV_SWITCH;
}

/* --------------------------------------------------------------- goalies */

typedef struct { fx reach, depth, speedBonus; } GoalieStats;
static const GoalieStats kGoalie[GOALIE_STYLE_COUNT] = {
    /* scrambler */ {FX_INT(10), FX_INT(20), FX_RATIO(4, 10)},
    /* butterfly */ {FX_INT(12), FX_INT(11), FX_RATIO(-2, 10)},
    /* poker     */ {FX_INT(10), FX_INT(15), 0},
};
static const fx kGoalieSpeed[DIFF_COUNT] = {FX_RATIO(14, 10), FX_RATIO(20, 10), FX_RATIO(23, 10)};
static const int kGoalieReact[DIFF_COUNT] = {12, 7, 6}; /* ticks after a shot leaves the stick */

static const GoalieStats *GStats(const Goalie *k) { return &kGoalie[k->style < GOALIE_STYLE_COUNT ? k->style : 0]; }
/* How far from his middle a goalie stops pucks: more in a player's butterfly. */
static fx Reach(const Goalie *k) { return GStats(k)->reach + (k->down ? KEEPER_DOWN_REACH : 0); }

V2 Game_GoalieHome(const Game *g, int team) {
    int inward = team == 0 ? 1 : -1;
    return V2_Make(Game_GoalLineX(g, team) + GStats(&g->gk[team])->depth * inward, 0);
}

static fx GoalieSpeed(const Game *g, int team) {
    const Goalie *k = &g->gk[team];
    fx s = kGoalieSpeed[g->setup.teamLevel[team] < DIFF_COUNT ? g->setup.teamLevel[team] : DIFF_NORMAL] + GStats(k)->speedBonus;
    if (g->setup.mode == MODE_SHOOTOUT && k->player < 0) s += Fx_Min(FX_RATIO(5, 10), FX_RATIO(1, 10) * (g->score[0] / 3)); /* sharper as you score */
    if (k->recover > 0) s = Fx_Mul(s, FX_RATIO(4, 10));
    return s;
}

/* Where the puck is (on a blade if carried). */
static V2 PuckAt(const Game *g) { return g->puck.pos; }

/* a + b as the machine adds them, wrapping at the ends of 32 bits rather
 * than overflowing (which C leaves undefined). A shot crawling almost
 * sideways can send a goalie's guess of where it crosses far off the ice;
 * 1.0.0 added the same way, so online games still agree. */
static fx WrapAdd(fx a, fx b) { return (fx)((uint32_t)a + (uint32_t)b); }

static void KeeperTick(Game *g, int t, const uint8_t press[MAX_PLAYERS], const PadInput in[MAX_PLAYERS]);
static void GoalieHoldTick(Game *g, int t, const uint8_t press[MAX_PLAYERS]);

static void MoveGoalies(Game *g, const uint8_t press[MAX_PLAYERS], const PadInput in[MAX_PLAYERS]) {
    for (int t = 0; t < 2; t++) {
        Goalie *k = &g->gk[t];
        if (!k->present) continue;
        if (k->recover > 0) k->recover--;
        if (k->player >= 0) {
            KeeperTick(g, t, press, in);
            if (g->phase != PH_PLAY) return; /* he asked for the whistle, or a poke ended a shootout try */
            continue;
        }
        if (k->hold > 0) {
            if (g->setup.mode == MODE_MATCH) GoalieHoldTick(g, t, press);
            continue;
        }
        fx netX = Game_GoalLineX(g, t);
        int inward = t == 0 ? 1 : -1;
        fx depth = GStats(k)->depth;
        V2 p = PuckAt(g);
        const Puck *pk = &g->puck;
        bool incoming = pk->flight == FLIGHT_SHOT && Fx_Mul(pk->vel.x, FX_INT(-inward)) > 0;
        if (incoming) {
            /* a shot is coming: a moment to react, then a push toward where it
             * will cross, not as quick as following the play */
            if (pk->age < kGoalieReact[g->setup.teamLevel[t] < DIFF_COUNT ? g->setup.teamLevel[t] : DIFF_NORMAL]) continue;
            fx gx = netX + depth * inward;
            fx across = pk->vel.x != 0 ? Fx_Mul(pk->vel.y, Fx_Div(gx - p.x, pk->vel.x)) : 0;
            fx inside = g->ice.netHalfW - FX_INT(4);
            fx ty = Fx_Clamp(WrapAdd(p.y, across), -inside, inside);
            V2 d = V2_Sub(V2_Make(gx, ty), k->pos);
            k->vel = V2_ClampLen(d, Fx_Mul(GoalieSpeed(g, t), FX_RATIO(7, 10)));
            k->pos = V2_Add(k->pos, k->vel);
            continue;
        }
        fx out = Fx_Mul(p.x - netX, FX_INT(inward)); /* how far the puck is out from the goal line */
        fx inside = g->ice.netHalfW - FX_INT(4);
        fx ty;
        if (out < FX_INT(8)) ty = Fx_Clamp(p.y, -inside, inside); /* at or behind the line: hug the post */
        else ty = Fx_Mul(p.y, Fx_Div(depth, out));                /* on the line from the puck to the middle of the net */
        ty += FX_INT(k->lean);
        ty = Fx_Clamp(ty, -inside, inside);
        V2 target = V2_Make(netX + depth * inward, ty);
        V2 d = V2_Sub(target, k->pos);
        fx max = GoalieSpeed(g, t);
        k->vel = V2_ClampLen(d, max);
        k->pos = V2_Add(k->pos, k->vel);
    }
}

/* ---------------------------------------------------------------- set-up */

void Game_DefaultSetup(GameSetup *s, uint64_t seed) {
    memset(s, 0, sizeof(*s));
    s->seed = seed;
    s->periodSeconds = 120;
    s->periods = 2;
    s->venue = VENUE_POND;
    s->mode = MODE_MATCH;
    s->twist = TWIST_NONE;
    s->teamLevel[0] = s->teamLevel[1] = DIFF_NORMAL;
    for (int i = 0; i < MAX_PLAYERS; i++) s->slotTeam[i] = -1;
    s->slotTeam[0] = 0;
    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < TEAM_SIZE; k++) s->build[t][k] = (uint8_t)Game_RosterBuild(k);
        s->goalieStyle[t] = GOALIE_BUTTERFLY;
    }
}

static void ResetPuck(Puck *p) {
    memset(p, 0, sizeof(*p));
    p->savedBy = -1;
    p->carrier = -1;
    p->lastTouch = -1;
    p->prevTouch = -1;
    p->passTo = -1;
    p->heldBy = -1;
}

static void ResetGoalies(Game *g) {
    for (int t = 0; t < 2; t++) {
        Goalie *k = &g->gk[t];
        if (!k->present) continue;
        k->pos = Game_GoalieHome(g, t);
        k->vel = V2_Make(0, 0);
        k->recover = 0;
        k->hold = 0;
        k->down = 0;
        k->poke = k->pokeCool = k->againstTicks = k->outAt = 0;
    }
}

static void ClearSkater(Skater *s) {
    s->vel = V2_Make(0, 0);
    s->stun = s->noPickup = s->actCool = s->shootBuf = s->charge = s->aiWait = s->aiCharge = 0;
    s->queued = 0;
    s->queuedTicks = 0;
    s->flags = 0;
}

static void EnterFaceoff(Game *g) {
    g->phase = PH_FACEOFF;
    g->phaseTicks = 0;
    for (int t = 0; t < 2; t++) {
        int first = t * TEAM_SIZE, centre = first, best = MAX_PLAYERS;
        for (int i = first; i < first + TEAM_SIZE; i++) {
            if (g->sk[i].player >= 0 && g->sk[i].player < best) { best = g->sk[i].player; centre = i; }
        }
        g->centre[t] = (int8_t)centre;
        fx mx = t == 0 ? FX_ONE : -FX_ONE;
        /* the dot, then left wing, right wing, left defence, right defence (from the team's own net) */
        V2 spots[TEAM_SIZE] = {
            V2_Make(Fx_Mul(FORM_CENTRE_X, mx), 0),
            V2_Make(Fx_Mul(FORM_WING_X, mx), Fx_Mul(FORM_WING_Y, mx)),
            V2_Make(Fx_Mul(FORM_WING_X, mx), -Fx_Mul(FORM_WING_Y, mx)),
            V2_Make(Fx_Mul(FORM_BACK_X, mx), Fx_Mul(FORM_BACK_Y, mx)),
            V2_Make(Fx_Mul(FORM_BACK_X, mx), -Fx_Mul(FORM_BACK_Y, mx)),
        };
        int next = 1;
        for (int i = first; i < first + TEAM_SIZE; i++) {
            Skater *s = &g->sk[i];
            s->pos = i == centre ? spots[0] : spots[next++];
            s->face = V2_Make(t == 0 ? FX_ONE : -FX_ONE, 0);
            ClearSkater(s);
        }
        g->falseStart[t] = 0;
    }
    ResetPuck(&g->puck);
    ResetGoalies(g);
    g->dropAt = DROP_MIN + (int32_t)Rng_Range(&g->rng, DROP_RAND);
    for (int t = 0; t < 2; t++) g->aiFaceoff[t] = (int16_t)Ai_FaceoffReaction(g, t);
}

/* In goal: the next town kid skates in (never the same one twice running),
 * with his build and signature move, and the shooters sharpen as it goes. */
static void PickShooter(Game *g) {
    int kids = RIVAL_COUNT * TEAM_SIZE, last = g->soShooter;
    int k;
    if (last >= 0 && last < kids) {
        k = (int)Rng_Range(&g->rng, (uint32_t)(kids - 1));
        if (k >= last) k++;
    } else {
        k = (int)Rng_Range(&g->rng, (uint32_t)kids);
    }
    g->soShooter = (int8_t)k;
    Skater *s = &g->sk[0];
    s->build = (uint8_t)Game_RosterBuild(k % TEAM_SIZE); /* rosters run in build order */
    uint8_t tr = Team_Rival(k / TEAM_SIZE)->traits[k % TEAM_SIZE];
    s->trait = tr < TRAIT_COUNT ? tr : TRAIT_NONE;
    int attempt = g->soAttempts + 1;
    g->setup.teamLevel[0] = (uint8_t)(attempt <= 4 ? DIFF_EASY : attempt <= 10 ? DIFF_NORMAL : DIFF_HARD);
}

/* A shootout attempt: the shooter at centre ice with the puck, the goalie set. */
static void EnterShootoutReady(Game *g) {
    g->phase = PH_SO_READY;
    g->phaseTicks = 0;
    g->soShot = 0;
    if (Game_KeeperShootout(g)) PickShooter(g);
    Skater *s = &g->sk[0];
    s->pos = V2_Make(FX_INT(-40), 0);
    s->face = V2_Make(FX_ONE, 0);
    ClearSkater(s);
    ResetPuck(&g->puck);
    g->puck.carrier = 0;
    g->puck.lastTouch = 0;
    g->puck.pos = Game_StickPoint(s);
    ResetGoalies(g);
}

/* A drill is the same for everyone, since its board compares scores: one
 * player on a quick skater, plain line-ups, no weather, no snow. */
static void DrillSetup(GameSetup *s) {
    s->venue = (uint8_t)Game_DrillVenue(s->drill);
    s->twist = TWIST_NONE;
    s->periods = 1;
    s->goalsToWin = 0;
    for (int t = 0; t < 2; t++) {
        s->goalieBy[t] = 0;
        s->goalieStyle[t] = GOALIE_BUTTERFLY;
        s->lean[t] = (AiLean){0, 0, 0, 0};
        for (int k = 0; k < TEAM_SIZE; k++) {
            s->build[t][k] = (uint8_t)Game_RosterBuild(k);
            s->trait[t][k] = TRAIT_NONE;
        }
    }
    s->teamLevel[0] = DIFF_NORMAL;
    s->teamLevel[1] = DIFF_EASY; /* keep-away's chasers and the one-timers' goalie start gentle */
    for (int p = 0; p < MAX_PLAYERS; p++) s->slotTeam[p] = p == 0 ? 0 : -1;
}

/* Players in goal (goalieBy) take their nets, where there are goalies; a
 * slot named by both teams goes to the first. */
static void SeatGoalies(Game *g) {
    GameSetup *s = &g->setup;
    for (int t = 0; t < 2; t++) {
        int p = s->goalieBy[t] - 1;
        if (p < 0) continue;
        if (!g->gk[t].present || (t == 1 && g->gk[0].player == p)) {
            s->goalieBy[t] = 0; /* on the pond (or taken), the slot skates as usual */
            continue;
        }
        g->gk[t].player = (int8_t)p;
        s->slotTeam[p] = (int8_t)t;
    }
}

static void DrillInit(Game *g);

/* Snow over a period of `ticks`: exactly 0.7 by its end, falling evenly. In
 * 1/65536ths of the smallest step, so none is lost or gained rounding. */
static uint32_t SnowRate(int32_t ticks) { return ticks > 0 ? (uint32_t)(((int64_t)FX_RATIO(7, 10) << 16) / ticks) : 0; }

void Game_Init(Game *g, const GameSetup *setup) {
    memset(g, 0, sizeof(*g)); /* padding too: the state is copied and compared whole */
    g->setup = *setup;
    GameSetup *s = &g->setup;
    if (s->periodSeconds < 30) s->periodSeconds = 30;
    if (s->periodSeconds > 600) s->periodSeconds = 600;
    if (s->periods < 1) s->periods = 1;
    if (s->periods > 3) s->periods = 3;
    if (s->venue >= VENUE_COUNT) s->venue = VENUE_POND;
    if (s->mode > MODE_DRILL) s->mode = MODE_MATCH;
    if (s->drill >= DRILL_COUNT || s->mode != MODE_DRILL) s->drill = DRILL_NONE;
    if (s->mode == MODE_DRILL && s->drill == DRILL_NONE) s->mode = MODE_MATCH;
    if (s->goalsToWin > 9) s->goalsToWin = 9;
    if (s->mode != MODE_MATCH) s->goalsToWin = 0;
    for (int t = 0; t < 2; t++) if (s->goalieBy[t] > MAX_PLAYERS) s->goalieBy[t] = 0;
    if (s->mode == MODE_DRILL) DrillSetup(s);
    if (s->goalsToWin > 0) s->periods = 1;
    if (s->twist >= TWIST_COUNT) s->twist = TWIST_NONE;
    if (s->mode == MODE_SHOOTOUT && s->venue == VENUE_POND) s->venue = VENUE_RINK; /* a shootout needs a goalie */
    for (int t = 0; t < 2; t++) {
        if (s->teamLevel[t] >= DIFF_COUNT) s->teamLevel[t] = DIFF_NORMAL;
        if (s->goalieStyle[t] >= GOALIE_STYLE_COUNT) s->goalieStyle[t] = GOALIE_BUTTERFLY;
    }
    Game_IceFor(s->venue, s->twist, &g->ice);
    Rng_Seed(&g->rng, s->seed);
    for (int i = 0; i < SKATERS; i++) {
        Skater *k = &g->sk[i];
        k->team = (uint8_t)Game_TeamOf(i);
        uint8_t b = s->build[k->team][i % TEAM_SIZE];
        k->build = b < BUILD_COUNT ? b : BUILD_BALANCED;
        uint8_t tr = s->trait[k->team][i % TEAM_SIZE];
        k->trait = tr < TRAIT_COUNT ? tr : TRAIT_NONE;
        k->player = -1;
        k->benched = s->mode == MODE_SHOOTOUT && i != 0;
    }
    for (int t = 0; t < 2; t++) {
        g->gk[t].present = g->ice.goalies && (s->mode == MODE_MATCH || t == 1);
        g->gk[t].style = s->goalieStyle[t];
        g->gk[t].player = -1; /* the computer's, unless a player takes it below */
    }
    for (int p = 0; p < MAX_PLAYERS; p++) g->slotSkater[p] = -1;
    if (s->mode == MODE_SHOOTOUT) {
        /* the shooter is the first player, if there is one; In goal, a
         * player is the goalie instead and the town's kids shoot */
        int keeper = s->goalieBy[1] - 1;
        s->goalieBy[0] = 0;
        for (int p = 0; p < MAX_PLAYERS; p++) s->slotTeam[p] = -1;
        if (keeper >= 0) {
            s->slotTeam[keeper] = 1;
            g->gk[1].player = (int8_t)keeper;
        } else if (setup->slotTeam[0] >= 0) {
            s->slotTeam[0] = 0;
            g->sk[0].player = 0;
            g->slotSkater[0] = 0;
        }
    } else if (s->mode == MODE_DRILL) {
        g->sk[0].player = 0;
        g->slotSkater[0] = 0;
    } else {
        SeatGoalies(g);
        for (int p = 0; p < MAX_PLAYERS; p++) {
            if (Game_GoalieTeamOf(g, p) >= 0) continue; /* in goal, not on skates */
            int team = s->slotTeam[p];
            if (team == 0 || team == 1) Game_JoinPlayer(g, p, team);
            else s->slotTeam[p] = -1;
        }
    }
    if (s->twist == TWIST_WIND) {
        V2 dir = Fx_DirVector((uint8_t)(1 + 4 * Rng_Range(&g->rng, 8))); /* one of eight ways */
        g->wind = V2_Scale(dir, WIND_PUSH);
    }
    g->events = 0;
    g->period = 1;
    g->clock = s->periodSeconds * TICK_HZ;
    g->snowPerTick = g->ice.snow ? SnowRate(g->clock) : 0;
    if (s->goalsToWin > 0) {
        /* first to N: no clock, and the snow piles up as over a three-minute period */
        g->clock = 0;
        g->snowPerTick = g->ice.snow ? SnowRate(FIRST_TO_SNOW) : 0;
    }
    if (s->twist == TWIST_BLIZZARD) g->snowPerTick = (uint32_t)((uint64_t)g->snowPerTick * 22 / 10);
    g->lastGoalTeam = g->lastScorer = g->lastAssist = -1;
    for (int t = 0; t < 2; t++)
        g->credit.firstGoal[t] = g->credit.firstOneTimer[t] = g->credit.firstSlap[t] = g->credit.firstOwnHalf[t] = g->credit.firstHit[t] = -1;
    g->winner = -1;
    g->soShooter = -1;
    if (s->mode == MODE_DRILL) DrillInit(g);
    else if (s->mode == MODE_SHOOTOUT) EnterShootoutReady(g);
    else EnterFaceoff(g);
}

static void KeeperWhistle(Game *g);

bool Game_JoinPlayer(Game *g, int slot, int team) {
    if (slot < 0 || slot >= MAX_PLAYERS || (team != 0 && team != 1)) return false;
    if (g->setup.mode != MODE_MATCH) return false;
    if (g->slotSkater[slot] >= 0 || Game_GoalieTeamOf(g, slot) >= 0) Game_LeavePlayer(g, slot); /* a goalie leaves his net to skate */
    int best = -1;
    int64_t bestD = 0;
    for (int i = team * TEAM_SIZE; i < (team + 1) * TEAM_SIZE; i++) {
        if (g->sk[i].player >= 0 || g->sk[i].benched) continue;
        int64_t d = V2_Len2(V2_Sub(g->sk[i].pos, g->puck.pos));
        if (best < 0 || d < bestD) { best = i; bestD = d; }
    }
    if (best < 0) return false;
    g->setup.slotTeam[slot] = (int8_t)team;
    g->sk[best].player = (int8_t)slot;
    g->slotSkater[slot] = (int8_t)best;
    return true;
}

bool Game_LeavePlayer(Game *g, int slot) {
    int t = Game_GoalieTeamOf(g, slot);
    if (t >= 0) {
        /* the computer takes the net back; a puck he was holding gets its whistle */
        Goalie *k = &g->gk[t];
        if (k->hold > 0 && g->phase == PH_PLAY && g->setup.mode == MODE_MATCH) KeeperWhistle(g);
        k->player = -1;
        k->down = 0;
        k->poke = 0;
        g->setup.goalieBy[t] = 0;
        g->setup.slotTeam[slot] = -1;
        return true;
    }
    if (slot < 0 || slot >= MAX_PLAYERS || g->slotSkater[slot] < 0) return false;
    g->sk[g->slotSkater[slot]].player = -1;
    g->slotSkater[slot] = -1;
    g->setup.slotTeam[slot] = -1;
    return true;
}

/* ------------------------------------------------------------ the puck */

/* In a drill the drill decides what a puck in a net or a save means (see
 * "the skills drills" below), and between tries the puck is out of play. */
static bool DrillPuckOut(const Game *g);
static void DrillInNet(Game *g, int net, fx crossY);
static void DrillSaved(Game *g);

static void Release(Game *g, int i, V2 vel, uint8_t flight) {
    Puck *p = &g->puck;
    p->carrier = -1;
    p->vel = vel;
    p->flight = flight;
    p->age = 0;
    p->oneTimer = 0;
    p->slap = 0;
    p->shotX = 0;
    p->passTo = -1;
    g->sk[i].noPickup = RELEASE_NO_PICKUP;
    g->sk[i].charge = 0;
}

/* Which side of the net a shot went for: 0 upper post, 1 middle, 2 lower post. */
static int ShotSide(fx ty) { return ty < FX_INT(-10) ? 0 : ty > FX_INT(10) ? 2 : 1; }

/* A shot. charge 0 is a wrist shot (or a one-timer), more is a slapshot. */
static void Shoot(Game *g, int i, V2 aim, bool oneTimer, int charge) {
    Skater *s = &g->sk[i];
    Puck *p = &g->puck;
    if (V2_IsZero(aim)) aim = s->face;
    fx speed = kBuild[s->build].shotSpeed;
    int spread = kBuild[s->build].scatter;
    bool slap = charge >= CHARGE_MIN;
    if (slap) {
        int c = charge > CHARGE_FULL ? CHARGE_FULL : charge;
        speed += Fx_Mul(speed, FX_RATIO(60, 100) * c / CHARGE_FULL);
        spread += spread * 8 * c / (10 * CHARGE_FULL);
        if (s->trait == TRAIT_CANNON) speed = Fx_Mul(speed, FX_RATIO(125, 100));
    } else if (s->trait == TRAIT_CANNON) {
        speed = Fx_Mul(speed, FX_RATIO(112, 100));
    }
    if (oneTimer) speed = Fx_Mul(speed, g->ice.slapshots ? SLAP_ONE_TIMER_BOOST : ONE_TIMER_BOOST);
    if (s->trait == TRAIT_SNIPER) spread /= 2;

    int sign = AttackSign(s->team);
    fx gx = sign > 0 ? g->ice.goalX : -g->ice.goalX;
    V2 toNet = V2_Sub(V2_Make(gx, 0), p->pos);
    fx dist = V2_Len(toNet);
    bool inFront = Fx_Mul(p->pos.x, sign * FX_ONE) < g->ice.goalX - FX_INT(4);
    fx ty = 0;
    if (inFront && V2_Dot(aim, V2_Norm(toNet)) > FX_RATIO(766, 1000) && Fx_Abs(aim.x) > FX_RATIO(3, 10)) {
        /* aimed anywhere near the net: it goes for the mouth, where the aim
         * line meets the goal line, inside the posts, plus some spread */
        fx inside = g->ice.netHalfW - FX_INT(7);
        ty = p->pos.y + Fx_Mul(aim.y, Fx_Div(gx - p->pos.x, aim.x));
        ty = Fx_Clamp(ty, -inside, inside);
        spread += dist / FX_INT(40);
        if (s->player < 0) spread += Ai_ShotScatter(g->setup.teamLevel[s->team]);
        if (oneTimer) spread /= 2;
        if (g->setup.mode == MODE_DRILL && g->setup.drill == DRILL_CANS && spread > 3) spread = 3; /* inside a can's window: aim decides it */
        if (spread > 0) ty += FX_INT((int)Rng_Range(&g->rng, (uint32_t)(2 * spread + 1)) - spread);
        aim = V2_Norm(V2_Sub(V2_Make(gx, ty), p->pos));
    }
    if (s->player >= 0) {
        Habits *h = &g->habits[s->player];
        h->shots++;
        h->sideShots[ShotSide(ty)]++;
        h->shotDistance += dist / FX_ONE;
    }
    if (g->setup.mode == MODE_SHOOTOUT) {
        g->soLastSide = (int8_t)(ShotSide(ty) - 1);
        g->soShot = 1; /* his one shot of the try */
    }
    Release(g, i, V2_Scale(aim, speed), FLIGHT_SHOT);
    p->oneTimer = oneTimer ? 1 : 0;
    p->slap = slap ? 1 : 0;
    p->shotX = (int16_t)(p->pos.x / FX_ONE);
    s->actCool = SHOT_COOL;
    s->shots++;
    s->flags |= SKF_SHOT;
    g->events |= EV_SHOT | (oneTimer ? EV_ONE_TIMER : 0) | (slap ? EV_SLAPSHOT : 0);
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

static void Pass(Game *g, int i, V2 aim) {
    Skater *s = &g->sk[i];
    if (V2_IsZero(aim)) aim = s->face;
    int first = s->team * TEAM_SIZE, best = -1;
    fx bestScore = 0;
    for (int j = first; j < first + TEAM_SIZE; j++) {
        if (j == i || g->sk[j].benched) continue;
        V2 v = V2_Sub(g->sk[j].pos, s->pos);
        fx d = V2_Len(v);
        /* down on the ice, or not allowed the puck again until after it would arrive: no use passing to him */
        if (g->sk[j].stun > 0 || g->sk[j].noPickup > (int)(Fx_Div(d, PASS_SPEED) >> 16)) continue;
        if (ThroughOwnMouth(g, s->team, g->puck.pos, g->sk[j].pos)) continue; /* not across your own open net */
        fx align = V2_Dot(V2_Norm(v), aim);
        fx score = 2 * align - Fx_Div(d, FX_INT(300));
        if (g->sk[j].player >= 0) score += FX_RATIO(1, 4);
        if (align < FX_RATIO(-2, 10)) score -= FX_RATIO(3, 2);
        if (best < 0 || score > bestScore) { best = j; bestScore = score; }
    }
    if (best < 0) return;
    Skater *to = &g->sk[best];
    fx speed = s->trait == TRAIT_PLAYMAKER ? Fx_Mul(PASS_SPEED, FX_RATIO(115, 100)) : PASS_SPEED;
    fx d = V2_Dist(to->pos, g->puck.pos);
    fx lead = Fx_Min(Fx_Div(d, speed), FX_INT(40));
    V2 target = V2_Add(to->pos, V2_Scale(to->vel, lead));
    V2 dir = V2_Norm(V2_Sub(target, g->puck.pos));
    if (V2_IsZero(dir)) dir = aim;
    Release(g, i, V2_Scale(dir, speed), FLIGHT_PASS);
    g->puck.passTo = (int8_t)best;
    s->actCool = PASS_COOL;
    s->flags |= SKF_PASSED;
    if (s->player >= 0) g->habits[s->player].passes++;
    g->events |= EV_PASS;
}

static void Pickup(Game *g, int i) {
    Puck *p = &g->puck;
    Skater *s = &g->sk[i];
    bool fromPass = p->flight == FLIGHT_PASS && p->passTo == i;
    if (p->lastTouch >= 0 && p->lastTouch != i && Game_TeamOf(p->lastTouch) == s->team) p->prevTouch = p->lastTouch;
    else if (p->lastTouch < 0 || Game_TeamOf(p->lastTouch) != s->team) p->prevTouch = -1;
    p->lastTouch = (int8_t)i;
    p->carrier = (int8_t)i;
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
    p->age = 0;
    p->slap = 0;  /* whatever shot it was is over: it's on a stick now */
    p->oneTimer = 0;
    p->shotX = 0;
    p->savedBy = -1;
    p->vel = s->vel;
    g->events |= EV_PICKUP;

    if (s->player < 0 && HumansOnTeam(g, s->team) == 1 && g->setup.mode == MODE_MATCH) {
        for (int slot = 0; slot < MAX_PLAYERS; slot++) {
            int k = g->slotSkater[slot];
            if (k >= 0 && Game_TeamOf(k) == s->team) { GiveControl(g, slot, i); break; }
        }
    }
    if (fromPass && s->shootBuf > 0) {
        /* straight off the pass, for the side of the net the goalie is
         * leaving (the middle on a pond, where there's no goalie) */
        int sign = AttackSign(s->team);
        fx gx = sign > 0 ? g->ice.goalX : -g->ice.goalX, ty = 0;
        const Goalie *k = &g->gk[1 - s->team];
        if (k->present) ty = Fx_Mul(g->ice.netHalfW - FX_INT(8), k->pos.y > 0 ? -FX_ONE : FX_ONE);
        V2 aim = V2_Norm(V2_Sub(V2_Make(gx, ty), p->pos));
        s->shootBuf = 0;
        Shoot(g, i, aim, true, 0);
    }
}

/* The records (stats, the scrapbook, the notice board): how a goal went
 * in, and how far behind each side has been. */
/* One more for a player's own tally, and the team's first of a kind. */
static void Credit(uint16_t counts[MAX_PLAYERS], int8_t first[2], const Game *g, int skater) {
    int team = Game_TeamOf(skater), slot = g->sk[skater].player;
    if (slot >= 0 && slot < MAX_PLAYERS && counts && counts[slot] < 65535) counts[slot]++;
    if (first && first[team] < 0) first[team] = (int8_t)skater;
}

static void CountGoal(Game *g, int team, int scorer) {
    const Puck *p = &g->puck;
    Credits *cr = &g->credit;
    if (scorer >= 0) Credit(cr->goals, cr->firstGoal, g, scorer);
    if (scorer >= 0 && p->carrier < 0) {
        /* off a shot, not tucked in on the stick */
        Skater *s = &g->sk[scorer];
        if (p->oneTimer) {
            s->oneTimerGoals++;
            Credit(cr->oneTimers, cr->firstOneTimer, g, scorer);
        } else if (p->slap) {
            s->slapGoals++;
            g->slapGoals[team]++;
            Credit(cr->slaps, cr->firstSlap, g, scorer);
        }
        /* shotX is cleared when anyone else touches the puck, so this was his
         * shot all the way, from his own side of centre ice (team 0 defends x < 0) */
        if (p->shotX * (team == 0 ? -1 : 1) > 0) {
            g->ownHalfGoals[team]++;
            Credit(cr->ownHalf, cr->firstOwnHalf, g, scorer);
        }
    }
    for (int t = 0; t < 2; t++) {
        int behind = g->score[1 - t] - g->score[t];
        if (behind > g->maxDeficit[t]) g->maxDeficit[t] = (int16_t)behind;
    }
}

static void ShootoutMiss(Game *g);

static void Goal(Game *g, int scoringTeam) {
    Puck *p = &g->puck;
    if (g->setup.mode == MODE_SHOOTOUT && scoringTeam != 0) {
        /* into his own empty net: that's no goal, it's a miss */
        p->carrier = -1;
        p->vel = V2_Make(0, 0);
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
        ShootoutMiss(g);
        return;
    }
    g->score[scoringTeam]++;
    g->lastGoalTeam = (int8_t)scoringTeam;
    int scorer = p->lastTouch >= 0 && Game_TeamOf(p->lastTouch) == scoringTeam ? p->lastTouch : -1;
    int assist = scorer >= 0 && p->prevTouch >= 0 && p->prevTouch != scorer && Game_TeamOf(p->prevTouch) == scoringTeam ? p->prevTouch : -1;
    g->lastScorer = (int8_t)scorer;
    g->lastAssist = (int8_t)assist;
    if (scorer >= 0) g->sk[scorer].goals++;
    if (assist >= 0) g->sk[assist].assists++;
    if (p->oneTimer) g->oneTimerGoals[scoringTeam]++;
    CountGoal(g, scoringTeam, scorer);
    p->carrier = -1;
    p->vel = V2_Scale(p->vel, FX_RATIO(15, 100));
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
    g->events |= EV_GOAL;
    g->phaseTicks = 0;
    if (g->setup.mode == MODE_SHOOTOUT) {
        g->soStreak++;
        if (g->soStreak > g->soBestStreak) g->soBestStreak = g->soStreak;
        Goalie *k = &g->gk[1];
        if (k->player < 0) {
            k->lean = (int16_t)(k->lean + 4 * g->soLastSide); /* he remembers where you beat him */
            if (k->lean > 12) k->lean = 12;
            if (k->lean < -12) k->lean = -12;
        }
        g->phase = PH_SO_RESULT;
    } else {
        g->phase = PH_GOAL;
    }
}

static void ShootoutMiss(Game *g);

/* The goalie has it: a whistle and a faceoff (or the end of a shootout try).
 * A player's goalie keeps it instead, and play waits on him. */
static void Freeze(Game *g, int team) {
    Puck *p = &g->puck;
    Goalie *k = &g->gk[team];
    p->carrier = -1;
    p->vel = V2_Make(0, 0);
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
    p->heldBy = (int8_t)team;
    p->slap = 0;
    p->shotX = 0;
    int inward = team == 0 ? 1 : -1;
    p->pos = V2_Add(k->pos, V2_Make(FX_INT(6) * inward, 0));
    k->hold = 1;
    bool theirs = p->lastTouch >= 0 && Game_TeamOf(p->lastTouch) != team;
    if (theirs && p->savedBy != team) k->saves++; /* a teammate's soft puck back to him isn't a save */
    p->savedBy = (int8_t)team;
    if (g->setup.mode == MODE_DRILL) {
        g->events |= EV_SAVE;
        DrillSaved(g); /* the try is over at once, no whistle */
        return;
    }
    if (g->setup.mode == MODE_MATCH) {
        /* no whistle: he holds it, and his team gets it back from his glove
         * (a player's goalie plays it out himself; the computer's waits for
         * his team to ask, or for his own count to run out) */
        k->againstTicks = 0;
        k->outAt = 0;
        if (k->player < 0) {
            bool humans = HumansOnTeam(g, team) > 0;
            k->outAt = (int16_t)(humans ? GOALIE_HOLD_MAX : Ai_GoalieHold(g, team));
        }
        g->events |= EV_SAVE;
        return;
    }
    g->events |= EV_FREEZE | EV_SAVE;
    g->phaseTicks = 0;
    if (g->setup.mode == MODE_SHOOTOUT) {
        ShootoutMiss(g); /* a save he holds on to is a miss like any other */
        g->phase = PH_SO_RESULT;
    } else {
        g->phase = PH_STOPPAGE;
    }
}

static void ShootoutMiss(Game *g) {
    if (g->setup.mode != MODE_SHOOTOUT || g->phase != PH_PLAY) return;
    g->soMisses++;
    g->soStreak = 0;
    Goalie *k = &g->gk[1];
    if (k->player < 0) {
        k->lean = (int16_t)(k->lean + 2 * g->soLastSide); /* and where you like to shoot */
        if (k->lean > 12) k->lean = 12;
        if (k->lean < -12) k->lean = -12;
    }
    g->events |= EV_SO_MISS;
    g->phase = PH_SO_RESULT;
    g->phaseTicks = 0;
}

/* A loose puck meets a goalie: a fast one rebounds, a slow one is held. */
static bool GoalieCollide(Game *g) {
    Puck *p = &g->puck;
    bool out = DrillPuckOut(g);
    for (int t = 0; t < 2; t++) {
        Goalie *k = &g->gk[t];
        if (!k->present || k->hold > 0) continue;
        if (p->flight == FLIGHT_PASS && p->lastTouch < 0 && p->age < KEEPER_REGRAB) continue; /* his own pass out */
        fx reach = Reach(k) + PUCK_R;
        if (!V2_Within(p->pos, k->pos, reach)) continue;
        V2 n = V2_Norm(V2_Sub(p->pos, k->pos));
        if (V2_IsZero(n)) n = V2_Make(t == 0 ? FX_ONE : -FX_ONE, 0);
        if (out) {
            /* a drill's puck out of play just stops against him */
            p->pos = V2_Add(k->pos, V2_Scale(n, reach));
            p->vel = V2_Make(0, 0);
            return true;
        }
        fx speed = V2_Len(p->vel);
        bool shot = p->flight == FLIGHT_SHOT;
        if (speed < REBOUND_SPEED) {
            Freeze(g, t);
            return true;
        }
        fx vn = V2_Dot(p->vel, n);
        if (vn < 0) p->vel = V2_Sub(p->vel, V2_Scale(n, vn + Fx_Mul(vn, FX_RATIO(35, 100)))); /* back out off him, a third of the speed */
        V2 side = V2_Perp(n);
        fx jitter = FX_INT((int)Rng_Range(&g->rng, 5) - 2) / 2;
        p->vel = V2_Add(V2_Scale(p->vel, FX_RATIO(6, 10)), V2_Scale(side, jitter));
        p->pos = V2_Add(k->pos, V2_Scale(n, reach));
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
        p->shotX = 0; /* off the goalie: not one clean shot any more */
        k->recover = GOALIE_RECOVER;
        if (shot && p->savedBy != t) { k->saves++; g->events |= EV_SAVE; } /* one save a shot */
        else if (!shot) g->events |= EV_BLOCK;
        if (shot) p->savedBy = (int8_t)t;
        if (g->setup.mode == MODE_SHOOTOUT) ShootoutMiss(g);
        if (g->setup.mode == MODE_DRILL) DrillSaved(g);
        return true;
    }
    return false;
}

/* The nets, for a puck that moved from prev to p->pos this sub-step. Each net
 * is a box behind its goal line, open at the front; anything that gets into
 * it except through the mouth is pushed back out of the side it came in by.
 * True if that was a goal. */
static bool NetCollide(Game *g, V2 prev) {
    Puck *p = &g->puck;
    fx NW = g->ice.netHalfW, ND = g->ice.netDepth;
    for (int net = 0; net < 2; net++) {
        fx out = net == 0 ? -FX_ONE : FX_ONE;
        fx gx = net == 0 ? -g->ice.goalX : g->ice.goalX;
        fx lx = Fx_Mul(p->pos.x - gx, out), ly = p->pos.y;
        fx plx = Fx_Mul(prev.x - gx, out), ply = prev.y;
        fx r = PUCK_R;
        if (lx < -r || lx > ND + r || Fx_Abs(ly) > NW + r) continue;
        if (lx < 0 && Fx_Abs(ly) < NW - r) continue; /* in front of the open mouth */
        bool wasInside = plx >= 0 && plx <= ND && Fx_Abs(ply) < NW - r;
        if (wasInside) {
            p->pos.x = gx + Fx_Mul(Fx_Clamp(lx, 0, ND - r), out);
            p->pos.y = Fx_Clamp(ly, -(NW - r), NW - r);
            p->vel = V2_Make(0, 0);
            return false;
        }
        if (plx < 0 && lx >= 0 && Fx_Abs(ly) < NW - r && Fx_Abs(ply) < NW - r) {
            if (g->setup.mode == MODE_DRILL) {
                /* where it crossed the goal line, for the tin cans */
                DrillInNet(g, net, ply + Fx_Mul(ly - ply, Fx_Div(-plx, lx - plx)));
                return true;
            }
            Goal(g, net == 0 ? 1 : 0); /* the left net is team 0's, so team 1 scored */
            return true;
        }
        if (plx > ND + r - FX_ONE) {
            p->pos.x = gx + Fx_Mul(ND + r, out);
            p->vel.x = -Fx_Mul(p->vel.x, NET_BOUNCE);
            g->events |= EV_NET;
        } else if (Fx_Abs(ply) >= NW + r - FX_ONE && plx >= -r + FX_ONE) {
            fx side = ply < 0 ? -FX_ONE : FX_ONE;
            p->pos.y = Fx_Mul(NW + r, side);
            p->vel.y = -Fx_Mul(p->vel.y, NET_BOUNCE);
            g->events |= EV_NET;
        } else {
            p->pos.x = gx - Fx_Mul(r, out);
            p->vel.x = -Fx_Mul(p->vel.x, POST_BOUNCE);
            g->events |= EV_POST;
        }
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
    }
    return false;
}

/* The edge of the ice: a snowbank buries a hard puck, boards bounce it. */
static bool EdgeCollide(Game *g) {
    Puck *p = &g->puck;
    if (Game_OnIce(g, p->pos, PUCK_R)) return false;
    V2 c = InnerPoint(g, p->pos);
    V2 n = V2_Norm(V2_Sub(p->pos, c));
    if (V2_IsZero(n)) n = V2_Make(0, FX_ONE);
    p->pos = V2_Add(c, V2_Scale(n, g->ice.r - PUCK_R));
    fx vn = V2_Dot(p->vel, n);
    if (!g->ice.boards && vn > BURY_SPEED) {
        p->vel = V2_Make(0, 0);
        p->buried = BURY_TICKS;
        p->carrier = -1;
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
        g->events |= EV_BANK;
        if (g->buries < 30000) g->buries++;
        if (p->lastTouch >= 0 && g->credit.buries[Game_TeamOf(p->lastTouch)] < 30000) g->credit.buries[Game_TeamOf(p->lastTouch)]++;
        return true;
    }
    if (vn > 0) {
        fx bounce = g->ice.boards ? BOARD_BOUNCE : BANK_BOUNCE;
        p->vel = V2_Sub(p->vel, V2_Scale(n, vn + Fx_Mul(vn, bounce)));
        p->vel = V2_Scale(p->vel, g->ice.boards ? FX_RATIO(95, 100) : FX_RATIO(90, 100));
        if (vn > FX_RATIO(1, 2)) g->events |= g->ice.boards ? EV_BOARDS : EV_BANK_SOFT;
    }
    return false;
}

static bool BodyBlock(Game *g) {
    Puck *p = &g->puck;
    if (p->flight == FLIGHT_NONE || p->lastTouch < 0) return false;
    int shooterTeam = Game_TeamOf(p->lastTouch);
    for (int i = 0; i < SKATERS; i++) {
        Skater *s = &g->sk[i];
        if (s->team == shooterTeam || s->stun > 0 || s->benched) continue;
        fx reach = SKATER_R + PUCK_R + (s->trait == TRAIT_WALL ? FX_INT(4) : 0);
        if (!V2_Within(p->pos, s->pos, reach)) continue;
        V2 n = V2_Norm(V2_Sub(p->pos, s->pos));
        if (V2_IsZero(n)) n = V2_Neg(V2_Norm(p->vel));
        fx vn = V2_Dot(p->vel, n);
        if (vn < 0) p->vel = V2_Sub(p->vel, V2_Scale(n, vn + Fx_Mul(vn, FX_RATIO(3, 10)))); /* off him, not on through */
        p->vel = V2_Scale(p->vel, FX_RATIO(4, 10));
        p->pos = V2_Add(s->pos, V2_Scale(n, reach));
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
        p->shotX = 0; /* someone else touched it */
        g->events |= EV_BLOCK;
        return true;
    }
    return false;
}

static bool TryPickup(Game *g) {
    Puck *p = &g->puck;
    if (DrillPuckOut(g)) return false; /* between a drill's tries nobody takes it */
    int best = -1;
    int64_t bestD = 0;
    for (int i = 0; i < SKATERS; i++) {
        Skater *s = &g->sk[i];
        if (s->stun > 0 || s->noPickup > 0 || s->benched) continue;
        if (g->setup.mode == MODE_DRILL && g->setup.drill == DRILL_ONETIMER && i == 1) continue; /* the feeder only ever has it from the drill */
        if (p->flight == FLIGHT_SHOT && p->lastTouch >= 0 && Game_TeamOf(p->lastTouch) == s->team && p->age < 30) continue;
        fx r = (p->flight == FLIGHT_PASS && p->passTo == i) ? RECEIVE_R : PICKUP_R;
        if (p->flight == FLIGHT_PASS && p->passTo == i && p->lastTouch >= 0 && g->sk[p->lastTouch].trait == TRAIT_PLAYMAKER) r += FX_INT(3);
        int64_t d = V2_Len2(V2_Sub(p->pos, Game_StickPoint(s)));
        if (d <= (int64_t)r * r && (best < 0 || d < bestD)) { best = i; bestD = d; }
    }
    if (best < 0) return false;
    Pickup(g, best);
    return true;
}

/* A carried puck sits on the blade: it can cross a goal line (a tuck-in),
 * but it can't go through a net, a goalie, or the edge of the ice. A goalie
 * can smother a puck dangled into his pads. */
static void CarryPuck(Game *g) {
    Puck *p = &g->puck;
    Skater *c = &g->sk[p->carrier];
    V2 prev = p->pos;
    p->pos = Game_StickPoint(c);
    p->vel = c->vel;
    if (c->player >= 0 && g->habits[c->player].carryTicks < 65535) g->habits[c->player].carryTicks++;
    {
        /* his own net's frame stops a puck he's carrying: an own goal takes a shot or a deflection */
        fx gx = Game_GoalLineX(g, c->team), into = c->team == 0 ? -FX_ONE : FX_ONE;
        fx past = Fx_Mul(p->pos.x - gx, into);
        if (past > -PUCK_R && past < g->ice.netDepth && Fx_Abs(p->pos.y) < g->ice.netHalfW + PUCK_R) p->pos.x = gx - Fx_Mul(PUCK_R, into);
    }
    if (NetCollide(g, prev)) return;
    for (int t = 0; t < 2; t++) {
        Goalie *k = &g->gk[t];
        if (!k->present || k->hold > 0) continue;
        fx reach = Reach(k) + PUCK_R;
        if (!V2_Within(p->pos, k->pos, reach)) continue;
        int chance = (k->style == GOALIE_POKER ? 12 : 6) + 4 * g->setup.teamLevel[t];
        if (c->team != t && (int)Rng_Range(&g->rng, 100) < chance) { Freeze(g, t); return; }
        V2 n = V2_Norm(V2_Sub(p->pos, k->pos));
        if (V2_IsZero(n)) n = V2_Make(0, FX_ONE);
        p->pos = V2_Add(k->pos, V2_Scale(n, reach));
    }
    if (!Game_OnIce(g, p->pos, PUCK_R)) p->pos = Game_ClampToIce(g, p->pos, PUCK_R);
}

static void UpdatePuck(Game *g) {
    Puck *p = &g->puck;
    if (p->heldBy >= 0) return; /* in a goalie's glove (a player's goalie: play goes on around him) */
    if (p->buried > 0) {
        if (--p->buried == 0) {
            V2 c = InnerPoint(g, p->pos);
            V2 n = V2_Norm(V2_Sub(p->pos, c));
            p->pos = V2_Add(c, V2_Scale(n, g->ice.r - FX_INT(24)));
            p->vel = V2_Scale(n, -FX_ONE);
            p->age = 0;
            g->events |= EV_DIG_OUT;
        }
        return;
    }
    if (p->carrier >= 0) {
        if (g->sk[p->carrier].stun > 0) p->carrier = -1;
        else { CarryPuck(g); return; }
    }
    if (!V2_IsZero(g->wind)) p->vel = V2_Add(p->vel, g->wind);
    fx speed = V2_Len(p->vel);
    int steps = 1 + speed / FX_INT(3);
    if (steps > 8) steps = 8;
    for (int k = 0; k < steps; k++) {
        V2 prev = p->pos;
        p->pos = V2_Add(p->pos, V2_Make(p->vel.x / steps, p->vel.y / steps));
        if (NetCollide(g, prev)) return;
        if (GoalieCollide(g)) return;
        if (EdgeCollide(g)) return;
        if (BodyBlock(g)) break;
        if (TryPickup(g)) return;
    }
    p->vel = V2_Scale(p->vel, FX_ONE - Friction(g, PUCK_FRICTION, PUCK_SNOW_FRICTION));
    /* a puck this slow has stopped (unless the wind is pushing it along) */
    if (V2_IsZero(g->wind) && V2_Len2(p->vel) < (int64_t)FX_RATIO(5, 100) * FX_RATIO(5, 100)) p->vel = V2_Make(0, 0);
    if (p->age < 30000) p->age++;
    if (p->flight == FLIGHT_PASS && p->age > 50) { p->flight = FLIGHT_NONE; p->passTo = -1; }
    if (p->flight == FLIGHT_SHOT && p->age > 70) p->flight = FLIGHT_NONE;
}

/* ------------------------------------------------------- a player in goal */

/* He asked for the whistle (or held on too long): the usual stoppage, then
 * a faceoff. The puck stays in his glove until then. */
static void KeeperWhistle(Game *g) {
    g->events |= EV_FREEZE;
    g->phase = PH_STOPPAGE;
    g->phaseTicks = 0;
}

/* A goalie plays the held puck out to skater `best` of his team. Nobody
 * gets the assist. */
static void GoaliePlayOut(Game *g, int t, int best) {
    Goalie *k = &g->gk[t];
    Puck *p = &g->puck;
    if (best < 0) return; /* nobody to pass to: keep it */
    const Skater *to = &g->sk[best];
    fx lead = Fx_Min(Fx_Div(V2_Dist(to->pos, p->pos), PASS_SPEED), FX_INT(40));
    V2 dir = V2_Norm(V2_Sub(V2_Add(to->pos, V2_Scale(to->vel, lead)), p->pos));
    if (V2_IsZero(dir)) dir = V2_Make(t == 0 ? FX_ONE : -FX_ONE, 0);
    p->vel = V2_Scale(dir, PASS_SPEED);
    p->flight = FLIGHT_PASS;
    p->passTo = (int8_t)best;
    p->carrier = -1;
    p->lastTouch = -1;
    p->prevTouch = -1;
    p->heldBy = -1;
    p->age = 0;
    p->oneTimer = 0;
    p->slap = 0;
    p->shotX = 0;
    k->hold = 0;
    k->againstTicks = 0;
    k->outAt = 0;
    g->events |= EV_PASS;
}

/* Whether a rival stands in the way of a pass from a to b (closer than
 * `margin` to the line between them). */
static bool PassLaneClear(const Game *g, int team, V2 a, V2 b, fx margin) {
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

/* The teammate a goalie plays a held puck to. `want` is a skater asked for
 * (a player who pressed Pass, or -1); `far` asks for the one furthest up the
 * ice (Shoot). Either way nobody is standing in the lane if that can be had:
 * the nearest teammate in the clear, else the nearest at all. */
static int GoalieOutlet(const Game *g, int t, int want, bool far) {
    const Puck *p = &g->puck;
    fx margin = FX_INT(14);
    if (want >= 0 && !g->sk[want].benched && g->sk[want].stun == 0 && PassLaneClear(g, t, p->pos, g->sk[want].pos, margin)) return want;
    int sign = t == 0 ? 1 : -1;
    int best = -1, any = -1;
    int64_t bestKey = 0, anyKey = 0;
    for (int j = t * TEAM_SIZE; j < (t + 1) * TEAM_SIZE; j++) {
        const Skater *s = &g->sk[j];
        if (s->benched || s->stun > 0) continue;
        int64_t key = far ? -(int64_t)Fx_Mul(s->pos.x, FX_INT(sign)) : V2_Len2(V2_Sub(s->pos, p->pos));
        if (any < 0 || key < anyKey) { any = j; anyKey = key; }
        if (!PassLaneClear(g, t, p->pos, s->pos, margin)) continue;
        if (best < 0 || key < bestKey) { best = j; bestKey = key; }
    }
    return best >= 0 ? best : any;
}

/* He plays the held puck out: to the teammate his stick points at, or the
 * nearest one when no direction is held. */
static void KeeperPassOut(Game *g, int t, V2 aim) {
    const Puck *p = &g->puck;
    int best = -1;
    fx bestScore = 0;
    int64_t bestD = 0;
    for (int j = t * TEAM_SIZE; j < (t + 1) * TEAM_SIZE; j++) {
        if (g->sk[j].benched) continue;
        V2 v = V2_Sub(g->sk[j].pos, p->pos);
        if (V2_IsZero(aim)) {
            int64_t d = V2_Len2(v);
            if (best < 0 || d < bestD) { best = j; bestD = d; }
            continue;
        }
        fx align = V2_Dot(V2_Norm(v), aim);
        fx score = 2 * align - Fx_Div(V2_Len(v), FX_INT(300));
        if (align < FX_RATIO(-2, 10)) score -= FX_RATIO(3, 2);
        if (best < 0 || score > bestScore) { best = j; bestScore = score; }
    }
    GoaliePlayOut(g, t, best);
}

/* The computer's goalie holding the puck, one tick: a player on his team
 * pressing Pass gets it (Shoot sends it up the ice to the furthest
 * teammate), and when nobody asks he plays it to the nearest teammate in
 * the clear once his count is up. */
static void GoalieHoldTick(Game *g, int t, const uint8_t press[MAX_PLAYERS]) {
    Goalie *k = &g->gk[t];
    k->vel = V2_Make(0, 0);
    if (k->againstTicks < 30000) k->againstTicks++;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        int i = g->slotSkater[p];
        if (i < 0 || Game_TeamOf(i) != t) continue;
        if (press[p] & BTN_PASS) { GoaliePlayOut(g, t, GoalieOutlet(g, t, i, false)); return; }
        if (press[p] & BTN_SHOOT) { GoaliePlayOut(g, t, GoalieOutlet(g, t, -1, true)); return; }
    }
    int limit = k->outAt > 0 ? k->outAt : GOALIE_HOLD_MAX;
    if (k->againstTicks >= limit) GoaliePlayOut(g, t, GoalieOutlet(g, t, -1, false));
}

/* A poke check: the stick jabs out, and a puck carrier close enough loses
 * it more often than not (back toward the goalie, like a skater's poke). */
static void PokeCheck(Game *g, int t) {
    Goalie *k = &g->gk[t];
    Puck *p = &g->puck;
    k->poke = POKE_TICKS;
    k->pokeCool = POKE_COOL;
    int c = p->carrier;
    if (c >= 0 && Game_TeamOf(c) != t && V2_Within(p->pos, k->pos, Reach(k) + POKE_RANGE) && (int)Rng_Range(&g->rng, 100) < POKE_PCT) {
        Skater *s = &g->sk[c];
        V2 toward = V2_Norm(V2_Sub(s->pos, k->pos));
        if (V2_IsZero(toward)) toward = V2_Make(t == 0 ? FX_ONE : -FX_ONE, 0);
        p->carrier = -1;
        p->flight = FLIGHT_NONE;
        p->passTo = -1;
        p->age = 0;
        p->slap = 0;
        p->shotX = 0;
        s->charge = 0;
        p->vel = V2_Scale(V2_Neg(toward), FX_RATIO(15, 10));
        s->noPickup = LOOSE_NO_PICKUP;
        g->events |= EV_POKE;
        if (g->setup.mode == MODE_SHOOTOUT) ShootoutMiss(g); /* a stop like any other */
        return;
    }
    g->events |= EV_WHIFF;
}

/* The box he moves in: just out from his goal line to a little past the
 * crease, and a little wider than the posts. */
static void KeeperBox(const Game *g, Goalie *k, int t) {
    int inward = t == 0 ? 1 : -1;
    fx netX = Game_GoalLineX(g, t);
    fx out = (k->pos.x - netX) * inward;
    fx in = Fx_Clamp(out, KEEPER_NEAR, KEEPER_FAR);
    if (in != out) {
        k->pos.x = netX + in * inward;
        k->vel.x = 0;
    }
    fx wide = g->ice.netHalfW + KEEPER_WIDE;
    if (Fx_Abs(k->pos.y) > wide) {
        k->pos.y = k->pos.y < 0 ? -wide : wide;
        k->vel.y = 0;
    }
}

/* A player in goal, one tick of play: the stick moves him, Shoot held
 * drops him into the butterfly, Check pokes. Holding the puck, Pass plays it
 * out and Shoot asks for the whistle. */
static void KeeperTick(Game *g, int t, const uint8_t press[MAX_PLAYERS], const PadInput in[MAX_PLAYERS]) {
    Goalie *k = &g->gk[t];
    int slot = k->player;
    uint8_t pressed = press[slot], held = in[slot].buttons;
    V2 stick = Fx_DirVector(in[slot].dir);
    if (k->poke > 0) k->poke--;
    if (k->pokeCool > 0) k->pokeCool--;
    if (k->hold > 0) {
        k->vel = V2_Make(0, 0);
        k->down = 0;
        if (k->againstTicks < 30000) k->againstTicks++;
        if (pressed & BTN_PASS) KeeperPassOut(g, t, stick);
        else if ((pressed & BTN_SHOOT) || k->againstTicks >= KEEPER_HOLD_MAX) KeeperWhistle(g);
        return;
    }
    k->down = (held & BTN_SHOOT) ? 1 : 0;
    if ((pressed & BTN_CHECK) && k->pokeCool == 0) {
        PokeCheck(g, t);
        if (g->phase != PH_PLAY) return;
    }
    V2 want = V2_Scale(stick, k->down ? KEEPER_DOWN_SPEED : KEEPER_SPEED);
    k->vel = V2_Add(k->vel, V2_Scale(V2_Sub(want, k->vel), KEEPER_EASE));
    k->pos = V2_Add(k->pos, k->vel);
    KeeperBox(g, k, t);
}

/* --------------------------------------------------------------- skaters */

static void Switch(Game *g, int i) {
    Skater *s = &g->sk[i];
    if (s->player < 0 || g->setup.mode == MODE_DRILL) return; /* a drill's player stays on his skater */
    int best = -1;
    int64_t bestD = 0;
    for (int j = s->team * TEAM_SIZE; j < (s->team + 1) * TEAM_SIZE; j++) {
        if (j == i || g->sk[j].player >= 0 || g->sk[j].benched) continue;
        int64_t d = V2_Len2(V2_Sub(g->sk[j].pos, g->puck.pos));
        if (best < 0 || d < bestD) { best = j; bestD = d; }
    }
    if (best >= 0) GiveControl(g, s->player, best);
}

static void Check(Game *g, int i) {
    Skater *s = &g->sk[i];
    int c = g->puck.carrier;
    fx range = CHECK_RANGE + (s->trait == TRAIT_PEST ? FX_INT(6) : 0);
    if (c < 0 || g->sk[c].team == s->team || !V2_Within(g->sk[c].pos, Game_StickPoint(s), range)) {
        Switch(g, i);
        return;
    }
    Skater *t = &g->sk[c];
    if (s->player >= 0) g->habits[s->player].checks++;
    fx speed = V2_Len(s->vel);
    V2 toward = V2_Norm(V2_Sub(t->pos, s->pos));
    if (V2_IsZero(toward)) toward = s->face;
    bool body = speed > BODY_CHECK_SPEED && V2_Dot(V2_Norm(s->vel), toward) > FX_RATIO(1, 2);
    int chance = body ? kBuild[s->build].checkPower - kBuild[t->build].checkPower / 3 + 15 : 45;
    if (s->trait == TRAIT_PEST) chance += 20;
    if (t->trait == TRAIT_DANGLER) chance -= 15;
    if (t->trait == TRAIT_WALL) chance -= 20;
    if ((int)Rng_Range(&g->rng, 100) >= chance) {
        s->actCool = WHIFF_COOL;
        if (body) s->vel = V2_Scale(s->vel, FX_RATIO(6, 10));
        g->events |= EV_WHIFF;
        return;
    }
    Puck *p = &g->puck;
    p->carrier = -1;
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
    p->age = 0;
    t->charge = 0;
    if (body) {
        V2 side = V2_Perp(toward);
        if (Rng_Range(&g->rng, 2)) side = V2_Neg(side);
        p->vel = V2_Add(V2_Scale(t->vel, FX_RATIO(1, 2)), V2_Add(V2_Scale(toward, FX_RATIO(15, 10)), V2_Scale(side, FX_INT(2))));
        t->stun = STUN_TICKS;
        t->vel = V2_Add(V2_Scale(t->vel, FX_RATIO(1, 2)), V2_Scale(toward, FX_INT(2)));
        t->flags |= SKF_HIT;
        if (s->hits < 65535) s->hits++;
        Credit(g->credit.hits, g->credit.firstHit, g, i);
        g->events |= EV_CHECK;
    } else {
        p->vel = V2_Scale(V2_Neg(toward), FX_RATIO(15, 10));
        g->events |= EV_POKE;
    }
    t->noPickup = LOOSE_NO_PICKUP;
    s->actCool = CHECK_COOL;
    s->flags |= SKF_CHECKED;
}

/* Shoot: a tap is a wrist shot; on a rink, holding winds up a slapshot that
 * goes when you let go (where the stick points then). */
#define QUEUE_TICKS 40 /* a press made while busy keeps until he can act (the longest wait is a missed check's 36) */

static void Act(Game *g, int i, const Cmd *cmdIn) {
    Skater *s = &g->sk[i];
    if (s->stun > 0 || s->benched) { s->charge = 0; s->queued = 0; return; }
    bool has = g->puck.carrier == i;
    Cmd now = *cmdIn;
    const Cmd *cmd = &now;
    /* too soon: a player's press waits. (Not the computer's: it decides again
     * every tick, and a shot it chose earlier would go where it's skating now.) */
    if (has && s->actCool > 0 && s->player >= 0 && (now.press & (BTN_SHOOT | BTN_PASS))) {
        s->queued = (uint8_t)(now.press & (BTN_SHOOT | BTN_PASS));
        s->queuedTicks = QUEUE_TICKS;
    }
    if (!has) s->queued = 0;
    if (s->queued && s->actCool == 0 && has) {
        now.press |= s->queued;
        s->queued = 0;
    }
    bool held = (cmd->hold & BTN_SHOOT) != 0;
    if (s->charge > 0) {
        if (!has) {
            s->charge = 0;
        } else if (held) {
            if (s->charge < CHARGE_MAX) s->charge++;
            if (s->charge == CHARGE_MIN) g->events |= EV_WINDUP; /* held long enough: this one is a slapshot */
            return;
        } else {
            int c = s->charge;
            s->charge = 0;
            Shoot(g, i, cmd->move, false, c >= CHARGE_MIN ? c : 0);
            return;
        }
    }
    if (cmd->press & BTN_SHOOT) {
        if (has && s->actCool == 0) {
            if (g->ice.slapshots) {
                s->charge = 1; /* a tap let go at once is still a wrist shot */
            } else {
                Shoot(g, i, cmd->move, false, 0);
            }
            return;
        }
        if (!has) s->shootBuf = ONE_TIMER_WINDOW;
    }
    if ((cmd->press & BTN_PASS) && has && s->actCool == 0) { Pass(g, i, cmd->move); return; }
    if ((cmd->press & BTN_CHECK) && !has && s->actCool == 0) Check(g, i);
}

static void KeepOffNets(const Game *g, Skater *s) {
    for (int net = 0; net < 2; net++) {
        fx gx = net == 0 ? -g->ice.goalX : g->ice.goalX;
        fx x0 = net == 0 ? gx - g->ice.netDepth : gx, x1 = net == 0 ? gx : gx + g->ice.netDepth;
        fx r = SKATER_R, NW = g->ice.netHalfW;
        if (s->pos.x < x0 - r || s->pos.x > x1 + r || Fx_Abs(s->pos.y) > NW + r) continue;
        fx dl = s->pos.x - (x0 - r), dr = (x1 + r) - s->pos.x, dy = NW + r - Fx_Abs(s->pos.y);
        if (dy <= dl && dy <= dr) {
            fx side = s->pos.y < 0 ? -FX_ONE : FX_ONE;
            s->pos.y = Fx_Mul(NW + r, side);
            s->vel.y = 0;
        } else if (dl < dr) {
            s->pos.x = x0 - r;
            if (s->vel.x > 0) s->vel.x = 0;
        } else {
            s->pos.x = x1 + r;
            if (s->vel.x < 0) s->vel.x = 0;
        }
    }
}

static void KeepOffGoalies(const Game *g, Skater *s) {
    for (int t = 0; t < 2; t++) {
        const Goalie *k = &g->gk[t];
        if (!k->present) continue;
        fx reach = Reach(k) + SKATER_R - FX_INT(2);
        if (!V2_Within(s->pos, k->pos, reach)) continue;
        V2 n = V2_Norm(V2_Sub(s->pos, k->pos));
        if (V2_IsZero(n)) n = V2_Make(t == 0 ? FX_ONE : -FX_ONE, 0);
        s->pos = V2_Add(k->pos, V2_Scale(n, reach));
        fx vn = V2_Dot(s->vel, n);
        if (vn < 0) s->vel = V2_Sub(s->vel, V2_Scale(n, vn));
    }
}

static void Contain(const Game *g, Skater *s) {
    KeepOffNets(g, s);
    KeepOffGoalies(g, s);
    if (!Game_OnIce(g, s->pos, SKATER_R)) {
        V2 c = InnerPoint(g, s->pos);
        V2 n = V2_Norm(V2_Sub(s->pos, c));
        if (V2_IsZero(n)) n = V2_Make(0, FX_ONE);
        s->pos = V2_Add(c, V2_Scale(n, g->ice.r - SKATER_R));
        fx vn = V2_Dot(s->vel, n);
        if (vn > 0) s->vel = V2_Sub(s->vel, V2_Scale(n, vn));
    }
}

static void Move(Game *g, int i, const Cmd *cmd) {
    Skater *s = &g->sk[i];
    if (s->benched) return;
    const BuildStats *b = &kBuild[s->build];
    V2 m = s->stun > 0 ? V2_Make(0, 0) : cmd->move;
    if (V2_IsZero(m)) {
        s->vel = V2_Scale(s->vel, FX_ONE - Friction(g, ICE_FRICTION, SNOW_FRICTION));
    } else {
        fx max = b->maxSpeed;
        if (g->puck.carrier == i && s->trait != TRAIT_DANGLER) max = Fx_Mul(max, CARRY_SPEED);
        if (s->charge > 0) max = Fx_Mul(max, WINDUP_SPEED);
        if (s->player < 0) max = Fx_Mul(max, Ai_SpeedFactor(g->setup.teamLevel[s->team]));
        fx speed = V2_Len(s->vel);
        if (speed > STOP_SPEED && V2_Dot(V2_Norm(s->vel), m) < STOP_ALONG) {
            s->vel = V2_Scale(s->vel, FX_ONE - STOP_BRAKE);
            s->flags |= SKF_STOPPED;
            g->events |= EV_STOP;
        } else {
            s->vel = V2_Add(s->vel, V2_Scale(m, b->accel));
            s->vel = V2_Scale(s->vel, FX_ONE - SKATE_DRAG);
            if (V2_Len2(s->vel) > (int64_t)max * max) {
                fx len = V2_Len(s->vel);
                fx eased = Fx_Max(max, len - b->accel);
                s->vel = V2_Scale(V2_Norm(s->vel), eased);
            }
        }
        /* straight back the other way, the blend would cancel to nothing and he'd
         * never turn: turn through his side instead (a keyboard's Left after Right) */
        V2 toward = V2_Dot(s->face, m) < FX_RATIO(-99, 100) ? V2_Perp(s->face) : m;
        V2 f = V2_Norm(V2_Add(s->face, V2_Scale(toward, TURN_RATE)));
        if (!V2_IsZero(f)) s->face = f;
    }
    s->pos = V2_Add(s->pos, s->vel);
    Contain(g, s);
}

static void Bump(Game *g) {
    fx reach = 2 * SKATER_R;
    for (int i = 0; i < SKATERS; i++) {
        for (int j = i + 1; j < SKATERS; j++) {
            Skater *a = &g->sk[i], *b = &g->sk[j];
            if (a->benched || b->benched) continue;
            V2 d = V2_Sub(b->pos, a->pos);
            if (V2_Len2(d) >= (int64_t)reach * reach) continue;
            fx len = V2_Len(d);
            V2 n = len > 0 ? V2_Norm(d) : V2_Make(FX_ONE, 0);
            if (V2_IsZero(n)) n = V2_Make(FX_ONE, 0);
            V2 push = V2_Scale(n, (reach - len) / 2);
            a->pos = V2_Sub(a->pos, push);
            b->pos = V2_Add(b->pos, push);
            fx closing = V2_Dot(V2_Sub(a->vel, b->vel), n);
            if (closing > 0) {
                V2 imp = V2_Scale(n, closing / 2);
                a->vel = V2_Sub(a->vel, imp);
                b->vel = V2_Add(b->vel, imp);
            }
        }
    }
    for (int i = 0; i < SKATERS; i++) if (!g->sk[i].benched) Contain(g, &g->sk[i]);
}

static void TickTimers(Skater *s) {
    if (s->stun > 0) s->stun--;
    if (s->noPickup > 0) s->noPickup--;
    if (s->actCool > 0) s->actCool--;
    if (s->shootBuf > 0) s->shootBuf--;
    if (s->queuedTicks > 0 && --s->queuedTicks == 0) s->queued = 0;
    if (s->aiWait > 0) s->aiWait--;
}

/* ------------------------------------------------------ the skills drills */

/* A drill is one player against a clock or a count, for points and a
 * medal. Goals don't count here: wherever a match would score, save or blow
 * the whistle, the drill decides what it means, and the game stays in
 * PH_PLAY until PH_OVER. Between tries (drill.wait > 0) the puck is out of
 * play: nobody may pick it up and it scores nothing. */

#define DRILL_READY_TICKS 90
#define DRILL_CLOCK (45 * TICK_HZ)
#define LAST_SHOT 60                     /* a try already under way when the clock runs out gets this long */
#define DEAD_SLOW FX_RATIO(1, 2)         /* a loose puck slower than this 30 ticks after a stick is dead */
#define DEAD_STILL 30
#define DEAD_OLD 120
#define CANS_SPARES 4
#define CANS_NEXT_PUCK 20
#define CANS_NEW_RACK 40
#define SLALOM_GATES 5
#define SLALOM_HALF FX_INT(26)           /* a gate's boots stand this far either side of its middle */
#define SLALOM_LIMIT (60 * TICK_HZ)
#define SLALOM_NEXT_PUCK 30
#define BOOT_R FX_INT(6)
#define BOOT_PENALTY 120
#define KEEPAWAY_DROP 30
#define KEEPAWAY_HUNTERS 3
#define FEED_SPOTS 3
#define FEED_SPOT_R FX_INT(24)
#define FEED_DWELL 8
#define FEED_TIMEOUT 180
#define FEED_NEXT 40
#define FACEOFF_DRILLS 10
#define FACEOFF_PAUSE 60

static const V2 kSpare[CANS_SPARES] = {
    {FX_INT(165), FX_INT(-110)}, {FX_INT(190), FX_INT(-45)}, {FX_INT(190), FX_INT(45)}, {FX_INT(165), FX_INT(110)},
};
static const V2 kSpot[FEED_SPOTS] = {{FX_INT(230), FX_INT(-55)}, {FX_INT(205), 0}, {FX_INT(230), FX_INT(55)}};
static const V2 kFeeder = {FX_INT(270), FX_INT(-150)}; /* by the right boards, beside the net */

static fx GateX(int gate) { return FX_INT(-230 + 110 * gate); }
static fx GateY(int gate) { return FX_INT(gate % 2 == 0 ? -60 : 60); }

/* Medal targets in points: bronze, silver, gold. The scripted players in
 * tests/test_solo.c scored these over 24 runs each (quarter, median and
 * three-quarter marks):
 *   tin cans    beginner 725/1500/1900, decent 2075/2175/2750, good 3050/3425/3550
 *   slalom      beginner 13.9 s (four boots), decent 8.5 s (7.4..11.8), good 4.7 s clean;
 *               points are 100 a gate + 3600 less the time in ticks
 *   keep-away   beginner 637/785/928, decent 1233/1342/1467, good 1940/2036/2203 (ticks held);
 *               since the chasers go round the nets instead of sticking on them,
 *               the beginner's 8 test runs are 248..1202 (half of them under 725)
 *   one-timers  beginner 3700/4100/5150, decent 5750/6950/7300, good 7900/8300/8750
 *   faceoffs    Pass 16 ticks after the drop 700..980, 13 ticks 1190..1530, 10 ticks 1600..2000
 * Those players steer with all 32 stick directions and never hesitate, and
 * people don't: the owner's first three goes at Tin cans (full speed, on a
 * keyboard) scored 100, 450 and 225. So the targets sit well below the
 * scripted scores wherever steering and timing decide it, with bronze in
 * reach of a first-timer: the slalom's are 30 s, 20 s and 13 s, keep-away's
 * 6.7 s, 15 s and 25 s held. Faceoffs already play at a person's pace. */
static const long kMedals[DRILL_COUNT][3] = {
    /* none      */ {0, 0, 0},
    /* cans      */ {400, 900, 1600},
    /* slalom    */ {2300, 2900, 3320},
    /* keep-away */ {400, 900, 1500},
    /* one-timer */ {1200, 2700, 4800},
    /* faceoffs  */ {600, 1100, 1500},
};

static bool DrillPuckOut(const Game *g) { return g->setup.mode == MODE_DRILL && g->drill.wait > 0; }

static void PuckOnStick(Game *g, int i) {
    Skater *s = &g->sk[i];
    ResetPuck(&g->puck);
    g->puck.carrier = (int8_t)i;
    g->puck.lastTouch = (int8_t)i;
    g->puck.pos = Game_StickPoint(s);
    g->puck.vel = s->vel;
}

static void Place(Skater *s, fx x, fx y, V2 face) {
    s->pos = V2_Make(x, y);
    s->face = V2_IsZero(face) ? V2_Make(FX_ONE, 0) : face;
    ClearSkater(s);
    s->benched = 0;
}

static void AddProp(Drill *d, int kind, V2 at, int group) {
    if (d->propCount >= DRILL_PROPS) return;
    Prop *pr = &d->prop[d->propCount++];
    memset(pr, 0, sizeof(*pr));
    pr->kind = (uint8_t)kind;
    pr->pos = at;
    pr->group = (int8_t)group;
}

static void Knock(Prop *pr, V2 fly) {
    pr->down = 1;
    pr->downTicks = 0;
    pr->fly = V2_IsZero(fly) ? V2_Make(FX_ONE, 0) : fly;
}

static void TickProps(Drill *d) {
    for (int k = 0; k < d->propCount; k++)
        if (d->prop[k].down && d->prop[k].downTicks < 30000) d->prop[k].downTicks++;
}

static void Streak(Drill *d, bool good) {
    if (!good) { d->streak = 0; return; }
    d->streak++;
    if (d->streak > d->bestStreak) d->bestStreak = d->streak;
}

/* One try is over: how it went and what it scored (counted in points by
 * the caller, bonuses included). */
static void TryOver(Game *g, bool good, int points) {
    g->drill.lastResult = good ? 1 : 0;
    g->drill.lastPoints = (int16_t)points;
    g->events |= EV_DRILL_TRY;
}

/* The puck is out of play for wait ticks: off any stick, nobody's. */
static void PuckOut(Game *g, int wait) {
    Puck *p = &g->puck;
    if (p->carrier >= 0) g->sk[p->carrier].charge = 0;
    p->carrier = -1;
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
    p->lastTouch = -1;
    p->prevTouch = -1;
    g->drill.wait = (int16_t)wait;
}

static void DrillEnd(Game *g) {
    Drill *d = &g->drill;
    d->done = 1;
    d->medal = (uint8_t)Game_DrillMedal(g->setup.drill, d->points);
    g->phase = PH_OVER;
    g->phaseTicks = 0;
    g->winner = 0;
    g->events |= EV_GAME_OVER;
}

/* A puck that left a stick and came to nothing: buried, stopped, too old,
 * or wide past the far goal line (either one, in keep-away). */
static bool PuckDead(const Game *g, bool bothEnds) {
    const Puck *p = &g->puck;
    if (p->buried > 0) return true;
    if (p->carrier >= 0 || p->heldBy >= 0) return false;
    if (p->age > DEAD_STILL && V2_Len2(p->vel) < (int64_t)DEAD_SLOW * DEAD_SLOW) return true;
    if (p->age > DEAD_OLD) return true;
    fx past = g->ice.goalX + PUCK_R;
    return p->pos.x > past || (bothEnds && p->pos.x < -past);
}

/* The puck in play and yours: on your stick, or loose off it. */
static bool Yours(const Game *g) {
    const Puck *p = &g->puck;
    return g->drill.wait == 0 && (p->carrier == 0 || (p->carrier < 0 && p->heldBy < 0 && p->lastTouch == 0));
}

/* Your shot (or anything off your stick) on its way. */
static bool ShotAway(const Game *g) {
    const Puck *p = &g->puck;
    return g->drill.wait == 0 && p->carrier < 0 && p->heldBy < 0 && p->lastTouch == 0;
}

/* A shot that rang off the net's frame this tick can't go in any more: in
 * the shooting drills that's a miss at once, not a puck to wait out. */
static bool OffTheFrame(const Game *g) { return (g->events & (EV_POST | EV_NET)) != 0; }

/* Over the goal line in a drill: the puck stays in the net where it crossed. */
static void StopInNet(Game *g, int net, fx crossY) {
    Puck *p = &g->puck;
    fx inside = g->ice.netHalfW - PUCK_R - FX_ONE;
    fx gx = net == 0 ? -g->ice.goalX : g->ice.goalX;
    if (p->carrier >= 0) g->sk[p->carrier].charge = 0;
    p->carrier = -1;
    p->pos = V2_Make(gx + (PUCK_R + FX_INT(2)) * (net == 0 ? -1 : 1), Fx_Clamp(crossY, -inside, inside));
    p->vel = V2_Make(0, 0);
    p->flight = FLIGHT_NONE;
    p->passTo = -1;
}

/* The countdown drills' clock. When it runs out a try already under way
 * gets LAST_SHOT ticks to finish (phaseTicks times them), then it's over. */
static void CountDown(Game *g, bool tryOn) {
    Drill *d = &g->drill;
    if (d->clock > 0) {
        if (--d->clock > 0) return;
        g->phaseTicks = 0;
    }
    if (tryOn && g->phaseTicks < LAST_SHOT) return;
    if (tryOn) {
        d->streak = 0;
        TryOver(g, false, 0);
    }
    DrillEnd(g);
}

/* --- Tin cans: knock the cans off the net's frame, rack after rack --- */

/* Odd racks have three cans, even racks four, closer together. */
static void NewRack(Game *g, int rack) {
    static const int kThree[3] = {-20, 0, 20}, kFour[4] = {-21, -7, 7, 21};
    Drill *d = &g->drill;
    int n = rack % 2 ? 3 : 4;
    d->propCount = CANS_SPARES;
    for (int k = 0; k < n; k++) AddProp(d, PROP_CAN, V2_Make(g->ice.goalX, FX_INT(n == 3 ? kThree[k] : kFour[k])), rack);
    d->step = (int16_t)rack;
}

static fx CanWindow(int rack) { return FX_INT(rack % 2 ? 7 : 5); }

/* How long every can of the rack has been down (the last one's ticks), or -1 while one stands. */
static int RackDownFor(const Drill *d) {
    int least = -1;
    for (int k = 0; k < d->propCount; k++) {
        const Prop *pr = &d->prop[k];
        if (pr->kind != PROP_CAN) continue;
        if (!pr->down) return -1;
        if (least < 0 || pr->downTicks < least) least = pr->downTicks;
    }
    return least;
}

static int NearestSpare(const Drill *d, V2 from) {
    int best = -1;
    int64_t bestD = 0;
    for (int k = 0; k < d->propCount; k++) {
        const Prop *pr = &d->prop[k];
        if (pr->kind != PROP_PUCK || pr->down) continue;
        int64_t dd = V2_Len2(V2_Sub(pr->pos, from));
        if (best < 0 || dd < bestD) { best = k; bestD = dd; }
    }
    return best;
}

/* The next puck is the spare nearest you, loose where it lies. When they're
 * all used a friend dumps the bucket out again. */
static void NextSparePuck(Game *g) {
    Drill *d = &g->drill;
    int k = NearestSpare(d, g->sk[0].pos);
    if (k < 0) {
        for (int j = 0; j < d->propCount; j++)
            if (d->prop[j].kind == PROP_PUCK) { d->prop[j].down = 0; d->prop[j].downTicks = 0; }
        k = NearestSpare(d, g->sk[0].pos);
    }
    ResetPuck(&g->puck);
    if (k < 0) return;
    d->prop[k].down = 1;
    d->prop[k].downTicks = 0;
    g->puck.pos = d->prop[k].pos;
}

static void CansInNet(Game *g, int net, fx crossY) {
    Drill *d = &g->drill;
    bool yours = Yours(g), carried = g->puck.carrier == 0;
    StopInNet(g, net, crossY);
    if (!yours) return;
    if (carried) { /* skated in under a can: it's knocked off by a shot or not at all */
        Streak(d, false);
        TryOver(g, false, 0);
        PuckOut(g, CANS_NEXT_PUCK);
        return;
    }
    int hit = -1;
    for (int k = 0; net == 1 && k < d->propCount && hit < 0; k++) {
        const Prop *pr = &d->prop[k];
        if (pr->kind == PROP_CAN && !pr->down && Fx_Abs(crossY - pr->pos.y) <= CanWindow(d->step)) hit = k;
    }
    if (hit < 0) {
        Streak(d, false);
        TryOver(g, false, 0);
        PuckOut(g, CANS_NEXT_PUCK);
        return;
    }
    /* off the back of the frame, and away from where the puck caught it */
    Prop *can = &d->prop[hit];
    Knock(can, V2_Norm(V2_Make(FX_INT(3), Fx_Clamp(can->pos.y - crossY, -FX_INT(5), FX_INT(5)))));
    g->events |= EV_CAN;
    d->count++;
    int points = 100 + 25 * (d->streak < 4 ? d->streak : 4);
    Streak(d, true);
    if (RackDownFor(d) >= 0) points += 150; /* the whole rack */
    d->points += points;
    TryOver(g, true, points);
    PuckOut(g, CANS_NEXT_PUCK);
}

static void CansTick(Game *g) {
    Drill *d = &g->drill;
    if (g->sk[0].flags & SKF_SHOT) d->tries++;
    if (RackDownFor(d) >= CANS_NEW_RACK) NewRack(g, d->step + 1);
    if (ShotAway(g) && (PuckDead(g, false) || OffTheFrame(g))) {
        Streak(d, false);
        TryOver(g, false, 0);
        PuckOut(g, CANS_NEXT_PUCK);
    }
    CountDown(g, ShotAway(g));
}

/* --- Boot slalom: five gates in order with the puck, then into the net --- */

static void LightGate(Drill *d) {
    for (int k = 0; k < d->propCount; k++)
        if (d->prop[k].kind == PROP_BOOT) d->prop[k].lit = d->prop[k].group == d->step;
}

static void SlalomInNet(Game *g, int net, fx crossY) {
    Drill *d = &g->drill;
    bool yours = Yours(g);
    StopInNet(g, net, crossY);
    if (!yours) return;
    if (net == 1 && d->step >= SLALOM_GATES) {
        int bonus = SLALOM_LIMIT - (d->clock + d->penalty);
        if (bonus < 0) bonus = 0;
        d->finished = 1;
        d->points += bonus;
        TryOver(g, true, bonus);
        PuckOut(g, 0);
        DrillEnd(g);
        return;
    }
    TryOver(g, false, 0); /* skate the gates first */
    PuckOut(g, SLALOM_NEXT_PUCK);
}

static void SlalomTick(Game *g, fx wasX) {
    Drill *d = &g->drill;
    const Skater *s = &g->sk[0];
    const Puck *p = &g->puck;
    if (s->flags & SKF_SHOT) d->tries++;
    /* through the next gate: going right, between its boots, the puck on your stick */
    if (d->step < SLALOM_GATES && p->carrier == 0) {
        fx gx = GateX(d->step);
        if (wasX < gx && s->pos.x >= gx && Fx_Abs(s->pos.y - GateY(d->step)) < SLALOM_HALF) {
            d->step++;
            d->count++;
            d->points += 100;
            g->events |= EV_GATE;
            LightGate(d);
        }
    }
    /* a boot your body or the puck touches goes over: two seconds on the time */
    for (int k = 0; k < d->propCount; k++) {
        Prop *b = &d->prop[k];
        if (b->kind != PROP_BOOT || b->down) continue;
        V2 from;
        if (V2_Within(s->pos, b->pos, SKATER_R + BOOT_R)) from = s->pos;
        else if (p->buried == 0 && V2_Within(p->pos, b->pos, PUCK_R + BOOT_R)) from = p->pos;
        else continue;
        Knock(b, V2_Norm(V2_Sub(b->pos, from)));
        d->penalty = (int16_t)(d->penalty + BOOT_PENALTY);
        g->events |= EV_BOOT;
    }
    if (ShotAway(g) && (PuckDead(g, false) || OffTheFrame(g))) {
        TryOver(g, false, 0);
        PuckOut(g, SLALOM_NEXT_PUCK);
    }
    d->clock++;
    if (d->clock + d->penalty >= SLALOM_LIMIT) DrillEnd(g); /* out of time, unfinished */
}

/* --- Keep-away: keep the puck from three chasers --- */

static void SpellOver(Game *g) {
    TryOver(g, true, g->drill.timer);
    g->drill.timer = 0;
}

static void KeepAwayInNet(Game *g, int net, fx crossY) {
    bool live = g->drill.wait == 0;
    StopInNet(g, net, crossY);
    if (live) PuckOut(g, KEEPAWAY_DROP);
}

static void KeepAwayTick(Game *g) {
    Drill *d = &g->drill;
    const Puck *p = &g->puck;
    int gone = DRILL_CLOCK - d->clock;
    /* the chasers sharpen as the clock runs */
    g->setup.teamLevel[1] = (uint8_t)(gone < 15 * TICK_HZ ? DIFF_EASY : gone < 30 * TICK_HZ ? DIFF_NORMAL : DIFF_HARD);
    if (p->carrier == 0) {
        if (d->timer == 0) d->tries++;
        d->held++;
        d->points++;
        if (d->timer < 30000) d->timer++;
    } else if (d->timer > 0) {
        SpellOver(g); /* they have it, or it's loose */
    }
    if (d->wait == 0 && p->carrier < 0 && p->lastTouch >= 0 && PuckDead(g, true)) PuckOut(g, KEEPAWAY_DROP);
    if (d->clock > 0 && --d->clock > 0) return;
    if (d->timer > 0) SpellOver(g);
    DrillEnd(g);
}

/* --- One-timers: settle in the lit spot, the feeder passes, one-time it --- */

/* The feeder has passed and the try is on (until a goal, a save, a dead puck or the time). */
static bool FeedOn(const Game *g) { return g->drill.wait == 0 && g->puck.carrier != 1; }

static void LightSpot(Drill *d, int spot) {
    for (int k = 0; k < d->propCount; k++)
        if (d->prop[k].kind == PROP_SPOT) d->prop[k].lit = d->prop[k].group == spot;
    d->step = (int16_t)spot;
}

static void FaceYou(Game *g, int i) {
    V2 f = V2_Norm(V2_Sub(g->sk[0].pos, g->sk[i].pos));
    if (!V2_IsZero(f)) g->sk[i].face = f;
}

/* The next feed: the puck back on the feeder's stick, another spot lit. */
static void NextFeed(Game *g) {
    Drill *d = &g->drill;
    LightSpot(d, (d->step + 1 + (int)Rng_Range(&g->rng, FEED_SPOTS - 1)) % FEED_SPOTS);
    d->timer = 0;
    Skater *f = &g->sk[1];
    Place(f, kFeeder.x, kFeeder.y, f->face);
    FaceYou(g, 1);
    g->gk[1].hold = 0;
    PuckOnStick(g, 1);
}

/* The feed: tape to tape, at your stick as it is now. (A match pass leads a
 * moving teammate; here that would go behind a player settling in the spot.) */
static void FeedPass(Game *g) {
    Skater *f = &g->sk[1];
    V2 dir = V2_Norm(V2_Sub(Game_StickPoint(&g->sk[0]), g->puck.pos));
    if (V2_IsZero(dir)) dir = f->face;
    Release(g, 1, V2_Scale(dir, PASS_SPEED), FLIGHT_PASS);
    g->puck.passTo = 0;
    f->actCool = PASS_COOL;
    f->flags |= SKF_PASSED;
    g->events |= EV_PASS;
}

static void FeedOver(Game *g, int points) {
    g->drill.points += points;
    TryOver(g, points > 0, points);
    PuckOut(g, FEED_NEXT);
}

static void FeedInNet(Game *g, int net, fx crossY) {
    Drill *d = &g->drill;
    const Puck *p = &g->puck;
    bool on = FeedOn(g), yours = p->lastTouch == 0, oneTimer = p->oneTimer && p->carrier < 0;
    StopInNet(g, net, crossY);
    if (!on) return;
    if (net == 1 && yours && oneTimer) {
        int points = 300 + 50 * d->streak;
        d->count++;
        Streak(d, true);
        /* the goalie sharpens as the one-timers go in */
        g->setup.teamLevel[1] = (uint8_t)(d->count < 3 ? DIFF_EASY : d->count < 6 ? DIFF_NORMAL : DIFF_HARD);
        FeedOver(g, points);
        return;
    }
    Streak(d, false);
    FeedOver(g, net == 1 && yours ? 100 : 0); /* any other goal of yours off the feed */
}

static void FeedTick(Game *g) {
    Drill *d = &g->drill;
    const Skater *you = &g->sk[0];
    const Puck *p = &g->puck;
    if (d->wait == 0 && p->carrier == 1) {
        /* settle in the lit spot and the feeder passes */
        FaceYou(g, 1);
        d->timer = V2_Within(you->pos, kSpot[d->step], FEED_SPOT_R) ? (int16_t)(d->timer + 1) : 0;
        if (d->timer >= FEED_DWELL && g->sk[1].actCool == 0) {
            FeedPass(g);
            d->tries++;
            d->timer = 0;
        }
    } else if (d->wait == 0) {
        /* the feed is out: a goal or a save ends it in the net or at the goalie; else it dies, or runs out of time */
        if (d->timer < 30000) d->timer++;
        bool dead = p->carrier < 0 && (PuckDead(g, false) || (p->lastTouch == 0 && OffTheFrame(g)));
        if (dead || d->timer >= FEED_TIMEOUT) {
            Streak(d, false);
            FeedOver(g, 0);
        }
    }
    CountDown(g, FeedOn(g));
}

/* --- Faceoffs: ten draws against a centre who gets quicker every time --- */

static void FaceoffDrillSet(Game *g) {
    int base = 26 - 2 * g->drill.step;
    if (base < 6) base = 6;
    g->aiFaceoff[1] = (int16_t)(base + (int)Rng_Range(&g->rng, 4));
    g->drill.reaction = 99; /* not gone yet */
}

/* A draw is decided, ticks after the drop: score it, and nobody moves for a moment. */
static void FaceoffDrillTaken(Game *g, int winner, bool youWent, int ticks) {
    Drill *d = &g->drill;
    d->tries++;
    if (winner == 0) {
        int points = 100 + 10 * (ticks < 20 ? 20 - ticks : 0);
        d->reaction = (int16_t)ticks;
        d->count++;
        d->points += points;
        Streak(d, true);
        TryOver(g, true, points);
    } else {
        if (d->reaction != -1) d->reaction = (int16_t)(youWent ? ticks : 99); /* -1: you jumped it */
        Streak(d, false);
        TryOver(g, false, 0);
    }
    g->puck.pos = Game_StickPoint(&g->sk[g->centre[winner]]);
    d->wait = FACEOFF_PAUSE;
}

static void FaceoffDrillTick(Game *g) {
    Drill *d = &g->drill;
    if (d->wait > 0 && --d->wait > 0) return;
    if (d->step + 1 >= FACEOFF_DRILLS) {
        DrillEnd(g);
        return;
    }
    d->step++;
    EnterFaceoff(g);
    FaceoffDrillSet(g);
}

/* --- the hooks game play calls --- */

static void DrillInNet(Game *g, int net, fx crossY) {
    switch (g->setup.drill) {
        case DRILL_CANS: CansInNet(g, net, crossY); break;
        case DRILL_SLALOM: SlalomInNet(g, net, crossY); break;
        case DRILL_KEEPAWAY: KeepAwayInNet(g, net, crossY); break;
        case DRILL_ONETIMER: FeedInNet(g, net, crossY); break;
        default: StopInNet(g, net, crossY); break;
    }
}

/* A goalie stopped the puck (or holds it): in the one-timers, that try is over. */
static void DrillSaved(Game *g) {
    if (g->setup.drill != DRILL_ONETIMER || !FeedOn(g)) return;
    Streak(&g->drill, false);
    FeedOver(g, 0);
}

/* Between tries: when the wait runs out (wait ticks after the try ended,
 * whichever way it ended), the next puck, or the next feed. */
static void DrillWaits(Game *g) {
    Drill *d = &g->drill;
    if (d->wait <= 0 || --d->wait > 0) return;
    switch (g->setup.drill) {
        case DRILL_CANS: NextSparePuck(g); break;
        case DRILL_SLALOM: PuckOnStick(g, 0); break;
        case DRILL_KEEPAWAY: ResetPuck(&g->puck); break; /* dropped loose at centre ice */
        case DRILL_ONETIMER: NextFeed(g); break;
        default: break;
    }
}

/* The rest of a drill's tick of play, after everything has moved. */
static void DrillTick(Game *g, fx wasX) {
    switch (g->setup.drill) {
        case DRILL_CANS: CansTick(g); break;
        case DRILL_SLALOM: SlalomTick(g, wasX); break;
        case DRILL_KEEPAWAY: KeepAwayTick(g); break;
        case DRILL_ONETIMER: FeedTick(g); break;
        default: break;
    }
}

static void DrillReadyTick(Game *g) {
    if (++g->phaseTicks < DRILL_READY_TICKS) return;
    g->phaseTicks = 0;
    if (g->setup.drill == DRILL_FACEOFF) {
        g->phase = PH_FACEOFF; /* the first draw: the puck drops when it drops */
    } else {
        g->phase = PH_PLAY;
        g->events |= EV_DROP; /* go! */
    }
}

/* The drill's layout: who is on the ice where, the props, the puck. */
static void DrillInit(Game *g) {
    Drill *d = &g->drill;
    V2 right = V2_Make(FX_ONE, 0);
    d->lastResult = -1;
    g->clock = 0;
    g->snowPerTick = 0;
    for (int i = 0; i < SKATERS; i++) g->sk[i].benched = 1;
    for (int t = 0; t < 2; t++) g->gk[t].present = 0;
    ResetPuck(&g->puck);
    switch (g->setup.drill) {
        case DRILL_CANS:
            Place(&g->sk[0], FX_INT(-40), 0, right);
            for (int k = 0; k < CANS_SPARES; k++) AddProp(d, PROP_PUCK, kSpare[k], 0);
            NewRack(g, 1);
            d->clock = DRILL_CLOCK;
            PuckOnStick(g, 0);
            break;
        case DRILL_SLALOM:
            Place(&g->sk[0], FX_INT(-340), 0, right);
            for (int k = 0; k < SLALOM_GATES; k++) {
                AddProp(d, PROP_BOOT, V2_Make(GateX(k), GateY(k) - SLALOM_HALF), k);
                AddProp(d, PROP_BOOT, V2_Make(GateX(k), GateY(k) + SLALOM_HALF), k);
            }
            LightGate(d);
            PuckOnStick(g, 0);
            break;
        case DRILL_KEEPAWAY: {
            /* three of the town's kids hunt you (the other two sit out): the medals were set for three */
            static const int kAt[KEEPAWAY_HUNTERS][2] = {{250, -120}, {250, 120}, {-250, 0}};
            Place(&g->sk[0], 0, 0, right);
            for (int k = 0; k < KEEPAWAY_HUNTERS; k++) {
                V2 at = V2_Make(FX_INT(kAt[k][0]), FX_INT(kAt[k][1]));
                Place(&g->sk[TEAM_SIZE + k], at.x, at.y, V2_Norm(V2_Neg(at))); /* facing you at centre ice */
            }
            d->clock = DRILL_CLOCK;
            PuckOnStick(g, 0);
            break;
        }
        case DRILL_ONETIMER:
            Place(&g->sk[0], FX_INT(150), 0, right);
            Place(&g->sk[1], kFeeder.x, kFeeder.y, right);
            FaceYou(g, 1);
            g->gk[1].present = 1;
            for (int k = 0; k < FEED_SPOTS; k++) AddProp(d, PROP_SPOT, kSpot[k], k);
            LightSpot(d, (int)Rng_Range(&g->rng, FEED_SPOTS));
            d->clock = DRILL_CLOCK;
            PuckOnStick(g, 1);
            break;
        case DRILL_FACEOFF:
            /* everyone lines up for the look; only the centres take part */
            for (int i = 0; i < SKATERS; i++) g->sk[i].benched = 0;
            g->gk[0].present = g->gk[1].present = 1;
            EnterFaceoff(g);
            FaceoffDrillSet(g);
            break;
        default: break;
    }
    ResetGoalies(g);
    g->phase = PH_READY;
    g->phaseTicks = 0;
}

/* ---------------------------------------------------------------- phases */

static void GameOver(Game *g) {
    g->phase = PH_OVER;
    g->phaseTicks = 0;
    g->winner = (int8_t)(g->setup.mode == MODE_SHOOTOUT ? 0 : g->score[0] > g->score[1] ? 0 : 1);
    g->events |= EV_GAME_OVER;
}

static void EndPeriod(Game *g) {
    g->events |= EV_PERIOD_END;
    if (g->period >= g->setup.periods && g->score[0] != g->score[1]) {
        GameOver(g);
        return;
    }
    g->phase = PH_BREAK;
    g->phaseTicks = 0;
    g->puck.carrier = -1;
}

static void CommandsFor(Game *g, const uint8_t press[MAX_PLAYERS], const PadInput in[MAX_PLAYERS], Cmd cmd[SKATERS]) {
    for (int i = 0; i < SKATERS; i++) {
        Skater *s = &g->sk[i];
        if (s->benched) { cmd[i] = (Cmd){{0, 0}, 0, 0}; continue; }
        if (s->player >= 0) {
            cmd[i].move = Fx_DirVector(in[s->player].dir);
            cmd[i].press = press[s->player];
            cmd[i].hold = in[s->player].buttons;
        } else {
            Ai_Command(g, i, &cmd[i]);
        }
    }
}

static void Glide(Game *g) {
    Cmd none = {{0, 0}, 0, 0};
    for (int i = 0; i < SKATERS; i++) Move(g, i, &none);
    Bump(g);
}

static void FaceoffTick(Game *g, const uint8_t press[MAX_PLAYERS]) {
    g->phaseTicks++;
    bool dropped = g->phaseTicks >= g->dropAt;
    if (g->phaseTicks == g->dropAt) g->events |= EV_DROP;
    bool goes[2] = {false, false};
    for (int t = 0; t < 2; t++) {
        Skater *c = &g->sk[g->centre[t]];
        bool pressed = c->player >= 0 ? (press[c->player] & BTN_PASS) != 0 : dropped && g->phaseTicks >= g->dropAt + g->aiFaceoff[t];
        if (!pressed) continue;
        if (!dropped) {
            g->falseStart[t] = FALSE_START_LOCK;
            g->events |= EV_FALSE_START;
            if (g->setup.mode == MODE_DRILL && t == 0) g->drill.reaction = -1; /* you jumped it */
        } else if (g->falseStart[t] == 0) {
            goes[t] = true;
        }
    }
    if (dropped) {
        for (int t = 0; t < 2; t++) if (g->falseStart[t] > 0) g->falseStart[t]--;
    }
    int winner = goes[0] && goes[1] ? (int)Rng_Range(&g->rng, 2) : goes[0] ? 0 : goes[1] ? 1 : -1;
    if (winner >= 0) {
        int c = g->centre[winner], after = g->phaseTicks - g->dropAt;
        g->puck.carrier = (int8_t)c;
        g->puck.lastTouch = (int8_t)c;
        g->phase = PH_PLAY;
        g->phaseTicks = 0;
        g->events |= EV_FACEOFF_WON;
        g->faceoffsWon[winner]++;
        Credit(g->credit.faceoffs, NULL, g, c);
        if (g->setup.mode == MODE_DRILL) FaceoffDrillTaken(g, winner, goes[0], after);
    } else if (dropped && g->phaseTicks > g->dropAt + FACEOFF_GIVE_UP) {
        g->phase = PH_PLAY;
        g->phaseTicks = 0;
    }
}

/* Has this shootout try come to nothing? */
static void ShootoutChecks(Game *g) {
    if (g->setup.mode != MODE_SHOOTOUT || g->phase != PH_PLAY) return;
    const Puck *p = &g->puck;
    bool loose = p->carrier < 0 && p->buried == 0;
    bool stopped = loose && V2_Len2(p->vel) < (int64_t)FX_RATIO(1, 2) * FX_RATIO(1, 2) && g->phaseTicks > 30;
    bool behind = p->pos.x > g->ice.goalX + FX_INT(2);
    bool again = g->soShot && p->carrier == 0; /* one shot a try: back on his stick, it's over */
    if (g->phaseTicks > SO_TIMEOUT || stopped || behind || again) ShootoutMiss(g);
}

static void PlayTick(Game *g, const uint8_t press[MAX_PLAYERS], const PadInput in[MAX_PLAYERS]) {
    g->phaseTicks++;
    bool drill = g->setup.mode == MODE_DRILL;
    if (drill) {
        TickProps(&g->drill);
        if (g->setup.drill == DRILL_FACEOFF) { FaceoffDrillTick(g); return; } /* between draws nobody moves */
        DrillWaits(g);
    }
    for (int i = 0; i < SKATERS; i++) TickTimers(&g->sk[i]);
    Cmd cmd[SKATERS];
    CommandsFor(g, press, in, cmd);
    for (int i = 0; i < SKATERS; i++) Act(g, i, &cmd[i]);
    if (g->phase != PH_PLAY) return; /* a one-timer straight in can end the tick */
    fx wasX = g->sk[0].pos.x; /* the slalom's gates */
    for (int i = 0; i < SKATERS; i++) Move(g, i, &cmd[i]);
    Bump(g);
    MoveGoalies(g, press, in);
    if (g->phase != PH_PLAY) return; /* a player's goalie blew the whistle */
    UpdatePuck(g);
    if (g->phase != PH_PLAY) return; /* a goal, a save held, a shootout try over */
    if (drill) {
        DrillTick(g, wasX);
        return;
    }
    ShootoutChecks(g);
    if (g->phase != PH_PLAY || g->setup.mode == MODE_SHOOTOUT) return;
    g->snowFrac += g->snowPerTick;
    g->snow = Fx_Min(FX_ONE, g->snow + (fx)(g->snowFrac >> 16));
    g->snowFrac &= 0xFFFFu;
    if (g->setup.goalsToWin == 0 && !Game_SuddenDeath(g) && --g->clock <= 0) {
        g->clock = 0;
        EndPeriod(g);
    }
}

static int GoalTicks(const Game *g) { return g->setup.venue == VENUE_ARENA ? ARENA_GOAL_TICKS : GOAL_TICKS; }

void Game_Step(Game *g, const PadInput in[MAX_PLAYERS]) {
    g->events = 0;
    for (int i = 0; i < SKATERS; i++) g->sk[i].flags = 0;
    uint8_t press[MAX_PLAYERS];
    for (int p = 0; p < MAX_PLAYERS; p++) {
        uint8_t b = (uint8_t)(in[p].buttons & BTN_ALL);
        press[p] = (uint8_t)(b & ~g->prevButtons[p]);
        g->prevButtons[p] = b;
    }
    switch (g->phase) {
        case PH_FACEOFF: FaceoffTick(g, press); break;
        case PH_PLAY: PlayTick(g, press, in); break;
        case PH_GOAL:
            g->phaseTicks++;
            Glide(g);
            if (g->phaseTicks >= GoalTicks(g)) {
                int n = g->setup.goalsToWin; /* first to N: no clock, no periods, just the score */
                if (n > 0) {
                    if (g->score[0] >= n || g->score[1] >= n) GameOver(g);
                    else EnterFaceoff(g);
                } else if (Game_SuddenDeath(g)) {
                    GameOver(g);
                } else if (g->clock <= 0) {
                    EndPeriod(g);
                } else {
                    EnterFaceoff(g);
                }
            }
            break;
        case PH_STOPPAGE:
            g->phaseTicks++;
            Glide(g);
            if (g->phaseTicks >= STOPPAGE_TICKS) {
                if (g->setup.goalsToWin == 0 && !Game_SuddenDeath(g) && g->clock <= 0) EndPeriod(g);
                else EnterFaceoff(g);
            }
            break;
        case PH_BREAK:
            /* the ice gets cleaned: shovels on the pond, a tractor on the rinks */
            g->phaseTicks++;
            Glide(g);
            g->snow = Fx_Max(0, g->snow - Fx_Max(g->snow / 40, FX_RATIO(1, 1000)));
            if (g->phaseTicks >= BREAK_TICKS) {
                g->snow = 0;
                g->period++;
                g->clock = Game_SuddenDeath(g) ? 0 : g->setup.periodSeconds * TICK_HZ;
                g->events |= EV_BREAK_DONE;
                EnterFaceoff(g);
            }
            break;
        case PH_SO_READY:
            g->phaseTicks++;
            if (g->phaseTicks >= SO_READY_TICKS) {
                g->phase = PH_PLAY;
                g->phaseTicks = 0;
                g->soAttempts++;
                g->events |= EV_DROP;
            }
            break;
        case PH_SO_RESULT:
            g->phaseTicks++;
            Glide(g);
            if (g->phaseTicks >= SO_RESULT_TICKS) {
                /* In goal: three goals and you're out; else three misses */
                bool over = Game_KeeperShootout(g) ? g->score[0] >= KEEPER_GOALS : g->soMisses >= 3;
                if (over) GameOver(g);
                else EnterShootoutReady(g);
            }
            break;
        case PH_READY: DrillReadyTick(g); break;
        case PH_OVER:
            if (g->setup.mode == MODE_DRILL) TickProps(&g->drill); /* the last can still tumbling under the medal */
            break;
        default: break;
    }
    g->tick++;
}

/* ------------------------------------------------------------- the hash */

static void H(uint64_t *h, int64_t v) {
    uint64_t u = (uint64_t)v;
    for (int b = 0; b < 8; b++) {
        *h ^= (u >> (8 * b)) & 0xffu;
        *h *= 1099511628211ull; /* FNV-1a, field by field so padding never counts */
    }
}

/* Anything single player switched on (1.1)? Online games never have any of
 * it (wire.c doesn't carry it), so they fingerprint exactly as 1.0.0's did. */
static bool Solo(const Game *g) {
    const GameSetup *s = &g->setup;
    return s->mode == MODE_DRILL || s->goalsToWin != 0 || s->goalieBy[0] != 0 || s->goalieBy[1] != 0;
}

static void HashSolo(uint64_t *h, const Game *g) {
    const GameSetup *s = &g->setup;
    H(h, s->drill); H(h, s->goalieBy[0]); H(h, s->goalieBy[1]); H(h, s->goalsToWin);
    H(h, s->teamLevel[0]); H(h, s->teamLevel[1]); /* the drills and In goal change them as they go */
    H(h, g->soShooter);
    for (int t = 0; t < 2; t++) {
        const Goalie *k = &g->gk[t];
        H(h, k->player); H(h, k->down); H(h, k->poke); H(h, k->pokeCool);
    }
    for (int i = 0; i < SKATERS; i++) { H(h, g->sk[i].build); H(h, g->sk[i].trait); } /* In goal's shooters */
    const Drill *d = &g->drill;
    H(h, d->clock); H(h, d->points); H(h, d->count); H(h, d->tries); H(h, d->streak); H(h, d->bestStreak);
    H(h, d->step); H(h, d->wait); H(h, d->penalty); H(h, d->held); H(h, d->lastResult); H(h, d->lastPoints);
    H(h, d->reaction); H(h, d->medal); H(h, d->done); H(h, d->finished); H(h, d->timer); H(h, d->propCount);
    for (int k = 0; k < d->propCount && k < DRILL_PROPS; k++) {
        const Prop *pr = &d->prop[k];
        H(h, pr->pos.x); H(h, pr->pos.y); H(h, pr->kind); H(h, pr->down); H(h, pr->lit); H(h, pr->group);
        H(h, pr->downTicks); H(h, pr->fly.x); H(h, pr->fly.y);
    }
}

uint64_t Game_Hash(const Game *g) {
    uint64_t h = 1469598103934665603ull;
    H(&h, (int64_t)g->rng.state);
    H(&h, g->setup.venue); H(&h, g->setup.mode); H(&h, g->setup.twist);
    H(&h, g->tick);
    H(&h, g->phase);
    H(&h, g->phaseTicks);
    H(&h, g->period);
    H(&h, g->clock);
    H(&h, g->score[0]); H(&h, g->score[1]);
    H(&h, g->oneTimerGoals[0]); H(&h, g->oneTimerGoals[1]);
    H(&h, g->snow); H(&h, g->snowFrac);
    H(&h, g->wind.x); H(&h, g->wind.y);
    H(&h, g->dropAt);
    for (int t = 0; t < 2; t++) {
        H(&h, g->centre[t]);
        H(&h, g->falseStart[t]);
        H(&h, g->aiFaceoff[t]);
        const Goalie *k = &g->gk[t];
        H(&h, k->present); H(&h, k->pos.x); H(&h, k->pos.y); H(&h, k->vel.x); H(&h, k->vel.y);
        H(&h, k->recover); H(&h, k->hold); H(&h, k->lean); H(&h, k->saves); H(&h, k->againstTicks); H(&h, k->outAt);
    }
    for (int p = 0; p < MAX_PLAYERS; p++) {
        H(&h, g->slotSkater[p]);
        H(&h, g->prevButtons[p]);
        H(&h, g->setup.slotTeam[p]);
    }
    for (int i = 0; i < SKATERS; i++) {
        const Skater *s = &g->sk[i];
        H(&h, s->pos.x); H(&h, s->pos.y);
        H(&h, s->vel.x); H(&h, s->vel.y);
        H(&h, s->face.x); H(&h, s->face.y);
        H(&h, s->player); H(&h, s->benched);
        H(&h, s->stun); H(&h, s->noPickup); H(&h, s->actCool); H(&h, s->shootBuf); H(&h, s->charge);
        H(&h, s->aiWait); H(&h, s->aiCharge);
        H(&h, s->goals); H(&h, s->assists); H(&h, s->shots);
        H(&h, s->queued); H(&h, s->queuedTicks);
    }
    const Puck *p = &g->puck;
    H(&h, p->pos.x); H(&h, p->pos.y);
    H(&h, p->vel.x); H(&h, p->vel.y);
    H(&h, p->carrier); H(&h, p->lastTouch); H(&h, p->prevTouch); H(&h, p->passTo);
    H(&h, p->flight); H(&h, p->oneTimer); H(&h, p->heldBy); H(&h, p->buried); H(&h, p->age); H(&h, p->savedBy);
    H(&h, g->soAttempts); H(&h, g->soMisses); H(&h, g->soStreak); H(&h, g->soLastSide); H(&h, g->soShot);
    H(&h, g->lastGoalTeam); H(&h, g->lastScorer); H(&h, g->lastAssist); H(&h, g->winner);
    if (Solo(g)) HashSolo(&h, g);
    return h;
}

/* ------------------------------------------------------- single player */

const char *Game_DrillName(int drill) {
    static const char *const kNames[DRILL_COUNT] = {"", "Tin cans", "Boot slalom", "Keep-away", "One-timers", "Faceoffs"};
    return (drill >= 0 && drill < DRILL_COUNT) ? kNames[drill] : "";
}

const char *Game_DrillMode(int drill) {
    static const char *const kModes[DRILL_COUNT] = {"", "drill-cans", "drill-slalom", "drill-keepaway", "drill-onetimer", "drill-faceoff"};
    return (drill >= 0 && drill < DRILL_COUNT) ? kModes[drill] : "";
}

int Game_DrillVenue(int drill) { return drill == DRILL_ONETIMER || drill == DRILL_FACEOFF ? VENUE_RINK : VENUE_POND; }

int Game_DrillMedal(int drill, long points) {
    if (drill <= DRILL_NONE || drill >= DRILL_COUNT) return MEDAL_NONE;
    int medal = MEDAL_NONE;
    for (int m = MEDAL_BRONZE; m <= MEDAL_GOLD; m++)
        if (points >= kMedals[drill][m - MEDAL_BRONZE]) medal = m;
    return medal;
}

long Game_DrillTarget(int drill, int medal) {
    if (drill <= DRILL_NONE || drill >= DRILL_COUNT || medal < MEDAL_BRONZE || medal > MEDAL_GOLD) return 0;
    return kMedals[drill][medal - MEDAL_BRONZE];
}

bool Game_KeeperShootout(const Game *g) { return g->setup.mode == MODE_SHOOTOUT && g->setup.goalieBy[1] != 0; }
int Game_KeeperSaves(const Game *g) { return g->soMisses; }

bool Game_Decided(const Game *g) {
    if (g->phase == PH_OVER) return true;
    if (g->phase != PH_GOAL || g->setup.mode != MODE_MATCH) return false;
    int n = g->setup.goalsToWin;
    if (n > 0) return g->score[0] >= n || g->score[1] >= n;
    if (Game_SuddenDeath(g)) return true;
    return g->clock <= 0 && g->period >= g->setup.periods && g->score[0] != g->score[1];
}

int Game_GoalieTeamOf(const Game *g, int slot) {
    if (slot < 0 || slot >= MAX_PLAYERS) return -1;
    for (int t = 0; t < 2; t++)
        if (g->gk[t].present && g->gk[t].player == slot) return t;
    return -1;
}
