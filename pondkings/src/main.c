#define _POSIX_C_SOURCE 200809L /* localtime_r */
#include "raylib.h"
#include "winscale.h"
#include "game.h"
#include "journey.h"
#include "render.h"
#include "screens.h"
#include "input.h"
#include "persist.h"
#include "teams.h"
#include "netui.h"
#include "crews.h"
#include "sounds.h"
#include "sfx.h"
#include "music.h"
#include "prefs.h"
#include "ghostlink.h"
#include "runlog.h"
#include "achievements.h"
#include "daily.h"
#include "season.h"
#include "ladder.h"
#include "profile.h"
#include "gear.h"
#include "stats.h"
#include "board.h"
#include "keynames.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Pond Kings: the screens, the players' devices, and the game run at a
 * fixed 60 ticks a second. Everything that decides a game is in game.c;
 * this file feeds it button presses, shows what happened and keeps the
 * records (the Journey, the boards, the launcher's run log and trophies). */

#define SLUG "pondkings"
#define CATALOG_NAME "Pond Kings" /* the name in Ghost Launcher (per-game player names) */

static const char *const kSfxFiles[SFX_COUNT] = {
    "select.wav", "confirm.wav", "back.wav", "pass.wav", "shot.wav", "onetimer.wav", "post.wav", "net.wav", "goal.wav", "cheer.wav",
    "bank.wav", "bump.wav", "dig.wav", "check.wav", "poke.wav", "stop.wav", "drop.wav", "whistle.wav", "shovel.wav", "false.wav",
};

typedef enum {
    APP_TITLE, APP_MENU, APP_JOIN, APP_SETUP, APP_SO_SETUP, APP_DAILY, APP_HUB, APP_SIGN, APP_GAME, APP_PAUSE,
    APP_RESULTS, APP_JOURNEY_RESULT, APP_JOURNEY_END, APP_SO_RESULT, APP_DAILY_RESULT, APP_HOWTO, APP_SETTINGS, APP_KEYS, APP_NET,
    /* single player (1.1) */
    APP_DRILLS, APP_LESSON, APP_DRILL_RESULT, APP_KEEPER_SETUP, APP_KEEPER_RESULT, APP_SEASON, APP_SEASON_RESULT, APP_SEASON_END,
    APP_LADDER, APP_LADDER_RESULT, APP_LADDER_END, APP_LOCKER, APP_NAME, APP_BOARD, APP_SCRAPBOOK, APP_NEWS
} AppState;

typedef enum { PLAY_QUICK, PLAY_JOURNEY, PLAY_SHOOTOUT, PLAY_DAILY, PLAY_ONLINE, PLAY_SEASON, PLAY_LADDER, PLAY_DRILL, PLAY_KEEPER } PlayKind;

#define REPLAY_LEN 180 /* three seconds of states for the arena's big screen */

typedef struct {
    AppState state;
    PlayKind play;
    int menuSel, setupSel, soSel, dailySel, hubSel, signStep, signTheirs, signSel, settingsSel, keysRow, keysCol, pauseSel, resultSel, howtoPage;
    bool hubConfirm, keysWaiting;
    JoinSlot slots[MAX_PLAYERS];
    Settings settings;
    Journey journey;
    bool haveJourney;
    JourneyResult jr;
    DailyInfo daily;
    RunScore runScore;
    bool trophyJingled;         /* this game's trophies have had their jingle */
    char username[GHOSTLINK_NAME_LEN];
    double acc;
    bool quit;
    int stopCool, shovelCool, overTicks;
    int rivals;                 /* side 1's colours and names */
    const char *rivalName;      /* a friend's crew, by name */
    CrewKid rivalKids[TEAM_SIZE];
    bool recorded;              /* this game's result is in the books */
    int opponent;               /* the town team being played (Team_Rival index), -1 for none or a crew */
    /* single player (1.1) */
    Profile profile;            /* the locker room */
    bool plainCrew;             /* the locker room's look is off (an online game) */
    CrewStats stats;
    Scrapbook scrap;
    NoticeBoard board;
    NewsLines news;             /* what the last game earned */
    AppState afterNews;         /* where the news card goes on to */
    Season season;
    bool haveSeason, seasonConfirm;
    SeasonResult sres;
    int seasonSel;
    Ladder ladder;
    bool haveLadder, ladderConfirm;
    LadderResult lres;
    LadderFoe foe;              /* the challenger on the ice */
    int ladderSel, ladderRung;
    int drill, drillSel, drillCol, lessonSel, lessonDrill;
    DrillsView drills;          /* best scores, read when the drills menu opens */
    long drillBest;             /* the best before this go */
    bool firstGo;               /* a drill's first go: its lesson's hint on screen */
    int keeperSel;
    int lockerTab, lockerRow, lockerTry;
    int nameField, nameMax, nameGrid;
    char nameBuf[PROFILE_CREW_LEN];
    int boardSel, boardScroll;
    bool boardDone;
    int scrapPage;
    bool pauseKeys;             /* the pause menu's Controls card is up */
    int lostSlot;               /* a player whose pad came unplugged mid-game (the pause says so), or -1 */
    AppState lastState;
    float stateAge;             /* seconds on this screen: results cards wait a moment before taking a press */
    char bannerText[64];        /* the line under the scoreboard, set when the game starts */
    int joinOrder[MAX_PLAYERS]; /* when each slot joined, to know which keyboard player Esc drops */
    int joinSeq;
} App;

static App sApp;
static Game sGame;
static Game sHistory[REPLAY_LEN], sReplay[REPLAY_LEN];
static int sHistHead = 0, sHistCount = 0, sReplayCount = 0;

/* ------------------------------------------------------------ helpers */

static void ResolveAssetsDir(char *buf, size_t size) {
    snprintf(buf, size, "%sassets", GetApplicationDirectory());
    if (DirectoryExists(buf)) return;
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && xdg[0]) snprintf(buf, size, "%s/pondkings/assets", xdg);
    else {
        const char *home = getenv("HOME");
        snprintf(buf, size, "%s/.local/share/pondkings/assets", home ? home : "");
    }
    if (DirectoryExists(buf)) return;
    if (DirectoryExists("assets")) snprintf(buf, size, "assets");
}

static void ApplySound(const Settings *s) {
    Sfx_SetEnabled(s->sound);
    Sfx_SetVolume(s->sfxVolume);
    Music_SetEnabled(s->sound);
    Music_SetVolume(Prefs_Get()->musicVolume);
}

static void ApplyKeys(const Settings *s) {
    Input_SetKeys(0, s->keys[0]);
    Input_SetKeys(1, s->keys[1]);
}

static int JoinedCount(const App *a) {
    int n = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) n += a->slots[p].joined ? 1 : 0;
    return n;
}
static int SlotOfDevice(const App *a, int dev) {
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined && a->slots[p].device == dev) return p;
    return -1;
}
static int FreeSlot(const App *a) {
    for (int p = 0; p < MAX_PLAYERS; p++) if (!a->slots[p].joined) return p;
    return -1;
}
/* King of the pond is the crew alone, five a side on the pond, so its crew is
 * TEAM_SIZE players at most (four pads never reach that; the rule lives here anyway). */
static bool RoomToJoin(const App *a) { return a->play != PLAY_LADDER || JoinedCount(a) < TEAM_SIZE; }

static bool KeyboardAlone(const App *a) {
    int n = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined && !Input_IsPad(a->slots[p].device)) n++;
    return n <= 1;
}

static uint64_t Seed(void) {
    static uint64_t counter = 0;
    uint64_t t = (uint64_t)time(NULL);
    return (t * 2654435761u) ^ (uint64_t)(uintptr_t)&counter ^ (++counter * 0x9E3779B97F4A7C15ull);
}

static void Today(int *y, int *m, int *d) {
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    *y = tm.tm_year + 1900;
    *m = tm.tm_mon + 1;
    *d = tm.tm_mday;
}

static void PrepareDaily(App *a) {
    DailyInfo *d = &a->daily;
    memset(d, 0, sizeof(*d));
    int y, m, day;
    Today(&y, &m, &day);
    snprintf(d->date, sizeof(d->date), "%04u-%02u-%02u", (unsigned)y % 10000u, (unsigned)m % 100u, (unsigned)day % 100u);
    if (Daily_Active()) {
        d->seed = Daily_Seed();
        snprintf(d->mode, sizeof(d->mode), "%s", Daily_Mode());
    } else {
        d->seed = Daily_SeedForDate(y, m, day);
        Daily_ModeForDate(y, m, day, d->mode, sizeof(d->mode));
    }
    d->rival = (int)(d->seed % RIVAL_COUNT);
    d->twist = 1 + (int)((d->seed / 7) % (TWIST_COUNT - 1));
    GhostScore rows[GHOSTLINK_TOP_N];
    int n = GhostLink_LoadScores(SLUG, d->mode, rows, GHOSTLINK_TOP_N);
    d->best = n > 0 ? rows[0].score : 0;
}

/* A finished run goes in the books: the launcher's run log, trophies, and
 * the local board (which ghost-sync shares if the player said yes). */
static void RecordRun(App *a, const char *mode, long score, int level, bool forTrophies) {
    RunScore *rs = &a->runScore;
    memset(rs, 0, sizeof(*rs));
    rs->score = score;
    RunLog_Append(SLUG, mode, score, level);
    if (Ach_CheckRun(SLUG, forTrophies ? score : 0, forTrophies ? level : 0) > 0) {
        char t[48];
        if (Ach_PopToast(t, sizeof(t))) snprintf(rs->toast, sizeof(rs->toast), "%s", t);
        Sfx_Jingle(JINGLE_LEVEL_UP); /* any more wait on the news card */
        a->trophyJingled = true;
    }
    if (score <= 0) return;
    char date[GHOSTLINK_DATE_LEN];
    int y, m, d;
    Today(&y, &m, &d);
    snprintf(date, sizeof(date), "%04u-%02u-%02u", (unsigned)y % 10000u, (unsigned)m % 100u, (unsigned)d % 100u);
    rs->rank = GhostLink_SubmitScore(SLUG, mode, a->username, score, date);
    rs->newBest = rs->rank == 1;
    GhostLink_TriggerSync();
}

/* ------------------------------------------------------------ starting games */

static void ClearRivalNames(App *a) {
    a->rivalName = NULL;
    memset(a->rivalKids, 0, sizeof(a->rivalKids));
}

static void ApplyGoalies(const App *a, GameSetup *s);

static void BeginGame(App *a, const GameSetup *s, PlayKind kind) {
    Game_Init(&sGame, s);
    Render_NewGame();
    a->play = kind;
    a->lostSlot = -1;
    /* the line under the scoreboard, for this game: the Journey and the season move on when it ends */
    a->bannerText[0] = '\0';
    if (kind == PLAY_DAILY) snprintf(a->bannerText, sizeof(a->bannerText), "Daily pond: %s", Game_TwistName(a->daily.twist));
    else if (kind == PLAY_JOURNEY) {
        char game[40]; /* "The final" goes after a comma: "The arena playoffs, the final" */
        snprintf(game, sizeof(game), "%s", Journey_GameName(&a->journey));
        if (!strncmp(game, "The ", 4)) game[0] = 't';
        snprintf(a->bannerText, sizeof(a->bannerText), "%s, %s", Journey_StageName(a->journey.stage), game);
    }
    else if (kind == PLAY_SEASON) snprintf(a->bannerText, sizeof(a->bannerText), "Winter season: %s", Season_StageName(&a->season));
    else if (kind == PLAY_LADDER) snprintf(a->bannerText, sizeof(a->bannerText), "King of the pond: rung %d", a->ladderRung);
    a->acc = 0.0;
    a->overTicks = 0;
    a->recorded = false;
    sHistCount = sHistHead = sReplayCount = 0;
    a->state = APP_GAME;
    Sfx_Play(SFX_WHISTLE);
}

static void StartQuick(App *a) {
    GameSetup s;
    Game_DefaultSetup(&s, Seed());
    s.venue = (uint8_t)a->settings.venue;
    s.periodSeconds = a->settings.periodMinutes * 60;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = a->slots[p].joined ? (int8_t)a->slots[p].team : -1;
    /* the difficulty is the computer's team's: a team with a player on it
     * gets the usual teammates and goalie, whatever the setting (as in the
     * Journey, the season and King of the pond) */
    for (int t = 0; t < 2; t++) {
        bool human = false;
        for (int p = 0; p < MAX_PLAYERS; p++) human |= s.slotTeam[p] == t;
        s.teamLevel[t] = (uint8_t)(human ? DIFF_NORMAL : a->settings.difficulty);
    }
    const TeamStyle *r = Team_Rival(a->settings.rivals);
    for (int k = 0; k < TEAM_SIZE; k++) s.trait[1][k] = r->traits[k];
    s.goalieStyle[1] = r->goalieStyle;
    ApplyGoalies(a, &s);
    a->rivals = a->settings.rivals;
    a->opponent = a->settings.rivals;
    ClearRivalNames(a);
    BeginGame(a, &s, PLAY_QUICK);
}

