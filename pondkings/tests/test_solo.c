/* Single player (1.1): the skills drills, a player in goal, In goal, first
 * to N and the counters the records read. Compiled by inclusion from
 * test_main.c (it shares CHECK, kNone, sLcg, Lcg, RandomInputs, Setup,
 * Steps, Scenario, ScenarioAt and Wake). Scripted players of three skills
 * play the drills; their scores set the medal targets in game.c
 * (test_solo_medals prints the table). */

/* ------------------------------------------------------------ scripted players */

enum { SOLO_BEGINNER, SOLO_DECENT, SOLO_GOOD, SOLO_SKILLS };
static const char *const kSoloBotName[SOLO_SKILLS] = {"beginner", "decent", "good"};

typedef struct {
    int react;      /* ticks before going for a new puck, or to the lit spot */
    int top;        /* skating speed they push for, tenths of a unit a tick */
    int wobble;     /* percent of ticks the stick drifts a notch */
    int tol;        /* tin cans: how close (world units) a shot has to line up with a can */
    int gap;        /* tin cans: how far out from the net they're happy to shoot */
    int slalomTop;  /* boot slalom: speed through the gates */
    int lead;       /* boot slalom: how far ahead along a gate's line they look */
    int timing;     /* one-timers: ticks before the pass arrives they press Shoot */
    int jitter;     /* one-timers: how far off that they can be, either way */
    int faceoff;    /* faceoffs: ticks after the drop they press Pass */
} SoloSkill;

static const SoloSkill kSoloBot[SOLO_SKILLS] = {
    /* beginner */ {30, 26, 20, 5, 170, 26, 45, 9, 8, 16},
    /* decent   */ {10, 34, 8, 3, 80, 26, 25, 8, 4, 13},
    /* good     */ {3, 40, 0, 2, 50, 40, 20, 6, 1, 10},
};

static struct {
    int seen;       /* ticks since something new to react to */
    int pressed;    /* one-timers: this pass has had its Shoot */
    int jitter;     /* one-timers: this pass's timing error */
    int round;      /* tin cans: too close to the net, going round again */
    uint8_t way;    /* keep-away: the way it last looked to go */
    uint8_t last;   /* buttons held last tick */
} sSoloBot;

/* The stick direction nearest a vector, 0 for none. */
static uint8_t SoloDir(V2 v) {
    V2 n = V2_Norm(v);
    if (V2_IsZero(n)) return 0;
    int best = 1;
    fx bestDot = V2_Dot(Fx_DirVector(1), n);
    for (int d = 2; d <= DIR_COUNT; d++) {
        fx dot = V2_Dot(Fx_DirVector((uint8_t)d), n);
        if (dot > bestDot) { best = d; bestDot = dot; }
    }
    return (uint8_t)best;
}

/* Skate for a point: push the velocity toward one that gets there, easing
 * off inside `slow` units of it (0: full speed through). */
static uint8_t SoloSteer(const Skater *s, V2 target, int top, fx slow) {
    V2 to = V2_Sub(target, s->pos);
    fx d = V2_Len(to), want = FX_RATIO(top, 10);
    if (slow > 0 && d < slow) want = Fx_Mul(want, Fx_Div(d, slow));
    V2 err = V2_Sub(V2_Scale(V2_Norm(to), want), s->vel);
    if (V2_Len2(err) < (int64_t)FX_RATIO(25, 100) * FX_RATIO(25, 100)) return 0;
    return SoloDir(err);
}

/* A shaky hand: now and then the stick is a notch off. */
static uint8_t SoloWobble(uint8_t dir, const SoloSkill *k) {
    if (dir == 0 || (int)(Lcg() % 100) >= k->wobble) return dir;
    int off = (Lcg() % 2) ? 1 : -1;
    return (uint8_t)(1 + (dir - 1 + off + DIR_COUNT) % DIR_COUNT);
}

/* Where a shot along stick direction dir from the puck crosses the goal line
 * (Shoot sends it there), or a sentinel far off when that's no shot at the net. */
static fx SoloCrossAt(const Game *g, int dir) {
    V2 aim = Fx_DirVector((uint8_t)dir), at = g->puck.pos;
    V2 toNet = V2_Norm(V2_Sub(V2_Make(g->ice.goalX, 0), at));
    if (aim.x < FX_RATIO(3, 10) || V2_Dot(aim, toNet) <= FX_RATIO(766, 1000)) return FX_INT(9999);
    return at.y + Fx_Mul(aim.y, Fx_Div(g->ice.goalX - at.x, aim.x));
}

static PadInput SoloCansBot(const Game *g, int skill, const SoloSkill *k) {
    PadInput in = {0, 0};
    const Skater *s = &g->sk[0];
    const Puck *p = &g->puck;
    const Drill *d = &g->drill;
    if (d->wait > 0 || (p->carrier < 0 && p->lastTouch == 0)) {
        /* the shot's away: a good player already heads for the next puck */
        sSoloBot.seen = 0;
        if (skill == SOLO_GOOD) {
            int near = -1;
            for (int j = 0; j < d->propCount; j++)
                if (d->prop[j].kind == PROP_PUCK && !d->prop[j].down &&
                    (near < 0 || V2_Len2(V2_Sub(d->prop[j].pos, s->pos)) < V2_Len2(V2_Sub(d->prop[near].pos, s->pos)))) near = j;
            if (near >= 0) in.dir = SoloSteer(s, d->prop[near].pos, k->top, FX_INT(30));
        }
        return in;
    }
    if (p->carrier < 0) {
        /* a fresh puck: a moment to notice it, then go and get it */
        if (sSoloBot.seen++ < k->react) return in;
        in.dir = SoloWobble(SoloSteer(s, p->pos, k->top, 0), k);
        return in;
    }
    /* on the stick: shoot when a stick direction lines up with a standing can
     * (a beginner only shoots straight, a decent player a notch either way) */
    int can = -1;
    fx best = 0;
    for (int j = 0; j < d->propCount; j++) {
        const Prop *pr = &d->prop[j];
        if (pr->kind != PROP_CAN || pr->down) continue;
        fx dy = Fx_Abs(pr->pos.y - p->pos.y);
        if (can < 0 || dy < best) { can = j; best = dy; }
        if (p->pos.x < g->ice.goalX - FX_INT(k->gap + 40)) continue;
        for (int dir = 1; dir <= DIR_COUNT; dir++) {
            int notch = dir <= DIR_COUNT / 2 ? dir - 1 : DIR_COUNT + 1 - dir;
            if (notch > (skill == SOLO_BEGINNER ? 0 : skill == SOLO_DECENT ? 1 : 3)) continue;
            if (Fx_Abs(SoloCrossAt(g, dir) - pr->pos.y) <= FX_INT(k->tol)) {
                in.dir = (uint8_t)dir;
                in.buttons = BTN_SHOOT;
                return in;
            }
        }
    }
    /* else to a spot in line with the nearest can, then on toward the net straight */
    fx sx = g->ice.goalX - FX_INT(k->gap), cy = can >= 0 ? d->prop[can].pos.y : 0;
    if (s->pos.x > g->ice.goalX - FX_INT(40)) sSoloBot.round = 1; /* too close: round again */
    if (sSoloBot.round && s->pos.x < sx - FX_INT(30)) sSoloBot.round = 0;
    if (sSoloBot.round) in.dir = SoloSteer(s, V2_Make(sx - FX_INT(50), cy), k->top, FX_INT(30));
    else if (V2_Within(s->pos, V2_Make(sx, cy), FX_INT(16))) in.dir = 1;
    else in.dir = SoloSteer(s, V2_Make(sx, cy), k->top, FX_INT(40));
    in.dir = SoloWobble(in.dir, k);
    return in;
}

static PadInput SoloSlalomBot(const Game *g, const SoloSkill *k) {
    PadInput in = {0, 0};
    const Skater *s = &g->sk[0];
    const Puck *p = &g->puck;
    const Drill *d = &g->drill;
    if (p->carrier != 0) return in;
    if (d->step >= 5) {
        /* every gate done: in front of the net and shoot */
        if (s->pos.x > FX_INT(200) && Fx_Abs(p->pos.y) < FX_INT(10)) { in.dir = 1; in.buttons = BTN_SHOOT; return in; }
        in.dir = SoloWobble(SoloSteer(s, V2_Make(FX_INT(240), 0), k->slalomTop, 0), k);
        return in;
    }
    /* along the next gate's line: aim at a point a little ahead on it */
    fx gx = FX_INT(-230 + 110 * d->step), cy = FX_INT(d->step % 2 ? 60 : -60);
    fx ax = Fx_Min(s->pos.x + FX_INT(k->lead), gx + FX_INT(30));
    in.dir = SoloWobble(SoloSteer(s, V2_Make(ax, cy), k->slalomTop, 0), k);
    return in;
}

/* A good player looks ahead: for each stick direction, where you'd be in a
 * moment, and how much room the chasers (coming straight on) leave there. */
static uint8_t SoloKeepAwayPlan(const Game *g) {
    const Skater *s = &g->sk[0];
    int best = 0;
    fx bestRoom = 0;
    for (int d = 1; d <= DIR_COUNT; d++) {
        V2 dir = Fx_DirVector((uint8_t)d);
        V2 at = V2_Add(s->pos, V2_Add(V2_Scale(s->vel, FX_INT(8)), V2_Scale(dir, FX_INT(50))));
        fx room = FX_INT(9999);
        if (!Game_OnIce(g, at, FX_INT(30))) room = -FX_INT(200) - V2_Dist(at, Game_ClampToIce(g, at, FX_INT(30)));
        for (int j = TEAM_SIZE; j < SKATERS; j++) {
            fx r = V2_Dist(g->sk[j].pos, at) - Fx_Mul(V2_Len(g->sk[j].vel), FX_INT(14)) - FX_INT(20);
            if (r < room) room = r;
        }
        if (best == 0 || room > bestRoom) { best = d; bestRoom = room; }
    }
    return (uint8_t)best;
}

/* With the puck: away from the chasers (the nearer, the more) and off the
 * edges; a beginner looks up less often, sees the edges late and skates
 * slower with it. Without it: cut off where the puck is going, and check
 * the carrier when in reach. */
static PadInput SoloKeepAwayBot(const Game *g, int skill, const SoloSkill *k) {
    PadInput in = {0, 0};
    const Skater *s = &g->sk[0];
    const Puck *p = &g->puck;
    if (p->carrier == 0) {
        static const int kLook[SOLO_SKILLS] = {10, 4, 1}, kMargin[SOLO_SKILLS] = {40, 70, 100}, kPull[SOLO_SKILLS] = {8, 14, 25};
        static const int kCarry[SOLO_SKILLS] = {30, 40, 40}; /* a beginner holds back with the puck */
        if (sSoloBot.seen++ % kLook[skill] != 0) { in.dir = sSoloBot.way; return in; } /* still going the way it last looked */
        if (skill == SOLO_GOOD) {
            in.dir = SoloKeepAwayPlan(g);
        } else {
            V2 flee = V2_Make(0, 0);
            for (int j = TEAM_SIZE; j < SKATERS; j++) {
                V2 away = V2_Norm(V2_Sub(s->pos, g->sk[j].pos));
                fx dd = Fx_Max(V2_Dist(g->sk[j].pos, s->pos), FX_INT(20));
                flee = V2_Add(flee, V2_Scale(away, Fx_Div(FX_INT(100), dd)));
            }
            V2 back = V2_Sub(Game_ClampToIce(g, s->pos, FX_INT(kMargin[skill])), s->pos);
            flee = V2_Add(flee, V2_Scale(V2_Norm(back), FX_RATIO(kPull[skill], 10)));
            in.dir = SoloDir(flee);
        }
        if (V2_Len2(s->vel) > (int64_t)FX_RATIO(kCarry[skill], 10) * FX_RATIO(kCarry[skill], 10)) in.dir = 0;
        in.dir = SoloWobble(in.dir, k);
        sSoloBot.way = in.dir;
        return in;
    }
    sSoloBot.seen = 0;
    if (g->drill.wait > 0) {
        in.dir = SoloWobble(SoloSteer(s, V2_Make(0, 0), k->top, FX_INT(40)), k); /* it'll be dropped at centre ice */
        return in;
    }
    V2 at = p->carrier >= 0 ? g->sk[p->carrier].pos : p->pos, run = p->carrier >= 0 ? g->sk[p->carrier].vel : p->vel;
    fx ahead = Fx_Min(Fx_Div(V2_Dist(at, s->pos), FX_INT(4)), FX_INT(skill == SOLO_BEGINNER ? 0 : 20));
    in.dir = SoloWobble(SoloSteer(s, V2_Add(at, V2_Scale(run, ahead)), 45, 0), k); /* everyone chases flat out */
    if (p->carrier >= TEAM_SIZE && V2_Within(at, Game_StickPoint(s), FX_INT(24))) in.buttons = BTN_CHECK;
    return in;
}

