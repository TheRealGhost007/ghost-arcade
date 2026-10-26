#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>
#include "fixed.h"
#include "rink.h"
#include "rng.h"

/* Pond Kings' rules core: the pond, the town rink and the arena, five a
 * side, with goalies on the rinks. No raylib, no float, no clock but the
 * tick count, no randomness but g->rng.
 *
 * Three promises online play depends on, kept everywhere in here:
 *   1. The same setup and the same button presses give the same game, tick
 *      for tick, on any machine (fixed.h says why the maths is integer).
 *   2. Button presses are the only input. Everything else, every computer
 *      player and goalie included, is worked out inside Game_Step.
 *   3. The whole state is one plain struct: copying it saves the game and
 *      copying it back restores it, as rollback does many times a second.
 * Game_Hash fingerprints the state so both machines can check they still
 * agree. */

#define TICK_HZ 60
/* The pace of play: the percent of TICK_HZ ticks the app runs a second.
 * Slower means everything (skaters, the puck, the computer players, the
 * clock) moves slower together, so nothing about the rules changes; online,
 * both computers play at the host's pace. */
#define GAME_SPEED_MIN 50
#define GAME_SPEED_MAX 100
#define GAME_SPEED_DEFAULT 70
/* Five a side. A roster runs in a fixed order of builds (Game_RosterBuild):
 * quick, balanced, big, quick, big, which is also where each kid lines up
 * for a faceoff: left wing, centre, left defence, right wing, right defence.
 * Each team has one active skater (the one with the puck, or the nearest to
 * it) and four support skaters who hold a formation (ai.c). */
#define TEAM_SIZE 5
#define SKATERS (2 * TEAM_SIZE)
#define MAX_PLAYERS 4 /* humans in one game: four pads, keyboards, or two machines' worth */
/* The computer's goalie holds a puck he stopped (MODE_MATCH): no whistle,
 * his team gets it back from his glove. He plays it out when a player on
 * his team presses Pass (to that player) or Shoot (up the ice), or by
 * himself after this many ticks (five seconds), to the nearest teammate
 * nobody is standing in front of. */
#define GOALIE_HOLD_MAX 300

/* --- one player's input for one tick --- */
enum { BTN_SHOOT = 1, BTN_PASS = 2, BTN_CHECK = 4, BTN_ALL = 7 };
typedef struct {
    uint8_t dir;     /* 0 none, 1..DIR_COUNT a stick direction (fixed.h) */
    uint8_t buttons; /* BTN_* held this tick; presses and releases are worked out inside */
} PadInput;

typedef enum { BUILD_QUICK, BUILD_BALANCED, BUILD_BIG, BUILD_COUNT } Build;
typedef enum { DIFF_EASY, DIFF_NORMAL, DIFF_HARD, DIFF_COUNT } Difficulty;
typedef enum { VENUE_POND, VENUE_RINK, VENUE_ARENA, VENUE_COUNT } Venue;
typedef enum { MODE_MATCH, MODE_SHOOTOUT, MODE_DRILL } GameMode;
/* The skills drills (MODE_DRILL): one player, a clock or a count, a score
 * and a medal. Offline only, like everything MODE_DRILL. */
typedef enum { DRILL_NONE, DRILL_CANS, DRILL_SLALOM, DRILL_KEEPAWAY, DRILL_ONETIMER, DRILL_FACEOFF, DRILL_COUNT } DrillKind;
typedef enum { MEDAL_NONE, MEDAL_BRONZE, MEDAL_SILVER, MEDAL_GOLD, MEDAL_COUNT } Medal;
/* Signature moves: what a signed player brings. */
typedef enum { TRAIT_NONE, TRAIT_CANNON, TRAIT_SNIPER, TRAIT_DANGLER, TRAIT_PEST, TRAIT_PLAYMAKER, TRAIT_WALL, TRAIT_COUNT } Trait;
/* The daily pond's one twist. */
typedef enum { TWIST_NONE, TWIST_WIND, TWIST_BLIZZARD, TWIST_GLASS_ICE, TWIST_TINY_NETS, TWIST_COUNT } Twist;
typedef enum { GOALIE_SCRAMBLER, GOALIE_BUTTERFLY, GOALIE_POKER, GOALIE_STYLE_COUNT } GoalieStyle;