static void StartJourneyGame(App *a) {
    GameSetup s;
    int8_t slotTeam[MAX_PLAYERS];
    for (int p = 0; p < MAX_PLAYERS; p++) slotTeam[p] = a->slots[p].joined ? 0 : -1;
    Journey_Setup(&a->journey, &s, slotTeam, Seed(), a->settings.periodMinutes);
    ApplyGoalies(a, &s);
    int opp = Journey_Opponent(&a->journey);
    ClearRivalNames(a);
    if (opp == JOURNEY_FRIEND) {
        a->rivals = 4; /* a friend's crew wears the Toque Squad's colours */
        a->rivalName = a->journey.friendCrew.name;
        for (int k = 0; k < TEAM_SIZE; k++) a->rivalKids[k] = a->journey.friendCrew.kids[k];
        a->opponent = -1;
    } else {
        a->rivals = opp;
        a->opponent = opp;
    }
    BeginGame(a, &s, PLAY_JOURNEY);
}

static void StartShootout(App *a) {
    GameSetup s;
    Game_DefaultSetup(&s, Seed());
    s.mode = MODE_SHOOTOUT;
    s.venue = (uint8_t)a->settings.soVenue;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = p == 0 ? 0 : -1;
    a->rivals = (int)(Seed() % RIVAL_COUNT);
    a->opponent = -1;
    s.goalieStyle[1] = Team_Rival(a->rivals)->goalieStyle;
    ClearRivalNames(a);
    BeginGame(a, &s, PLAY_SHOOTOUT);
}

static void StartDaily(App *a) {
    GameSetup s;
    Game_DefaultSetup(&s, a->daily.seed);
    s.venue = VENUE_POND;
    s.twist = (uint8_t)a->daily.twist;
    s.periodSeconds = 60;
    s.periods = 2;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = p == 0 ? 0 : -1;
    const TeamStyle *r = Team_Rival(a->daily.rival);
    for (int k = 0; k < TEAM_SIZE; k++) s.trait[1][k] = r->traits[k];
    a->rivals = a->daily.rival;
    a->opponent = a->daily.rival;
    ClearRivalNames(a);
    BeginGame(a, &s, PLAY_DAILY);
}

/* One-player modes: whoever picked it plays, as P1. */
static void SoloSlot(App *a) {
    memset(a->slots, 0, sizeof(a->slots));
    a->slots[0] = (JoinSlot){true, Input_MenuDevice(), 0, false};
}

/* ------------------------------------------------------------ single player (1.1) */

/* Who plays in goal: the first player on each team who asked to. On the
 * pond there are no goalies, and the game has them skate instead. */
static void ApplyGoalies(const App *a, GameSetup *s) {
    s->goalieBy[0] = s->goalieBy[1] = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        if (!a->slots[p].joined || !a->slots[p].goalie) continue;
        int t = s->slotTeam[p];
        if ((t == 0 || t == 1) && s->goalieBy[t] == 0) s->goalieBy[t] = (uint8_t)(p + 1);
    }
}

/* A keyboard half's skating keys in words: "WASD", "the arrows", or the four keys it has now. */
static void MoveKeys(int half, char *out, size_t size) {
    const int *k = Input_Keys(half);
    if (k[KA_UP] == KEY_W && k[KA_LEFT] == KEY_A && k[KA_DOWN] == KEY_S && k[KA_RIGHT] == KEY_D) snprintf(out, size, "WASD");
    else if (k[KA_UP] == KEY_UP && k[KA_LEFT] == KEY_LEFT && k[KA_DOWN] == KEY_DOWN && k[KA_RIGHT] == KEY_RIGHT) snprintf(out, size, "the arrows");
    else snprintf(out, size, "%s %s %s %s", Input_KeyLabel(k[KA_UP]), Input_KeyLabel(k[KA_LEFT]), Input_KeyLabel(k[KA_DOWN]), Input_KeyLabel(k[KA_RIGHT]));
}

/* The keys to name for one device (a lesson's, a hint's). alone: the only
 * keyboard player, who skates with either half's keys. */
static KeyNames KeysFor(int dev, bool alone) {
    static char buf[4][48];
    if (Input_IsPad(dev)) {
        snprintf(buf[0], sizeof(buf[0]), "the stick");
    } else if (alone) {
        char l[40], r[40];
        MoveKeys(0, l, sizeof(l));
        MoveKeys(1, r, sizeof(r));
        snprintf(buf[0], sizeof(buf[0]), "%s or %s", l, r);
    } else {
        MoveKeys(dev == DEV_KEYS_RIGHT ? 1 : 0, buf[0], sizeof(buf[0]));
    }
    snprintf(buf[1], sizeof(buf[1]), "%s", Input_ButtonName(dev, BTN_SHOOT, true));
    snprintf(buf[2], sizeof(buf[2]), "%s", Input_ButtonName(dev, BTN_PASS, true));
    snprintf(buf[3], sizeof(buf[3]), "%s", Input_ButtonName(dev, BTN_CHECK, true));
    return (KeyNames){buf[0], buf[1], buf[2], buf[3]};
}

/* The keys of the player a one-player mode is for. */
static KeyNames Keys(const App *a) { return KeysFor(a->slots[0].joined ? a->slots[0].device : Input_MenuDevice(), KeyboardAlone(a)); }

static void TodayString(char *out, size_t size) {
    int y, m, d;
    Today(&y, &m, &d);
    snprintf(out, size, "%04u-%02u-%02u", (unsigned)y % 10000u, (unsigned)m % 100u, (unsigned)d % 100u);
}

/* The Journey's own kids go by the names the locker room gives them; signed
 * kids keep theirs. */
static void SyncJourneyNames(App *a) {
    for (int k = 0; k < TEAM_SIZE; k++)
        if (a->journey.crew[k].from < 0) Journey_CleanName(a->profile.kid[k], a->journey.crew[k].name, JOURNEY_NAME_LEN);
}

static int8_t CrewSlots(const App *a, int8_t slotTeam[MAX_PLAYERS]) {
    int8_t n = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        slotTeam[p] = a->slots[p].joined ? 0 : -1;
        if (a->slots[p].joined) n++;
    }
    return n;
}

static void OpenSeason(App *a) {
    a->haveSeason = Season_Load(&a->season);
    a->seasonSel = 0;
    a->seasonConfirm = false;
    a->state = APP_SEASON;
}

static void StartSeasonGame(App *a) {
    int opp = 1, venue = VENUE_RINK;
    if (!Season_Next(&a->season, &opp, &venue)) { OpenSeason(a); return; }
    GameSetup s;
    int8_t slotTeam[MAX_PLAYERS];
    CrewSlots(a, slotTeam);
    Season_Setup(&a->season, &s, slotTeam, Seed(), a->settings.periodMinutes);
    ApplyGoalies(a, &s);
    ClearRivalNames(a);
    a->rivals = opp - 1;
    a->opponent = opp - 1;
    BeginGame(a, &s, PLAY_SEASON);
}

static void OpenLadder(App *a) {
    a->haveLadder = Ladder_Load(&a->ladder);
    a->ladderSel = 0;
    a->ladderConfirm = false;
    if (a->haveLadder && a->ladder.active) Ladder_Foe(&a->ladder, a->ladder.wins + 1, &a->foe);
    a->state = APP_LADDER;
}

static void StartLadderGame(App *a) {
    a->ladderRung = a->ladder.wins + 1;
    Ladder_Foe(&a->ladder, a->ladderRung, &a->foe);
    GameSetup s;
    int8_t slotTeam[MAX_PLAYERS];
    CrewSlots(a, slotTeam);
    Ladder_Setup(&a->ladder, &s, slotTeam, Seed());
    ClearRivalNames(a);
    a->rivals = a->foe.colours;
    a->rivalName = a->foe.name;
    for (int k = 0; k < TEAM_SIZE; k++) snprintf(a->rivalKids[k].name, sizeof(a->rivalKids[k].name), "%s", a->foe.kid[k]);
    a->opponent = a->foe.town; /* a town team, or -1 for an all-star crew */
    BeginGame(a, &s, PLAY_LADDER);
}

static long BoardBest(const char *mode) {
    GhostScore rows[1];
    int n = GhostLink_LoadScores(SLUG, mode, rows, 1);
    return n > 0 ? rows[0].score : 0;
}

static void OpenDrills(App *a) {
    memset(&a->drills, 0, sizeof(a->drills));
    for (int d = 1; d < DRILL_COUNT; d++) {
        a->drills.best[d] = BoardBest(Game_DrillMode(d));
        a->drills.lessonSeen[d] = (a->settings.lessonsSeen >> d) & 1u;
    }
    a->state = APP_DRILLS;
}

static void StartDrill(App *a, int drill) {
    a->drill = drill;
    a->firstGo = !((a->settings.lessonsSeen >> drill) & 1u);
    if (a->firstGo) {
        a->settings.lessonsSeen |= 1u << drill;
        Settings_Save(&a->settings);
    }
    a->drillBest = BoardBest(Game_DrillMode(drill));
    if (!a->slots[0].joined) SoloSlot(a);
    GameSetup s;
    Game_DefaultSetup(&s, Seed());
    s.mode = MODE_DRILL;
    s.drill = (uint8_t)drill;
    s.venue = (uint8_t)Game_DrillVenue(drill);
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = p == 0 ? 0 : -1;
    ClearRivalNames(a);
    a->rivals = (int)(Seed() % RIVAL_COUNT); /* their colours only: a drill plays the same for everyone */
    a->opponent = -1;
    BeginGame(a, &s, PLAY_DRILL);
}

static void StartKeeper(App *a) {
    if (!a->slots[0].joined) SoloSlot(a);
    GameSetup s;
    Game_DefaultSetup(&s, Seed());
    s.mode = MODE_SHOOTOUT;
    s.venue = (uint8_t)a->settings.keeperVenue;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = p == 0 ? 1 : -1;
    s.goalieBy[1] = 1;
    s.goalieStyle[1] = Team_Crew()->goalieStyle;
    ClearRivalNames(a);
    a->rivals = 0;
    a->opponent = -1;
    BeginGame(a, &s, PLAY_KEEPER);
}

static void AddNews(App *a, const char *text, int item) {
    NewsLines *n = &a->news;
    if (n->count >= NEWS_LINES) { n->more++; return; }
    snprintf(n->line[n->count], sizeof(n->line[0]), "%s", text);
    n->item[n->count] = item;
    n->count++;
}

/* A finished game into the records: the kids' numbers, the scrapbook, the
 * notice board and the gear it pays. What's new goes on the news card. */
static void Records(App *a, int kind, const Game *g) {
    memset(&a->news, 0, sizeof(a->news));
    const char *kids[TEAM_SIZE];
    for (int k = 0; k < TEAM_SIZE; k++) kids[k] = a->play == PLAY_JOURNEY ? a->journey.crew[k].name : a->profile.kid[k];
    char date[STATS_DATE_LEN];
    TodayString(date, sizeof(date));
    GameReport r;
    Report_FromGame(&r, g, kind, kids, a->profile.goalie, date);
    r.opponent = (int8_t)a->opponent;
    r.journeyChampion = kind == REPORT_JOURNEY && a->jr.champion;
    r.seasonChampion = kind == REPORT_SEASON && a->sres.champion;
    r.playoffs = kind == REPORT_SEASON && a->sres.madePlayoffs;
    r.ladderWins = (int16_t)(kind == REPORT_LADDER && a->lres.won ? a->lres.wins : 0);
    Stats_Add(&a->stats, &r);
    Stats_Save(&a->stats);
    int fresh[FIRST_COUNT];
    int firsts = Scrapbook_Note(&a->scrap, &r, fresh, FIRST_COUNT);
    if (firsts > 0) Scrapbook_Save(&a->scrap);
    BoardNews bn;
    Board_Check(&a->board, &r, &bn);
    char line[160];
    for (int i = 0; i < bn.notes; i++) {
        const NoteDef *note = Board_Note(bn.note[i]);
        const GearItem *it = note ? Gear_Item(note->reward) : NULL;
        if (!note) continue;
        snprintf(line, sizeof(line), "Notice board: \"%s\" done! The %s is yours.", note->text, it ? it->name : "?");
        AddNews(a, line, note->reward);
    }
    bool gave = false;
    for (int i = 0; i < bn.gears; i++) {
        if (Profile_Give(&a->profile, bn.gear[i])) gave = true;
        bool fromNote = false;
        for (int k = 0; k < bn.notes; k++) {
            const NoteDef *note = Board_Note(bn.note[k]);
            if (note && note->reward == bn.gear[i]) fromNote = true;
        }
        const GearItem *it = Gear_Item(bn.gear[i]);
        if (fromNote || !it) continue;
        snprintf(line, sizeof(line), "%s: the %s is yours.", it->how, it->name);
        AddNews(a, line, bn.gear[i]);
    }
    if (gave) Profile_Save(&a->profile);
    Board_Save(&a->board); /* after the gear it paid is saved: a note is never done without its prize */
    for (int i = 0; i < firsts; i++) {
        const ScrapEntry *e = &a->scrap.e[fresh[i]];
        if (e->who[0]) snprintf(line, sizeof(line), "Scrapbook: %s (%s)", Scrapbook_Title(fresh[i]), e->who);
        else snprintf(line, sizeof(line), "Scrapbook: %s", Scrapbook_Title(fresh[i]));
        AddNews(a, line, -1);
    }
    char t[48];
    while (Ach_PopToast(t, sizeof(t))) { /* trophies the game won */
        snprintf(line, sizeof(line), "Trophy: %s", t);
        AddNews(a, line, -1);
        if (!a->trophyJingled) Sfx_Jingle(JINGLE_LEVEL_UP);
        a->trophyJingled = true;
    }
}