#define SOLO_FEED_LOOK 30 /* ticks before the next feed the good player moves */

static PadInput SoloFeedBot(const Game *g, int skill, const SoloSkill *k) {
    PadInput in = {0, 0};
    const Skater *s = &g->sk[0];
    const Puck *p = &g->puck;
    const Drill *d = &g->drill;
    if (p->carrier == 0) {
        /* took it on the stick: shoot at once, for the far side */
        fx side = g->gk[1].pos.y > 0 ? FX_INT(-30) : FX_INT(30);
        in.dir = SoloDir(V2_Sub(V2_Make(g->ice.goalX, side), p->pos));
        in.buttons = BTN_SHOOT;
        return in;
    }
    V2 spot = V2_Make(0, 0), others = V2_Make(0, 0);
    for (int j = 0; j < d->propCount; j++) {
        if (d->prop[j].kind != PROP_SPOT) continue;
        if (d->prop[j].lit) spot = d->prop[j].pos;
        else others = V2_Add(others, V2_Scale(d->prop[j].pos, FX_RATIO(1, 2)));
    }
    if (d->wait > 0) {
        /* the next spot is one of the other two: a good player waits between them */
        sSoloBot.pressed = 0;
        sSoloBot.seen = 0;
        if (skill == SOLO_GOOD && d->wait < SOLO_FEED_LOOK) in.dir = SoloSteer(s, others, k->top, FX_INT(50));
        return in;
    }
    if (p->carrier == 1) {
        if (sSoloBot.seen++ < k->react) return in;
        sSoloBot.pressed = 0;
        sSoloBot.jitter = k->jitter ? (int)(Lcg() % (uint32_t)(2 * k->jitter + 1)) - k->jitter : 0;
        in.dir = SoloWobble(SoloSteer(s, spot, k->top, FX_INT(70)), k);
        return in;
    }
    if (p->flight == FLIGHT_PASS && p->passTo == 0) {
        /* the pass is coming: hold still, and Shoot just before it gets here */
        fx speed = Fx_Max(V2_Len(p->vel), FX_ONE);
        int eta = (V2_Dist(p->pos, Game_StickPoint(s)) - RECEIVE_R) / speed;
        if (!sSoloBot.pressed && eta <= k->timing + sSoloBot.jitter) { in.buttons = BTN_SHOOT; sSoloBot.pressed = 1; }
        in.dir = SoloSteer(s, s->pos, k->top, FX_INT(70));
        return in;
    }
    return in;
}

static PadInput SoloFaceoffBot(const Game *g, const SoloSkill *k) {
    PadInput in = {0, 0};
    if (g->phase == PH_FACEOFF && g->phaseTicks + 1 - g->dropAt == k->faceoff) in.buttons = BTN_PASS;
    return in;
}

static PadInput SoloBot(const Game *g, int skill) {
    const SoloSkill *k = &kSoloBot[skill];
    PadInput in = {0, 0};
    if (g->phase == PH_PLAY || g->phase == PH_FACEOFF) {
        switch (g->setup.drill) {
            case DRILL_CANS: in = SoloCansBot(g, skill, k); break;
            case DRILL_SLALOM: in = SoloSlalomBot(g, k); break;
            case DRILL_KEEPAWAY: in = SoloKeepAwayBot(g, skill, k); break;
            case DRILL_ONETIMER: in = SoloFeedBot(g, skill, k); break;
            case DRILL_FACEOFF: in = SoloFaceoffBot(g, k); break;
            default: break;
        }
    }
    /* a button held last tick is let go first, so every press is a fresh one */
    if (in.buttons & sSoloBot.last) in.buttons = 0;
    sSoloBot.last = in.buttons;
    return in;
}

static void SoloSetup(GameSetup *s, int drill, uint64_t seed) {
    Game_DefaultSetup(s, seed);
    s->mode = MODE_DRILL;
    s->drill = (uint8_t)drill;
}

/* One drill played start to finish by a scripted player. */
static void SoloBotDrill(Game *g, int drill, uint64_t seed, int skill) {
    GameSetup s;
    SoloSetup(&s, drill, seed);
    Game_Init(g, &s);
    memset(&sSoloBot, 0, sizeof(sSoloBot));
    sLcg = (uint32_t)(seed * 2654435761u) + (uint32_t)skill * 7u + 1u;
    for (int t = 0; t < 60 * 120 && g->phase != PH_OVER; t++) {
        PadInput in[MAX_PLAYERS] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
        in[0] = SoloBot(g, skill);
        Game_Step(g, in);
    }
}

/* ------------------------------------------------------------ helpers */

static void SoloStep(Game *g, uint8_t dir, uint8_t buttons) {
    PadInput in[MAX_PLAYERS] = {{dir, buttons}, {0, 0}, {0, 0}, {0, 0}};
    Game_Step(g, in);
}

/* A drill, through its Ready: the next tick is the first of play. */
static void SoloGo(Game *g, int drill, uint64_t seed) {
    GameSetup s;
    SoloSetup(&s, drill, seed);
    Game_Init(g, &s);
    for (int t = 0; t < 200 && g->phase == PH_READY; t++) Game_Step(g, kNone);
}

static void SoloPuck(Game *g, int carrier, V2 at, V2 vel, int lastTouch, int flight) {
    Puck *p = &g->puck;
    memset(p, 0, sizeof(*p));
    p->carrier = (int8_t)carrier;
    p->lastTouch = (int8_t)lastTouch;
    p->prevTouch = -1;
    p->passTo = -1;
    p->heldBy = -1;
    p->savedBy = -1;
    p->pos = carrier >= 0 ? Game_StickPoint(&g->sk[carrier]) : at;
    p->vel = vel;
    p->flight = (uint8_t)flight;
}

/* Skater 0 standing at (x, y), facing a way, the puck on the stick. */
static void SoloHolding(Game *g, fx x, fx y, V2 face) {
    Skater *s = &g->sk[0];
    s->pos = V2_Make(x, y);
    s->face = face;
    s->vel = V2_Make(0, 0);
    s->actCool = s->noPickup = s->charge = 0;
    SoloPuck(g, 0, s->pos, V2_Make(0, 0), 0, FLIGHT_NONE);
}

/* Steps until a drill's try ends, up to n ticks: true if it did. */
static bool SoloUntilTry(Game *g, int n) {
    for (int t = 0; t < n; t++) {
        Game_Step(g, kNone);
        if (g->events & EV_DRILL_TRY) return true;
    }
    return false;
}

static const Prop *SoloProp(const Drill *d, int kind, fx x, fx y) {
    for (int k = 0; k < d->propCount; k++)
        if (d->prop[k].kind == kind && d->prop[k].pos.x == x && d->prop[k].pos.y == y) return &d->prop[k];
    return NULL;
}

/* Props of a kind (down: 0 standing, 1 down, -1 either). */
static int SoloCountProps(const Drill *d, int kind, int down) {
    int n = 0;
    for (int k = 0; k < d->propCount; k++) n += d->prop[k].kind == kind && (down < 0 || d->prop[k].down == down);
    return n;
}

static bool SoloBoardName(const char *s) {
    int n = 0;
    for (; s[n]; n++)
        if (!((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= '0' && s[n] <= '9') || s[n] == '-')) return false;
    return n >= 1 && n <= 24;
}

/* ------------------------------------------------------------ set-up */

static void test_solo_setup(void) {
    static const char *const kNames[DRILL_COUNT] = {"", "Tin cans", "Boot slalom", "Keep-away", "One-timers", "Faceoffs"};
    static const char *const kModes[DRILL_COUNT] = {"", "drill-cans", "drill-slalom", "drill-keepaway", "drill-onetimer", "drill-faceoff"};
    bool names = true, modes = true, venues = true, medals = true;
    for (int d = DRILL_CANS; d < DRILL_COUNT; d++) {
        if (strcmp(Game_DrillName(d), kNames[d]) != 0) names = false;
        if (strcmp(Game_DrillMode(d), kModes[d]) != 0 || !SoloBoardName(Game_DrillMode(d))) modes = false;
        if (Game_DrillVenue(d) != (d == DRILL_ONETIMER || d == DRILL_FACEOFF ? VENUE_RINK : VENUE_POND)) venues = false;
        long b = Game_DrillTarget(d, MEDAL_BRONZE), sv = Game_DrillTarget(d, MEDAL_SILVER), gd = Game_DrillTarget(d, MEDAL_GOLD);
        if (!(0 < b && b < sv && sv < gd)) medals = false;
        if (Game_DrillMedal(d, b - 1) != MEDAL_NONE || Game_DrillMedal(d, b) != MEDAL_BRONZE || Game_DrillMedal(d, sv - 1) != MEDAL_BRONZE ||
            Game_DrillMedal(d, sv) != MEDAL_SILVER || Game_DrillMedal(d, gd - 1) != MEDAL_SILVER || Game_DrillMedal(d, gd) != MEDAL_GOLD ||
            Game_DrillMedal(d, 1000000) != MEDAL_GOLD || Game_DrillMedal(d, -5) != MEDAL_NONE)
            medals = false;
    }
    CHECK(names, "drills: their names");
    CHECK(modes, "drills: their boards' names, fit for the score files");
    CHECK(venues, "drills: the pond for cans, slalom and keep-away, the town rink for one-timers and faceoffs");
    CHECK(medals, "drills: bronze, silver and gold from one table of targets");
    CHECK(Game_DrillName(DRILL_NONE)[0] == '\0' && Game_DrillName(DRILL_COUNT)[0] == '\0' && Game_DrillMode(-1)[0] == '\0' &&
          Game_DrillMedal(DRILL_NONE, 99999) == MEDAL_NONE && Game_DrillTarget(DRILL_CANS, MEDAL_NONE) == 0 && Game_DrillTarget(DRILL_COUNT, MEDAL_GOLD) == 0,
          "drills: no drill, or a bad one, has no name and no medals");

    GameSetup s;
    static Game g;
    Game_DefaultSetup(&s, 1);
    s.mode = MODE_DRILL;
    s.drill = DRILL_NONE;
    Game_Init(&g, &s);
    bool asMatch = g.setup.mode == MODE_MATCH && g.phase == PH_FACEOFF;
    s.drill = DRILL_COUNT + 3;
    Game_Init(&g, &s);
    asMatch = asMatch && g.setup.mode == MODE_MATCH && g.setup.drill == DRILL_NONE;
    s.mode = 9;
    Game_Init(&g, &s);
    CHECK(asMatch && g.setup.mode == MODE_MATCH, "setup: a drill with no drill, or a mode that doesn't exist, is a match");
    Game_DefaultSetup(&s, 2);
    s.drill = DRILL_CANS;
    s.goalsToWin = 200;
    s.goalieBy[0] = MAX_PLAYERS + 1;
    s.goalieBy[1] = 250;
    Game_Init(&g, &s);
    CHECK(g.setup.drill == DRILL_NONE && g.setup.goalsToWin == 9 && g.setup.goalieBy[0] == 0 && g.setup.goalieBy[1] == 0,
          "setup: the new fields are kept in range");
    Game_DefaultSetup(&s, 3);
    s.mode = MODE_SHOOTOUT;
    s.goalsToWin = 3;
    Game_Init(&g, &s);
    CHECK(g.setup.goalsToWin == 0 && !Game_KeeperShootout(&g) && g.sk[0].player == 0,
          "setup: first to N is for matches, and a shootout with nobody in goal is the usual one");

    /* a drill sets its own stage */
    Game_DefaultSetup(&s, 4);
    s.mode = MODE_DRILL;
    s.drill = DRILL_KEEPAWAY;
    s.venue = VENUE_ARENA;
    s.twist = TWIST_BLIZZARD;
    s.periods = 3;
    s.goalsToWin = 3;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = (int8_t)(p % 2);
    s.goalieBy[0] = 2;
    s.goalieBy[1] = 3;
    s.build[0][0] = BUILD_BIG;
    s.trait[0][0] = TRAIT_CANNON;
    s.teamLevel[1] = DIFF_HARD;
    Game_Init(&g, &s);
    bool slots = g.setup.slotTeam[0] == 0 && g.slotSkater[0] == 0 && g.sk[0].player == 0;
    for (int p = 1; p < MAX_PLAYERS; p++) if (g.setup.slotTeam[p] != -1 || g.slotSkater[p] != -1) slots = false;
    CHECK(g.setup.venue == VENUE_POND && g.setup.twist == TWIST_NONE && g.setup.periods == 1 && g.snowPerTick == 0 && g.setup.goalsToWin == 0 &&
          g.setup.goalieBy[0] == 0 && g.setup.goalieBy[1] == 0, "setup: a drill picks its venue: no twist, one period, no snow, nobody in goal");
    CHECK(slots, "setup: a drill is one player, slot 0, on skater 0");
    CHECK(g.sk[0].build == BUILD_QUICK && g.sk[0].trait == TRAIT_NONE && g.setup.teamLevel[1] == DIFF_EASY,
          "setup: and the same line-ups for everyone, so the boards compare");
    CHECK(g.phase == PH_READY && g.drill.lastResult == -1 && !Game_JoinPlayer(&g, 1, 0), "setup: it starts at Ready, and nobody drops in");

    Game_DefaultSetup(&s, 5);
    s.venue = VENUE_RINK;
    Game_Init(&g, &s);
    CHECK(g.gk[0].player == -1 && g.gk[1].player == -1 && Game_GoalieTeamOf(&g, 0) == -1 && Game_GoalieTeamOf(&g, -1) == -1 &&
          Game_GoalieTeamOf(&g, MAX_PLAYERS) == -1, "setup: every goalie is the computer's unless a player takes it");
}