/* How a team's computer players lean: a rival crew's habits, or a grudge. */
typedef struct {
    int8_t shoot, pass, check; /* percent points added to taking a shot, a pass, a check */
    int8_t side;               /* -1 shoots for the upper post (screen), +1 the lower one, 0 either */
} AiLean;

typedef struct {
    uint64_t seed;
    int32_t periodSeconds;          /* 30..600 */
    int32_t periods;                /* 1..3; a tie after the last goes to sudden death */
    uint8_t venue, mode, twist;
    uint8_t teamLevel[2];           /* Difficulty of each team's computer skaters and goalie */
    int8_t slotTeam[MAX_PLAYERS];   /* each player's team, 0 or 1, or -1 when not playing */
    uint8_t build[2][TEAM_SIZE];
    uint8_t trait[2][TEAM_SIZE];
    uint8_t goalieStyle[2];
    AiLean lean[2];
    /* Single player (1.1). Zero means off for every one of these, which is
     * what an online setup decodes to: wire.c doesn't carry them, so online
     * games never have them. */
    uint8_t drill;                  /* MODE_DRILL: which DrillKind */
    uint8_t goalieBy[2];            /* 0: the computer plays team t's goalie; p + 1: player slot p does (rinks only) */
    uint8_t goalsToWin;             /* 0: periods and a clock; N (1..9): no clock, first to N wins (King of the pond) */
} GameSetup;

/* The ice for a venue: the shape, the nets and what the edges and the rules do. */
typedef struct {
    fx hl, hw, r;                   /* half length, half width, corner radius */
    fx goalX, netHalfW, netDepth;
    uint8_t boards;                 /* boards bounce the puck; a snowbank swallows it */
    uint8_t goalies, slapshots, snow;
} Ice;

typedef enum { PH_FACEOFF, PH_PLAY, PH_GOAL, PH_STOPPAGE, PH_BREAK, PH_SO_READY, PH_SO_RESULT, PH_OVER, PH_READY } Phase;
/* PH_READY: a drill's "Ready... go!" before its clock starts. */

/* One-tick flags for the renderer and the sounds (cleared every Game_Step). */
enum {
    EV_PASS = 1u << 0,
    EV_SHOT = 1u << 1,
    EV_ONE_TIMER = 1u << 2,
    EV_GOAL = 1u << 3,
    EV_POST = 1u << 4,
    EV_NET = 1u << 5,          /* the puck hit the outside of a net */
    EV_BANK = 1u << 6,         /* a hard puck buried itself in a snowbank */
    EV_BANK_SOFT = 1u << 7,    /* a slow puck bumped a snowbank */
    EV_DIG_OUT = 1u << 8,      /* a buried puck is back on the ice */
    EV_CHECK = 1u << 9,        /* a body check knocked the puck loose */
    EV_POKE = 1u << 10,        /* a poke check knocked it loose */
    EV_WHIFF = 1u << 11,       /* a check that missed */
    EV_PICKUP = 1u << 12,
    EV_STOP = 1u << 13,        /* a skater dug in for a hard stop: snow spray */
    EV_DROP = 1u << 14,        /* the faceoff puck dropped */
    EV_FALSE_START = 1u << 15, /* someone went for it before the drop */
    EV_FACEOFF_WON = 1u << 16,
    EV_PERIOD_END = 1u << 17,
    EV_GAME_OVER = 1u << 18,
    EV_SWITCH = 1u << 19,      /* a player took over another skater */
    EV_BREAK_DONE = 1u << 20,  /* the ice is clean and the next period starts */
    EV_BLOCK = 1u << 21,       /* a shot or pass hit an opponent's body and dropped loose */
    EV_BOARDS = 1u << 22,      /* the puck rattled off the boards */
    EV_SAVE = 1u << 23,        /* a goalie stopped a shot */
    EV_FREEZE = 1u << 24,      /* a goalie held on: whistle, faceoff */
    EV_WINDUP = 1u << 25,      /* a slapshot started winding up */
    EV_SLAPSHOT = 1u << 26,
    EV_SO_MISS = 1u << 27,     /* a shootout attempt ended without a goal */
    EV_CAN = 1u << 28,         /* a drill: a tin can knocked off the net */
    EV_BOOT = 1u << 29,        /* a drill: a boot knocked over */
    EV_GATE = 1u << 30,        /* a drill: a pair of boots skated through */
};
/* The top bit: an enum constant has to fit an int, so this one is a macro. */
#define EV_DRILL_TRY (1u << 31)    /* a drill: one try is over (drill.lastResult and lastPoints say how it went) */