/* Every prize the notice board says is yours: a crew.txt that was lost or
 * damaged (or a save that failed) gets them back. */
static void GiveOwedGear(App *a) {
    int owed[BOARD_NOTES + 4];
    int n = Board_OwedGear(&a->board, owed, BOARD_NOTES + 4);
    bool gave = false;
    for (int i = 0; i < n; i++) gave |= Profile_Give(&a->profile, owed[i]);
    if (gave) Profile_Save(&a->profile);
}

/* The news card first when a game earned anything, then on to next. */
static void ShowAfter(App *a, AppState next) {
    if (a->news.count > 0) {
        a->afterNews = next;
        a->state = APP_NEWS;
    } else {
        a->state = next;
    }
}

/* ------------------------------------------------------------ sounds */

/* A tick's sounds, from its events. Online, a tick stepped again after a
 * correction comes here too, with only what's new in it (OnLate). */
static void EventSounds(const Game *g) {
    uint32_t ev = g->events;
    if (ev & EV_PASS) Sfx_PlayVaried(SFX_PASS, 0.06f);
    if (ev & EV_SHOT) Sfx_PlayVaried((ev & (EV_ONE_TIMER | EV_SLAPSHOT)) ? SFX_ONE_TIMER : SFX_SHOT, 0.05f);
    if (ev & EV_POST) Sfx_PlayVaried(SFX_POST, 0.03f);
    if (ev & (EV_NET | EV_BLOCK | EV_SAVE)) Sfx_PlayVaried(SFX_NET, 0.08f);
    if (ev & EV_BOARDS) Sfx_PlayPitched(SFX_CHECK, 1.25f);
    if (ev & EV_GOAL) { Sfx_Play(SFX_GOAL); Sfx_Play(SFX_CHEER); }
    if (ev & EV_BANK) Sfx_PlayVaried(SFX_BANK, 0.05f);
    if (ev & EV_BANK_SOFT) Sfx_PlayVaried(SFX_BUMP, 0.08f);
    if (ev & EV_DIG_OUT) Sfx_Play(SFX_DIG);
    if (ev & EV_CHECK) Sfx_PlayVaried(SFX_CHECK, 0.05f);
    if (ev & EV_POKE) Sfx_PlayVaried(SFX_POKE, 0.08f);
    if (ev & EV_DROP) Sfx_Play(SFX_DROP);
    if (ev & EV_FALSE_START) Sfx_Play(SFX_FALSE);
    if (ev & (EV_PERIOD_END | EV_GAME_OVER | EV_FREEZE)) Sfx_Play(SFX_WHISTLE);
    if (ev & EV_SO_MISS) Sfx_Play(SFX_FALSE);
    /* the drills */
    if (ev & EV_CAN) Sfx_PlayPitched(SFX_POST, 1.6f);
    if (ev & EV_BOOT) Sfx_PlayVaried(SFX_BUMP, 0.1f);
    if (ev & EV_GATE) Sfx_PlayPitched(SFX_SELECT, 1.25f);
    if ((ev & EV_DRILL_TRY) && g->drill.lastResult == 1 && (g->setup.drill == DRILL_ONETIMER || g->setup.drill == DRILL_SLALOM)) Sfx_Play(SFX_GOAL);
    if ((ev & EV_DRILL_TRY) && g->setup.drill == DRILL_FACEOFF) Sfx_Play(g->drill.lastResult == 1 ? SFX_CONFIRM : SFX_FALSE);
    if ((ev & EV_GAME_OVER) && g->setup.mode == MODE_DRILL && g->drill.medal >= MEDAL_BRONZE) Sfx_Jingle(JINGLE_LEVEL_UP);
}

static void SkateStopSound(App *a, const Game *g) {
    if ((g->events & EV_STOP) && a->stopCool == 0) { Sfx_PlayVaried(SFX_STOP, 0.1f); a->stopCool = 14; }
}

static void StepSounds(App *a, const Game *g) {
    EventSounds(g);
    if (a->stopCool > 0) a->stopCool--;
    SkateStopSound(a, g);
    if (g->phase == PH_BREAK && g->phaseTicks < 220) {
        if (a->shovelCool > 0) a->shovelCool--;
        else { Sfx_PlayVaried(SFX_SHOVEL, 0.1f); a->shovelCool = 55; }
    }
}

static void OnTick(const Game *g, void *ctx) {
    Render_OnStep(g);
    StepSounds((App *)ctx, g);
}

/* Online: what a corrected tick turned up (the other player's shot, mostly). */
static void OnLate(const Game *g, void *ctx) {
    Render_OnLateEvents(g);
    EventSounds(g);
    SkateStopSound((App *)ctx, g);
}

static const Game *ShownGame(const App *a) { return a->play == PLAY_ONLINE ? NetUi_Game() : &sGame; }

/* The pace of play as a fraction: the settings' Game speed, or online the
 * host's (the two computers must step together). */
static float PlaySpeed(const App *a) {
    int pct = a->play == PLAY_ONLINE ? NetUi_Speed() : a->settings.gameSpeed;
    if (pct < GAME_SPEED_MIN || pct > GAME_SPEED_MAX) pct = GAME_SPEED_MAX;
    return (float)pct / 100.0f;
}

static void MusicFor(const App *a) {
    if (a->state == APP_PAUSE && a->play != PLAY_ONLINE) { Music_SetMode(MUSIC_PAUSED); return; }
    if (a->state != APP_GAME && a->state != APP_PAUSE) { Music_SetMode(MUSIC_MENU); return; }
    const Game *g = ShownGame(a);
    if (!g) { Music_SetMode(MUSIC_MENU); return; }
    Music_SetMode(MUSIC_PLAY);
    float intensity = 0.45f;
    if (abs(g->score[0] - g->score[1]) <= 1) intensity += 0.2f;
    if (g->setup.goalsToWin > 0) {
        /* first to N: it builds when the next goal wins */
        if (g->score[0] >= g->setup.goalsToWin - 1 || g->score[1] >= g->setup.goalsToWin - 1) intensity += 0.3f;
    } else if (Game_SuddenDeath(g) || (g->period >= g->setup.periods && Game_ClockSeconds(g) <= 30 && g->setup.mode == MODE_MATCH)) {
        intensity += 0.3f;
    }
    if (g->setup.venue == VENUE_ARENA) intensity += 0.1f;
    if (g->phase == PH_BREAK) intensity = 0.3f;
    Music_SetIntensity(intensity);
}

/* ------------------------------------------------------------ menus */

/* Enter sets confirm and start at once (input.c), so a screen's Start
 * shortcut ("play now") only counts when confirm isn't set: a pad's Start
 * button. With Enter, whatever is picked is what happens. */
static bool StartOnly(const MenuPress *m) { return m->start && !m->confirm; }

static void Move(int *sel, int n, const MenuPress *m) {
    if (m->up) { *sel = (*sel + n - 1) % n; Sfx_Play(SFX_SELECT); }
    if (m->down) { *sel = (*sel + 1) % n; Sfx_Play(SFX_SELECT); }
}

static bool GoaliesFor(int kind);

static void OpenJoin(App *a, PlayKind kind) {
    a->play = kind;
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined && !Input_DeviceReady(a->slots[p].device)) a->slots[p].joined = false;
    /* goalie picks carried over from another mode: none where there are no
     * goalies, else one a team (in the crew modes everyone is one team) */
    bool taken[2] = {false, false};
    for (int p = 0; p < MAX_PLAYERS; p++) {
        JoinSlot *js = &a->slots[p];
        if (!js->goalie) continue;
        int team = kind == PLAY_QUICK ? (js->team == 1 ? 1 : 0) : 0;
        if (!js->joined || !GoaliesFor(kind) || taken[team]) js->goalie = false;
        else taken[team] = true;
    }
    a->state = APP_JOIN;
}

static void OpenHub(App *a) {
    a->haveJourney = Journey_Load(&a->journey);
    if (a->haveJourney) SyncJourneyNames(a);
    a->hubSel = 0;
    a->hubConfirm = false;
    a->state = APP_HUB;
    if (a->haveJourney && a->journey.active && a->journey.canSign) { /* won, and left before signing */
        a->signStep = 0;
        a->signSel = 0;
        a->state = APP_SIGN;
    }
}

static void UpdateTitle(App *a) {
    MenuPress m = Input_MenuAny();
    if (m.confirm || m.start || m.join) { Sfx_Play(SFX_CONFIRM); a->state = APP_MENU; }
}

/* One sign: Up/Down walk the list round, Left/Right jump to the next group's first line. */
static void MenuMove(int *sel, const MenuPress *m) {
    static const int kStart[MENU_GROUPS] = MENU_GROUP_STARTS;
    int now = *sel;
    if (m->up) now = (now + MENU_ITEMS - 1) % MENU_ITEMS;
    if (m->down) now = (now + 1) % MENU_ITEMS;
    if (m->left || m->right) {
        int group = 0;
        for (int gq = 0; gq < MENU_GROUPS; gq++) if (kStart[gq] <= *sel) group = gq;
        group = (group + (m->right ? 1 : MENU_GROUPS - 1)) % MENU_GROUPS;
        now = kStart[group];
    }
    if (now != *sel) Sfx_Play(SFX_SELECT);
    *sel = now;
}

static void OpenLocker(App *a) {
    a->lockerTab = LOCKER_CREW;
    a->lockerRow = -1;
    a->lockerTry = -1;
    a->state = APP_LOCKER;
}

static void UpdateMenu(App *a) {
    MenuPress m = Input_MenuAny();
    MenuMove(&a->menuSel, &m);
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_TITLE; return; }
    if (!m.confirm) return;
    Sfx_Play(SFX_CONFIRM);
    switch (a->menuSel) {
        case MI_JOURNEY: OpenJoin(a, PLAY_JOURNEY); break;
        case MI_SEASON: OpenJoin(a, PLAY_SEASON); break;
        case MI_LADDER: OpenJoin(a, PLAY_LADDER); break;
        case MI_QUICK: OpenJoin(a, PLAY_QUICK); break;
        case MI_ONLINE: SoloSlot(a); NetUi_OpenOnline(&a->settings, a->slots); a->state = APP_NET; break;
        case MI_DRILLS: SoloSlot(a); a->drillCol = 0; OpenDrills(a); break;
        case MI_SHOOTOUT: SoloSlot(a); a->soSel = SO_SETUP_ROWS - 1; a->state = APP_SO_SETUP; break;
        case MI_KEEPER: SoloSlot(a); a->keeperSel = KEEPER_SETUP_ROWS - 1; a->state = APP_KEEPER_SETUP; break;
        case MI_DAILY: SoloSlot(a); PrepareDaily(a); a->dailySel = 0; a->state = APP_DAILY; break;
        case MI_LOCKER: OpenLocker(a); break;
        case MI_BOARD: a->boardSel = 0; a->boardDone = false; a->boardScroll = 0; a->state = APP_BOARD; break;
        case MI_SCRAPBOOK: a->scrapPage = 0; a->state = APP_SCRAPBOOK; break;
        case MI_CREWS: {
            Journey j;
            bool have = Journey_Load(&j);
            NetUi_OpenCrews(&a->settings, have ? &j : NULL);
            a->state = APP_NET;
            break;
        }
        case MI_HOWTO: a->howtoPage = 0; a->state = APP_HOWTO; break;
        case MI_SETTINGS: a->settingsSel = 0; a->state = APP_SETTINGS; break;
        default: a->quit = true; break;
    }
}

/* Modes where a player may pick goalie (the rinks; on the pond they skate). */
static bool GoaliesFor(int kind) { return kind == PLAY_QUICK || kind == PLAY_JOURNEY || kind == PLAY_SEASON; }