/* ------------------------------------------------------------ the layouts */

static void test_solo_layouts(void) {
    static Game g;
    GameSetup s;
    SoloSetup(&s, DRILL_CANS, 11);
    Game_Init(&g, &s);
    int benched = 0;
    for (int i = 1; i < SKATERS; i++) benched += g.sk[i].benched;
    fx gx = g.ice.goalX;
    CHECK(g.phase == PH_READY && benched == SKATERS - 1 && !g.sk[0].benched && g.sk[0].pos.x == FX_INT(-40) && g.sk[0].pos.y == 0 &&
          g.sk[0].face.x == FX_ONE && g.puck.carrier == 0, "cans: you at centre ice with the puck, alone");
    const Prop *mid = SoloProp(&g.drill, PROP_CAN, gx, 0);
    bool spares = SoloCountProps(&g.drill, PROP_PUCK, 0) == 4 && SoloProp(&g.drill, PROP_PUCK, FX_INT(165), FX_INT(-110)) && SoloProp(&g.drill, PROP_PUCK, FX_INT(190), FX_INT(45));
    bool cans = SoloCountProps(&g.drill, PROP_CAN, 0) == 3 && SoloProp(&g.drill, PROP_CAN, gx, FX_INT(-20)) && SoloProp(&g.drill, PROP_CAN, gx, FX_INT(20)) && mid && mid->group == 1;
    CHECK(spares && cans && g.drill.step == 1 && g.drill.clock == 45 * TICK_HZ && Game_ClockSeconds(&g) == 45,
          "cans: four spare pucks, a rack of three on the net, 45 seconds");
    V2 at = g.sk[0].pos;
    bool still = true;
    for (int t = 0; t < 89; t++) {
        SoloStep(&g, 1, (uint8_t)(t % 2 ? BTN_SHOOT : 0));
        if (g.phase != PH_READY || !V2_Within(g.sk[0].pos, at, 0) || g.puck.carrier != 0) still = false;
    }
    CHECK(still && g.drill.clock == 45 * TICK_HZ, "ready: nothing moves and the clock waits");
    SoloStep(&g, 0, 0);
    CHECK(g.phase == PH_PLAY && (g.events & EV_DROP) && Game_PuckDropped(&g), "ready: then go");

    SoloSetup(&s, DRILL_SLALOM, 12);
    Game_Init(&g, &s);
    bool boots = SoloCountProps(&g.drill, PROP_BOOT, 0) == 10;
    for (int k = 0; k < 5; k++) {
        fx x = FX_INT(-230 + 110 * k), cy = FX_INT(k % 2 ? 60 : -60);
        const Prop *a = SoloProp(&g.drill, PROP_BOOT, x, cy - FX_INT(26)), *b = SoloProp(&g.drill, PROP_BOOT, x, cy + FX_INT(26));
        if (!a || !b || a->group != k || b->group != k || a->lit != (k == 0) || b->lit != (k == 0)) boots = false;
    }
    CHECK(boots && g.sk[0].pos.x == FX_INT(-340) && g.puck.carrier == 0 && g.drill.clock == 0 && g.drill.step == 0,
          "slalom: five gates of boots, the first lit, you at the far end with the puck");

    SoloSetup(&s, DRILL_KEEPAWAY, 13);
    Game_Init(&g, &s);
    bool chasers = g.sk[1].benched && g.sk[2].benched && !g.sk[TEAM_SIZE].benched && !g.sk[TEAM_SIZE + 1].benched && !g.sk[TEAM_SIZE + 2].benched &&
                   g.sk[TEAM_SIZE + 3].benched && g.sk[TEAM_SIZE + 4].benched && g.sk[TEAM_SIZE].pos.x == FX_INT(250) && g.sk[TEAM_SIZE].pos.y == FX_INT(-120) &&
                   g.sk[TEAM_SIZE + 2].pos.x == FX_INT(-250) && g.sk[TEAM_SIZE].face.x < 0 && g.sk[TEAM_SIZE + 2].face.x > 0;
    CHECK(chasers && V2_IsZero(g.sk[0].pos) && g.puck.carrier == 0 && g.drill.clock == 45 * TICK_HZ && g.setup.teamLevel[1] == DIFF_EASY,
          "keep-away: you at centre ice with the puck, three chasers around you");

    SoloSetup(&s, DRILL_ONETIMER, 14);
    Game_Init(&g, &s);
    bool feeder = !g.sk[1].benched && g.sk[1].pos.x == FX_INT(270) && g.sk[1].pos.y == FX_INT(-150) && g.puck.carrier == 1 && g.sk[1].player == -1;
    bool rest = g.sk[2].benched && g.sk[3].benched && g.sk[4].benched && g.sk[5].benched && g.gk[1].present && !g.gk[0].present && g.gk[1].style == GOALIE_BUTTERFLY;
    int lit = 0;
    for (int k = 0; k < g.drill.propCount; k++) lit += g.drill.prop[k].kind == PROP_SPOT && g.drill.prop[k].lit;
    CHECK(g.setup.venue == VENUE_RINK && feeder && rest && g.sk[0].pos.x == FX_INT(150) && SoloCountProps(&g.drill, PROP_SPOT, -1) == 3 && lit == 1 &&
          SoloProp(&g.drill, PROP_SPOT, FX_INT(205), 0) && g.drill.prop[g.drill.step].lit,
          "one-timers: the town rink, the feeder by the net with the puck, three spots and one lit");

    SoloSetup(&s, DRILL_FACEOFF, 15);
    Game_Init(&g, &s);
    int on = 0;
    for (int i = 0; i < SKATERS; i++) on += !g.sk[i].benched;
    CHECK(g.setup.venue == VENUE_RINK && on == SKATERS && g.centre[0] == 0 && g.centre[1] == TEAM_SIZE && g.gk[0].present && g.gk[1].present &&
          g.drill.step == 0 && g.drill.clock == 0 && g.aiFaceoff[1] >= 26 && g.aiFaceoff[1] <= 29 && !Game_PuckDropped(&g),
          "faceoffs: everyone lined up for the look, your centre against theirs");
    for (int t = 0; t < 90; t++) Game_Step(&g, kNone);
    CHECK(g.phase == PH_FACEOFF && !(g.events & EV_DROP) && g.phaseTicks == 0, "faceoffs: after Ready, the first draw");
}

/* ------------------------------------------------------------ tin cans */

static void test_solo_cans(void) {
    static Game g;
    SoloGo(&g, DRILL_CANS, 21);
    V2 right = V2_Make(FX_ONE, 0);
    fx gx = g.ice.goalX;
    /* from close in, lined up with the middle can: it can't miss */
    SoloHolding(&g, gx - FX_INT(33), 0, right);
    SoloStep(&g, 1, BTN_SHOOT);
    CHECK((g.events & EV_SHOT) && g.drill.tries == 1, "cans: a shot is a try");
    bool tried = SoloUntilTry(&g, 40);
    const Prop *mid = SoloProp(&g.drill, PROP_CAN, gx, 0);
    CHECK(tried && (g.events & EV_CAN) && mid && mid->down && mid->fly.x > 0 && g.drill.count == 1 && g.drill.points == 100 &&
          g.drill.lastResult == 1 && g.drill.lastPoints == 100 && g.drill.streak == 1, "cans: a shot into the net at a can knocks it off: 100");
    CHECK(g.puck.pos.x > gx && g.puck.pos.x < gx + g.ice.netDepth && V2_IsZero(g.puck.vel) && g.drill.wait > 0 && g.score[0] == 0 && g.phase == PH_PLAY,
          "cans: the puck stays dead in the net, and it isn't a goal");
    /* the next puck is the spare nearest you, 20 ticks later */
    int after = 0;
    while (g.drill.wait > 1) { Game_Step(&g, kNone); after++; }
    g.sk[0].pos = V2_Make(FX_INT(150), FX_INT(95));
    g.sk[0].vel = V2_Make(0, 0);
    Game_Step(&g, kNone);
    after++;
    const Prop *spare = SoloProp(&g.drill, PROP_PUCK, FX_INT(165), FX_INT(110));
    CHECK(after == 20 && spare && spare->down && g.puck.pos.x == FX_INT(165) && g.puck.pos.y == FX_INT(110) && g.puck.carrier == -1 && g.puck.lastTouch == -1,
          "cans: 20 ticks later the spare nearest you is the next puck, where it lies");
    /* the middle can's down: the same shot hits nothing standing */
    SoloHolding(&g, gx - FX_INT(33), 0, right);
    SoloStep(&g, 1, BTN_SHOOT);
    tried = SoloUntilTry(&g, 40);
    CHECK(tried && !(g.events & EV_CAN) && g.drill.lastResult == 0 && g.drill.lastPoints == 0 && g.drill.streak == 0 && g.drill.points == 100,
          "cans: a shot at a fallen can is a miss, and the streak is gone");
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    SoloHolding(&g, gx - FX_INT(33), FX_INT(20), right);
    SoloStep(&g, 1, BTN_SHOOT);
    SoloUntilTry(&g, 40);
    bool second = g.drill.lastPoints == 100 && g.drill.streak == 1;
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    SoloHolding(&g, gx - FX_INT(33), FX_INT(-20), right);
    SoloStep(&g, 1, BTN_SHOOT);
    SoloUntilTry(&g, 40);
    CHECK(second && g.drill.lastPoints == 125 + 150 && g.drill.points == 100 + 100 + 275 && g.drill.count == 3 && SoloCountProps(&g.drill, PROP_CAN, 0) == 0,
          "cans: hits in a row score more, and clearing the rack is 150 more");
    int rack = 0;
    while (g.drill.step == 1 && rack < 100) { Game_Step(&g, kNone); rack++; }
    bool four = SoloCountProps(&g.drill, PROP_CAN, 0) == 4 && SoloCountProps(&g.drill, PROP_CAN, -1) == 4 && SoloProp(&g.drill, PROP_CAN, gx, FX_INT(-21)) &&
                SoloProp(&g.drill, PROP_CAN, gx, FX_INT(7)) && SoloProp(&g.drill, PROP_CAN, gx, FX_INT(7))->group == 2;
    CHECK(rack == 40 && g.drill.step == 2 && four, "cans: 40 ticks later the next rack: four, closer together");
    /* wide of the net: dead past the goal line, a miss */
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    SoloHolding(&g, FX_INT(200), FX_INT(120), right);
    SoloStep(&g, 1, BTN_SHOOT);
    tried = SoloUntilTry(&g, 60);
    CHECK(tried && g.drill.lastResult == 0 && g.drill.streak == 0, "cans: a shot wide of the net is a miss");
    /* off the post: a miss at once */
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    SoloPuck(&g, -1, V2_Make(gx - FX_INT(20), FX_INT(28)), V2_Make(FX_INT(6), 0), 0, FLIGHT_SHOT);
    Game_Step(&g, kNone);
    tried = (g.events & EV_DRILL_TRY) != 0;
    if (!tried) tried = SoloUntilTry(&g, 3);
    CHECK(tried && g.drill.lastResult == 0, "cans: a shot off the frame is a miss straight away");
    /* the spares all used: a friend dumps the bucket again */
    for (int k = 0; k < g.drill.propCount; k++) if (g.drill.prop[k].kind == PROP_PUCK) g.drill.prop[k].down = 1;
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    CHECK(SoloCountProps(&g.drill, PROP_PUCK, 0) == 3 && g.puck.lastTouch == -1 && g.puck.carrier == -1, "cans: no spares left, all four come back");

    /* the clock: at zero a shot already away finishes, then it's over */
    SoloGo(&g, DRILL_CANS, 22);
    g.drill.clock = 1;
    SoloHolding(&g, gx - FX_INT(150), 0, right);
    SoloStep(&g, 1, BTN_SHOOT);
    bool waits = g.phase == PH_PLAY && g.drill.clock == 0;
    tried = SoloUntilTry(&g, 60);
    CHECK(waits && tried && g.phase == PH_OVER && g.drill.done && (g.events & EV_GAME_OVER) && g.drill.points == (g.drill.lastResult ? 100 : 0) &&
          g.drill.medal == Game_DrillMedal(DRILL_CANS, g.drill.points) && g.winner == 0, "cans: the last shot counts, then it's over");
    SoloGo(&g, DRILL_CANS, 23);
    g.drill.clock = 1;
    Game_Step(&g, kNone);
    CHECK(g.phase == PH_OVER && g.drill.done && g.drill.medal == MEDAL_NONE, "cans: with no shot away, over at zero");
    SoloGo(&g, DRILL_CANS, 24);
    g.drill.clock = 1;
    SoloPuck(&g, -1, V2_Make(FX_INT(-300), 0), V2_Make(FX_ONE, 0), 0, FLIGHT_SHOT); /* a slow one, far out */
    int extra = 0;
    while (g.phase == PH_PLAY && extra < 200) { Game_Step(&g, kNone); extra++; }
    CHECK(g.phase == PH_OVER && extra == 61 && g.drill.lastResult == 0, "cans: but a shot gets 60 ticks at most");
}