/* Per skater, for the renderer: what happened to it this tick. */
enum { SKF_STOPPED = 1, SKF_HIT = 2, SKF_CHECKED = 4, SKF_SHOT = 8, SKF_PASSED = 16 };

typedef struct {
    V2 pos, vel;
    V2 face;            /* unit: where the stick points */
    uint8_t team, build, trait;
    uint8_t benched;    /* off the ice (the shootout): no physics, not drawn */
    int8_t player;      /* the human slot steering it, or -1 for the computer */
    uint8_t flags;      /* SKF_*, this tick only */
    int16_t stun;       /* ticks it can do nothing (knocked over by a check) */
    int16_t noPickup;   /* ticks before it may take a loose puck */
    int16_t actCool;    /* ticks before its next shot, pass or check */
    int16_t shootBuf;   /* Shoot pressed without the puck: a one-timer waiting */
    int16_t charge;     /* ticks a slapshot has been winding up, 0 if not */
    int16_t aiWait;     /* ticks before the computer decides its next action */
    int16_t aiCharge;   /* how long the computer means to wind up */
    uint16_t goals, assists, shots;
    uint16_t oneTimerGoals, slapGoals; /* how its goals went in */
    uint16_t hits;      /* body checks it landed (the puck knocked loose) */
    uint8_t queued;     /* Shoot or Pass pressed while it couldn't act yet: done as soon as it can */
    int16_t queuedTicks; /* how long that press keeps */
} Skater;

typedef struct {
    V2 pos, vel;
    uint8_t present, style;
    int16_t recover;    /* ticks still getting up after a save */
    int16_t hold;       /* ticks holding the puck before the whistle */
    int16_t lean;       /* shootout: how far it cheats toward the shooter's favourite side (world units) */
    uint16_t saves;
    int8_t player;      /* the human slot playing in goal, or -1 for the computer */
    uint8_t down;       /* a player's goalie dropped into the butterfly (Shoot held) */
    int16_t poke;       /* ticks left on a poke check reaching out */
    int16_t pokeCool;   /* ticks before the next poke check */
    int16_t againstTicks; /* ticks a goalie has been holding the puck */
    int16_t outAt;      /* the computer's goalie plays a held puck out at this many ticks (a computer team: sooner than GOALIE_HOLD_MAX) */
} Goalie;

typedef enum { FLIGHT_NONE, FLIGHT_PASS, FLIGHT_SHOT } Flight;

typedef struct {
    V2 pos, vel;
    int8_t carrier;     /* skater index, or -1 when loose */
    int8_t lastTouch;   /* who last had it (goal credit), -1 at a faceoff */
    int8_t prevTouch;   /* who had it before that, on the same team: the assist */
    int8_t passTo;      /* who a pass in flight is meant for, or -1 */
    uint8_t flight;     /* Flight: what the loose puck is doing */
    uint8_t oneTimer;   /* the shot in flight was a one-timer */
    int8_t heldBy;      /* the team whose goalie has it, or -1 */
    int16_t buried;     /* ticks left in a snowbank; 0 on the ice */
    int16_t age;        /* ticks since it left a stick */
    uint8_t slap;       /* the shot in flight was a slapshot */
    int8_t savedBy;     /* the team whose goalie has already counted a save off this shot, or -1 */
    int16_t shotX;      /* where the last shot was taken from: x in world units */
} Puck;

/* The skills drills' props: cans on the net, boots on the ice, a spot to
 * skate to, spare pucks waiting their turn. */
