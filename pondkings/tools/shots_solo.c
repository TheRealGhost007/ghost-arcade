/* Pictures of Pond Kings' single player, drawn by the real render.c from a
 * HIDDEN window (it is never shown on the desktop): the five drills from
 * Ready to their medal, a player in goal, In goal, first to 3 on the pond,
 * every piece of gear on the locker room's kids, and a crew in its own
 * colours, numbers and gear. Every game moment comes from the real rules,
 * Game_Init and Game_Step, with button presses from small scripted players
 * (skate to the puck, aim at a can, follow the gates, run from the
 * chasers, take the feed, go on the drop, track the puck in goal).
 *
 *   (`make shots` builds and runs this with the other two; by hand:)
 *   gcc -std=c17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Isrc -I../ghost-common \
 *       $(pkg-config --cflags raylib) tools/shots_solo.c src/render.c src/game.c src/ai.c \
 *       src/teams.c src/profile.c src/gear.c ../ghost-common/rng.c ../ghost-common/safefile.c \
 *       -o build/shots-solo $(pkg-config --libs raylib) -lm
 *   ./build/shots-solo build/shots */
#include "raylib.h"
#include "rlgl.h"
#include "game.h"
#include "render.h"
#include "teams.h"
#include "profile.h"
#include "gear.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static RenderTexture2D sTarget;
static const char *sOut = ".";
static int sCount = 0, sMissing = 0;

static void Save(const char *name) {
    Image img = LoadImageFromTexture(sTarget.texture);
    ImageFlipVertical(&img);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", sOut, name);
    if (ExportImage(img, path)) sCount++;
    else printf("could not write %s\n", path);
    UnloadImage(img);
}

/* Drawn as fine as the game draws it (main.c's Win_InitSupersampled). */
#define SHOT_SCALE 2

static void Begin(void) {
    BeginDrawing(); /* raylib wants a frame around texture drawing */
    BeginTextureMode(sTarget);
    ClearBackground((Color){10, 14, 38, 255});
    rlPushMatrix();
    rlScalef(SHOT_SCALE, SHOT_SCALE, 1.0f);
}

static void End(void) {
    rlPopMatrix();
    EndTextureMode();
    EndDrawing();
}

static void Missing(const char *name, const char *why) {
    printf("no picture %s: %s\n", name, why);
    sMissing++;
}

static const PadInput kNone[MAX_PLAYERS] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};

static void StepWith(Game *g, const PadInput in[MAX_PLAYERS]) {
    Game_Step(g, in);
    Render_OnStep(g);
    Render_Prepare(g, 1.0f / 60.0f);
}

static void Step(Game *g, int n) {
    for (int k = 0; k < n; k++) StepWith(g, kNone);
}

static void Shot(const Game *g, const RenderInfo *ri, const char *name) {
    Render_Prepare(g, 0.0f);
    Begin();
    Render_Game(g, ri);
    End();
    Save(name);
}

static RenderInfo Info(void) {
    RenderInfo ri;
    memset(&ri, 0, sizeof(ri));
    ri.passKey[0] = "SHIFT";
    ri.shootKey[0] = "X";
    ri.pingMs = -1;
    return ri;
}

/* ------------------------------------------------------------ the scripted player */

static float X(fx v) { return Fx_ToFloat(v); }

/* The stick direction (1..DIR_COUNT, clockwise from right, y down) nearest a way. */
static uint8_t DirToward(float dx, float dy) {
    if (fabsf(dx) < 0.01f && fabsf(dy) < 0.01f) return 0;
    int k = (int)lroundf(atan2f(dy, dx) / (2.0f * PI / (float)DIR_COUNT));
    k = ((k % DIR_COUNT) + DIR_COUNT) % DIR_COUNT;
    return (uint8_t)(k + 1);
}

static uint8_t DirTo(const Game *g, int skater, float x, float y) { return DirToward(x - X(g->sk[skater].pos.x), y - X(g->sk[skater].pos.y)); }

static float Dist(V2 a, float x, float y) { return hypotf(X(a.x) - x, X(a.y) - y); }

/* P1's input this tick: a direction and the buttons held. A press is a
 * button that wasn't held the tick before, so a script that wants to press
 * the same button twice lets go in between (Press does that). */
static PadInput sIn[MAX_PLAYERS];
static uint8_t sLast;

static void Hold(uint8_t dir, uint8_t buttons) {
    memset(sIn, 0, sizeof(sIn));
    sIn[0].dir = dir;
    sIn[0].buttons = buttons;
}

/* buttons pressed this tick: only if they weren't held last tick */
static void Press(uint8_t dir, uint8_t buttons) { Hold(dir, (uint8_t)(buttons & ~sLast)); }

static void Go(Game *g) {
    StepWith(g, sIn);
    sLast = sIn[0].buttons;
}

static bool Mine(const Game *g) { return g->puck.carrier == 0; }

/* ------------------------------------------------------------ drills */

static void DrillSetup(GameSetup *s, int drill, uint64_t seed) {
    Game_DefaultSetup(s, seed);
    s->mode = MODE_DRILL;
    s->drill = (uint8_t)drill;
    for (int p = 0; p < MAX_PLAYERS; p++) s->slotTeam[p] = -1;
    s->slotTeam[0] = 0;
}