/* ------------------------------------------------------------ the slalom */

static void test_solo_slalom(void) {
    static Game g;
    SoloGo(&g, DRILL_SLALOM, 31);
    V2 right = V2_Make(FX_ONE, 0), left = V2_Make(-FX_ONE, 0);
    int gates = 0;
    SoloHolding(&g, FX_INT(-260), FX_INT(-60), right);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 1, 0); gates += (g.events & EV_GATE) != 0; }
    const Prop *next = SoloProp(&g.drill, PROP_BOOT, FX_INT(-120), FX_INT(34)), *first = SoloProp(&g.drill, PROP_BOOT, FX_INT(-230), FX_INT(-86));
    CHECK(gates == 1 && g.drill.step == 1 && g.drill.count == 1 && g.drill.points == 100 && next && next->lit && first && !first->lit && g.drill.penalty == 0,
          "slalom: through the next gate with the puck: 100, and the next gate lights");
    /* the gate after next, the wrong way, without the puck, outside the boots: nothing */
    SoloHolding(&g, FX_INT(-40), FX_INT(-60), right);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 1, 0); gates += (g.events & EV_GATE) != 0; }
    bool order = gates == 1 && g.drill.step == 1;
    SoloHolding(&g, FX_INT(-100), FX_INT(60), left);
    g.sk[0].vel = V2_Make(FX_INT(-3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 17, 0); gates += (g.events & EV_GATE) != 0; }
    bool wrongWay = gates == 1 && g.drill.step == 1;
    SoloHolding(&g, FX_INT(-150), FX_INT(60), right);
    SoloPuck(&g, -1, V2_Make(0, FX_INT(170)), V2_Make(0, 0), -1, FLIGHT_NONE);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 1, 0); gates += (g.events & EV_GATE) != 0; }
    bool noPuck = gates == 1 && g.drill.step == 1;
    SoloHolding(&g, FX_INT(-150), FX_INT(130), right);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 1, 0); gates += (g.events & EV_GATE) != 0; }
    bool outside = gates == 1 && g.drill.step == 1 && g.drill.penalty == 0;
    CHECK(order && wrongWay && noPuck && outside, "slalom: out of order, the wrong way, without the puck or outside the boots does nothing");
    SoloHolding(&g, FX_INT(-150), FX_INT(60), right);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    for (int t = 0; t < 20; t++) { SoloStep(&g, 1, 0); gates += (g.events & EV_GATE) != 0; }
    CHECK(gates == 2 && g.drill.step == 2 && g.drill.points == 200, "slalom: then through it properly");
    /* boots: two seconds each, once */
    SoloHolding(&g, FX_INT(-50), FX_INT(-86), right);
    g.sk[0].vel = V2_Make(FX_INT(3), 0);
    int knocked = 0;
    for (int t = 0; t < 30; t++) { SoloStep(&g, 1, 0); knocked += (g.events & EV_BOOT) != 0; }
    const Prop *boot = SoloProp(&g.drill, PROP_BOOT, FX_INT(-10), FX_INT(-86));
    CHECK(knocked == 1 && boot && boot->down && boot->fly.x > 0 && g.drill.penalty == 120 && g.drill.step == 2,
          "slalom: a boot you touch goes over, away from you: two seconds, once");
    SoloHolding(&g, FX_INT(-200), FX_INT(150), right);
    SoloPuck(&g, -1, V2_Make(FX_INT(80), FX_INT(34)), V2_Make(FX_INT(2), 0), -1, FLIGHT_NONE);
    for (int t = 0; t < 20; t++) { Game_Step(&g, kNone); knocked += (g.events & EV_BOOT) != 0; }
    CHECK(knocked == 2 && g.drill.penalty == 240 && SoloProp(&g.drill, PROP_BOOT, FX_INT(100), FX_INT(34))->down, "slalom: so does one the loose puck touches");
    /* into the net early: no good, and the puck comes back to your stick */
    SoloHolding(&g, g.ice.goalX - FX_INT(40), 0, right);
    SoloStep(&g, 1, BTN_SHOOT);
    bool tried = SoloUntilTry(&g, 30);
    bool early = tried && g.drill.lastResult == 0 && !g.drill.finished && g.phase == PH_PLAY;
    int back = 0;
    while (g.puck.carrier != 0 && back < 100) { Game_Step(&g, kNone); back++; }
    CHECK(early && back == 30 && g.puck.lastTouch == 0, "slalom: into the net before the gates is no good; 30 ticks later the puck is back on your stick");
    /* every gate done, into the net: finished, the time left is the bonus */
    g.drill.step = 5;
    int pointsBefore = g.drill.points;
    SoloHolding(&g, g.ice.goalX - FX_INT(40), 0, right);
    SoloStep(&g, 1, BTN_SHOOT);
    SoloUntilTry(&g, 30);
    int bonus = 60 * TICK_HZ - (g.drill.clock + g.drill.penalty);
    CHECK(g.phase == PH_OVER && g.drill.finished && g.drill.done && g.drill.lastResult == 1 && g.drill.lastPoints == bonus && bonus > 0 &&
          g.drill.points == pointsBefore + bonus && g.drill.medal == Game_DrillMedal(DRILL_SLALOM, g.drill.points),
          "slalom: through them all and into the net: finished, the time left over is points");
    /* the time runs up with the boots in it; at 60 s it's over */
    SoloGo(&g, DRILL_SLALOM, 32);
    g.drill.penalty = 240;
    g.drill.clock = 60 * TICK_HZ - 240 - 2;
    Game_Step(&g, kNone);
    bool notYet = g.phase == PH_PLAY;
    Game_Step(&g, kNone);
    CHECK(notYet && g.phase == PH_OVER && !g.drill.finished && g.drill.points == 0 && g.drill.medal == MEDAL_NONE, "slalom: out of time at 60 seconds, boots counted");
}

/* ------------------------------------------------------------ keep-away */

static void test_solo_keepaway(void) {
    static Game g;
    SoloGo(&g, DRILL_KEEPAWAY, 41);
    for (int t = 0; t < 30; t++) Game_Step(&g, kNone);
    CHECK(g.puck.carrier == 0 && g.drill.held == 30 && g.drill.points == 30 && g.drill.timer == 30 && g.drill.tries == 1 && g.setup.teamLevel[1] == DIFF_EASY,
          "keep-away: every tick the puck is yours scores");
    g.drill.clock = 45 * TICK_HZ - 15 * TICK_HZ;
    Game_Step(&g, kNone);
    bool normal = g.setup.teamLevel[1] == DIFF_NORMAL;
    g.drill.clock = 45 * TICK_HZ - 30 * TICK_HZ;
    Game_Step(&g, kNone);
    CHECK(normal && g.setup.teamLevel[1] == DIFF_HARD, "keep-away: the chasers sharpen at 15 and 30 seconds");
    int spell = g.drill.timer;
    g.sk[TEAM_SIZE].pos = V2_Make(FX_INT(200), FX_INT(100)); /* they have it, well away from you */
    SoloPuck(&g, TEAM_SIZE, V2_Make(0, 0), V2_Make(0, 0), TEAM_SIZE, FLIGHT_NONE);
    Game_Step(&g, kNone);
    CHECK((g.events & EV_DRILL_TRY) && g.drill.lastResult == 1 && g.drill.lastPoints == spell && g.drill.timer == 0,
          "keep-away: losing it ends the spell, and says how long it was");
    for (int i = TEAM_SIZE; i < SKATERS; i++) g.sk[i].stun = 30000; /* parked for the rest */
    SoloPuck(&g, -1, V2_Make(FX_INT(100), FX_INT(160)), V2_Make(0, 0), TEAM_SIZE, FLIGHT_NONE);
    g.puck.buried = 50;
    Game_Step(&g, kNone);
    bool out = g.drill.wait > 0;
    int ticks = 0;
    while (g.drill.wait > 0 && ticks < 100) { Game_Step(&g, kNone); ticks++; }
    CHECK(out && ticks == 30 && V2_IsZero(g.puck.pos) && g.puck.carrier == -1 && g.puck.lastTouch == -1 && g.puck.buried == 0,
          "keep-away: a dead puck is dropped at centre ice 30 ticks later");
    SoloPuck(&g, -1, V2_Make(g.ice.goalX - FX_INT(20), 0), V2_Make(FX_INT(5), 0), TEAM_SIZE, FLIGHT_NONE);
    for (ticks = 0; ticks < 20 && g.drill.wait == 0; ticks++) Game_Step(&g, kNone);
    CHECK(g.drill.wait > 0 && g.puck.pos.x > g.ice.goalX && g.score[1] == 0 && g.score[0] == 0, "keep-away: a puck in a net is dead too, no goal");

    /* the whole drill standing still: they take it, and keep it from you */
    SoloGo(&g, DRILL_KEEPAWAY, 42);
    int t = 0, stolenAt = -1;
    fx gapAtSteal = 0, gapLater = 0;
    while (g.phase == PH_PLAY && t < 5000) {
        Game_Step(&g, kNone);
        t++;
        if (stolenAt < 0 && g.puck.carrier >= TEAM_SIZE) { stolenAt = t; gapAtSteal = V2_Dist(g.puck.pos, g.sk[0].pos); }
        if (stolenAt > 0 && t == stolenAt + 40) gapLater = V2_Dist(g.puck.pos, g.sk[0].pos);
    }
    CHECK(g.phase == PH_OVER && t == 45 * TICK_HZ && g.drill.done && (g.events & EV_GAME_OVER) && g.drill.held == g.drill.points &&
          g.drill.medal == Game_DrillMedal(DRILL_KEEPAWAY, g.drill.points), "keep-away: 45 seconds, then the medal");
    CHECK(stolenAt > 0 && gapLater > gapAtSteal, "keep-away: stand still and they take it, and skate it away from you");
}