#define DRILL_PROPS 16
typedef enum { PROP_NONE, PROP_CAN, PROP_BOOT, PROP_SPOT, PROP_PUCK } PropKind;
typedef struct {
    V2 pos;
    uint8_t kind;       /* PropKind */
    uint8_t down;       /* a can knocked off, a boot knocked over, a spare puck taken */
    uint8_t lit;        /* the next gate's boots, the spot to skate to */
    int8_t group;       /* the gate a boot belongs to, the rack a can is in */
    int16_t downTicks;  /* ticks since it went down (for the renderer's tumble) */
    V2 fly;             /* which way it went down (unit), for the renderer */
} Prop;

/* A drill in progress (MODE_DRILL). All of it is game state, copied and
 * hashed like the rest, so a drill replays tick for tick. */
typedef struct {
    int32_t clock;      /* ticks left; the slalom counts up instead (its time) */
    int32_t points;
    int16_t count;      /* cans down, gates passed, one-timer goals, faceoffs won */
    int16_t tries;      /* shots, feeds or faceoffs taken */
    int16_t streak, bestStreak;
    int16_t step;       /* the next gate; the rack; the faceoff number */
    int16_t wait;       /* ticks before the next puck, feed or faceoff */
    int16_t penalty;    /* the slalom: ticks added for boots knocked over */
    int32_t held;       /* keep-away: ticks the puck was yours */
    int8_t lastResult;  /* the last try: 1 good, 0 no good, -1 none yet */
    int16_t lastPoints; /* what the last try scored */
    int16_t reaction;   /* the faceoff drill: ticks after the drop you went (-1 too early) */
    uint8_t medal;      /* Medal, once it's over */
    uint8_t done;
    uint8_t finished;   /* the slalom: through every gate and into the net */
    uint8_t propCount;
    Prop prop[DRILL_PROPS];
    int16_t timer;      /* the try under way: one-timers, ticks in the lit spot, then since the feed; keep-away, this spell with the puck */
} Drill;

/* Credit where it's due, for the notice board and the scrapbook: what each
 * player's own skater did (not the computer playing beside them), who on
 * each team did a thing first, and the pucks each team buried. Read at the
 * end; nothing in the rules looks at it. */
typedef struct {
    uint16_t goals[MAX_PLAYERS], oneTimers[MAX_PLAYERS], slaps[MAX_PLAYERS], ownHalf[MAX_PLAYERS], hits[MAX_PLAYERS], faceoffs[MAX_PLAYERS];
    int8_t firstGoal[2], firstOneTimer[2], firstSlap[2], firstOwnHalf[2], firstHit[2]; /* a skater, -1 for nobody yet */
    int16_t buries[2];      /* by the team that last touched the puck */
} Credits;

/* What a player does, for the rival crews (their habits) and the results. */
typedef struct {
    uint16_t shots, passes, checks, carryTicks;
    uint16_t sideShots[3]; /* aimed at the upper post, the middle, the lower post */
    int32_t shotDistance;  /* summed, world units */
} Habits;

typedef struct {
    GameSetup setup;
    Ice ice;
    Skater sk[SKATERS];
    Goalie gk[2];           /* gk[t] guards team t's net */
    Puck puck;
    Rng rng;
    V2 wind;                /* the WIND twist: a steady push on the puck */
    uint32_t tick;
    uint8_t phase;          /* Phase */
    int32_t phaseTicks;     /* ticks spent in this phase */
    int32_t period;         /* 1-based; above setup.periods is sudden death */
    int32_t clock;          /* ticks left in the period (unused in sudden death) */
    int32_t score[2];
    int32_t oneTimerGoals[2];
    fx snow;                /* 0..FX_ONE: snow lying on the pond slows everything */
    uint32_t snowPerTick;   /* how fast it falls, in 1/65536ths of snow's smallest step a tick */
    uint32_t snowFrac;      /* fallen so far toward the next step */
    int32_t dropAt;         /* phaseTicks when the faceoff puck drops */
    int8_t centre[2];       /* each team's skater in the faceoff circle */
    int16_t falseStart[2];  /* ticks a centre who jumped the drop must wait */
    int16_t aiFaceoff[2];   /* ticks after the drop a computer centre reacts */
    int8_t slotSkater[MAX_PLAYERS]; /* which skater each player steers, -1 none */
    uint8_t prevButtons[MAX_PLAYERS];
    Habits habits[MAX_PLAYERS];
    /* shootout */
    int32_t soAttempts, soMisses, soStreak, soBestStreak;
    int8_t soLastSide;      /* where the last attempt went: -1, 0, +1 */
    uint32_t events;        /* EV_*, this tick only */
    int8_t lastGoalTeam, lastScorer, lastAssist; /* the latest goal, -1 before any */
    int8_t winner;          /* at PH_OVER: 0 or 1 (in a shootout, 0) */
    /* the records (stats, the scrapbook, the notice board) */
    int32_t slapGoals[2];
    int32_t faceoffsWon[2];
    int16_t ownHalfGoals[2];  /* scored with a shot from the scorer's own half */
    int16_t maxDeficit[2];    /* the most goals each team was behind by */
    int16_t buries;           /* pucks buried in a snowbank */
    int8_t soShooter;         /* in goal (a shootout with a player as the goalie): the town kid skating in, team * 3 + kid */
    uint8_t soShot;           /* the shootout's shooter has let his one shot go this try */
    Credits credit;
    Drill drill;
} Game;