static void UpdateJoin(App *a) {
    bool teams = a->play == PLAY_QUICK;
    bool backUsed = false; /* a back press that dropped a player doesn't also leave the screen */
    for (int d = 0; d < DEV_COUNT; d++) {
        if (!Input_DeviceReady(d)) continue;
        MenuPress m = Input_Menu(d);
        int slot = SlotOfDevice(a, d);
        bool keyboard = !Input_IsPad(d);
        if (slot >= 0) {
            if (teams && (m.left || m.right)) {
                a->slots[slot].team = 1 - a->slots[slot].team;
                for (int q = 0; q < MAX_PLAYERS; q++) /* the team it joins may have its goalie already */
                    if (q != slot && a->slots[q].joined && a->slots[q].goalie && a->slots[q].team == a->slots[slot].team) a->slots[slot].goalie = false;
                Sfx_Play(SFX_SELECT);
            }
            if (GoaliesFor(a->play) && (m.up || m.down)) {
                JoinSlot *js = &a->slots[slot];
                js->goalie = !js->goalie;
                int team = teams ? js->team : 0;
                for (int q = 0; q < MAX_PLAYERS; q++) /* one goalie a team */
                    if (q != slot && js->goalie && a->slots[q].joined && (teams ? a->slots[q].team : 0) == team) a->slots[q].goalie = false;
                Sfx_Play(SFX_SELECT);
            }
            if (m.back && !keyboard) { /* a pad's B: that pad drops out */
                a->slots[slot].joined = false;
                Sfx_Play(SFX_BACK);
                backUsed = true;
            }
        } else if (m.join) {
            int free = FreeSlot(a);
            if (free >= 0 && RoomToJoin(a)) {
                a->slots[free] = (JoinSlot){true, d, 0, false};
                a->joinOrder[free] = ++a->joinSeq;
                Sfx_Play(SFX_CONFIRM);
            }
        }
    }
    /* both keyboard halves share Esc and Backspace: they drop the keyboard player who joined last */
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) {
        int last = -1;
        for (int p = 0; p < MAX_PLAYERS; p++)
            if (a->slots[p].joined && !Input_IsPad(a->slots[p].device) && (last < 0 || a->joinOrder[p] > a->joinOrder[last])) last = p;
        if (last >= 0) {
            a->slots[last].joined = false;
            Sfx_Play(SFX_BACK);
            backUsed = true;
        }
    }
    MenuPress any = Input_MenuAny();
    if (any.back && !backUsed && JoinedCount(a) == 0) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined && !Input_DeviceReady(a->slots[p].device)) a->slots[p].joined = false; /* unplugged */
    if (any.start && JoinedCount(a) > 0) {
        Sfx_Play(SFX_CONFIRM);
        if (a->play == PLAY_JOURNEY) OpenHub(a);
        else if (a->play == PLAY_SEASON) OpenSeason(a);
        else if (a->play == PLAY_LADDER) OpenLadder(a);
        else { a->setupSel = SETUP_ROWS - 1; a->state = APP_SETUP; }
    }
}

static void UpdateSetup(App *a) {
    MenuPress m = Input_MenuAny();
    Settings *s = &a->settings;
    Move(&a->setupSel, SETUP_ROWS, &m);
    int step = m.left ? -1 : m.right ? 1 : 0;
    if (step) {
        if (a->setupSel == 0) s->venue = (s->venue + VENUE_COUNT + step) % VENUE_COUNT;
        if (a->setupSel == 1) s->rivals = (s->rivals + RIVAL_COUNT + step) % RIVAL_COUNT;
        if (a->setupSel == 2) s->periodMinutes = 1 + (s->periodMinutes - 1 + 3 + step) % 3;
        if (a->setupSel == 3) s->difficulty = (s->difficulty + DIFF_COUNT + step) % DIFF_COUNT;
        if (a->setupSel < 4) { Settings_Save(s); Sfx_Play(SFX_SELECT); }
    }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_JOIN; return; }
    if ((m.confirm && a->setupSel == 4) || m.start) StartQuick(a);
}

static void UpdateShootoutSetup(App *a) {
    MenuPress m = Input_MenuAny();
    Move(&a->soSel, SO_SETUP_ROWS, &m);
    if ((m.left || m.right) && a->soSel == 0) {
        a->settings.soVenue = a->settings.soVenue == VENUE_RINK ? VENUE_ARENA : VENUE_RINK;
        Settings_Save(&a->settings);
        Sfx_Play(SFX_SELECT);
    }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    if ((m.confirm && a->soSel == 1) || m.start) { SoloSlot(a); StartShootout(a); }
}

static void UpdateDaily(App *a) {
    MenuPress m = Input_MenuAny();
    if (m.left || m.right) { a->dailySel = 1 - a->dailySel; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    if (m.confirm || m.start) {
        if (a->dailySel == 1 && !StartOnly(&m)) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
        SoloSlot(a);
        StartDaily(a);
    }
}

static void NewJourney(App *a) {
    CrewCard friends[8];
    int n = NetUi_FriendCrews(friends, 8);
    const CrewCard *pick = n > 0 ? &friends[(int)(Seed() % (uint64_t)n)] : NULL;
    Journey_New(&a->journey, Seed(), pick);
    a->haveJourney = true;
    Journey_Save(&a->journey);
}

static void UpdateHub(App *a) {
    MenuPress m = Input_MenuAny();
    Journey *j = &a->journey;
    bool running = a->haveJourney && j->active;
    if (!running) {
        Move(&a->hubSel, 2, &m);
        if (m.back || (m.confirm && a->hubSel == 1)) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
        if (m.confirm || m.start) { Sfx_Play(SFX_CONFIRM); NewJourney(a); a->hubSel = 0; }
        return;
    }
    if (m.left) { a->hubSel = (a->hubSel + (a->hubConfirm ? 1 : HUB_ITEMS - 1)) % (a->hubConfirm ? 2 : HUB_ITEMS); Sfx_Play(SFX_SELECT); }
    if (m.right) { a->hubSel = (a->hubSel + 1) % (a->hubConfirm ? 2 : HUB_ITEMS); Sfx_Play(SFX_SELECT); }
    if (m.back) {
        Sfx_Play(SFX_BACK);
        if (a->hubConfirm) { a->hubConfirm = false; a->hubSel = 1; }
        else a->state = APP_MENU;
        return;
    }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->hubConfirm) {
        if (a->hubSel == 0) { Journey_Delete(); NewJourney(a); }
        a->hubConfirm = false;
        a->hubSel = 0;
        return;
    }
    if (a->hubSel == 0 || StartOnly(&m)) StartJourneyGame(a);
    else if (a->hubSel == 1) { a->hubConfirm = true; a->hubSel = 1; }
    else a->state = APP_MENU;
}

static void UpdateSign(App *a) {
    MenuPress m = Input_MenuAny();
    Move(&a->signSel, TEAM_SIZE + 1, &m);
    if (!m.confirm) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->signStep == 0) {
        if (a->signSel == TEAM_SIZE) { Journey_Pass(&a->journey); Journey_Save(&a->journey); OpenHub(a); return; }
        CrewKid options[TEAM_SIZE];
        Journey_SignOptions(&a->journey, options);
        if (Journey_OnCrew(&a->journey, &options[a->signSel])) { Sfx_Play(SFX_FALSE); return; } /* already one of yours */
        a->signTheirs = a->signSel;
        a->signStep = 1;
        a->signSel = 0;
        return;
    }
    if (a->signSel == TEAM_SIZE) { a->signStep = 0; a->signSel = a->signTheirs; return; }
    Journey_Sign(&a->journey, a->signTheirs, a->signSel);
    Journey_Save(&a->journey);
    OpenHub(a);
}