/* ------------------------------------------------------------ one-timers */

/* The lit spot. */
static V2 SoloLitSpot(const Game *g) { return g->drill.prop[g->drill.step].pos; }

/* Waits for the feed in the lit spot and one-times it: true if a one-timer went. */
static bool SoloOneTimer(Game *g, bool oneTime) {
    while (g->drill.wait > 0) Game_Step(g, kNone);
    g->sk[0].pos = SoloLitSpot(g);
    g->sk[0].vel = V2_Make(0, 0);
    bool one = false;
    for (int t = 0; t < 80 && !(g->events & EV_DRILL_TRY); t++) {
        fx d = V2_Dist(g->puck.pos, Game_StickPoint(&g->sk[0]));
        SoloStep(g, 0, (uint8_t)(oneTime && g->puck.flight == FLIGHT_PASS && d < FX_INT(60) ? BTN_SHOOT : 0));
        if (g->events & EV_ONE_TIMER) one = true;
        if (!oneTime && g->puck.carrier == 0) break;
    }
    return one;
}

static void test_solo_onetimer(void) {
    static Game g;
    SoloGo(&g, DRILL_ONETIMER, 51);
    g.sk[0].pos = V2_Make(FX_INT(100), FX_INT(100));
    bool fed = false;
    for (int t = 0; t < 100; t++) { Game_Step(&g, kNone); fed = fed || (g.events & EV_PASS); }
    CHECK(!fed && g.puck.carrier == 1 && g.drill.tries == 0, "one-timers: no feed until you're in the lit spot");
    g.sk[0].pos = SoloLitSpot(&g);
    int ticks = 0;
    do { Game_Step(&g, kNone); ticks++; } while (!(g.events & EV_PASS) && ticks < 30);
    CHECK(ticks == 8 && g.puck.flight == FLIGHT_PASS && g.puck.passTo == 0 && g.drill.tries == 1, "one-timers: eight ticks settled in the spot and the feeder passes");
    /* with nobody in goal a one-timer can't miss */
    g.gk[1].present = 0;
    bool one = false;
    for (int t = 0; t < 80 && !(g.events & EV_DRILL_TRY); t++) {
        fx d = V2_Dist(g.puck.pos, Game_StickPoint(&g.sk[0]));
        SoloStep(&g, 0, (uint8_t)(d < FX_INT(60) ? BTN_SHOOT : 0));
        one = one || (g.events & EV_ONE_TIMER);
    }
    CHECK(one && (g.events & EV_DRILL_TRY) && g.drill.lastResult == 1 && g.drill.lastPoints == 300 && g.drill.count == 1 && g.drill.streak == 1 &&
          g.drill.points == 300 && g.score[0] == 0, "one-timers: Shoot as the pass arrives, in it goes: 300");
    int was = g.drill.step, back = 0;
    while (g.drill.wait > 0 && back < 100) { Game_Step(&g, kNone); back++; }
    CHECK(back == 40 && g.puck.carrier == 1 && g.drill.step != was && g.drill.prop[g.drill.step].lit && !g.drill.prop[was].lit,
          "one-timers: 40 ticks later the puck's back with the feeder and another spot lights");
    one = SoloOneTimer(&g, true);
    CHECK(one && g.drill.lastPoints == 350 && g.drill.points == 650 && g.drill.streak == 2, "one-timers: in a row they're worth more");
    /* take it on the stick and shoot: a goal, but only 100 and the streak's gone */
    SoloOneTimer(&g, false);
    bool took = g.puck.carrier == 0;
    SoloStep(&g, SoloDir(V2_Sub(V2_Make(g.ice.goalX, 0), g.puck.pos)), BTN_SHOOT);
    SoloStep(&g, SoloDir(V2_Sub(V2_Make(g.ice.goalX, 0), g.puck.pos)), 0);
    bool tried = SoloUntilTry(&g, 60);
    CHECK(took && tried && g.drill.lastResult == 1 && g.drill.lastPoints == 100 && g.drill.streak == 0 && g.drill.count == 2,
          "one-timers: any other goal off the feed is 100, and ends the streak");
    /* the goalie back: a save ends the try */
    g.gk[1].present = 1;
    g.gk[1].pos = Game_GoalieHome(&g, 1);
    SoloOneTimer(&g, false);
    SoloPuck(&g, -1, V2_Add(g.gk[1].pos, V2_Make(FX_INT(-40), 0)), V2_Make(FX_INT(8), 0), 0, FLIGHT_SHOT);
    tried = false;
    bool saved = false;
    for (int t = 0; t < 20 && !tried; t++) { Game_Step(&g, kNone); tried = (g.events & EV_DRILL_TRY) != 0; saved = saved || (g.events & EV_SAVE); }
    CHECK(tried && saved && g.drill.lastResult == 0 && g.drill.streak == 0, "one-timers: a save, and that try is over");
    SoloOneTimer(&g, false);
    SoloPuck(&g, -1, V2_Add(g.gk[1].pos, V2_Make(FX_INT(-25), 0)), V2_Make(FX_INT(2), 0), 0, FLIGHT_NONE);
    tried = false;
    bool whistle = false;
    for (int t = 0; t < 20 && !tried; t++) { Game_Step(&g, kNone); tried = (g.events & EV_DRILL_TRY) != 0; whistle = whistle || (g.events & EV_FREEZE); }
    CHECK(tried && !whistle && g.phase == PH_PLAY && g.puck.heldBy == 1 && g.drill.lastResult == 0, "one-timers: a puck he holds ends the try at once, no whistle");
    /* keep it on the stick: 180 ticks after the pass the try is over */
    while (g.drill.wait > 0) Game_Step(&g, kNone);
    g.sk[0].pos = SoloLitSpot(&g);
    g.sk[0].vel = V2_Make(0, 0);
    int pass = -1, t = 0;
    for (; t < 400 && !(g.events & EV_DRILL_TRY); t++) {
        Game_Step(&g, kNone);
        if (g.events & EV_PASS) pass = t;
    }
    CHECK(pass >= 0 && t - 1 - pass == 180 && g.drill.lastResult == 0 && g.puck.carrier == -1, "one-timers: 180 ticks after the pass, that try is over");
    /* the goalie sharpens as the one-timers go in */
    g.gk[1].present = 0;
    g.drill.count = 2;
    SoloOneTimer(&g, true);
    bool normal = g.drill.count == 3 && g.setup.teamLevel[1] == DIFF_NORMAL;
    g.drill.count = 5;
    SoloOneTimer(&g, true);
    CHECK(normal && g.drill.count == 6 && g.setup.teamLevel[1] == DIFF_HARD, "one-timers: the goalie sharpens at three and six");
}

/* ------------------------------------------------------------ faceoffs */

static void test_solo_faceoff(void) {
    static Game g;
    GameSetup s;
    SoloSetup(&s, DRILL_FACEOFF, 61);
    Game_Init(&g, &s);
    while (g.phase == PH_READY) Game_Step(&g, kNone);
    for (int t = 0; t < 200 && g.phase == PH_FACEOFF; t++) SoloStep(&g, 0, (uint8_t)(g.phaseTicks + 1 - g.dropAt == 5 ? BTN_PASS : 0));
    CHECK(g.phase == PH_PLAY && (g.events & EV_FACEOFF_WON) && (g.events & EV_DRILL_TRY) && g.drill.reaction == 5 && g.drill.count == 1 &&
          g.drill.points == 250 && g.drill.lastPoints == 250 && g.drill.lastResult == 1 && g.drill.tries == 1 && g.faceoffsWon[0] == 1,
          "faceoffs: Pass 5 ticks after the drop wins it: 100, and 10 for every tick under 20");
    Skater was[SKATERS];
    memcpy(was, g.sk, sizeof(was));
    int pause = 0;
    bool still = true;
    while (g.phase == PH_PLAY && pause < 100) {
        SoloStep(&g, 5, BTN_SHOOT);
        pause++;
        for (int i = 0; i < SKATERS && g.phase == PH_PLAY; i++) if (!V2_Within(g.sk[i].pos, was[i].pos, 0)) still = false;
    }
    CHECK(pause == 60 && still && g.phase == PH_FACEOFF && g.drill.step == 1 && g.aiFaceoff[1] >= 24 && g.aiFaceoff[1] <= 27 && g.drill.reaction == 99,
          "faceoffs: a pause with nobody moving, then the next draw against a quicker centre");
    SoloStep(&g, 0, BTN_PASS);
    bool jumped = (g.events & EV_FALSE_START) && g.drill.reaction == -1;
    while (g.phase == PH_FACEOFF) Game_Step(&g, kNone);
    CHECK(jumped && g.drill.lastResult == 0 && g.drill.reaction == -1 && g.drill.count == 1 && g.faceoffsWon[1] == 1,
          "faceoffs: go before the drop and you're locked out: lost, too early");
    while (g.phase == PH_PLAY) Game_Step(&g, kNone);
    while (g.phase == PH_FACEOFF) Game_Step(&g, kNone);
    CHECK(g.drill.lastResult == 0 && g.drill.reaction == 99 && g.drill.tries == 3, "faceoffs: never go and it's lost, too slow");
    /* the rest, won quickly; their centre gets quicker every time */
    bool reactions = true;
    int guard = 0;
    while (g.phase != PH_OVER && guard++ < 60 * 60 * 3) {
        if (g.phase == PH_FACEOFF && g.phaseTicks == 0) {
            int base = 26 - 2 * g.drill.step;
            if (base < 6) base = 6;
            if (g.aiFaceoff[1] < base || g.aiFaceoff[1] > base + 3) reactions = false;
        }
        SoloStep(&g, 0, (uint8_t)(g.phase == PH_FACEOFF && g.phaseTicks + 1 - g.dropAt == 3 ? BTN_PASS : 0));
    }
    CHECK(reactions, "faceoffs: their centre reacts in about 26 - 2n ticks (6 at least)");
    CHECK(g.phase == PH_OVER && g.drill.tries == 10 && g.drill.count == 8 && g.drill.done && g.drill.points == 250 + 7 * 270 &&
          g.drill.medal == Game_DrillMedal(DRILL_FACEOFF, g.drill.points) && g.drill.step == 9, "faceoffs: ten draws, then the medal");
}

/* ------------------------------------------------------------ determinism */