void Game_DefaultSetup(GameSetup *s, uint64_t seed);
void Game_Init(Game *g, const GameSetup *setup);
/* One tick. in[] has MAX_PLAYERS entries; players not in the game are ignored. */
void Game_Step(Game *g, const PadInput in[MAX_PLAYERS]);
/* A fingerprint of everything that decides what happens next. */
uint64_t Game_Hash(const Game *g);

/* Couch drop-in: a player joins a team mid-game (taking over one of its
 * computer skaters) or leaves (the computer takes theirs back). Returns
 * false if the team has no free skater, or the slot was not playing. */
bool Game_JoinPlayer(Game *g, int slot, int team);
bool Game_LeavePlayer(Game *g, int slot);

/* --- read-only helpers for the renderer, the sounds and the tests --- */
int Game_TeamOf(int skater);                         /* 0 for 0..TEAM_SIZE-1, 1 for the rest */
int Game_RosterBuild(int place);                     /* the Build of roster place 0..TEAM_SIZE-1: quick, balanced, big, quick, big */
const char *Game_RosterWords(int place);             /* "the quick one", "the all-rounder", ... for the locker room */
fx Game_GoalLineX(const Game *g, int defendingTeam); /* the x of the net a team defends */
V2 Game_StickPoint(const Skater *s);
bool Game_OnIce(const Game *g, V2 p, fx radius);     /* inside the ice with room for radius */
V2 Game_ClampToIce(const Game *g, V2 p, fx radius);  /* p, or the nearest point on the ice with that room */
void Game_IceFor(int venue, int twist, Ice *out);
const char *Game_BuildName(int build);               /* "Quick", "Balanced", "Big" */
const char *Game_TraitName(int trait);               /* "Cannon", ... ("" for none) */
const char *Game_TraitWords(int trait);              /* one line: what it does */
const char *Game_VenueName(int venue);               /* "The pond", ... */
const char *Game_TwistName(int twist);
int Game_ClockSeconds(const Game *g);                /* rounded up; 0 in sudden death */
bool Game_SuddenDeath(const Game *g);
bool Game_PuckDropped(const Game *g);                /* the faceoff puck has dropped */
V2 Game_GoalieHome(const Game *g, int team);         /* where a goalie stands when the puck is far */

/* --- single player (1.1) --- */
const char *Game_DrillName(int drill);               /* "Tin cans", "Boot slalom", ... */
const char *Game_DrillMode(int drill);               /* its board: "drill-cans", ... */
int Game_DrillVenue(int drill);                      /* where it's played */
int Game_DrillMedal(int drill, long points);         /* the Medal a score earns */
long Game_DrillTarget(int drill, int medal);         /* the points a medal needs */
/* A shootout with a player in goal and the computer shooting ("In goal"). */
bool Game_KeeperShootout(const Game *g);
int Game_KeeperSaves(const Game *g);                 /* attempts that didn't go in */
int Game_GoalieTeamOf(const Game *g, int slot);      /* the team whose goalie slot plays, or -1 */
/* The result is in: the game is over, or the goal being celebrated ends it. */
bool Game_Decided(const Game *g);

#endif