static void StartDrill(Game *g, int drill, uint64_t seed) {
    GameSetup s;
    DrillSetup(&s, drill, seed);
    Game_Init(g, &s);
    Render_NewGame();
    sLast = 0;
    Hold(0, 0);
}

/* Ready, a moment in */
static bool ReadyShot(Game *g, const RenderInfo *ri, const char *name) {
    if (g->setup.mode != MODE_DRILL || g->phase != PH_READY) {
        Missing(name, "the drill didn't start in Ready");
        return false;
    }
    Step(g, 30);
    Shot(g, ri, name);
    return true;
}

/* plays the drill out with the script until it's over, then a moment for the medal */
static void OverShot(Game *g, const RenderInfo *ri, void (*script)(Game *), const char *name) {
    for (int guard = 0; guard < 60 * 120 && g->phase != PH_OVER; guard++) {
        script(g);
        Go(g);
    }
    if (g->phase != PH_OVER) {
        Missing(name, "the drill never ended");
        return;
    }
    Step(g, 40);
    Shot(g, ri, name);
}

/* Tin cans: skate to the puck; with it, line up in front of a can still
 * standing and shoot at it. */
static void CansScript(Game *g) {
    if (g->phase != PH_PLAY) { Hold(0, 0); return; }
    if (!Mine(g)) {
        if (g->puck.carrier < 0 && g->puck.flight == FLIGHT_NONE && g->puck.buried == 0)
            Hold(DirTo(g, 0, X(g->puck.pos.x), X(g->puck.pos.y)), 0);
        else Hold(0, 0);
        return;
    }
    float gx = X(g->ice.goalX), ty = 0.0f;
    for (int i = 0; i < g->drill.propCount; i++) {
        const Prop *p = &g->drill.prop[i];
        if (p->kind == PROP_CAN && !p->down) { ty = X(p->pos.y); break; }
    }
    float sx = gx - 110.0f;
    if (Dist(g->sk[0].pos, sx, ty) > 24.0f) Hold(DirTo(g, 0, sx, ty), 0);
    else Press(DirTo(g, 0, gx, ty), BTN_SHOOT);
}

static void Cans(void) {
    static Game g;
    RenderInfo ri = Info();
    StartDrill(&g, DRILL_CANS, 101);
    ri.hint = "Shoot (X) at the cans on the net. Knock a whole rack off for a bonus.";
    if (!ReadyShot(&g, &ri, "solo-hint")) return;
    ri.hint = NULL;
    Shot(&g, &ri, "solo-cans-ready");
    bool knock = false, rack = false;
    for (int guard = 0; guard < 60 * 60 && g.phase != PH_OVER && !(knock && rack); guard++) {
        CansScript(&g);
        Go(&g);
        if (!knock && (g.events & EV_CAN)) {
            for (int k = 0; k < 9; k++) { CansScript(&g); Go(&g); }
            Shot(&g, &ri, "solo-cans-knock");
            knock = true;
        }
        if (!rack && (g.events & EV_DRILL_TRY) && g.drill.lastResult == 1 && g.drill.lastPoints > 200) {
            for (int k = 0; k < 12; k++) { CansScript(&g); Go(&g); }
            Shot(&g, &ri, "solo-cans-rack");
            rack = true;
        }
    }
    if (!knock) Missing("solo-cans-knock", "no can was knocked off");
    if (!rack) Missing("solo-cans-rack", "no rack was cleared");
    OverShot(&g, &ri, CansScript, "solo-cans-over");
}

/* The boot slalom: for each gate, line up behind it on its middle, then
 * skate straight through (the second gate's near boot gets clipped on the
 * way, for the picture); after the fifth, into the net. */
static const float kGateX[5] = {-230, -120, -10, 100, 210};
static const float kGateY[5] = {-60, 60, -60, 60, -60};
static bool sClip = true;
static int sGate = -1, sThrough = 0;

static void SlalomScript(Game *g) {
    if (g->phase != PH_PLAY) { Hold(0, 0); return; }
    if (!Mine(g)) {
        Hold(g->puck.carrier < 0 ? DirTo(g, 0, X(g->puck.pos.x), X(g->puck.pos.y)) : 0, 0);
        return;
    }
    int k = g->drill.step;
    float x = X(g->sk[0].pos.x), y = X(g->sk[0].pos.y);
    if (k >= 5) {
        float gx = X(g->ice.goalX);
        if (x < gx - 120.0f) Hold(DirTo(g, 0, gx - 110.0f, 0.0f), 0);
        else Press(DirTo(g, 0, gx, 0.0f), BTN_SHOOT);
        return;
    }
    float gx = kGateX[k], cy = kGateY[k];
    if (k != sGate) { sGate = k; sThrough = 0; }
    if (k == 1 && sClip) {
        Hold(DirTo(g, 0, gx, cy + 26.0f), 0); /* straight at the near boot */
        return;
    }
    if (sThrough && x > gx + 45.0f) sThrough = 0; /* went by without it counting: round again */
    if (!sThrough && x < gx - 45.0f && fabsf(y - cy) < 8.0f) sThrough = 1;
    if (sThrough) Hold(DirTo(g, 0, gx + 70.0f, cy), 0);
    else Hold(DirTo(g, 0, gx - 80.0f, cy), 0);
}