static void UpdateSettings(App *a) {
    MenuPress m = Input_MenuAny();
    Settings *s = &a->settings;
    Move(&a->settingsSel, SETTINGS_ROWS, &m);
    int step = m.left ? -1 : m.right ? 1 : 0;
    bool toggle = step != 0 || m.confirm;
    bool changed = false;
    switch (a->settingsSel) {
        case 0:
            if (step) { s->sfxVolume += step * 10; s->sfxVolume = s->sfxVolume < 0 ? 0 : s->sfxVolume > 100 ? 100 : s->sfxVolume; changed = true; }
            break;
        case 1:
            if (step) { Prefs_HandleRow(0, step < 0, step > 0, false); changed = true; }
            break;
        case 2:
            if (toggle) { s->sound = !s->sound; changed = true; }
            break;
        case 3:
            if (toggle) { Prefs_Get()->fullscreen = !Prefs_Get()->fullscreen; Prefs_Save(); changed = true; }
            break;
        case 4:
            if (step) {
                s->gameSpeed += step * 10;
                s->gameSpeed = s->gameSpeed < GAME_SPEED_MIN ? GAME_SPEED_MIN : s->gameSpeed > GAME_SPEED_MAX ? GAME_SPEED_MAX : s->gameSpeed;
                changed = true;
            }
            break;
        case 5:
            if (m.confirm) { Sfx_Play(SFX_CONFIRM); a->keysRow = 0; a->keysCol = 0; a->keysWaiting = false; a->state = APP_KEYS; return; }
            break;
        default:
            if (m.confirm) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
            break;
    }
    if (changed) { Settings_Save(s); ApplySound(s); Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
}

static void UpdateKeys(App *a) {
    Settings *s = &a->settings;
    if (a->keysWaiting) {
        if (Input_MenuAny().back) { a->keysWaiting = false; Sfx_Play(SFX_BACK); return; } /* Esc, Backspace or a pad's B */
        int k = Input_KeyPressedNow();
        if (k <= 0) return;
        const char *keyName = Keys_NameFromCode(k);
        if (Input_KeyReserved(k) || !keyName || !keyName[0]) { Sfx_Play(SFX_FALSE); return; } /* a key the settings can't keep would be lost at the next start */
        /* a key used elsewhere swaps with the one it replaces */
        int old = s->keys[a->keysCol][a->keysRow];
        for (int h = 0; h < 2; h++)
            for (int act = 0; act < KA_COUNT; act++) if (s->keys[h][act] == k) s->keys[h][act] = old;
        s->keys[a->keysCol][a->keysRow] = k;
        a->keysWaiting = false;
        ApplyKeys(s);
        Settings_Save(s);
        Sfx_Play(SFX_CONFIRM);
        return;
    }
    MenuPress m = Input_MenuAny();
    if (m.up) { a->keysRow = (a->keysRow + KEYS_ROWS - 1) % KEYS_ROWS; Sfx_Play(SFX_SELECT); }
    if (m.down) { a->keysRow = (a->keysRow + 1) % KEYS_ROWS; Sfx_Play(SFX_SELECT); }
    if ((m.left || m.right) && a->keysRow < KA_COUNT) { a->keysCol = 1 - a->keysCol; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_SETTINGS; return; }
    if (m.confirm) {
        if (a->keysRow == KA_COUNT) {
            Input_DefaultKeys(0, s->keys[0]);
            Input_DefaultKeys(1, s->keys[1]);
            ApplyKeys(s);
            Settings_Save(s);
            Sfx_Play(SFX_CONFIRM);
        } else {
            a->keysWaiting = true;
            (void)GetKeyPressed(); /* forget the Enter that got us here */
            Sfx_Play(SFX_SELECT);
        }
    }
}

/* ------------------------------------------------------------ playing */

/* Friends can drop in and out of the games with teams; the one-player modes stay one player's. */
static bool DropInAllowed(int kind) { return kind == PLAY_QUICK || kind == PLAY_JOURNEY || kind == PLAY_SEASON || kind == PLAY_LADDER; }

/* Someone sitting out (more players than skaters) takes a skater that has
 * just come free on their team. */
static void HandOffSkater(App *a, int team) {
    for (int q = 0; q < MAX_PLAYERS && (team == 0 || team == 1); q++)
        if (a->slots[q].joined && sGame.slotSkater[q] < 0 && Game_GoalieTeamOf(&sGame, q) < 0 && Game_JoinPlayer(&sGame, q, team)) break;
}

static void DropInOut(App *a) {
    if (!DropInAllowed(a->play)) return;
    for (int d = DEV_PAD0; d < DEV_COUNT; d++) {
        if (!Input_DeviceReady(d)) continue;
        int slot = SlotOfDevice(a, d);
        if (slot < 0) {
            if (!Input_Menu(d).join) continue;
            int free = FreeSlot(a);
            if (free < 0) continue;
            int team = Game_JoinPlayer(&sGame, free, 0) ? 0 : (a->play == PLAY_QUICK && Game_JoinPlayer(&sGame, free, 1)) ? 1 : -1;
            if (team < 0) continue;
            a->slots[free] = (JoinSlot){true, d, team, false};
            a->joinOrder[free] = ++a->joinSeq;
            Sfx_Play(SFX_CONFIRM);
        } else if (Input_HeldLeave(d)) {
            int team = sGame.setup.slotTeam[slot];
            Game_LeavePlayer(&sGame, slot);
            a->slots[slot].joined = false;
            Sfx_Play(SFX_BACK);
            HandOffSkater(a, team);
        }
    }
}

static void RememberState(const Game *g) {
    sHistory[sHistHead] = *g;
    sHistHead = (sHistHead + 1) % REPLAY_LEN;
    if (sHistCount < REPLAY_LEN) sHistCount++;
}

static void TakeReplay(void) {
    sReplayCount = sHistCount;
    int start = (sHistHead - sHistCount + REPLAY_LEN) % REPLAY_LEN;
    for (int k = 0; k < sHistCount; k++) sReplay[k] = sHistory[(start + k) % REPLAY_LEN];
}

/* The game just ended: the books, then the right results screen. */
/* How this machine's players play, for the rival crews: their habits from
 * a finished game added to the running total. */
static void NoteStyle(const Game *g, uint8_t slotMask) {
    PlayStyle ps;
    Crews_LoadStyle(&ps);
    bool any = false;
    for (int p = 0; p < MAX_PLAYERS; p++)
        if (((slotMask >> p) & 1) && g->setup.slotTeam[p] >= 0 && g->slotSkater[p] >= 0 && Game_GoalieTeamOf(g, p) < 0) { /* goalies and sitters have no skating habits */
            Crews_AddGame(&ps, &g->habits[p]);
            any = true;
        }
    if (any) Crews_SaveStyle(&ps);
}

static uint8_t JoinedMask(const App *a) {
    uint8_t m = 0;
    for (int p = 0; p < MAX_PLAYERS; p++)
        if (a->slots[p].joined) m |= (uint8_t)(1u << p);
    return m;
}

static void FinishGame(App *a) {
    const Game *g = &sGame;
    a->resultSel = 0;
    a->trophyJingled = false;
    switch (a->play) {
        case PLAY_JOURNEY: {
            Journey_Result(&a->journey, g, &a->jr);
            Journey_Save(&a->journey);
            NoteStyle(g, JoinedMask(a));
            RunLog_Append(SLUG, "journey-game", a->jr.points, Journey_Level(&a->journey));
            /* the run's over: on the board now, not when a card is dismissed (the window may close first) */
            if (a->journey.finished) RecordRun(a, "journey", a->journey.points, Journey_Level(&a->journey), true);
            Records(a, REPORT_JOURNEY, g);
            ShowAfter(a, APP_JOURNEY_RESULT);
            break;
        }
        case PLAY_SEASON:
            Season_Record(&a->season, g, &a->sres);
            Season_Save(&a->season);
            NoteStyle(g, JoinedMask(a));
            RunLog_Append(SLUG, "season-game", a->sres.points, 0);
            if (a->sres.out || a->sres.champion) RecordRun(a, "season", a->season.points, 0, false);
            Records(a, REPORT_SEASON, g);
            ShowAfter(a, APP_SEASON_RESULT);
            break;
        case PLAY_LADDER:
            Ladder_Record(&a->ladder, g, &a->lres);
            Ladder_Save(&a->ladder);
            NoteStyle(g, JoinedMask(a));
            RunLog_Append(SLUG, "ladder-game", a->lres.points, a->lres.wins);
            if (a->lres.over) RecordRun(a, "ladder", a->ladder.points, 0, false);
            Records(a, REPORT_LADDER, g);
            ShowAfter(a, APP_LADDER_RESULT);
            break;
        case PLAY_DRILL:
            RecordRun(a, Game_DrillMode(a->drill), g->drill.points, 0, false);
            Records(a, REPORT_DRILL, g);
            ShowAfter(a, APP_DRILL_RESULT);
            break;
        case PLAY_KEEPER:
            RecordRun(a, "in-goal", Game_KeeperSaves(g), 0, false);
            Records(a, REPORT_INGOAL, g);
            ShowAfter(a, APP_KEEPER_RESULT);
            break;
        case PLAY_SHOOTOUT:
            RecordRun(a, "shootout", g->score[0], 0, false);
            Records(a, REPORT_SHOOTOUT, g);
            ShowAfter(a, APP_SO_RESULT);
            break;
        case PLAY_DAILY:
            NoteStyle(g, JoinedMask(a));
            RecordRun(a, a->daily.mode, Journey_GamePoints(g, 0), 0, false);
            Records(a, REPORT_DAILY, g);
            ShowAfter(a, APP_DAILY_RESULT);
            break;
        default: {
            /* a game played counts for the first and the Regular trophies, and for the launcher's stats */
            NoteStyle(g, JoinedMask(a));
            RunLog_Append(SLUG, "quick", g->score[0], 0);
            Ach_CheckRun(SLUG, 0, 0); /* its trophies go on the news card */
            Records(a, REPORT_QUICK, g);
            ShowAfter(a, APP_RESULTS);
            break;
        }
    }
}

/* Online there's one player at this computer, and the controller that
 * pressed Host or Join only picked the first one: whichever one they pick
 * up and press a button on is theirs from then on. (A stick drifting on a
 * pad nobody holds doesn't count: only a button press.) */
static void FollowOnlineDevice(App *a) {
    static uint8_t held[DEV_COUNT];
    JoinSlot *me = NULL;
    for (int p = 0; p < MAX_PLAYERS && !me; p++) if (a->slots[p].joined) me = &a->slots[p];
    if (!me) return;
    int now = me->device == DEV_KEYS_RIGHT ? DEV_KEYS_LEFT : me->device;
    for (int d = 0; d < DEV_COUNT; d++) {
        if (d == DEV_KEYS_RIGHT) continue; /* one player: the left half reads every key */
        uint8_t b = Input_DeviceReady(d) ? Input_Read(d, true).buttons : 0;
        bool pressed = (b & ~held[d]) != 0;
        held[d] = b;
        if (pressed && d != now) {
            me->device = d;
            now = d;
        }
    }
}

static void UpdateGame(App *a, float dt) {
    bool pause = IsKeyPressed(KEY_ESCAPE);
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined && Input_IsPad(a->slots[p].device) && Input_Menu(a->slots[p].device).start) pause = true;
    const Game *shown = ShownGame(a);
    /* no pausing out of a result that's in: the goal that decides it counts */
    if (pause && shown && shown->phase != PH_OVER && (a->play == PLAY_ONLINE || !Game_Decided(shown))) {
        Sfx_Play(SFX_BACK);
        a->pauseSel = 0;
        a->pauseKeys = false;
        a->state = APP_PAUSE;
        return;
    }
    DropInOut(a);
    if (a->play != PLAY_ONLINE && shown && !Game_Decided(shown)) {
        for (int p = 0; p < MAX_PLAYERS; p++) { /* a pad that came unplugged: stop and say so */
            if (!a->slots[p].joined || !Input_IsPad(a->slots[p].device) || Input_DeviceReady(a->slots[p].device)) continue;
            a->lostSlot = p;
            a->pauseSel = 0;
            a->pauseKeys = false;
            a->state = APP_PAUSE;
            Sfx_Play(SFX_BACK);
            return;
        }
    }

    PadInput in[MAX_PLAYERS];
    memset(in, 0, sizeof(in));
    if (a->play == PLAY_ONLINE) FollowOnlineDevice(a);
    bool alone = KeyboardAlone(a);
    if (a->play == PLAY_ONLINE) {
        int n = 0;
        for (int p = 0; p < MAX_PLAYERS; p++) {
            if (!a->slots[p].joined) continue;
            int slot = NetUi_SlotFor(n++);
            if (slot >= 0 && slot < MAX_PLAYERS) in[slot] = Input_Read(a->slots[p].device, alone);
        }
        if (!NetUi_StepGame(in, dt, OnTick, OnLate, a)) { a->state = APP_NET; return; }
        const Game *g = NetUi_Game();
        /* the result shown is the one both machines agree on */
        if (g && g->phase == PH_OVER && NetUi_Settled()) {
            if (!a->recorded) {
                a->recorded = true;
                int slot = NetUi_SlotFor(0);
                int team = slot >= 0 ? g->setup.slotTeam[slot] : 0;
                RunLog_Append(SLUG, "online", g->score[team < 0 ? 0 : team], 0);
                Ach_CheckRun(SLUG, 0, 0);
                memset(&a->news, 0, sizeof(a->news));
                char t[48], line[64];
                while (Ach_PopToast(t, sizeof(t))) { /* on the news card, before the results */
                    snprintf(line, sizeof(line), "Trophy: %s", t);
                    if (a->news.count == 0) Sfx_Jingle(JINGLE_LEVEL_UP);
                    AddNews(a, line, -1);
                }
                if (slot >= 0) NoteStyle(g, (uint8_t)(1u << slot));
            }
            if (++a->overTicks > 90) { a->resultSel = 0; ShowAfter(a, APP_RESULTS); }
        }
        return;
    }
    for (int p = 0; p < MAX_PLAYERS; p++) if (a->slots[p].joined) in[p] = Input_Read(a->slots[p].device, alone);

    a->acc += (dt > 0.25f ? 0.25f : dt) * PlaySpeed(a); /* a slower pace: fewer ticks a second, all else the same */
    const double tick = 1.0 / TICK_HZ;
    while (a->acc >= tick) {
        Game_Step(&sGame, in);
        if (sGame.setup.venue == VENUE_ARENA) {
            if (sGame.events & EV_GOAL) TakeReplay();
            else if (sGame.phase == PH_PLAY || sGame.phase == PH_FACEOFF) RememberState(&sGame);
        }
        OnTick(&sGame, a);
        a->acc -= tick;
        if (sGame.phase == PH_OVER) a->overTicks++;
    }
    if (sGame.phase == PH_OVER && a->overTicks > 45 && !a->recorded) {
        a->recorded = true;
        FinishGame(a);
    }
}

/* Back to the game. A pad that came unplugged and isn't back: in the games
 * with teams the computer takes its skater; alone, the keyboard takes over. */
static void ResumePlay(App *a) {
    int p = a->lostSlot;
    a->lostSlot = -1;
    a->pauseKeys = false;
    a->state = APP_GAME;
    if (p < 0 || p >= MAX_PLAYERS || !a->slots[p].joined || Input_DeviceReady(a->slots[p].device)) return;
    if (DropInAllowed(a->play)) {
        int team = sGame.setup.slotTeam[p];
        Game_LeavePlayer(&sGame, p);
        a->slots[p].joined = false;
        HandOffSkater(a, team);
    } else {
        a->slots[p].device = SlotOfDevice(a, DEV_KEYS_LEFT) < 0 ? DEV_KEYS_LEFT : DEV_KEYS_RIGHT;
    }
}

static void UpdatePause(App *a) {
    MenuPress m = Input_MenuAny();
    bool online = a->play == PLAY_ONLINE;
    if (online) {
        /* the game can't stop for one player: keep it running underneath */
        PadInput none[MAX_PLAYERS];
        memset(none, 0, sizeof(none));
        if (!NetUi_StepGame(none, GetFrameTime(), OnTick, OnLate, a)) { a->state = APP_NET; return; }
    }
    DropInOut(a);
    if (a->pauseKeys) {
        if (m.confirm || m.back || m.start) { Sfx_Play(SFX_BACK); a->pauseKeys = false; }
        return;
    }
    Move(&a->pauseSel, PAUSE_ITEMS, &m);
    bool noRestart = online || a->play == PLAY_LADDER; /* online can't; King of the pond's one loss can't be undone */
    if (noRestart && a->pauseSel == 1) a->pauseSel = m.up ? 0 : 2;
    if (m.back || StartOnly(&m)) { Sfx_Play(SFX_CONFIRM); ResumePlay(a); return; } /* Enter picks what's highlighted */
    if (!m.confirm) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->pauseSel == 0) { ResumePlay(a); return; }
    if (a->pauseSel == 2) { a->pauseKeys = true; return; }
    if (online) { NetUi_Leave(); a->state = APP_MENU; return; }
    if (a->play == PLAY_LADDER && a->pauseSel == 3) {
        /* giving up is a loss: the run ends and its points go on the board */
        Ladder_Forfeit(&a->ladder, &a->lres);
        Ladder_Save(&a->ladder);
        RecordRun(a, "ladder", a->ladder.points, 0, false);
        a->state = APP_LADDER_END;
        return;
    }
    if (a->pauseSel == 1) {
        bool firstGo = a->firstGo;
        switch (a->play) {
            case PLAY_JOURNEY: StartJourneyGame(a); break; /* a restart isn't a loss */
            case PLAY_SEASON: StartSeasonGame(a); break;
            case PLAY_LADDER: StartLadderGame(a); break;
            case PLAY_DRILL: StartDrill(a, a->drill); a->firstGo = firstGo; break;
            case PLAY_KEEPER: StartKeeper(a); break;
            case PLAY_SHOOTOUT: StartShootout(a); break;
            case PLAY_DAILY: StartDaily(a); break;
            default: StartQuick(a); break;
        }
        return;
    }
    switch (a->play) {
        case PLAY_JOURNEY: OpenHub(a); break;
        case PLAY_SEASON: OpenSeason(a); break;
        case PLAY_LADDER: OpenLadder(a); break;
        case PLAY_DRILL: OpenDrills(a); break;
        default: a->state = APP_MENU; break;
    }
}