static void test_solo_determinism(void) {
    static Game a, b, saved;
    PadInput in[MAX_PLAYERS];
    bool same = true, differ = true, restore = true, notices = true;
    for (int drill = DRILL_CANS; drill < DRILL_COUNT; drill++) {
        GameSetup s;
        SoloSetup(&s, drill, 70u + (uint64_t)drill);
        Game_Init(&a, &s);
        Game_Init(&b, &s);
        sLcg = 500u + (uint32_t)drill;
        for (int t = 0; t < 60 * 50 && a.phase != PH_OVER; t++) {
            RandomInputs(in);
            Game_Step(&a, in);
            Game_Step(&b, in);
            if (Game_Hash(&a) != Game_Hash(&b) || memcmp(&a.drill, &b.drill, sizeof(a.drill)) != 0) same = false;
        }
        s.seed ^= 1;
        Game_Init(&b, &s);
        sLcg = 500u + (uint32_t)drill;
        for (int t = 0; t < 60 * 50 && b.phase != PH_OVER; t++) { RandomInputs(in); Game_Step(&b, in); }
        if (drill != DRILL_SLALOM && Game_Hash(&a) == Game_Hash(&b)) differ = false; /* the slalom has nothing random in it */
        /* save, play on, load, replay */
        s.seed ^= 1;
        Game_Init(&a, &s);
        sLcg = 900u + (uint32_t)drill;
        for (int t = 0; t < 600; t++) { RandomInputs(in); Game_Step(&a, in); }
        saved = a;
        uint32_t at = sLcg;
        for (int t = 0; t < 900; t++) { RandomInputs(in); Game_Step(&a, in); }
        uint64_t ahead = Game_Hash(&a);
        a = saved;
        sLcg = at;
        for (int t = 0; t < 900; t++) { RandomInputs(in); Game_Step(&a, in); }
        if (Game_Hash(&a) != ahead) restore = false;
        b = saved;
        b.drill.points++;
        if (Game_Hash(&b) == Game_Hash(&saved)) notices = false;
        b = saved;
        if (b.drill.propCount > 0) {
            b.drill.prop[0].down ^= 1;
            if (Game_Hash(&b) == Game_Hash(&saved)) notices = false;
        }
    }
    CHECK(same, "drills: the same presses give the same drill, tick for tick");
    CHECK(differ, "drills: another seed is another drill");
    CHECK(restore, "drills: save mid-drill, play on, load, replay: the same drill");
    CHECK(notices, "drills: the fingerprint sees the drill's score and props");

    /* In goal, a player in goal in a match, and first to 3 */
    for (int k = 0; k < 3; k++) {
        GameSetup s;
        Setup(&s, 80u + (uint64_t)k, k == 1 ? 1 : 0, 0);
        s.venue = VENUE_RINK;
        if (k == 0) { s.mode = MODE_SHOOTOUT; s.goalieBy[1] = 1; }
        if (k == 1) s.goalieBy[1] = 2;
        if (k == 2) { s.venue = VENUE_POND; s.goalsToWin = 3; s.slotTeam[0] = 1; }
        Game_Init(&a, &s);
        Game_Init(&b, &s);
        sLcg = 77u + (uint32_t)k;
        same = true;
        for (int t = 0; t < 60 * 60 && a.phase != PH_OVER; t++) {
            RandomInputs(in);
            Game_Step(&a, in);
            Game_Step(&b, in);
            if (Game_Hash(&a) != Game_Hash(&b)) same = false;
            if (t == 900) saved = a;
        }
        uint64_t end = Game_Hash(&a);
        a = saved;
        sLcg = 77u + (uint32_t)k;
        for (int t = 0; t <= 900; t++) RandomInputs(in);
        for (int t = 901; t < 60 * 60 && a.phase != PH_OVER; t++) { RandomInputs(in); Game_Step(&a, in); }
        static const char *const kWhat[3] = {"in goal: the same presses, the same shootout, and a restore replays it",
                                             "a player's goalie: the same presses, the same game, and a restore replays it",
                                             "first to 3: the same presses, the same game, and a restore replays it"};
        CHECK(same && Game_Hash(&a) == end, kWhat[k]);
    }
}

/* ------------------------------------------------------------ a player in goal */

/* The town rink, slot 0 in team 1's goal, every skater parked, play on. */
static void SoloKeeperRink(Game *g, uint64_t seed) {
    GameSetup s;
    Setup(&s, seed, 0, 0);
    s.venue = VENUE_RINK;
    s.goalieBy[1] = 1;
    Game_Init(g, &s);
    g->phase = PH_PLAY;
    g->phaseTicks = 0;
    for (int i = 0; i < SKATERS; i++) {
        g->sk[i].stun = 30000;
        g->sk[i].vel = V2_Make(0, 0);
        g->sk[i].pos = V2_Make(FX_INT(i % 2 ? 250 : -250), FX_INT(i < 3 ? -150 : 150));
    }
    SoloPuck(g, -1, V2_Make(0, 0), V2_Make(0, 0), -1, FLIGHT_NONE);
}

/* A slow puck into his pads: held. True once he has it. */
static bool SoloKeeperHolds(Game *g) {
    g->gk[1].pos = V2_Make(g->ice.goalX - FX_INT(11), 0);
    SoloPuck(g, -1, V2_Make(g->ice.goalX - FX_INT(40), 0), V2_Make(FX_INT(2), 0), 0, FLIGHT_NONE);
    for (int t = 0; t < 30; t++) {
        SoloStep(g, 0, 0);
        if (g->puck.heldBy == 1) return true;
    }
    return false;
}

static void test_solo_keeper(void) {
    static Game g;
    SoloKeeperRink(&g, 101);
    fx gx = g.ice.goalX;
    bool skaters = true;
    for (int i = 0; i < SKATERS; i++) if (g.sk[i].player >= 0) skaters = false;
    CHECK(g.gk[1].player == 0 && g.gk[0].player == -1 && g.setup.slotTeam[0] == 1 && g.slotSkater[0] == -1 && skaters &&
          Game_GoalieTeamOf(&g, 0) == 1 && Game_GoalieTeamOf(&g, 1) == -1, "in goal: a player takes team 1's net, and steers no skater");
    fx top = 0;
    for (int t = 0; t < 80; t++) { SoloStep(&g, 17, 0); top = Fx_Max(top, V2_Len(g.gk[1].vel)); }
    bool farOut = g.gk[1].pos.x == gx - FX_INT(64);
    for (int t = 0; t < 80; t++) SoloStep(&g, 1, 0);
    bool back = g.gk[1].pos.x == gx - FX_INT(4);
    for (int t = 0; t < 80; t++) SoloStep(&g, 9, 0);
    bool wide = g.gk[1].pos.y == g.ice.netHalfW + FX_INT(26);
    CHECK(farOut && back && wide && top <= FX_RATIO(24, 10) + 4 && top > FX_INT(2),
          "in goal: the stick moves him about a box in front of his net, at 2.4 a tick");
    for (int t = 0; t < 40; t++) SoloStep(&g, 0, 0);
    CHECK(V2_Len(g.gk[1].vel) < FX_RATIO(1, 100), "in goal: let go of the stick and he stops");
    SoloStep(&g, 0, BTN_SHOOT);
    bool down = g.gk[1].down == 1;
    SoloStep(&g, 0, 0);
    bool up = g.gk[1].down == 0;
    top = 0;
    for (int t = 0; t < 40; t++) { SoloStep(&g, 25, BTN_SHOOT); top = Fx_Max(top, V2_Len(g.gk[1].vel)); }
    CHECK(down && up && top <= FX_ONE + 4, "in goal: Shoot held drops him into the butterfly, slow to move; letting go stands him up");

    /* down, he covers more: a shot 19 wide of him */
    for (int k = 0; k < 2; k++) {
        SoloKeeperRink(&g, 102);
        g.gk[1].pos = V2_Make(gx - FX_INT(11), 0);
        SoloPuck(&g, -1, V2_Make(gx - FX_INT(80), FX_INT(19)), V2_Make(FX_INT(8), 0), 0, FLIGHT_SHOT);
        bool saved = false, goal = false;
        for (int t = 0; t < 30; t++) { SoloStep(&g, 0, (uint8_t)(k ? BTN_SHOOT : 0)); saved = saved || (g.events & EV_SAVE); goal = goal || (g.events & EV_GOAL); }
        if (k == 0) CHECK(goal && !saved && g.score[0] == 1, "in goal: standing, a shot 19 wide of him goes in");
        else CHECK(saved && g.gk[1].saves >= 1, "in goal: down in the butterfly, he gets a pad to the same shot");
    }

    /* the poke check */
    int pokes = 0, whiffs = 0;
    bool knocked = true;
    for (uint64_t seed = 0; seed < 40; seed++) {
        SoloKeeperRink(&g, 200 + seed);
        g.gk[1].pos = V2_Make(gx - FX_INT(11), 0);
        Skater *c = &g.sk[0];
        c->stun = 0;
        c->aiWait = c->actCool = 1000; /* he'd shoot or pass otherwise */
        c->pos = V2_Make(gx - FX_INT(50), 0);
        c->face = V2_Make(FX_ONE, 0);
        SoloPuck(&g, 0, c->pos, V2_Make(0, 0), 0, FLIGHT_NONE);
        SoloStep(&g, 0, BTN_CHECK);
        if (g.events & EV_POKE) {
            pokes++;
            if (g.puck.carrier != -1 || c->noPickup <= 0) knocked = false;
        }
        if (g.events & EV_WHIFF) whiffs++;
        if (g.gk[1].poke != 10 || g.gk[1].pokeCool != 36) knocked = false;
    }
    CHECK(pokes + whiffs == 40 && pokes >= 12 && whiffs >= 8 && knocked, "in goal: Check pokes the puck off a carrier in reach about half the time");
    SoloKeeperRink(&g, 300);
    SoloStep(&g, 0, BTN_CHECK);
    bool first = (g.events & EV_WHIFF) != 0;
    SoloStep(&g, 0, 0);
    SoloStep(&g, 0, BTN_CHECK);
    bool soon = !(g.events & (EV_WHIFF | EV_POKE));
    for (int t = 0; t < 40; t++) SoloStep(&g, 0, 0);
    SoloStep(&g, 0, BTN_CHECK);
    CHECK(first && soon && (g.events & EV_WHIFF), "in goal: a poke at nothing whiffs, and the next takes a moment");

    /* holding it: play goes on, Pass plays it out */
    SoloKeeperRink(&g, 400);
    Skater *mate = &g.sk[TEAM_SIZE + 1];
    mate->stun = 0;
    mate->pos = V2_Make(FX_INT(150), FX_INT(-80));
    bool held = SoloKeeperHolds(&g);
    CHECK(held && g.gk[1].hold > 0 && g.phase == PH_PLAY && !(g.events & EV_FREEZE) && (g.events & EV_SAVE) && g.gk[1].saves == 1,
          "in goal: a slow puck is held, and play goes on: no whistle");
    V2 at = g.gk[1].pos, glove = g.puck.pos;
    for (int t = 0; t < 20; t++) SoloStep(&g, 17, 0);
    CHECK(V2_Within(g.gk[1].pos, at, 0) && V2_Within(g.puck.pos, glove, 0) && g.puck.heldBy == 1 && g.phase == PH_PLAY,
          "in goal: holding it, he stays put and so does the puck");
    SoloStep(&g, SoloDir(V2_Sub(mate->pos, g.gk[1].pos)), BTN_PASS);
    CHECK((g.events & EV_PASS) && g.puck.flight == FLIGHT_PASS && g.puck.passTo == TEAM_SIZE + 1 && g.puck.lastTouch == -1 && g.puck.heldBy == -1 && g.gk[1].hold == 0,
          "in goal: Pass plays it out to the teammate his stick points at");
    bool regrab = false;
    for (int t = 0; t < 15; t++) { SoloStep(&g, 0, 0); regrab = regrab || g.puck.heldBy >= 0; }
    CHECK(!regrab, "in goal: and he doesn't grab his own pass back");
    SoloKeeperRink(&g, 401);
    g.sk[3].stun = g.sk[5].stun = 0;
    g.sk[3].pos = V2_Make(FX_INT(100), FX_INT(120));
    g.sk[5].pos = V2_Make(FX_INT(230), FX_INT(60));
    SoloKeeperHolds(&g);
    SoloStep(&g, 0, BTN_PASS);
    CHECK((g.events & EV_PASS) && g.puck.passTo == 5, "in goal: with no direction held, to the nearest teammate");

    /* or the whistle: Shoot, or held too long */
    SoloKeeperRink(&g, 402);
    SoloKeeperHolds(&g);
    SoloStep(&g, 0, BTN_SHOOT);
    bool whistle = (g.events & EV_FREEZE) && g.phase == PH_STOPPAGE && g.puck.heldBy == 1;
    for (int t = 0; t < 60 && g.phase == PH_STOPPAGE; t++) Game_Step(&g, kNone);
    CHECK(whistle && g.phase == PH_FACEOFF && g.puck.heldBy == -1 && g.gk[1].hold == 0, "in goal: Shoot while holding it is the whistle, then a faceoff");
    SoloKeeperRink(&g, 403);
    SoloKeeperHolds(&g);
    int n = 0;
    while (g.phase == PH_PLAY && n < 200) { SoloStep(&g, 0, 0); n++; }
    CHECK(g.phase == PH_STOPPAGE && n == 90 && (g.events & EV_FREEZE), "in goal: held for 90 ticks, the whistle goes anyway");

    /* leaving, joining, and where there's no goal */
    SoloKeeperRink(&g, 404);
    CHECK(Game_LeavePlayer(&g, 0) && g.gk[1].player == -1 && g.setup.goalieBy[1] == 0 && g.setup.slotTeam[0] == -1 && !Game_LeavePlayer(&g, 0),
          "in goal: leaving hands the net back to the computer");
    SoloKeeperRink(&g, 405);
    SoloKeeperHolds(&g);
    CHECK(Game_LeavePlayer(&g, 0) && g.phase == PH_STOPPAGE && (g.events & EV_FREEZE), "in goal: leaving with the puck in the glove blows the whistle");
    SoloKeeperRink(&g, 406);
    CHECK(Game_JoinPlayer(&g, 0, 1) && g.gk[1].player == -1 && g.slotSkater[0] >= TEAM_SIZE && g.setup.goalieBy[1] == 0,
          "in goal: joining as a skater leaves the net");
    GameSetup s;
    Setup(&s, 407, 1, 0);
    s.goalieBy[0] = 1;
    Game_Init(&g, &s);
    CHECK(!g.gk[0].present && g.gk[0].player == -1 && g.setup.goalieBy[0] == 0 && g.slotSkater[0] >= 0 && Game_TeamOf(g.slotSkater[0]) == 0,
          "in goal: the pond has no goalies, so the player skates");
    Setup(&s, 408, 0, 0);
    s.venue = VENUE_RINK;
    s.goalieBy[0] = s.goalieBy[1] = 2;
    Game_Init(&g, &s);
    CHECK(g.gk[0].player == 1 && g.gk[1].player == -1 && g.setup.goalieBy[1] == 0 && g.setup.slotTeam[1] == 0, "in goal: one slot can't play both nets");
    /* a team with a player in goal and one on skates: a pickup hands control to the skater */
    Setup(&s, 409, 0, 1);
    s.venue = VENUE_RINK;
    s.goalieBy[1] = 2;
    Game_Init(&g, &s);
    int mine = g.slotSkater[0];
    g.phase = PH_PLAY;
    int other = mine == TEAM_SIZE ? TEAM_SIZE + 1 : TEAM_SIZE;
    g.sk[other].pos = V2_Make(0, FX_INT(60));
    g.sk[other].face = V2_Make(FX_ONE, 0);
    g.sk[other].stun = g.sk[other].noPickup = 0;
    SoloPuck(&g, -1, Game_StickPoint(&g.sk[other]), V2_Make(0, 0), -1, FLIGHT_NONE);
    Game_Step(&g, kNone);
    CHECK(g.gk[1].player == 1 && Game_TeamOf(mine) == 1 && g.puck.carrier == other && g.slotSkater[0] == other && g.slotSkater[1] == -1,
          "in goal: a teammate on skates still takes over whoever picks the puck up");
}