static void Slalom(void) {
    static Game g;
    RenderInfo ri = Info();
    StartDrill(&g, DRILL_SLALOM, 202);
    if (!ReadyShot(&g, &ri, "solo-slalom-ready")) return;
    sClip = true;
    sGate = -1;
    bool boot = false, net = false;
    for (int guard = 0; guard < 60 * 70 && g.phase != PH_OVER && !net; guard++) {
        SlalomScript(&g);
        Go(&g);
        if (!boot && (g.events & EV_BOOT)) {
            sClip = false;
            for (int k = 0; k < 6; k++) { SlalomScript(&g); Go(&g); }
            Shot(&g, &ri, "solo-slalom-gates");
            boot = true;
        }
        if (g.drill.step >= 5 && !net && g.puck.carrier == 0 && X(g.sk[0].pos.x) > 190.0f) {
            Shot(&g, &ri, "solo-slalom-net");
            net = true;
        }
    }
    if (!boot) Missing("solo-slalom-gates", "no boot went over");
    if (!net) Missing("solo-slalom-net", "the gates weren't all skated");
    OverShot(&g, &ri, SlalomScript, "solo-slalom-over");
}

/* Keep-away: away from the nearest chaser, pulled back toward the middle
 * near the edges; without the puck, after it, checking whoever has it. */
static void KeepAwayScript(Game *g) {
    if (g->phase != PH_PLAY) { Hold(0, 0); return; }
    float x = X(g->sk[0].pos.x), y = X(g->sk[0].pos.y);
    if (!Mine(g)) {
        int c = g->puck.carrier;
        float px = X(g->puck.pos.x), py = X(g->puck.pos.y);
        if (c >= TEAM_SIZE) {
            V2 stick = Game_StickPoint(&g->sk[0]);
            bool close = Dist(g->sk[c].pos, X(stick.x), X(stick.y)) < 22.0f;
            Press(DirTo(g, 0, X(g->sk[c].pos.x), X(g->sk[c].pos.y)), close ? BTN_CHECK : 0);
        } else {
            Hold(DirTo(g, 0, px, py), 0);
        }
        return;
    }
    float best = 1e9f, ax = 0.0f, ay = 0.0f;
    for (int i = TEAM_SIZE; i < SKATERS; i++) {
        if (g->sk[i].benched) continue;
        float d = Dist(g->sk[i].pos, x, y);
        if (d < best) { best = d; ax = x - X(g->sk[i].pos.x); ay = y - X(g->sk[i].pos.y); }
    }
    float l = hypotf(ax, ay);
    if (l > 0.01f) { ax /= l; ay /= l; }
    Hold(DirToward(ax - x / 260.0f, ay - y / 150.0f), 0);
}

static bool Chased(const Game *g) {
    if (!Mine(g)) return false;
    for (int i = TEAM_SIZE; i < SKATERS; i++)
        if (!g->sk[i].benched && Dist(g->sk[i].pos, X(g->sk[0].pos.x), X(g->sk[0].pos.y)) < 70.0f) return true;
    return false;
}

static void KeepAway(void) {
    static Game g;
    RenderInfo ri = Info();
    StartDrill(&g, DRILL_KEEPAWAY, 303);
    if (!ReadyShot(&g, &ri, "solo-keepaway-ready")) return;
    bool chase = false;
    for (int guard = 0; guard < 60 * 50 && g.phase != PH_OVER && !chase; guard++) {
        KeepAwayScript(&g);
        Go(&g);
        if (g.phase == PH_PLAY && g.drill.held > TICK_HZ && Chased(&g)) {
            Shot(&g, &ri, "solo-keepaway-chase");
            chase = true;
        }
    }
    if (!chase) Missing("solo-keepaway-chase", "never had the puck a second with a chaser close");
    OverShot(&g, &ri, KeepAwayScript, "solo-keepaway-over");
}

/* One-timers: to the lit spot and wait; Shoot just before the feed arrives. */
static void OneTimerScript(Game *g) {
    if (g->phase != PH_PLAY) { Hold(0, 0); return; }
    if (Mine(g)) {
        Press(DirTo(g, 0, X(g->ice.goalX), 0.0f), BTN_SHOOT);
        return;
    }
    const Puck *pk = &g->puck;
    if (pk->flight == FLIGHT_PASS && pk->passTo == 0) {
        V2 stick = Game_StickPoint(&g->sk[0]);
        if (Dist(pk->pos, X(stick.x), X(stick.y)) < 34.0f) Press(DirTo(g, 0, X(g->ice.goalX), 0.0f), BTN_SHOOT);
        else Hold(0, 0);
        return;
    }
    for (int i = 0; i < g->drill.propCount; i++) {
        const Prop *p = &g->drill.prop[i];
        if (p->kind != PROP_SPOT || !p->lit) continue;
        if (Dist(g->sk[0].pos, X(p->pos.x), X(p->pos.y)) > 8.0f) Hold(DirTo(g, 0, X(p->pos.x), X(p->pos.y)), 0);
        else Hold(0, 0);
        return;
    }
    Hold(0, 0);
}