/* A card that just came up waits a moment before it takes a press: the
 * shot fired as the clock ran out shouldn't also pick "Again". */
static bool CardReady(const App *a) { return a->stateAge >= 0.4f; }

static void UpdateResults(App *a) {
    if (a->play == PLAY_ONLINE) {
        /* keep talking until we leave: the other computer may still need
         * our last presses before its final whistle counts */
        PadInput none[MAX_PLAYERS];
        memset(none, 0, sizeof(none));
        if (!NetUi_StepGame(none, GetFrameTime(), OnTick, OnLate, a)) { a->state = APP_NET; return; }
    }
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (m.left || m.right) { a->resultSel = 1 - a->resultSel; Sfx_Play(SFX_SELECT); }
    if (m.back) {
        Sfx_Play(SFX_BACK);
        if (a->play == PLAY_ONLINE) NetUi_Leave(); /* say goodbye and close the connection */
        a->state = APP_MENU;
        return;
    }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->play == PLAY_ONLINE) { NetUi_Leave(); a->state = APP_MENU; return; }
    if (a->resultSel == 1) { a->state = APP_MENU; return; }
    if (a->state == APP_SO_RESULT) StartShootout(a);
    else if (a->state == APP_DAILY_RESULT) { PrepareDaily(a); StartDaily(a); }
    else StartQuick(a);
}

static void UpdateJourneyResult(App *a) {
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (!m.confirm && !m.start && !m.back) return;
    Sfx_Play(SFX_CONFIRM);
    Journey *j = &a->journey;
    if (j->finished) { a->state = APP_JOURNEY_END; return; }
    if (j->canSign) { a->signStep = 0; a->signSel = 0; a->state = APP_SIGN; return; }
    OpenHub(a);
}

/* ------------------------------------------------------------ single player (1.1) screens */

static void UpdateDrills(App *a) {
    MenuPress m = Input_MenuAny();
    Move(&a->drillSel, DRILLS_ROWS, &m);
    if ((m.left || m.right) && a->drillSel < DRILLS_ROWS - 1) { a->drillCol = 1 - a->drillCol; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    if (!m.confirm && !m.start) return;
    if (a->drillSel == DRILLS_ROWS - 1) {
        if (m.confirm) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
        return;
    }
    int d = a->drillSel + 1;
    Sfx_Play(SFX_CONFIRM);
    bool seen = (a->settings.lessonsSeen >> d) & 1u;
    SoloSlot(a); /* whoever pressed to start plays it */
    if (a->drillCol == 1 || !seen) {
        a->lessonDrill = d;
        a->lessonSel = 0;
        a->state = APP_LESSON;
    } else {
        StartDrill(a, d);
    }
}

static void UpdateLesson(App *a) {
    MenuPress m = Input_MenuAny();
    if (m.left || m.right) { a->lessonSel = 1 - a->lessonSel; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_DRILLS; return; }
    if (StartOnly(&m) || (m.confirm && a->lessonSel == 0)) { Sfx_Play(SFX_CONFIRM); SoloSlot(a); StartDrill(a, a->lessonDrill); }
    else if (m.confirm) { Sfx_Play(SFX_BACK); a->state = APP_DRILLS; }
}

static void UpdateDrillResult(App *a) {
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (m.left) { a->resultSel = (a->resultSel + DRILL_RESULT_ITEMS - 1) % DRILL_RESULT_ITEMS; Sfx_Play(SFX_SELECT); }
    if (m.right) { a->resultSel = (a->resultSel + 1) % DRILL_RESULT_ITEMS; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); OpenDrills(a); return; }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (StartOnly(&m) || a->resultSel == 0) { SoloSlot(a); StartDrill(a, a->drill); }
    else if (a->resultSel == 1) OpenDrills(a);
    else a->state = APP_MENU;
}

static void UpdateKeeperSetup(App *a) {
    MenuPress m = Input_MenuAny();
    Move(&a->keeperSel, KEEPER_SETUP_ROWS, &m);
    if ((m.left || m.right) && a->keeperSel == 0) {
        a->settings.keeperVenue = a->settings.keeperVenue == VENUE_RINK ? VENUE_ARENA : VENUE_RINK;
        Settings_Save(&a->settings);
        Sfx_Play(SFX_SELECT);
    }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    if ((m.confirm && a->keeperSel == 1) || m.start) { Sfx_Play(SFX_CONFIRM); SoloSlot(a); StartKeeper(a); }
}

static void UpdateKeeperResult(App *a) {
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (m.left || m.right) { a->resultSel = 1 - a->resultSel; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (StartOnly(&m) || a->resultSel == 0) { SoloSlot(a); StartKeeper(a); }
    else a->state = APP_MENU;
}

static void UpdateSeason(App *a) {
    MenuPress m = Input_MenuAny();
    Season *s = &a->season;
    int opp, venue;
    bool running = a->haveSeason && s->active && !s->finished && Season_Next(s, &opp, &venue);
    if (!running) {
        Move(&a->seasonSel, SEASON_HUB_ITEMS, &m);
        if (a->seasonSel == 1 && (m.left || m.right)) {
            int step = m.left ? -1 : 1;
            a->settings.seasonDifficulty = (a->settings.seasonDifficulty + DIFF_COUNT + step) % DIFF_COUNT;
            Settings_Save(&a->settings);
            Sfx_Play(SFX_SELECT);
        }
        if (m.back || (m.confirm && a->seasonSel == 2)) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
        if ((m.confirm && a->seasonSel == 0) || StartOnly(&m)) {
            Sfx_Play(SFX_CONFIRM);
            Season_New(s, Seed(), a->settings.seasonDifficulty);
            Season_Save(s);
            a->haveSeason = true;
            a->seasonSel = 0;
        }
        return;
    }
    int n = a->seasonConfirm ? 2 : SEASON_HUB_ITEMS;
    if (m.left) { a->seasonSel = (a->seasonSel + n - 1) % n; Sfx_Play(SFX_SELECT); }
    if (m.right) { a->seasonSel = (a->seasonSel + 1) % n; Sfx_Play(SFX_SELECT); }
    if (m.back) {
        Sfx_Play(SFX_BACK);
        if (a->seasonConfirm) { a->seasonConfirm = false; a->seasonSel = 1; }
        else a->state = APP_MENU;
        return;
    }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->seasonConfirm) {
        if (a->seasonSel == 0) {
            Season_Delete();
            memset(s, 0, sizeof(*s));
            a->haveSeason = false;
        }
        a->seasonConfirm = false;
        a->seasonSel = 0;
        return;
    }
    if (a->seasonSel == 0 || StartOnly(&m)) StartSeasonGame(a);
    else if (a->seasonSel == 1) { a->seasonConfirm = true; a->seasonSel = 1; }
    else a->state = APP_MENU;
}

static void UpdateSeasonResult(App *a) {
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (!m.confirm && !m.start && !m.back) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->sres.out || a->sres.champion || a->season.finished) a->state = APP_SEASON_END;
    else OpenSeason(a);
}

static void UpdateLadder(App *a) {
    MenuPress m = Input_MenuAny();
    Ladder *l = &a->ladder;
    bool running = a->haveLadder && l->active;
    if (!running) {
        Move(&a->ladderSel, 2, &m);
        if (m.back || (m.confirm && a->ladderSel == 1)) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
        if ((m.confirm && a->ladderSel == 0) || StartOnly(&m)) {
            Sfx_Play(SFX_CONFIRM);
            Ladder_New(l, Seed());
            Ladder_Save(l);
            a->haveLadder = true;
            Ladder_Foe(l, 1, &a->foe);
            a->ladderSel = 0;
        }
        return;
    }
    int n = a->ladderConfirm ? 2 : LADDER_HUB_ITEMS;
    if (m.left) { a->ladderSel = (a->ladderSel + n - 1) % n; Sfx_Play(SFX_SELECT); }
    if (m.right) { a->ladderSel = (a->ladderSel + 1) % n; Sfx_Play(SFX_SELECT); }
    if (m.back) {
        Sfx_Play(SFX_BACK);
        if (a->ladderConfirm) { a->ladderConfirm = false; a->ladderSel = 1; }
        else a->state = APP_MENU;
        return;
    }
    if (!m.confirm && !m.start) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->ladderConfirm) {
        if (a->ladderSel == 0) {
            /* giving up ends the run like a loss would: its points go on the board */
            if (l->wins > 0) RecordRun(a, "ladder", l->points, 0, false);
            Ladder_Delete();
            Ladder_New(l, Seed());
            Ladder_Save(l);
            Ladder_Foe(l, 1, &a->foe);
        }
        a->ladderConfirm = false;
        a->ladderSel = 0;
        return;
    }
    if (a->ladderSel == 0 || StartOnly(&m)) StartLadderGame(a);
    else if (a->ladderSel == 1) { a->ladderConfirm = true; a->ladderSel = 1; }
    else a->state = APP_MENU;
}

static void UpdateLadderResult(App *a) {
    if (!CardReady(a)) return;
    MenuPress m = Input_MenuAny();
    if (!m.confirm && !m.start && !m.back) return;
    Sfx_Play(SFX_CONFIRM);
    if (a->lres.over) a->state = APP_LADDER_END;
    else OpenLadder(a);
}

static void LockerSave(App *a) {
    Profile_Save(&a->profile);
    Profile_Apply(&a->profile);
    Screen_SetCrew(&a->profile);
}

/* Left/Right through a slot's gear: what's yours goes on; what isn't yet is
 * shown on the kid, with how to earn it. */
static void CycleGear(App *a, int kid, int slot, int step) {
    int items[GEAR_COUNT];
    int n = Gear_InSlot(slot, items, GEAR_COUNT);
    if (n <= 0) return;
    int cur = a->lockerTry >= 0 ? a->lockerTry : Profile_Wearing(&a->profile, kid, slot);
    int at = 0;
    for (int i = 0; i < n; i++) if (items[i] == cur) at = i;
    int next = items[(at + n + step) % n];
    if (Profile_Owns(&a->profile, next)) {
        Profile_Wear(&a->profile, kid, next);
        a->lockerTry = -1;
        LockerSave(a);
    } else {
        a->lockerTry = next;
    }
}

/* field: 0 the crew's name, 1..TEAM_SIZE a kid's (roster place + 1), TEAM_SIZE + 1 the goalie's. */
static void OpenName(App *a, int field) {
    a->nameField = field;
    const char *cur = field == 0 ? a->profile.crew : field == TEAM_SIZE + 1 ? a->profile.goalie : a->profile.kid[field - 1];
    a->nameMax = field == 0 ? PROFILE_CREW_LEN - 1 : PROFILE_NAME_LEN - 1;
    snprintf(a->nameBuf, sizeof(a->nameBuf), "%s", cur);
    a->nameGrid = 0;
    while (GetCharPressed() != 0) {} /* the key that opened this isn't a letter */
    a->state = APP_NAME;
}

static void UpdateLocker(App *a) {
    MenuPress m = Input_MenuAny();
    Profile *p = &a->profile;
    int rows = Screen_LockerRows(a->lockerTab);
    int step = m.left ? -1 : m.right ? 1 : 0;
    if (a->lockerRow < 0) {
        if (step) { a->lockerTab = (a->lockerTab + LOCKER_TABS + step) % LOCKER_TABS; a->lockerTry = -1; Sfx_Play(SFX_SELECT); }
        if (m.down || m.confirm) { a->lockerRow = 0; Sfx_Play(SFX_SELECT); }
        if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
        return;
    }
    if (m.up) { a->lockerRow--; a->lockerTry = -1; Sfx_Play(SFX_SELECT); return; }
    if (m.down) { a->lockerRow = (a->lockerRow + 1) % rows; a->lockerTry = -1; Sfx_Play(SFX_SELECT); return; }
    if (m.back) { Sfx_Play(SFX_BACK); a->lockerRow = -1; a->lockerTry = -1; return; }
    int row = a->lockerRow;
    if (row == rows - 1) {
        if (m.confirm) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
        return;
    }
    if (m.confirm && row == 0) {
        Sfx_Play(SFX_CONFIRM);
        OpenName(a, a->lockerTab == LOCKER_CREW ? 0 : a->lockerTab == LOCKER_GOALIE ? TEAM_SIZE + 1 : a->lockerTab - LOCKER_KID0 + 1);
        return;
    }
    if (!step) return;
    switch (a->lockerTab) {
        case LOCKER_CREW:
            if (row == 1) p->jersey = (uint8_t)((p->jersey + CREW_COLOURS + step) % CREW_COLOURS);
            if (row == 2) p->trim = (uint8_t)((p->trim + CREW_COLOURS + step) % CREW_COLOURS);
            if (row == 3) p->toque = (uint8_t)((p->toque + CREW_COLOURS + step) % CREW_COLOURS);
            if (row >= 1 && row <= 3) LockerSave(a);
            if (row == 4) CycleGear(a, 0, GEAR_JERSEY, step);
            break;
        case LOCKER_GOALIE:
            if (row == 1) { p->goalieNumber = (uint8_t)((p->goalieNumber + 100 + step) % 100); LockerSave(a); }
            break;
        default: {
            int k = a->lockerTab - LOCKER_KID0;
            if (row == 1) { p->number[k] = (uint8_t)((p->number[k] + 100 + step) % 100); LockerSave(a); }
            if (row >= 2 && row <= 4) CycleGear(a, k, row == 2 ? GEAR_TOQUE : row == 3 ? GEAR_SCARF : GEAR_STICK, step);
            break;
        }
    }
    Sfx_Play(SFX_SELECT);
}