/* ------------------------------------------------------------ In goal */

/* Stands in the shooter's way, and drops when a shot comes. */
static PadInput SoloKeeperBot(const Game *g) {
    const Goalie *k = &g->gk[1];
    const Puck *p = &g->puck;
    PadInput in = {0, 0};
    fx y = Fx_Clamp(Fx_Mul(p->pos.y, FX_RATIO(2, 5)), -FX_INT(28), FX_INT(28));
    if (p->flight == FLIGHT_SHOT && p->vel.x > 0) {
        y = Fx_Clamp(p->pos.y + Fx_Mul(p->vel.y, Fx_Div(k->pos.x - p->pos.x, p->vel.x)), -FX_INT(36), FX_INT(36));
        in.buttons = BTN_SHOOT;
    }
    V2 to = V2_Sub(V2_Make(g->ice.goalX - FX_INT(14), y), k->pos);
    if (V2_Len(to) > FX_INT(2)) in.dir = SoloDir(to);
    return in;
}

static void test_solo_ingoal(void) {
    GameSetup s;
    static Game g;
    Game_DefaultSetup(&s, 501);
    s.mode = MODE_SHOOTOUT;
    s.venue = VENUE_RINK;
    s.goalieBy[1] = 1;
    Game_Init(&g, &s);
    CHECK(Game_KeeperShootout(&g) && g.gk[1].player == 0 && g.sk[0].player == -1 && g.slotSkater[0] == -1 && g.setup.slotTeam[0] == 1 &&
          g.soShooter >= 0 && g.soShooter < RIVAL_COUNT * TEAM_SIZE && g.setup.teamLevel[0] == DIFF_EASY && Game_GoalieTeamOf(&g, 0) == 1,
          "in goal: you're the goalie, and a town kid skates in");
    int last = -1, repeats = 0, kinds = 0, wrongKid = 0, wrongLevel = 0, readies = 0, guard = 0;
    bool seen[RIVAL_COUNT * TEAM_SIZE] = {false};
    while (g.phase != PH_OVER && guard++ < 60 * 60 * 30) {
        if (g.phase == PH_SO_READY && g.phaseTicks == 0) {
            int k = g.soShooter;
            repeats += k == last;
            last = k;
            if (!seen[k]) { seen[k] = true; kinds++; }
            if (g.sk[0].build != Game_RosterBuild(k % TEAM_SIZE) || g.sk[0].trait != Team_Rival(k / TEAM_SIZE)->traits[k % TEAM_SIZE]) wrongKid++;
            int n = g.soAttempts + 1;
            if (g.setup.teamLevel[0] != (n <= 4 ? DIFF_EASY : n <= 10 ? DIFF_NORMAL : DIFF_HARD)) wrongLevel++;
            readies++;
        }
        PadInput in[MAX_PLAYERS] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
        in[0] = SoloKeeperBot(&g);
        Game_Step(&g, in);
    }
    printf("  in goal: %d saves before the third goal, %d shooters\n", Game_KeeperSaves(&g), kinds);
    CHECK(g.phase == PH_OVER && g.score[0] == 3 && Game_KeeperSaves(&g) == g.soMisses && g.soAttempts == 3 + g.soMisses && readies == g.soAttempts,
          "in goal: three goals and you're out; every other try is a save");
    CHECK(repeats == 0 && kinds >= 3 && wrongKid == 0, "in goal: the shooters vary, each with his own build and signature move");
    CHECK(wrongLevel == 0 && g.soAttempts > 10, "in goal: and they sharpen: easy for four, normal to ten, hard after");
    CHECK(g.gk[1].lean == 0, "in goal: a player in goal doesn't lean the way the computer's does");
    /* a goalie who plays stops more than one who stands there */
    int still = 0, playing = 0;
    for (uint64_t seed = 0; seed < 4; seed++) {
        for (int k = 0; k < 2; k++) {
            s.seed = 600 + seed;
            Game_Init(&g, &s);
            guard = 0;
            while (g.phase != PH_OVER && guard++ < 60 * 60 * 30) {
                PadInput in[MAX_PLAYERS] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
                if (k) in[0] = SoloKeeperBot(&g);
                Game_Step(&g, in);
            }
            if (k) playing += Game_KeeperSaves(&g);
            else still += Game_KeeperSaves(&g);
        }
    }
    printf("  in goal: standing still %d saves, playing %d (four games each)\n", still, playing);
    CHECK(playing > still, "in goal: playing the shooter makes saves");
}

/* ------------------------------------------------------------ first to N */

static void test_solo_first_to(void) {
    GameSetup s;
    static Game g;
    Setup(&s, 601, 0, 0);
    s.goalsToWin = 3;
    s.periods = 3;
    s.periodSeconds = 30;
    Game_Init(&g, &s);
    CHECK(g.setup.periods == 1 && g.clock == 0 && Game_ClockSeconds(&g) == 0 && !Game_SuddenDeath(&g) && g.snowPerTick == (uint32_t)(((int64_t)FX_RATIO(7, 10) << 16) / (180 * TICK_HZ)),
          "first to 3: one period, no clock, and snow as over three minutes");
    bool brk = false, periodEnd = false, clock = true;
    int t = 0;
    while (g.phase != PH_OVER && t < 60 * 60 * 15) {
        Game_Step(&g, kNone);
        t++;
        brk = brk || g.phase == PH_BREAK;
        periodEnd = periodEnd || (g.events & EV_PERIOD_END);
        clock = clock && g.clock == 0 && Game_ClockSeconds(&g) == 0 && !Game_SuddenDeath(&g);
    }
    printf("  first to 3: %d-%d in %d s\n", g.score[0], g.score[1], t / TICK_HZ);
    CHECK(g.phase == PH_OVER && g.winner >= 0 && g.score[g.winner] == 3 && g.score[1 - g.winner] < 3 && !brk && !periodEnd && clock,
          "first to 3: the first team to three wins, with no clock and no breaks");
}

/* ------------------------------------------------------------ the records' counters */