static void OneTimers(void) {
    static Game g;
    RenderInfo ri = Info();
    StartDrill(&g, DRILL_ONETIMER, 404);
    if (!ReadyShot(&g, &ri, "solo-onetimer-ready")) return;
    bool feed = false, goal = false;
    for (int guard = 0; guard < 60 * 50 && g.phase != PH_OVER && !(feed && goal); guard++) {
        OneTimerScript(&g);
        Go(&g);
        const Puck *pk = &g.puck;
        if (!feed && pk->flight == FLIGHT_PASS && pk->passTo == 0 && pk->age >= 6) {
            Shot(&g, &ri, "solo-onetimer-feed");
            feed = true;
        }
        if (!goal && (g.events & EV_DRILL_TRY) && g.drill.lastResult == 1) {
            for (int k = 0; k < 10; k++) { OneTimerScript(&g); Go(&g); }
            Shot(&g, &ri, "solo-onetimer-goal");
            goal = true;
        }
    }
    if (!feed) Missing("solo-onetimer-feed", "no feed came");
    if (!goal) Missing("solo-onetimer-goal", "no goal off a feed");
    OverShot(&g, &ri, OneTimerScript, "solo-onetimer-over");
}

/* Faceoffs: Pass ten ticks after the drop; the fourth one jumped early. */
static void FaceoffScript(Game *g) {
    if (g->phase != PH_FACEOFF) { Hold(0, 0); return; }
    int at = g->drill.step == 3 ? g->dropAt - 14 : g->dropAt + 10;
    if (g->phaseTicks + 1 == at) Press(0, BTN_PASS);
    else Hold(0, 0);
}

static void Faceoffs(void) {
    static Game g;
    RenderInfo ri = Info();
    StartDrill(&g, DRILL_FACEOFF, 505);
    if (!ReadyShot(&g, &ri, "solo-faceoff-ready")) return;
    bool drop = false, won = false, early = false;
    for (int guard = 0; guard < 60 * 120 && g.phase != PH_OVER && !(drop && won && early); guard++) {
        FaceoffScript(&g);
        Go(&g);
        if (!drop && g.phase == PH_FACEOFF && g.drill.step >= 1 && g.phaseTicks == g.dropAt - 12) {
            Shot(&g, &ri, "solo-faceoff-drop");
            drop = true;
        }
        if ((g.events & EV_DRILL_TRY) && ((!won && g.drill.lastResult == 1) || (!early && g.drill.reaction < 0))) {
            bool isEarly = g.drill.reaction < 0;
            for (int k = 0; k < 12; k++) { FaceoffScript(&g); Go(&g); }
            Shot(&g, &ri, isEarly ? "solo-faceoff-early" : "solo-faceoff-won");
            if (isEarly) early = true;
            else won = true;
        }
    }
    if (!drop) Missing("solo-faceoff-drop", "never saw a faceoff about to drop");
    if (!won) Missing("solo-faceoff-won", "never won one");
    if (!early) Missing("solo-faceoff-early", "never jumped one");
    OverShot(&g, &ri, FaceoffScript, "solo-faceoff-over");
}

/* ------------------------------------------------------------ a player in goal */

/* Tracks the puck across the crease; down while a shot is on its way;
 * pokes at a carrier close in. */
static void GoalieScript(Game *g, int t) {
    const Goalie *k = &g->gk[t];
    const Puck *pk = &g->puck;
    float py = X(pk->pos.y), gy = X(k->pos.y);
    uint8_t dir = fabsf(py - gy) > 3.0f ? (py < gy ? (uint8_t)25 : (uint8_t)9) : 0; /* up or down the crease */
    uint8_t buttons = 0;
    if (pk->flight == FLIGHT_SHOT) buttons |= BTN_SHOOT;
    int c = pk->carrier;
    if (c >= 0 && Game_TeamOf(c) != t && Dist(k->pos, X(g->sk[c].pos.x), X(g->sk[c].pos.y)) < 40.0f && k->pokeCool == 0) buttons |= BTN_CHECK;
    Press(dir, buttons);
    if (pk->flight == FLIGHT_SHOT) sIn[0].buttons |= BTN_SHOOT; /* holding is fine: down stays down */
}