static bool NameChar(int c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '.' || c == '\'';
}

static void FinishName(App *a, bool keep) {
    bool any = false;
    for (const char *c = a->nameBuf; *c; c++) if (*c != ' ') any = true;
    if (keep && any) { /* an empty name keeps the old one */
        Profile *p = &a->profile;
        if (a->nameField == 0) Profile_CleanName(a->nameBuf, p->crew, sizeof(p->crew));
        else if (a->nameField == TEAM_SIZE + 1) Profile_CleanName(a->nameBuf, p->goalie, sizeof(p->goalie));
        else {
            char old[PROFILE_NAME_LEN];
            snprintf(old, sizeof(old), "%s", p->kid[a->nameField - 1]);
            Profile_CleanName(a->nameBuf, p->kid[a->nameField - 1], sizeof(p->kid[0]));
            if (Stats_Rename(&a->stats, old, p->kid[a->nameField - 1])) Stats_Save(&a->stats); /* the kid keeps their numbers */
        }
        LockerSave(a);
    }
    while (GetCharPressed() != 0) {}
    a->state = APP_LOCKER;
}

/* Typing a name: the keyboard types; pads pick from the letter grid. */
static void UpdateName(App *a) {
    int len = (int)strlen(a->nameBuf);
    int ch;
    while ((ch = GetCharPressed()) != 0) {
        if (NameChar(ch) && len < a->nameMax) {
            a->nameBuf[len++] = (char)ch;
            a->nameBuf[len] = '\0';
        }
    }
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && len > 0) a->nameBuf[--len] = '\0';
    if (Input_EnterHit()) { Sfx_Play(SFX_CONFIRM); FinishName(a, true); return; }
    if (IsKeyPressed(KEY_ESCAPE)) { Sfx_Play(SFX_BACK); FinishName(a, false); return; }
    int letters = (int)strlen(NAME_GRID), cols = NAME_GRID_COLS, cells = NAME_GRID_CELLS, rows = (cells + cols - 1) / cols;
    for (int d = DEV_PAD0; d < DEV_COUNT; d++) {
        if (!Input_DeviceReady(d)) continue;
        MenuPress m = Input_Menu(d);
        int c = a->nameGrid % cols, r = a->nameGrid / cols;
        if (m.left) c = (c + cols - 1) % cols;
        if (m.right) c = (c + 1) % cols;
        if (m.up) r = (r + rows - 1) % rows;
        if (m.down) r = (r + 1) % rows;
        int at = r * cols + c;
        if (at >= cells) at = cells - 1; /* the last row is short */
        if (at != a->nameGrid) { a->nameGrid = at; Sfx_Play(SFX_SELECT); }
        if (m.confirm) {
            if (a->nameGrid < letters) {
                if (len < a->nameMax) { a->nameBuf[len++] = NAME_GRID[a->nameGrid]; a->nameBuf[len] = '\0'; }
            } else if (a->nameGrid == letters) {
                if (len > 0) a->nameBuf[--len] = '\0';
            } else {
                Sfx_Play(SFX_CONFIRM);
                FinishName(a, true);
                return;
            }
            Sfx_Play(SFX_SELECT);
        }
        if (m.back) {
            if (len > 0) a->nameBuf[--len] = '\0';
            else { Sfx_Play(SFX_BACK); FinishName(a, false); return; }
        }
        if (m.start) { Sfx_Play(SFX_CONFIRM); FinishName(a, true); return; }
    }
}

static void UpdateBoard(App *a) {
    MenuPress m = Input_MenuAny();
    if (a->boardDone) {
        int done = Board_DoneCount(&a->board), maxScroll = done > 12 ? done - 12 : 0;
        if (m.up && a->boardScroll > 0) { a->boardScroll--; Sfx_Play(SFX_SELECT); }
        if (m.down && a->boardScroll < maxScroll) { a->boardScroll++; Sfx_Play(SFX_SELECT); }
        if (m.confirm || m.back) { Sfx_Play(SFX_BACK); a->boardDone = false; a->boardSel = BOARD_PINNED; }
        return;
    }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; return; }
    int pinned[BOARD_PINNED];
    int n = Board_Pinned(&a->board, pinned, BOARD_PINNED);
    int sel = a->boardSel, rowsUsed = (n + 2) / 3;
    if (sel == BOARD_PINNED || n == 0) {
        sel = BOARD_PINNED;
        if (m.up && n > 0) sel = (rowsUsed - 1) * 3;
        if (m.confirm) { Sfx_Play(SFX_CONFIRM); a->boardDone = true; a->boardScroll = 0; return; }
    } else {
        int col = sel % 3, row = sel / 3;
        if (m.left) col = (col + 2) % 3;
        if (m.right) col = (col + 1) % 3;
        if (m.up) row = (row + rowsUsed - 1) % rowsUsed;
        if (m.down) row++;
        if (row >= rowsUsed) sel = BOARD_PINNED;
        else {
            sel = row * 3 + col;
            if (sel >= n) sel = n - 1;
        }
    }
    if (sel != a->boardSel) { a->boardSel = sel; Sfx_Play(SFX_SELECT); }
}

static void UpdateScrapbook(App *a) {
    MenuPress m = Input_MenuAny();
    int pages = Screen_ScrapbookPages();
    if (m.left && a->scrapPage > 0) { a->scrapPage--; Sfx_Play(SFX_SELECT); }
    if ((m.right || m.confirm) && a->scrapPage + 1 < pages) { a->scrapPage++; Sfx_Play(SFX_SELECT); }
    if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
}

/* ------------------------------------------------------------ drawing */

static void FillInfo(const App *a, RenderInfo *ri) {
    memset(ri, 0, sizeof(*ri));
    ri->rivals = a->play == PLAY_ONLINE ? NetUi_Rivals() : a->rivals;
    ri->pingMs = a->play == PLAY_ONLINE ? NetUi_PingMs() : -1;
    ri->waiting = a->play == PLAY_ONLINE && NetUi_Waiting();
    bool alone = KeyboardAlone(a);
    int n = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        if (!a->slots[p].joined) continue;
        int slot = a->play == PLAY_ONLINE ? NetUi_SlotFor(n++) : p;
        if (slot < 0 || slot >= MAX_PLAYERS) continue;
        /* copies: Input_KeyLabel keeps only its last four answers, and more key names follow below */
        static char keyName[MAX_PLAYERS][2][24];
        snprintf(keyName[slot][0], sizeof(keyName[slot][0]), "%s", Input_ButtonName(a->slots[p].device, BTN_PASS, alone));
        snprintf(keyName[slot][1], sizeof(keyName[slot][1]), "%s", Input_ButtonName(a->slots[p].device, BTN_SHOOT, alone));
        ri->passKey[slot] = keyName[slot][0];
        ri->shootKey[slot] = keyName[slot][1];
    }
    if (a->play == PLAY_JOURNEY)
        for (int k = 0; k < TEAM_SIZE; k++) ri->crewNames[k] = a->journey.crew[k].name;
    if (a->rivalName && (a->play == PLAY_JOURNEY || a->play == PLAY_LADDER)) {
        ri->rivalName = a->rivalName;
        for (int k = 0; k < TEAM_SIZE; k++) ri->rivalNames[k] = a->rivalKids[k].name;
    }
    if (a->play != PLAY_ONLINE) ri->crew = &a->profile; /* online, the other computer can't see your locker room */
    if (a->play == PLAY_KEEPER) {
        int sh = sGame.soShooter;
        if (sh >= 0 && sh < RIVAL_COUNT * TEAM_SIZE) ri->shooterName = Team_Rival(sh / TEAM_SIZE)->kids[sh % TEAM_SIZE];
    }
    if (a->play == PLAY_DRILL && a->firstGo) {
        KeyNames k = Keys(a);
        ri->hint = Screen_DrillHint(a->drill, &k);
    }
    /* the goalie's keys, while they're new: In goal's first shooters, a game's first seconds */
    static char goalieHint[200];
    static char sitOut[96];
    if (a->play != PLAY_ONLINE && sGame.setup.mode == MODE_MATCH && sGame.tick < 600) {
        for (int p = 0; p < MAX_PLAYERS; p++) {
            if (!a->slots[p].joined || sGame.slotSkater[p] >= 0 || Game_GoalieTeamOf(&sGame, p) >= 0) continue;
            snprintf(sitOut, sizeof(sitOut), "P%d sits this one out: it's five a side%s", p + 1, sGame.ice.goalies ? "" : " on the pond");
            ri->hint = sitOut;
            break;
        }
    }
    if (!ri->hint && a->play == PLAY_KEEPER && sGame.soAttempts <= 2) {
        KeyNames k = Keys(a);
        snprintf(goalieHint, sizeof(goalieHint), "Move: %s   Hold %s: butterfly   %s: poke check", k.move, k.shoot, k.check);
        ri->hint = goalieHint;
    } else if (!ri->hint && a->play != PLAY_ONLINE && sGame.setup.mode == MODE_MATCH && sGame.tick < 720) {
        for (int t = 0; t < 2 && !ri->hint; t++) {
            int slot = sGame.gk[t].present ? sGame.gk[t].player : -1;
            if (slot < 0 || slot >= MAX_PLAYERS || !a->slots[slot].joined) continue;
            KeyNames k = KeysFor(a->slots[slot].device, KeyboardAlone(a));
            snprintf(goalieHint, sizeof(goalieHint), "P%d in goal: %s to move, hold %s for the butterfly, %s to poke, %s plays it out", slot + 1, k.move,
                     k.shoot, k.check, k.pass);
            ri->hint = goalieHint;
        }
    }
    if (a->play != PLAY_ONLINE && a->bannerText[0]) ri->banner = a->bannerText;
}

static void DrawGame(const App *a) {
    RenderInfo ri;
    FillInfo(a, &ri);
    const Game *g = ShownGame(a);
    if (!g) return;
    /* the arena's big screen: after the first second of a goal, the goal again */
    if (a->play != PLAY_ONLINE && g->phase == PH_GOAL && g->setup.venue == VENUE_ARENA && sReplayCount > 20 && g->phaseTicks >= 60) {
        float t = (float)(g->phaseTicks - 60) / 260.0f;
        if (t < 1.0f) {
            int frame = (int)(t * (float)(sReplayCount - 1));
            ri.replay = true;
            ri.replayProgress = t;
            Render_Game(&sReplay[frame], &ri);
            return;
        }
    }
    Render_Game(g, &ri);
}