static void test_solo_counters(void) {
    static Game g;
    /* a slapshot goal */
    ScenarioAt(&g, 701, VENUE_RINK);
    g.gk[0].present = g.gk[1].present = 0;
    Wake(&g, 0, V2_Make(FX_INT(150), 0), V2_Make(FX_ONE, 0));
    g.sk[0].player = 0;
    g.slotSkater[0] = 0;
    SoloPuck(&g, 0, g.sk[0].pos, V2_Make(0, 0), 0, FLIGHT_NONE);
    Steps(&g, 1);
    for (int t = 0; t < 40; t++) SoloStep(&g, 0, BTN_SHOOT);
    SoloStep(&g, 0, 0);
    bool slap = (g.events & EV_SLAPSHOT) && g.puck.slap == 1 && g.puck.shotX == 163;
    bool goal = false;
    for (int t = 0; t < 60 && !goal; t++) { Game_Step(&g, kNone); goal = (g.events & EV_GOAL) != 0; }
    CHECK(slap && goal && g.sk[0].slapGoals == 1 && g.slapGoals[0] == 1 && g.sk[0].oneTimerGoals == 0 && g.ownHalfGoals[0] == 0,
          "counters: a slapshot goal, and where the shot was taken");
    /* a one-timer goal (test_pass_and_one_timer's play) */
    Scenario(&g, 8);
    Wake(&g, 0, V2_Make(FX_INT(100), FX_INT(80)), V2_Make(FX_ONE, 0));
    Wake(&g, 1, V2_Make(FX_INT(230), FX_INT(-20)), V2_Make(FX_ONE, 0));
    g.puck.carrier = 0; g.puck.lastTouch = 0;
    g.sk[0].player = 0; g.slotSkater[0] = 0;
    g.sk[1].player = 1; g.slotSkater[1] = 1;
    Steps(&g, 1);
    PadInput pass[MAX_PLAYERS] = {{28, BTN_PASS}, {0, 0}, {0, 0}, {0, 0}};
    Game_Step(&g, pass);
    goal = false;
    for (int t = 0; t < 90 && !goal; t++) {
        PadInput hold[MAX_PLAYERS] = {{0, 0}, {0, (uint8_t)((t % 6) < 3 ? BTN_SHOOT : 0)}, {0, 0}, {0, 0}};
        Game_Step(&g, hold);
        goal = (g.events & EV_GOAL) != 0;
    }
    CHECK(goal && g.sk[1].oneTimerGoals == 1 && g.oneTimerGoals[0] == 1 && g.sk[1].slapGoals == 0 && g.puck.slap == 0, "counters: a one-timer goal");
    /* a goal from your own half, the shot untouched all the way; and one from the other half */
    for (int k = 0; k < 2; k++) {
        Scenario(&g, 702 + (uint64_t)k);
        Wake(&g, 0, V2_Make(FX_INT(k ? 60 : -60), 0), V2_Make(FX_ONE, 0));
        g.sk[0].player = 0;
        g.slotSkater[0] = 0;
        SoloPuck(&g, 0, g.sk[0].pos, V2_Make(0, 0), 0, FLIGHT_NONE);
        Steps(&g, 1);
        SoloStep(&g, 1, BTN_SHOOT);
        goal = false;
        for (int t = 0; t < 150 && !goal; t++) { Game_Step(&g, kNone); goal = (g.events & EV_GOAL) != 0; }
        if (k == 0) CHECK(goal && g.ownHalfGoals[0] == 1 && g.lastScorer == 0, "counters: a goal from your own half of the ice");
        else CHECK(goal && g.ownHalfGoals[0] == 0, "counters: one from the other half isn't");
    }
    /* body checks that land; a poke isn't one */
    int hits = 0, pokes = 0;
    for (uint64_t seed = 0; seed < 40 && (hits == 0 || pokes == 0); seed++) {
        for (int k = 0; k < 2; k++) {
            Scenario(&g, 9);
            Wake(&g, TEAM_SIZE, V2_Make(0, 0), V2_Make(-FX_ONE, 0));
            g.puck.carrier = TEAM_SIZE; g.puck.lastTouch = TEAM_SIZE;
            Wake(&g, 2, V2_Make(FX_INT(-30), 0), V2_Make(FX_ONE, 0));
            g.sk[2].vel = V2_Make(k ? 0 : FX_INT(3), 0); /* standing still: a poke */
            g.sk[2].player = 0; g.slotSkater[0] = 2;
            Rng_Seed(&g.rng, seed + 100);
            PadInput in[MAX_PLAYERS] = {{k ? 0 : 1, BTN_CHECK}, {0, 0}, {0, 0}, {0, 0}};
            Game_Step(&g, in);
            if ((g.events & EV_CHECK) && g.sk[2].hits == 1) hits++;
            if ((g.events & EV_POKE) && g.sk[2].hits == 0) pokes++;
        }
    }
    CHECK(hits > 0 && pokes > 0, "counters: a body check that knocks the puck loose is a hit; a poke isn't");
    /* faceoffs won, and a draw nobody takes */
    GameSetup s;
    Setup(&s, 703, 1, 0);
    Game_Init(&g, &s);
    while (!Game_PuckDropped(&g)) Game_Step(&g, kNone);
    Game_Step(&g, kNone);
    PadInput go[MAX_PLAYERS] = {{0, BTN_PASS}, {0, 0}, {0, 0}, {0, 0}};
    Game_Step(&g, go);
    bool won = g.faceoffsWon[0] == 1 && g.faceoffsWon[1] == 0;
    Setup(&s, 704, 1, 1);
    Game_Init(&g, &s);
    while (g.phase == PH_FACEOFF) Game_Step(&g, kNone);
    CHECK(won && g.faceoffsWon[0] == 0 && g.faceoffsWon[1] == 0, "counters: faceoffs won, not the ones nobody takes");
    /* the most a team has been behind */
    Scenario(&g, 705);
    for (int k = 0; k < 3; k++) {
        g.phase = PH_PLAY;
        bool theirs = k < 2;
        SoloPuck(&g, -1, V2_Make(theirs ? -GOAL_X + FX_INT(20) : GOAL_X - FX_INT(20), FX_INT(5)), V2_Make(theirs ? FX_INT(-2) : FX_INT(2), 0), theirs ? 4 : 1, FLIGHT_NONE);
        goal = false;
        for (int t = 0; t < 40 && !goal; t++) { Game_Step(&g, kNone); goal = (g.events & EV_GOAL) != 0; }
    }
    CHECK(g.score[1] == 2 && g.score[0] == 1 && g.maxDeficit[0] == 2 && g.maxDeficit[1] == 0, "counters: the most each team was behind by");
    /* a puck buried in a snowbank */
    Scenario(&g, 706);
    g.puck.pos = V2_Make(0, POND_HW - FX_INT(40));
    g.puck.vel = V2_Make(0, FX_INT(9));
    for (int t = 0; t < 20 && !(g.events & EV_BANK); t++) Game_Step(&g, kNone);
    CHECK(g.buries == 1, "counters: pucks buried in the snow");
}

/* ------------------------------------------------------------ online stays as it was */

/* Online games have every 1.1 field off, and both machines must play the
 * same rules tick for tick. 1.1.0 changed the rules on purpose (goalies'
 * rebounds, turning straight round, skating round a net, no carrying the
 * puck into your own net, presses made a moment too soon, the pace in the
 * setup), and wire.c's version went to 2, so a 1.0 machine never meets a
 * 1.1 one. These four games, with these presses, pin 1.1.0's rules: if one
 * of them changes, the rules changed, and the wire version must go up too. */
static void test_solo_online_unchanged(void) {
    static const struct { uint64_t seed; int humans0, humans1, venue, mode, twist, periodSeconds; uint32_t lcg; uint64_t hash; } kGames[] = {
        /* re-pinned for 1.2.0 (five a side, the goalie holds): WIRE_VERSION 3 */
        {777, 2, 1, VENUE_POND, MODE_MATCH, TWIST_NONE, 120, 99, 0x32630e209a24bba2ull},
        {4343, 2, 1, VENUE_ARENA, MODE_MATCH, TWIST_NONE, 120, 17, 0x67c5a7b7abcf0603ull},
        {31, 1, 0, VENUE_RINK, MODE_SHOOTOUT, TWIST_NONE, 120, 5, 0x92fcf19a27e513cdull},
        {2026, 1, 1, VENUE_POND, MODE_MATCH, TWIST_WIND, 60, 3, 0x2abd034b40984da2ull},
    };
    bool same = true;
    for (size_t k = 0; k < sizeof(kGames) / sizeof(kGames[0]); k++) {
        GameSetup s;
        Setup(&s, kGames[k].seed, kGames[k].humans0, kGames[k].humans1);
        s.venue = (uint8_t)kGames[k].venue;
        s.mode = (uint8_t)kGames[k].mode;
        s.twist = (uint8_t)kGames[k].twist;
        s.periodSeconds = kGames[k].periodSeconds;
        static Game g;
        Game_Init(&g, &s);
        sLcg = kGames[k].lcg;
        PadInput in[MAX_PLAYERS];
        for (int t = 0; t < 3000; t++) { RandomInputs(in); Game_Step(&g, in); }
        if (Game_Hash(&g) != kGames[k].hash) {
            same = false;
            printf("  game %zu fingerprints 0x%016llxull\n", k, (unsigned long long)Game_Hash(&g)); /* for re-pinning after a deliberate rules change */
        }
    }
    CHECK(same, "online: 1.2.0's rules play these games exactly as pinned (a change needs a new wire version)");
}

/* ------------------------------------------------------------ the medals */

#define SOLO_MEDAL_RUNS 8

/* The scripted players steer with all 32 stick directions and never
 * hesitate, so they're much sharper than people: the targets in game.c sit
 * well below them (a person's first goes at Tin cans scored 100 to 450).
 * So here the targets only have to be in order: every scripted player gets
 * a medal, the good one mostly gold, and never less often than the decent
 * one. */
static void test_solo_medals(void) {
    static Game g;
    static const char *const kMedalName[MEDAL_COUNT] = {"none", "bronze", "silver", "gold"};
    bool decentBronze = true, goodGold = true, beginnerBronze = true, finished = true;
    int decentGolds = 0;
    for (int drill = DRILL_CANS; drill < DRILL_COUNT; drill++) {
        printf("  %-11s targets %ld/%ld/%ld\n", Game_DrillName(drill), Game_DrillTarget(drill, MEDAL_BRONZE),
               Game_DrillTarget(drill, MEDAL_SILVER), Game_DrillTarget(drill, MEDAL_GOLD));
        for (int skill = 0; skill < SOLO_SKILLS; skill++) {
            long lo = 0, hi = 0, sum = 0;
            int medals[MEDAL_COUNT] = {0, 0, 0, 0};
            for (int r = 0; r < SOLO_MEDAL_RUNS; r++) {
                SoloBotDrill(&g, drill, 1000 + (uint64_t)r * 37, skill);
                long p = g.drill.points;
                if (r == 0 || p < lo) lo = p;
                if (r == 0 || p > hi) hi = p;
                sum += p;
                medals[g.drill.medal]++;
                if (g.phase != PH_OVER || !g.drill.done || g.drill.medal != Game_DrillMedal(drill, p)) finished = false;
            }
            printf("    %-8s %5ld..%5ld (mean %5ld): %d none, %d %s, %d %s, %d %s\n", kSoloBotName[skill], lo, hi, sum / SOLO_MEDAL_RUNS,
                   medals[0], medals[1], kMedalName[1], medals[2], kMedalName[2], medals[3], kMedalName[3]);
            if (skill == SOLO_DECENT && medals[MEDAL_NONE] > 0) decentBronze = false;
            if (skill == SOLO_DECENT) decentGolds = medals[MEDAL_GOLD];
            if (skill == SOLO_GOOD && (medals[MEDAL_GOLD] < SOLO_MEDAL_RUNS / 2 || medals[MEDAL_GOLD] < decentGolds)) goodGold = false;
            if (skill == SOLO_BEGINNER && medals[MEDAL_NONE] > SOLO_MEDAL_RUNS / 4) beginnerBronze = false;
        }
    }
    CHECK(finished, "medals: every scripted drill runs to its end and its medal");
    CHECK(beginnerBronze, "medals: even the scripted beginner mostly gets a medal");
    CHECK(decentBronze, "medals: decent play always gets at least bronze");
    CHECK(goodGold, "medals: good play mostly gets gold, and never less often than decent play");
}

/* Credit: the notice board's "you" is the player's own skater, never the
 * computer beside them; and each team's first of a kind is kept. */
static void test_solo_credit(void) {
    static Game g;
    ScenarioAt(&g, 701, VENUE_RINK);
    g.gk[0].present = g.gk[1].present = 0;
    Wake(&g, 0, V2_Make(FX_INT(150), 0), V2_Make(FX_ONE, 0));
    g.sk[0].player = 0;
    g.slotSkater[0] = 0;
    SoloPuck(&g, 0, g.sk[0].pos, V2_Make(0, 0), 0, FLIGHT_NONE);
    Steps(&g, 1);
    for (int t = 0; t < 40; t++) SoloStep(&g, 0, BTN_SHOOT);
    SoloStep(&g, 0, 0);
    bool goal = false;
    for (int t = 0; t < 60 && !goal; t++) { Game_Step(&g, kNone); goal = (g.events & EV_GOAL) != 0; }
    CHECK(goal && g.credit.goals[0] == 1 && g.credit.slaps[0] == 1 && g.credit.firstGoal[0] == 0 && g.credit.firstSlap[0] == 0 && g.credit.firstGoal[1] == -1,
          "credit: the player's own slapshot goal is theirs, and the crew's first");
    /* the same shot by the computer's skater: the crew's first goal, nobody's own */
    ScenarioAt(&g, 702, VENUE_RINK);
    g.gk[0].present = g.gk[1].present = 0;
    Wake(&g, 2, V2_Make(FX_INT(200), 0), V2_Make(FX_ONE, 0));
    SoloPuck(&g, -1, V2_Make(FX_INT(260), 0), V2_Make(FX_INT(9), 0), 2, FLIGHT_SHOT);
    goal = false;
    for (int t = 0; t < 60 && !goal; t++) { Game_Step(&g, kNone); goal = (g.events & EV_GOAL) != 0; }
    bool nobody = true;
    for (int p = 0; p < MAX_PLAYERS; p++) nobody &= g.credit.goals[p] == 0;
    CHECK(goal && nobody && g.credit.firstGoal[0] == 2, "credit: a computer skater's goal is the crew's, not a player's");
}

static void test_solo(void) {
    test_solo_setup();
    test_solo_layouts();
    test_solo_cans();
    test_solo_slalom();
    test_solo_keepaway();
    test_solo_onetimer();
    test_solo_faceoff();
    test_solo_determinism();
    test_solo_keeper();
    test_solo_ingoal();
    test_solo_first_to();
    test_solo_counters();
    test_solo_credit();
    test_solo_online_unchanged();
    test_solo_medals();
}