static void InGoal(void) {
    static Game g;
    RenderInfo ri = Info();
    bool ready = false, play = false, saved = false, goal = false;
    for (uint64_t seed = 6100; seed < 6140 && !(saved && goal); seed++) {
        GameSetup s;
        Game_DefaultSetup(&s, seed);
        s.mode = MODE_SHOOTOUT;
        s.venue = VENUE_RINK;
        s.goalieBy[1] = 1;
        for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = -1;
        Game_Init(&g, &s);
        Render_NewGame();
        sLast = 0;
        if (!Game_KeeperShootout(&g)) {
            Missing("solo-ingoal-ready", "Game_KeeperShootout is false for a shootout with goalieBy[1] = 1");
            return;
        }
        for (int guard = 0; guard < 60 * 60 * 3 && g.phase != PH_OVER && !(saved && goal); guard++) {
            GoalieScript(&g, 1);
            Go(&g);
            if (!ready && g.phase == PH_SO_READY && g.phaseTicks == 20) {
                Shot(&g, &ri, "solo-ingoal-ready");
                ready = true;
            }
            if (!play && g.phase == PH_PLAY && g.phaseTicks == 45) {
                Shot(&g, &ri, "solo-ingoal-play");
                play = true;
            }
            if (g.phase == PH_SO_RESULT && g.phaseTicks == 22) {
                bool in = g.soStreak > 0;
                if (in && !goal) {
                    Shot(&g, &ri, "solo-ingoal-goal");
                    goal = true;
                } else if (!in && !saved) {
                    Shot(&g, &ri, "solo-ingoal-saved");
                    saved = true;
                }
            }
        }
    }
    if (!ready) Missing("solo-ingoal-ready", "no attempt began");
    if (!play) Missing("solo-ingoal-play", "no attempt was skated");
    if (!saved) Missing("solo-ingoal-saved", "never saved one");
    if (!goal) Missing("solo-ingoal-goal", "nobody scored");
}

/* P1 in the crew's goal at the town rink, the computer skating both teams. */
static void PlayerGoalie(void) {
    static Game g;
    RenderInfo ri = Info();
    GameSetup s;
    Game_DefaultSetup(&s, 7070);
    s.venue = VENUE_RINK;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = -1;
    s.goalieBy[0] = 1;
    s.goalieStyle[0] = GOALIE_SCRAMBLER;
    Game_Init(&g, &s);
    Render_NewGame();
    sLast = 0;
    if (g.gk[0].player != 0) {
        Missing("solo-goalie-stand", "goalieBy[0] = 1 didn't put P1 in goal");
        return;
    }
    Step(&g, g.dropAt + 200);
    Shot(&g, &ri, "solo-goalie-stand");
    for (int k = 0; k < 6; k++) {
        Hold(0, BTN_SHOOT);
        Go(&g);
    }
    if (g.gk[0].down) Shot(&g, &ri, "solo-goalie-down");
    else Missing("solo-goalie-down", "holding Shoot didn't drop the goalie");
    Hold(0, 0);
    Go(&g);
    /* the computer shoots from further out than a poke reaches, so one of
     * them carries it in close, and P1 pokes at it */
    bool poked = false;
    for (int tries = 0; tries < 10 && !poked; tries++) {
        int guard = 0;
        while ((g.phase != PH_PLAY || g.gk[0].hold > 0) && guard++ < 60 * 20) Step(&g, 1);
        Skater *c = &g.sk[TEAM_SIZE]; /* the rivals' first skater */
        c->pos = V2_Add(g.gk[0].pos, V2_Make(FX_INT(27), FX_INT(8)));
        c->vel = V2_Make(-FX_RATIO(1, 2), 0);
        c->face = V2_Make(-FX_ONE, 0);
        c->stun = c->noPickup = c->actCool = 0;
        g.puck.carrier = TEAM_SIZE;
        g.puck.lastTouch = TEAM_SIZE;
        g.puck.flight = FLIGHT_NONE;
        g.puck.pos = Game_StickPoint(c);
        sLast = 0;
        Press(0, BTN_CHECK);
        Go(&g);
        /* the stick's furthest out halfway through; a caught rebound would hide it */
        for (int k = 0; k < 5 && !poked; k++) {
            if (g.gk[0].poke >= 5 && g.gk[0].poke <= 7 && g.gk[0].hold == 0) {
                Shot(&g, &ri, "solo-goalie-poke");
                poked = true;
            }
            Hold(0, 0);
            Go(&g);
        }
        Step(&g, 120); /* anything held is whistled by now */
    }
    if (!poked) Missing("solo-goalie-poke", "Check with a carrier in close didn't poke");
    /* a slow puck sliding into P1's pads: a player's goalie holds on */
    bool held = false;
    for (int tries = 0; tries < 20 && !held; tries++) {
        int guard = 0;
        while ((g.phase != PH_PLAY || g.gk[0].hold > 0) && guard++ < 60 * 20) Step(&g, 1);
        Puck *pk = &g.puck;
        pk->carrier = -1;
        pk->flight = FLIGHT_NONE;
        pk->passTo = -1;
        pk->age = 40;
        pk->pos = V2_Add(g.gk[0].pos, V2_Make(FX_INT(24), FX_INT(2)));
        pk->vel = V2_Make(-FX_INT(2), 0);
        for (int k = 0; k < 30 && !held; k++) {
            Hold(0, 0);
            Go(&g);
            held = g.gk[0].hold > 0 && g.phase == PH_PLAY;
        }
    }
    if (held) {
        Step(&g, 20);
        Shot(&g, &ri, "solo-goalie-hold");
    } else {
        Missing("solo-goalie-hold", "the goalie never held on");
    }
}

/* ------------------------------------------------------------ first to 3 */

static bool Scored(const Game *g) { return (g->events & EV_GOAL) != 0; }
static bool Facing(const Game *g) { return g->phase == PH_FACEOFF; }