static void Draw(const App *a) {
    switch (a->state) {
        case APP_TITLE: Screen_Title(); break;
        case APP_MENU: Screen_Menu(a->menuSel); break;
        case APP_JOIN: {
            bool freeDev[DEV_COUNT];
            for (int d = 0; d < DEV_COUNT; d++) freeDev[d] = Input_DeviceReady(d) && SlotOfDevice(a, d) < 0 && FreeSlot(a) >= 0 && RoomToJoin(a);
            bool crew = a->play == PLAY_JOURNEY || a->play == PLAY_SEASON || a->play == PLAY_LADDER;
            Screen_Join(a->slots, a->settings.rivals, freeDev, DEV_COUNT, a->play == PLAY_QUICK, GoaliesFor(a->play), crew ? "THE CREW" : NULL);
            /* five a side: four players all skate for one crew, so nobody has to sit out */
            break;
        }
        case APP_SETUP: Screen_Setup(a->setupSel, &a->settings, a->slots); break;
        case APP_SO_SETUP: Screen_ShootoutSetup(a->soSel, &a->settings); break;
        case APP_DAILY: Screen_Daily(&a->daily, a->dailySel); break;
        case APP_HUB: Screen_JourneyHub(&a->journey, a->haveJourney, a->hubSel, a->hubConfirm, a->settings.periodMinutes); break;
        case APP_SIGN: Screen_Sign(&a->journey, a->signStep, a->signTheirs, a->signSel); break;
        case APP_HOWTO: Screen_HowTo(a->howtoPage); break;
        case APP_SETTINGS: Screen_Settings(a->settingsSel, &a->settings); break;
        case APP_KEYS: Screen_Keys(a->keysRow, a->keysCol, &a->settings, a->keysWaiting); break;
        case APP_NET: NetUi_Draw(); break;
        case APP_GAME: DrawGame(a); break;
        case APP_PAUSE:
            DrawGame(a);
            if (a->lostSlot >= 0) {
                char note[128];
                snprintf(note, sizeof(note), "P%d's pad came unplugged. Plug it back in, or Resume and %s.", a->lostSlot + 1,
                         DropInAllowed(a->play) ? "the computer takes over" : "play on with the keyboard");
                int w = Render_TextWidth(note, 20);
                DrawRectangle(SCREEN_W / 2 - w / 2 - 16, 120, w + 32, 36, (Color){120, 30, 40, 230});
                Render_TextCentred(note, SCREEN_W / 2, 128, 20, (Color){255, 240, 220, 255});
            }
            if (a->pauseKeys) Screen_Controls(DropInAllowed(a->play));
            else Screen_Pause(a->pauseSel, a->play == PLAY_ONLINE ? PAUSE_ONLINE : a->play == PLAY_LADDER ? PAUSE_GIVE_UP : PAUSE_LOCAL, DropInAllowed(a->play));
            break;
        case APP_RESULTS: {
            DrawGame(a);
            RenderInfo ri;
            FillInfo(a, &ri);
            Screen_Results(ShownGame(a), &ri, a->play == PLAY_ONLINE ? 1 : a->resultSel);
            break;
        }
        case APP_JOURNEY_RESULT: {
            DrawGame(a);
            RenderInfo ri;
            FillInfo(a, &ri);
            Screen_JourneyResult(&a->journey, &a->jr, &sGame, &ri);
            break;
        }
        case APP_JOURNEY_END: Screen_JourneyEnd(&a->journey, &a->runScore); break;
        case APP_SO_RESULT: DrawGame(a); Screen_ShootoutResult(&sGame, &a->runScore, a->resultSel); break;
        case APP_DAILY_RESULT: DrawGame(a); Screen_DailyResult(&sGame, &a->daily, &a->runScore, a->resultSel); break;
        case APP_NEWS: DrawGame(a); Screen_News(&a->news, &a->profile); break;
        case APP_DRILLS: Screen_Drills(&a->drills, a->drillSel, a->drillCol); break;
        case APP_LESSON: {
            KeyNames k = Keys(a);
            Screen_Lesson(a->lessonDrill, &k, a->lessonSel);
            break;
        }
        case APP_DRILL_RESULT: DrawGame(a); Screen_DrillResult(&sGame, &a->runScore, a->drillBest, a->resultSel); break;
        case APP_KEEPER_SETUP: {
            KeyNames k = Keys(a);
            Screen_KeeperSetup(a->keeperSel, &a->settings, &k);
            break;
        }
        case APP_KEEPER_RESULT: DrawGame(a); Screen_KeeperResult(&sGame, &a->runScore, a->resultSel); break;
        case APP_SEASON: Screen_SeasonHub(&a->season, a->haveSeason, a->seasonSel, a->settings.seasonDifficulty, a->seasonConfirm, a->settings.periodMinutes); break;
        case APP_SEASON_RESULT: {
            DrawGame(a);
            RenderInfo ri;
            FillInfo(a, &ri);
            Screen_SeasonResult(&a->season, &a->sres, &sGame, &ri);
            break;
        }
        case APP_SEASON_END: Screen_SeasonEnd(&a->season, &a->runScore); break;
        case APP_LADDER: Screen_LadderHub(&a->ladder, a->haveLadder, a->haveLadder && a->ladder.active ? &a->foe : NULL, a->ladderSel, a->ladderConfirm); break;
        case APP_LADDER_RESULT: {
            DrawGame(a);
            RenderInfo ri;
            FillInfo(a, &ri);
            Screen_LadderResult(&a->ladder, &a->lres, &sGame, &ri);
            break;
        }
        case APP_LADDER_END: Screen_LadderEnd(&a->ladder, &a->runScore); break;
        case APP_LOCKER:
        case APP_NAME: {
            LockerView v = {&a->profile, a->lockerTab, a->lockerRow, a->lockerTry, NULL};
            Screen_Locker(&v);
            if (a->state == APP_NAME) {
                /* "Your crew's name", "Name your quick one" .. "Name your other big one" (the roster's words), "Name your goalie" */
                char title[48];
                int f = a->nameField;
                if (f >= 1 && f <= TEAM_SIZE) {
                    const char *w = Game_RosterWords(f - 1);
                    snprintf(title, sizeof(title), "Name your %s", !strncmp(w, "the ", 4) ? w + 4 : w);
                } else snprintf(title, sizeof(title), "%s", f == TEAM_SIZE + 1 ? "Name your goalie" : "Your crew's name");
                Screen_NameEntry(title, a->nameBuf, a->nameMax, a->nameGrid);
            }
            break;
        }
        case APP_BOARD: Screen_Board(&a->board, a->boardSel, a->boardDone, a->boardScroll); break;
        case APP_SCRAPBOOK: Screen_Scrapbook(&a->stats, &a->scrap, a->scrapPage); break;
    }
}

int main(int argc, char **argv) {
    App *a = &sApp;
    memset(a, 0, sizeof(*a));
    Daily_Init(argc, argv);
    Settings_Load(&a->settings);
    Profile_Load(&a->profile);
    Profile_Apply(&a->profile);
    Screen_SetCrew(&a->profile);
    Stats_Load(&a->stats);
    Scrapbook_Load(&a->scrap);
    Board_Load(&a->board);
    GiveOwedGear(a);
    a->lostSlot = -1;
    ApplyKeys(&a->settings);
    Prefs_Load();
    GhostLink_GetUsername(CATALOG_NAME, a->username, sizeof(a->username));
    GhostLink_TriggerSync();

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(SCREEN_W, SCREEN_H, "Pond Kings");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    Win_InitSupersampled(SCREEN_W, SCREEN_H, 2); /* drawn twice as fine: smooth people, not blocks */

    char assets[512];
    ResolveAssetsDir(assets, sizeof(assets));
    char icon[640];
    snprintf(icon, sizeof(icon), "%s/icons/pondkings.png", assets);
    if (FileExists(icon)) {
        Image img = LoadImage(icon);
        if (img.data) { SetWindowIcon(img); UnloadImage(img); }
    }
    Sfx_Init(assets, kSfxFiles, SFX_COUNT);
    Music_Init(SLUG);
    ApplySound(&a->settings);
    Render_Init();
    Render_SetCanvasScale(Win_Supersample());
    NetUi_Init(a->username);

    a->state = APP_TITLE;
    if (Daily_Active()) { /* started from the launcher's daily desk */
        SoloSlot(a);
        PrepareDaily(a);
        a->state = APP_DAILY;
    }
    while (!a->quit && !WindowShouldClose()) {
        Win_Update();
        Input_Update();
        float dt = GetFrameTime();
        if (a->state != a->lastState) { a->lastState = a->state; a->stateAge = 0.0f; }
        else a->stateAge += dt;
        switch (a->state) {
            case APP_TITLE: UpdateTitle(a); break;
            case APP_MENU: UpdateMenu(a); break;
            case APP_JOIN: UpdateJoin(a); break;
            case APP_SETUP: UpdateSetup(a); break;
            case APP_SO_SETUP: UpdateShootoutSetup(a); break;
            case APP_DAILY: UpdateDaily(a); break;
            case APP_HUB: UpdateHub(a); break;
            case APP_SIGN: UpdateSign(a); break;
            case APP_GAME: UpdateGame(a, dt); break;
            case APP_PAUSE: UpdatePause(a); break;
            case APP_RESULTS:
            case APP_SO_RESULT:
            case APP_DAILY_RESULT: UpdateResults(a); break;
            case APP_JOURNEY_RESULT: UpdateJourneyResult(a); break;
            case APP_JOURNEY_END: {
                if (!CardReady(a)) break;
                MenuPress m = Input_MenuAny();
                if (m.confirm || m.start || m.back) { Sfx_Play(SFX_CONFIRM); a->state = APP_MENU; }
                break;
            }
            case APP_HOWTO: {
                MenuPress m = Input_MenuAny();
                if (m.left) a->howtoPage = (a->howtoPage + HOWTO_PAGES - 1) % HOWTO_PAGES;
                if (m.right || m.confirm) a->howtoPage = (a->howtoPage + 1) % HOWTO_PAGES;
                if (m.back) { Sfx_Play(SFX_BACK); a->state = APP_MENU; }
                break;
            }
            case APP_SETTINGS: UpdateSettings(a); break;
            case APP_KEYS: UpdateKeys(a); break;
            case APP_NEWS: {
                if (a->play == PLAY_ONLINE) { /* as on the results card: keep talking till we leave */
                    PadInput none[MAX_PLAYERS];
                    memset(none, 0, sizeof(none));
                    if (!NetUi_StepGame(none, GetFrameTime(), OnTick, OnLate, a)) { a->state = APP_NET; break; }
                }
                if (!CardReady(a)) break;
                MenuPress m = Input_MenuAny();
                if (m.confirm || m.start || m.back) { Sfx_Play(SFX_CONFIRM); a->state = a->afterNews; }
                break;
            }
            case APP_DRILLS: UpdateDrills(a); break;
            case APP_LESSON: UpdateLesson(a); break;
            case APP_DRILL_RESULT: UpdateDrillResult(a); break;
            case APP_KEEPER_SETUP: UpdateKeeperSetup(a); break;
            case APP_KEEPER_RESULT: UpdateKeeperResult(a); break;
            case APP_SEASON: UpdateSeason(a); break;
            case APP_SEASON_RESULT: UpdateSeasonResult(a); break;
            case APP_SEASON_END:
            case APP_LADDER_END: {
                if (!CardReady(a)) break;
                MenuPress m = Input_MenuAny();
                if (m.confirm || m.start || m.back) { Sfx_Play(SFX_CONFIRM); a->state = APP_MENU; }
                break;
            }
            case APP_LADDER: UpdateLadder(a); break;
            case APP_LADDER_RESULT: UpdateLadderResult(a); break;
            case APP_LOCKER: UpdateLocker(a); break;
            case APP_NAME: UpdateName(a); break;
            case APP_BOARD: UpdateBoard(a); break;
            case APP_SCRAPBOOK: UpdateScrapbook(a); break;
            case APP_NET: {
                NetUiStep r = NetUi_Update(&a->settings);
                if (r == NETUI_BACK) a->state = APP_MENU;
                else if (r == NETUI_PLAY) {
                    a->play = PLAY_ONLINE;
                    a->overTicks = 0;
                    a->recorded = false;
                    memset(a->slots, 0, sizeof(a->slots));
                    a->slots[0] = (JoinSlot){true, NetUi_LocalDevice(), 0, false};
                    Render_NewGame();
                    a->state = APP_GAME;
                }
                break;
            }
        }
        MusicFor(a);
        /* online, everyone sees the plain Rink Rats: the other computer can't see your locker room */
        bool plain = a->play == PLAY_ONLINE && (a->state == APP_GAME || a->state == APP_PAUSE || a->state == APP_NEWS || a->state == APP_RESULTS);
        if (plain != a->plainCrew) {
            a->plainCrew = plain;
            Profile_Apply(plain ? NULL : &a->profile);
            Screen_SetCrew(plain ? NULL : &a->profile);
        }
        bool inGame = a->state == APP_GAME || a->state == APP_PAUSE || a->state == APP_RESULTS || a->state == APP_JOURNEY_RESULT ||
                      a->state == APP_SO_RESULT || a->state == APP_DAILY_RESULT || a->state == APP_NEWS || a->state == APP_DRILL_RESULT ||
                      a->state == APP_KEEPER_RESULT || a->state == APP_SEASON_RESULT || a->state == APP_LADDER_RESULT;
        Render_Prepare(inGame ? ShownGame(a) : NULL, inGame ? dt * PlaySpeed(a) : dt); /* the effects keep the game's pace */
        Win_BeginFrame();
        ClearBackground((Color){10, 14, 38, 255});
        Draw(a);
        Win_EndFrame();
    }

    NetUi_Shutdown();
    Render_Shutdown();
    Music_Shutdown();
    Sfx_Shutdown();
    Win_Shutdown();
    CloseWindow();
    return 0;
}