static bool Until(Game *g, bool (*done)(const Game *), int guard) {
    for (int k = 0; k < guard; k++) {
        StepWith(g, kNone);
        if (done(g)) return true;
    }
    return false;
}

static void FirstTo3(void) {
    static Game g;
    RenderInfo ri = Info();
    ri.banner = "King of the pond: rung 4";
    GameSetup s;
    Game_DefaultSetup(&s, 8080);
    s.goalsToWin = 3;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = -1;
    Game_Init(&g, &s);
    Render_NewGame();
    if (!Until(&g, Scored, 60 * 60 * 5)) {
        Missing("solo-first-to-3", "nobody scored");
        return;
    }
    Step(&g, 40);
    Shot(&g, &ri, "solo-first-to-3");
    /* both a goal away: the next faceoff decides it */
    if (!Until(&g, Facing, 60 * 30)) {
        Missing("solo-first-to-3-point", "no faceoff after the goal");
        return;
    }
    g.score[0] = g.score[1] = 2;
    Step(&g, 10);
    Shot(&g, &ri, "solo-first-to-3-point");
}

/* ------------------------------------------------------------ gear */

static void Lineup(const char *name, const char *title, int slot, const Profile *base, int perRow, int scale) {
    int ids[GEAR_COUNT], n = Gear_InSlot(slot, ids, GEAR_COUNT);
    Begin();
    Render_Backdrop(true);
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 150});
    Render_TextCentred(title, SCREEN_W / 2, 18, 30, (Color){236, 242, 255, 255});
    int rows = (n + perRow - 1) / perRow, cellW = SCREEN_W / perRow, cellH = (SCREEN_H - 70) / (rows > 0 ? rows : 1);
    for (int i = 0; i < n; i++) {
        int cx = (i % perRow) * cellW + cellW / 2, feet = 70 + (i / perRow) * cellH + cellH - 40;
        Render_KidPreview(base, i % TEAM_SIZE, ids[i], cx, feet, scale, 0.6f + 0.37f * (float)i);
        const GearItem *it = Gear_Item(ids[i]);
        Render_TextCentred(it ? it->name : "?", cx, feet + 14, 10, (Color){236, 242, 255, 255});
    }
    End();
    Save(name);
}

static void Wear(Profile *p, int kid, int item) {
    Profile_Give(p, item);
    if (!Profile_Wear(p, kid, item)) printf("could not wear item %d\n", item);
}

static void Gear(void) {
    Profile p;
    Profile_Default(&p);
    Lineup("solo-gear-toques", "TOQUES", GEAR_TOQUE, &p, 6, 4);
    Lineup("solo-gear-scarves", "SCARVES", GEAR_SCARF, &p, 5, 4);
    Lineup("solo-gear-sticks", "STICKS", GEAR_STICK, &p, 4, 4);
    Lineup("solo-gear-jerseys", "JERSEYS", GEAR_JERSEY, &p, 5, 4);

    /* the locker room's close-up: the five kids and the goalie, big, and a few things tried on */
    Profile q;
    Profile_Default(&q);
    snprintf(q.crew, sizeof(q.crew), "Night Owls");
    q.jersey = 3; /* navy */
    q.trim = 7;   /* gold */
    q.toque = 5;  /* sky blue */
    q.number[0] = 9;
    q.number[1] = 23;
    q.number[2] = 88;
    q.number[3] = 4;
    q.number[4] = 77;
    q.goalieNumber = 1;
    Wear(&q, 0, GEAR_TOQUE_BOBBLE);
    Wear(&q, 1, GEAR_TOQUE_EARFLAP);
    Wear(&q, 2, GEAR_TOQUE_VIKING);
    Wear(&q, 0, GEAR_SCARF_LONG);
    Wear(&q, 1, GEAR_SCARF_STRIPED);
    Wear(&q, 0, GEAR_STICK_GLOW);
    Wear(&q, 2, GEAR_STICK_CANDY);
    Wear(&q, 3, GEAR_SCARF_LONG);
    Wear(&q, 4, GEAR_TOQUE_BOBBLE);
    Wear(&q, 0, GEAR_JERSEY_HOOPS);
    Begin();
    Render_Backdrop(true);
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 150});
    Render_TextCentred("THE LOCKER ROOM", SCREEN_W / 2, 18, 30, (Color){236, 242, 255, 255});
    for (int k = 0; k <= TEAM_SIZE; k++) Render_KidPreview(&q, k, -1, 80 + 160 * k, 420, 4, 1.0f + 0.8f * (float)k); /* six across */
    Render_KidPreview(&p, 1, -1, 140, 600, 3, 1.0f);
    Render_KidPreview(&p, TEAM_SIZE, GEAR_JERSEY_STAR, 330, 600, 3, 1.0f);
    Render_KidPreview(&q, 2, GEAR_JERSEY_CHAMPS, 520, 600, 3, 1.0f);
    Render_KidPreview(&q, TEAM_SIZE, GEAR_JERSEY_CHAMPS, 710, 600, 3, 1.0f);
    End();
    Save("solo-gear-closeup");
}

/* ------------------------------------------------------------ the crew's own look */

/* A crew in gold and black: the Snowplows' yellow is too close, so they come
 * in their away jersey. Numbers on the backs, mixed gear, the goalie's number. */
static void CrewGame(void) {
    static Game g;
    Profile p;
    Profile_Default(&p);
    snprintf(p.crew, sizeof(p.crew), "Golden Geese");
    snprintf(p.kid[0], sizeof(p.kid[0]), "Ace");
    snprintf(p.kid[1], sizeof(p.kid[1]), "Bo");
    snprintf(p.kid[2], sizeof(p.kid[2]), "Cy");
    snprintf(p.kid[3], sizeof(p.kid[3]), "Dee");
    snprintf(p.kid[4], sizeof(p.kid[4]), "Eli");
    snprintf(p.goalie, sizeof(p.goalie), "Wall");
    p.jersey = 7; /* gold */
    p.trim = 10;  /* black */
    p.toque = 4;  /* royal blue */
    p.number[0] = 9;
    p.number[1] = 23;
    p.number[2] = 88;
    p.number[3] = 4;
    p.number[4] = 77;
    p.goalieNumber = 30;
    Wear(&p, 0, GEAR_TOQUE_BEAR);
    Wear(&p, 1, GEAR_TOQUE_STRIPED);
    Wear(&p, 2, GEAR_TOQUE_LONG);
    Wear(&p, 0, GEAR_SCARF_RAINBOW);
    Wear(&p, 1, GEAR_SCARF_CHECKED);
    Wear(&p, 2, GEAR_SCARF_LONG);
    Wear(&p, 0, GEAR_STICK_GOLD);
    Wear(&p, 1, GEAR_STICK_GLOW);
    Wear(&p, 2, GEAR_STICK_WHITE);
    Wear(&p, 0, GEAR_JERSEY_CHEVRON);
    Profile_Apply(&p);
    RenderInfo ri = Info();
    ri.crew = &p;
    ri.rivals = 0; /* the Snowplows */
    static const char *const kNames[VENUE_COUNT] = {"solo-crew-pond", "solo-crew-rink", "solo-crew-arena"};
    for (int v = VENUE_POND; v < VENUE_COUNT; v++) {
        GameSetup s;
        Game_DefaultSetup(&s, 9191 + (uint64_t)v);
        s.venue = (uint8_t)v;
        for (int q = 0; q < MAX_PLAYERS; q++) s.slotTeam[q] = -1;
        Game_Init(&g, &s);
        Render_NewGame();
        Step(&g, g.dropAt + 420);
        /* one of the crew skating away up the ice, its number on its back */
        g.sk[1].face = V2_Make(FX_RATIO(1, 10), -FX_ONE);
        g.sk[1].vel = V2_Make(FX_RATIO(1, 4), -FX_INT(3));
        Shot(&g, &ri, kNames[v]);
    }
    Profile_Apply(NULL); /* the plain Rink Rats again */
}

/* ------------------------------------------------------------ the people, close up */

/* The frame as drawn, a part of it blown up with hard pixels (what's seen is
 * what the frame has). r is in the game's logical coordinates. */
static void SaveZoom(const char *name, Rectangle r, int factor) {
    Image img = LoadImageFromTexture(sTarget.texture);
    ImageFlipVertical(&img);
    ImageCrop(&img, (Rectangle){r.x * SHOT_SCALE, r.y * SHOT_SCALE, r.width * SHOT_SCALE, r.height * SHOT_SCALE});
    ImageResizeNN(&img, img.width * factor, img.height * factor);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.png", sOut, name);
    if (ExportImage(img, path)) sCount++;
    else printf("could not write %s\n", path);
    UnloadImage(img);
}

/* Skater i put where the picture wants it, facing ang (radians, y down), moving at speed. */
static void Pose(Game *g, int i, float x, float y, float ang, float speed) {
    Skater *k = &g->sk[i];
    k->benched = 0;
    k->stun = k->charge = 0;
    k->pos = V2_Make((fx)(x * 65536.0f), (fx)(y * 65536.0f));
    k->face = V2_Make((fx)(cosf(ang) * 65536.0f), (fx)(sinf(ang) * 65536.0f));
    k->vel = V2_Make((fx)(cosf(ang) * speed * 65536.0f), (fx)(sinf(ang) * speed * 65536.0f));
}

static void PeopleScene(Game *g, int venue, uint64_t seed) {
    GameSetup s;
    Game_DefaultSetup(&s, seed);
    s.venue = (uint8_t)venue;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = -1;
    s.goalieStyle[0] = GOALIE_SCRAMBLER;
    s.goalieStyle[1] = GOALIE_BUTTERFLY;
    Game_Init(g, &s);
    g->phase = PH_PLAY;
    g->phaseTicks = 200;
    Render_NewGame();
}

/* A moment of skating along their velocities, so the strides and the scarves get going (the rules aren't stepped). */
static void Glide(Game *g) {
    for (int k = 0; k < 24; k++) {
        for (int i = 0; i < SKATERS; i++) g->sk[i].pos = V2_Add(g->sk[i].pos, V2_Scale(g->sk[i].vel, FX_RATIO(1, 24)));
        Render_OnStep(g);
        Render_Prepare(g, 1.0f / 60.0f);
    }
}

/* The people up close: the kids every way round, standing and skating; the
 * crew in its gear; the goalies' poses; knocked flat; winding up. Posed by
 * hand (only the drawing is on show here), drawn at the game's canvas,
 * then blown up. */
static void People(void) {
    static Game g;
    RenderInfo ri = Info();
    static const float kAng[SKATERS] = {0.0f, 1.5708f, 3.1416f, -1.5708f, 0.785f, -2.356f};
    for (int moving = 0; moving < 2; moving++) {
        PeopleScene(&g, moving ? VENUE_POND : VENUE_RINK, 4040);
        for (int i = 0; i < SKATERS; i++) Pose(&g, i, -250.0f + 100.0f * (float)i, -30.0f, kAng[i], moving ? 3.2f : 0.0f);
        g.sk[0].player = 0;
        g.puck.carrier = 2;
        g.puck.pos = Game_StickPoint(&g.sk[2]);
        Glide(&g);
        Shot(&g, &ri, moving ? "solo-people-skating" : "solo-people-standing");
        SaveZoom(moving ? "solo-people-skating-close" : "solo-people-standing-close", (Rectangle){200, 320, 560, 90}, 2);
    }
    /* the crew in its own colours and gear, every way round */
    Profile p;
    Profile_Default(&p);
    p.jersey = 4; /* royal blue */
    p.trim = 11;  /* white */
    p.toque = 2;  /* dark red */
    p.number[0] = 9;
    p.number[1] = 23;
    p.number[2] = 88;
    Wear(&p, 0, GEAR_TOQUE_BEAR);
    Wear(&p, 1, GEAR_TOQUE_EARFLAP);
    Wear(&p, 2, GEAR_TOQUE_VIKING);
    Wear(&p, 0, GEAR_SCARF_RAINBOW);
    Wear(&p, 1, GEAR_SCARF_STRIPED);
    Wear(&p, 2, GEAR_SCARF_LONG);
    Wear(&p, 0, GEAR_STICK_GLOW);
    Wear(&p, 1, GEAR_STICK_CANDY);
    Wear(&p, 2, GEAR_STICK_GOLD);
    Wear(&p, 0, GEAR_JERSEY_SASH);
    Profile_Apply(&p);
    ri.crew = &p;
    PeopleScene(&g, VENUE_RINK, 4141);
    static const float kCrewAng[SKATERS] = {0.0f, -1.5708f, 2.7f, 3.1416f, 1.5708f, -0.785f, 0.4f, -2.2f, 2.0f, 0.785f};
    for (int i = 0; i < SKATERS; i++) Pose(&g, i, -315.0f + 70.0f * (float)i, -30.0f, kCrewAng[i], 2.6f); /* ten in a line */
    Glide(&g);
    Shot(&g, &ri, "solo-people-crew");
    SaveZoom("solo-people-crew-close", (Rectangle){200, 320, 560, 90}, 2);
    ri.crew = NULL;
    Profile_Apply(NULL);
    /* the goalies (a scrambler standing, a butterfly) and two kids: knocked flat, winding up */
    PeopleScene(&g, VENUE_RINK, 4242);
    for (int i = 0; i < SKATERS; i++) g.sk[i].benched = 1;
    Pose(&g, 1, -130.0f, 0.0f, 0.0f, 0.0f);
    g.sk[1].stun = 30;
    Pose(&g, 4, 130.0f, 0.0f, 2.8f, 0.4f);
    g.sk[4].charge = 34;
    g.puck.carrier = 4;
    g.puck.pos = Game_StickPoint(&g.sk[4]);
    Shot(&g, &ri, "solo-people-goalies");
    SaveZoom("solo-people-goalies-close", (Rectangle){120, 330, 720, 80}, 2);
    /* the same goalies sprawled after a save, and holding on */
    g.gk[0].recover = 10;
    g.gk[1].hold = 20;
    g.puck.carrier = -1;
    g.puck.heldBy = 1;
    g.puck.pos = g.gk[1].pos;
    Shot(&g, &ri, "solo-people-goalies-2");
    SaveZoom("solo-people-goalies-2-close", (Rectangle){120, 330, 720, 80}, 2);
}

int main(int argc, char **argv) {
    if (argc > 1) sOut = argv[1];
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(SCREEN_W, SCREEN_H, "pondkings-shots-solo");
    sTarget = LoadRenderTexture(SCREEN_W * SHOT_SCALE, SCREEN_H * SHOT_SCALE);
    Render_Init();
    Render_SetCanvasScale(SHOT_SCALE);
    for (int k = 0; k < 120; k++) Render_Prepare(NULL, 1.0f / 60.0f); /* let the snow and smoke get going */

    Cans();
    Slalom();
    KeepAway();
    OneTimers();
    Faceoffs();
    InGoal();
    PlayerGoalie();
    FirstTo3();
    Gear();
    CrewGame();
    People();

    Render_Shutdown();
    UnloadRenderTexture(sTarget);
    CloseWindow();
    printf("%d pictures in %s\n", sCount, sOut);
    return sMissing == 0 ? 0 : 1;
}
