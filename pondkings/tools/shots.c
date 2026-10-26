/* Pictures of Pond Kings' real screens, drawn by the real render.c,
 * screens.c and netui.c from a HIDDEN window (it is never shown on the
 * desktop), for checking the look without playing. `make shots` writes them
 * to build/shots (tools/shots_venues.c does the rinks and the arena). The
 * game moments come from real games between computer players, run tick by
 * tick through game.c; the Journey from journey.c; the online screens from
 * netui.c's preview states, with no network. */
#include "raylib.h"
#include "rlgl.h"
#include "game.h"
#include "journey.h"
#include "render.h"
#include "screens.h"
#include "input.h"
#include "netui.h"
#include "prefs.h"
#include "season.h"
#include "ladder.h"
#include "profile.h"
#include "gear.h"
#include "stats.h"
#include "board.h"
#include <stdio.h>
#include <string.h>

static RenderTexture2D sTarget;
static const char *sOut = ".";
static int sCount = 0;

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

static const PadInput kNone[MAX_PLAYERS] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};

static void Step(Game *g, int n) {
    for (int k = 0; k < n; k++) {
        Game_Step(g, kNone);
        Render_OnStep(g);
        Render_Prepare(g, 1.0f / 60.0f);
    }
}

/* Draws the game as P1 would see it: the skater nearest the puck wears P1's
 * ring and tag for the picture only (the computer is really steering). */
static void Shoot(Game *g, const RenderInfo *ri, const char *name) {
    Render_Prepare(g, 0.0f);
    int tag = -1;
    if (g->phase != PH_FACEOFF) {
        int64_t best = 0;
        for (int i = 0; i < TEAM_SIZE; i++) {
            if (g->sk[i].player >= 0) { tag = -1; break; }
            int64_t d = V2_Len2(V2_Sub(g->sk[i].pos, g->puck.pos));
            if (tag < 0 || d < best) { tag = i; best = d; }
        }
    }
    if (tag >= 0) g->sk[tag].player = 0;
    Begin();
    Render_Game(g, ri);
    End();
    if (tag >= 0) g->sk[tag].player = -1;
    Save(name);
}

static void PlayOut(Game *g) {
    int guard = 0;
    while (g->phase != PH_OVER && guard++ < 60 * 60 * 20) Step(g, 1);
}

/* A finished game between computer teams, from a setup. */
static void PlayedGame(Game *g, const GameSetup *s) {
    Game_Init(g, s);
    Render_NewGame();
    PlayOut(g);
}

/* The single-player screens (1.1): drills, in goal, the season, the
 * ladder, the locker room, the notice board, the scrapbook, the news card. */
static void SoloScreens(Settings *settings) {
    static Game g;
    RenderInfo ri;
    memset(&ri, 0, sizeof(ri));
    ri.pingMs = -1;
    KeyNames keys = {"WASD or the arrows", "SPACE", "LEFT SHIFT", "E"};

    Profile prof;
    Profile_Default(&prof);
    Profile_Give(&prof, GEAR_TOQUE_BOBBLE);
    Profile_Give(&prof, GEAR_SCARF_STRIPED);
    Profile_Give(&prof, GEAR_JERSEY_HOOPS);
    Profile_Wear(&prof, 0, GEAR_TOQUE_BOBBLE);
    Profile_Wear(&prof, 1, GEAR_SCARF_STRIPED);
    Profile_Wear(&prof, 0, GEAR_JERSEY_HOOPS);
    Profile_Apply(&prof);
    ri.crew = &prof;

    /* drills */
    DrillsView dv;
    memset(&dv, 0, sizeof(dv));
    dv.best[DRILL_CANS] = Game_DrillTarget(DRILL_CANS, MEDAL_SILVER) + 40;
    dv.best[DRILL_SLALOM] = Game_DrillTarget(DRILL_SLALOM, MEDAL_BRONZE) + 10;
    dv.best[DRILL_FACEOFF] = Game_DrillTarget(DRILL_FACEOFF, MEDAL_GOLD) + 100;
    dv.lessonSeen[DRILL_CANS] = dv.lessonSeen[DRILL_SLALOM] = dv.lessonSeen[DRILL_FACEOFF] = true;
    Begin(); Screen_Drills(&dv, 0, 0); End(); Save("drills");
    Begin(); Screen_Drills(&dv, 3, 1); End(); Save("drills-lesson");
    for (int d = 1; d < DRILL_COUNT; d++) {
        char name[32];
        snprintf(name, sizeof(name), "lesson-%d", d);
        Begin(); Screen_Lesson(d, &keys, 0); End(); Save(name);
    }
    GameSetup s;
    Game_DefaultSetup(&s, 99);
    s.mode = MODE_DRILL;
    s.drill = DRILL_CANS;
    for (int p = 0; p < MAX_PLAYERS; p++) s.slotTeam[p] = p == 0 ? 0 : -1;
    PlayedGame(&g, &s); /* nobody steering: the clock runs out on a quiet drill */
    g.drill.points = (int32_t)Game_DrillTarget(DRILL_CANS, MEDAL_SILVER) + 75;
    g.drill.count = 11;
    g.drill.bestStreak = 4;
    g.drill.medal = (uint8_t)Game_DrillMedal(DRILL_CANS, g.drill.points);
    RunScore drs = {g.drill.points, 2, false, ""};
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_DrillResult(&g, &drs, g.drill.points + 300, 0); End(); Save("drill-result");

    /* the news card */
    NewsLines news;
    memset(&news, 0, sizeof(news));
    snprintf(news.line[0], sizeof(news.line[0]), "Notice board: \"Win a game at the town rink\" done! The Hoops jersey is yours.");
    news.item[0] = GEAR_JERSEY_HOOPS;
    snprintf(news.line[1], sizeof(news.line[1]), "Scrapbook: First win at the town rink");
    news.item[1] = -1;
    snprintf(news.line[2], sizeof(news.line[2]), "Scrapbook: First slapshot goal (Tank)");
    news.item[2] = -1;
    news.count = 3;
    Begin(); Render_Game(&g, &ri); Screen_News(&news, &prof); End(); Save("news");

    /* in goal */
    Begin(); Screen_KeeperSetup(1, settings, &keys); End(); Save("keeper-setup");
    GameSetup ks;
    Game_DefaultSetup(&ks, 2026);
    ks.mode = MODE_SHOOTOUT;
    ks.venue = VENUE_RINK;
    for (int p = 0; p < MAX_PLAYERS; p++) ks.slotTeam[p] = p == 0 ? 1 : -1;
    ks.goalieBy[1] = 1;
    PlayedGame(&g, &ks);
    RunScore krs = {Game_KeeperSaves(&g), 1, true, ""};
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_KeeperResult(&g, &krs, 0); End(); Save("keeper-result");

    /* the winter season: a few weeks of computer games */
    static Season season;
    Begin(); Screen_SeasonHub(&season, false, 0, DIFF_NORMAL, false, 2); End(); Save("season-start");
    Season_New(&season, 4711, DIFF_NORMAL);
    for (int w = 0; w < 4; w++) {
        GameSetup ss;
        int8_t slotTeam[MAX_PLAYERS] = {-1, -1, -1, -1};
        Season_Setup(&season, &ss, slotTeam, 300 + (uint64_t)w, 1);
        PlayedGame(&g, &ss);
        SeasonResult sr;
        Season_Record(&season, &g, &sr);
        if (w == 3) {
            int opp = 1, venue = VENUE_RINK;
            Season_Next(&season, &opp, &venue);
            ri.rivals = opp - 1;
            Render_Prepare(&g, 0.0f);
            Begin(); Render_Game(&g, &ri); Screen_SeasonResult(&season, &sr, &g, &ri); End(); Save("season-result");
        }
    }
    Begin(); Screen_SeasonHub(&season, true, 0, DIFF_NORMAL, false, 2); End(); Save("season-hub");
    Begin(); Screen_SeasonHub(&season, true, 1, DIFF_NORMAL, true, 2); End(); Save("season-new-confirm");
    season.finished = 1;
    season.champion = 1;
    season.madePlayoffs = 1;
    RunScore srs = {season.points, 1, true, ""};
    Begin(); Screen_SeasonEnd(&season, &srs); End(); Save("season-end");

    /* king of the pond */
    static Ladder ladder;
    memset(&ladder, 0, sizeof(ladder));
    LadderFoe foe;
    Begin(); Screen_LadderHub(&ladder, false, NULL, 0, false); End(); Save("ladder-start");
    Ladder_New(&ladder, 777);
    for (int w = 0; w < 6; w++) {
        GameSetup ls;
        int8_t slotTeam[MAX_PLAYERS] = {-1, -1, -1, -1};
        Ladder_Setup(&ladder, &ls, slotTeam, 900 + (uint64_t)w);
        Game_Init(&g, &ls);
        g.phase = PH_OVER;
        g.score[0] = LADDER_GOALS;
        g.score[1] = w % 3;
        g.winner = 0;
        LadderResult lr;
        Ladder_Record(&ladder, &g, &lr);
    }
    Ladder_Foe(&ladder, ladder.wins + 1, &foe);
    Begin(); Screen_LadderHub(&ladder, true, &foe, 0, false); End(); Save("ladder-hub");
    {
        GameSetup ls;
        int8_t slotTeam[MAX_PLAYERS] = {-1, -1, -1, -1};
        Ladder_Setup(&ladder, &ls, slotTeam, 1234);
        Game_Init(&g, &ls);
        Render_NewGame();
        Step(&g, g.dropAt + 400);
        memset(&ri, 0, sizeof(ri));
        ri.pingMs = -1;
        ri.crew = &prof;
        ri.rivals = foe.colours;
        ri.rivalName = foe.name;
        for (int k = 0; k < TEAM_SIZE; k++) ri.rivalNames[k] = foe.kid[k];
        ri.banner = "King of the pond: rung 7";
        Shoot(&g, &ri, "ladder-play");
        PlayOut(&g);
        LadderResult lr = {g.winner == 0, 850, ladder.wins + (g.winner == 0 ? 1 : 0), g.winner != 0};
        Render_Prepare(&g, 0.0f);
        Begin(); Render_Game(&g, &ri); Screen_LadderResult(&ladder, &lr, &g, &ri); End(); Save("ladder-result");
    }
    ladder.over = 1;
    RunScore lrs = {ladder.points, 3, false, ""};
    Begin(); Screen_LadderEnd(&ladder, &lrs); End(); Save("ladder-end");

    /* the locker room */
    LockerView lv = {&prof, LOCKER_CREW, -1, -1, NULL};
    Begin(); Screen_Locker(&lv); End(); Save("locker-crew");
    lv.row = 1;
    Begin(); Screen_Locker(&lv); End(); Save("locker-colour");
    lv.tab = LOCKER_KID0;
    lv.row = 2;
    Begin(); Screen_Locker(&lv); End(); Save("locker-kid");
    lv.tryItem = GEAR_TOQUE_CROWN;
    Begin(); Screen_Locker(&lv); End(); Save("locker-locked");
    lv.tab = LOCKER_GOALIE;
    lv.row = 1;
    lv.tryItem = -1;
    Begin(); Screen_Locker(&lv); End(); Save("locker-goalie");
    lv.tab = LOCKER_KID1;
    lv.row = 0;
    Begin(); Screen_Locker(&lv); Screen_NameEntry("Name your all-rounder", "Sammy", PROFILE_NAME_LEN - 1, 20); End(); Save("locker-name");

    /* the notice board */
    NoticeBoard nb;
    Board_Clear(&nb);
    nb.done[0] = nb.done[1] = nb.done[3] = 1;
    snprintf(nb.doneDate[0], sizeof(nb.doneDate[0]), "2026-10-20");
    snprintf(nb.doneDate[1], sizeof(nb.doneDate[1]), "2026-10-21");
    snprintf(nb.doneDate[3], sizeof(nb.doneDate[3]), "2026-10-22");
    nb.saves = 4;
    nb.crewGoals = 37;
    Begin(); Screen_Board(&nb, 4, false, 0); End(); Save("board");
    Begin(); Screen_Board(&nb, BOARD_PINNED, true, 0); End(); Save("board-done");

    /* the scrapbook */
    static CrewStats st;
    Stats_Clear(&st);
    static const char *const kKids[] = {"Zippy", "Sam", "Tank", "Moose", "Flurry"};
    for (int i = 0; i < 5; i++) {
        KidStats *k = &st.kid[st.count++];
        snprintf(k->name, sizeof(k->name), "%s", kKids[i]);
        k->games = 20 - i * 3;
        k->goals = 14 - i * 2;
        k->assists = 9 - i;
        k->shots = 60 - i * 7;
        k->bestPoints = (int16_t)(5 - i);
        snprintf(k->bestDate, sizeof(k->bestDate), "2026-10-%02d", 10 + i);
        k->bestAgainst = (int8_t)(i % RIVAL_COUNT);
        k->hatTricks = i == 0 ? 2 : 0;
    }
    st.games = 20;
    st.wins = 13;
    st.crewGoals = 61;
    st.goalieGames = 4;
    st.goalieSaves = 57;
    st.goalieShutouts = 1;
    static Scrapbook sb;
    Scrapbook_Clear(&sb);
    static const int kGot[] = {FIRST_GOAL, FIRST_WIN, FIRST_ONE_TIMER, FIRST_SHUTOUT, FIRST_SAVE, FIRST_MEDAL, FIRST_DAILY};
    for (unsigned i = 0; i < sizeof(kGot) / sizeof(kGot[0]); i++) {
        ScrapEntry *e = &sb.e[kGot[i]];
        e->have = 1;
        snprintf(e->date, sizeof(e->date), "2026-10-%02u", 12u + i);
        snprintf(e->who, sizeof(e->who), "%s", kGot[i] == FIRST_SAVE ? "Mo" : kKids[i % 3]);
        snprintf(e->what, sizeof(e->what), "%s", kGot[i] == FIRST_MEDAL ? "Silver in Tin cans" : "against the Snowplows at the pond");
    }
    for (int pg = 0; pg < Screen_ScrapbookPages(); pg++) {
        char name[32];
        snprintf(name, sizeof(name), "scrapbook-%d", pg + 1);
        Begin(); Screen_Scrapbook(&st, &sb, pg); End(); Save(name);
    }
    Profile_Apply(NULL);
}

int main(int argc, char **argv) {
    if (argc > 1) sOut = argv[1];
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(SCREEN_W, SCREEN_H, "pondkings-shots");
    sTarget = LoadRenderTexture(SCREEN_W * SHOT_SCALE, SCREEN_H * SHOT_SCALE);
    Prefs_Load();
    Render_Init();
    Render_SetCanvasScale(SHOT_SCALE);
    NetUi_Init("TRG");
    for (int k = 0; k < 120; k++) Render_Prepare(NULL, 1.0f / 60.0f); /* let the snow and smoke get going */

    Settings settings;
    Settings_Default(&settings);
    JoinSlot slots[MAX_PLAYERS];
    memset(slots, 0, sizeof(slots));
    slots[0] = (JoinSlot){true, DEV_KEYS_LEFT, 0, false};
    slots[1] = (JoinSlot){true, DEV_PAD0, 0, true};
    slots[2] = (JoinSlot){true, DEV_PAD1, 1, false};
    bool freeDev[DEV_COUNT] = {false, true, false, false, true, true};

    /* the menus */
    Begin(); Screen_Title(); End(); Save("title");
    Begin(); Screen_Menu(0); End(); Save("menu");
    Begin(); Screen_Menu(MI_ONLINE); End(); Save("menu-online");
    Begin(); Screen_Menu(MI_LOCKER); End(); Save("menu-locker");
    Begin(); Screen_Join(slots, settings.rivals, freeDev, DEV_COUNT, true, true, NULL); End(); Save("join");
    Begin(); Screen_Join(slots, settings.rivals, freeDev, DEV_COUNT, false, true, "THE CREW"); End(); Save("join-journey");
    Begin(); Screen_Join(slots, settings.rivals, freeDev, DEV_COUNT, false, false, "THE CREW"); End(); Save("join-ladder");
    Begin(); Screen_Setup(3, &settings, slots); End(); Save("setup");
    settings.venue = VENUE_ARENA;
    Begin(); Screen_Setup(0, &settings, slots); End(); Save("setup-arena");
    settings.venue = VENUE_POND;
    Begin(); Screen_ShootoutSetup(0, &settings); End(); Save("shootout-setup");
    DailyInfo daily = {"2026-10-22", "daily-20261022", 20261022, 2, TWIST_WIND, 0};
    Begin(); Screen_Daily(&daily, 0); End(); Save("daily");
    for (int p = 0; p < HOWTO_PAGES; p++) {
        char name[32];
        snprintf(name, sizeof(name), "howto-%d", p + 1);
        Begin(); Screen_HowTo(p); End(); Save(name);
    }
    Begin(); Screen_Settings(4, &settings); End(); Save("settings");
    Begin(); Screen_Keys(4, 0, &settings, false); End(); Save("keys");
    Begin(); Screen_Keys(2, 1, &settings, true); End(); Save("keys-waiting");

    /* the Journey */
    static Journey j;
    Journey_New(&j, 4242, NULL);
    Begin(); Screen_JourneyHub(&j, true, 0, false, 2); End(); Save("journey-hub");
    Begin(); Screen_JourneyHub(&j, true, 1, true, 2); End(); Save("journey-new-confirm");
    static Game g;
    GameSetup s;
    int8_t crewSlots[MAX_PLAYERS] = {0, -1, -1, -1};
    Journey_Setup(&j, &s, crewSlots, 20261022, 1);
    Game_Init(&g, &s);
    Render_NewGame();
    PlayOut(&g);
    g.score[0] = g.score[1] + 2; /* the picture is of a win */
    g.winner = 0;
    JourneyResult jr;
    Journey_Result(&j, &g, &jr);
    RenderInfo ri;
    memset(&ri, 0, sizeof(ri));
    ri.rivals = j.lastOpponent >= 0 && j.lastOpponent < RIVAL_COUNT ? j.lastOpponent : 0;
    ri.pingMs = -1;
    for (int k = 0; k < TEAM_SIZE; k++) ri.crewNames[k] = j.crew[k].name;
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_JourneyResult(&j, &jr, &g, &ri); End(); Save("journey-result");
    if (j.canSign) {
        Begin(); Screen_Sign(&j, 0, 0, 1); End(); Save("journey-sign");
        Begin(); Screen_Sign(&j, 1, 1, 2); End(); Save("journey-sign-room");
    } else {
        printf("no picture journey-sign: the win didn't offer a signing\n");
    }
    Begin(); Screen_JourneyHub(&j, true, 0, false, 2); End(); Save("journey-hub-after-win");
    j.finished = 1;
    j.champion = 1;
    j.active = 0;
    RunScore rs = {8450, 1, true, "Pond Kings"};
    Begin(); Screen_JourneyEnd(&j, &rs); End(); Save("journey-end");

    /* a quick game on the pond */
    memset(&ri, 0, sizeof(ri));
    ri.rivals = 0;
    ri.pingMs = -1;
    ri.passKey[0] = "SHIFT";
    ri.passKey[1] = "A";
    Game_DefaultSetup(&s, 20261022);
    s.slotTeam[0] = 0;
    s.slotTeam[1] = 0;
    s.slotTeam[2] = 1;
    s.periodSeconds = 60;
    Game_Init(&g, &s);
    Render_NewGame();
    Step(&g, g.dropAt - 20);
    Shoot(&g, &ri, "faceoff");

    /* the players stand still, so the computer takes their skaters from here */
    for (int p = 0; p < MAX_PLAYERS; p++) Game_LeavePlayer(&g, p);
    Step(&g, 600);
    Shoot(&g, &ri, "play");

    int guard = 0;
    while (!(g.events & EV_GOAL) && guard++ < 60 * 60 * 5) Step(&g, 1);
    Step(&g, 30);
    Shoot(&g, &ri, "goal");

    guard = 0;
    while (g.phase != PH_BREAK && guard++ < 60 * 60 * 5) Step(&g, 1);
    Step(&g, 30);
    Shoot(&g, &ri, "snow-before-shovel");
    Step(&g, 80);
    Shoot(&g, &ri, "shovel-break");

    Step(&g, 400);
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_Pause(0, PAUSE_LOCAL, true); End(); Save("pause");
    Begin(); Render_Game(&g, &ri); Screen_Pause(3, PAUSE_ONLINE, false); End(); Save("pause-online");
    Begin(); Render_Game(&g, &ri); Screen_Controls(true); End(); Save("pause-controls");
    ri.pingMs = 48;
    ri.waiting = true;
    Shoot(&g, &ri, "online-waiting");
    ri.pingMs = -1;
    ri.waiting = false;

    PlayOut(&g);
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_Results(&g, &ri, 0); End(); Save("results");

    /* the shootout and the daily's results */
    GameSetup so;
    Game_DefaultSetup(&so, 77);
    so.mode = MODE_SHOOTOUT;
    so.venue = VENUE_RINK;
    for (int p = 0; p < MAX_PLAYERS; p++) so.slotTeam[p] = p == 0 ? 0 : -1;
    Game_Init(&g, &so);
    Render_NewGame();
    PlayOut(&g);
    RunScore sors = {g.score[0] > 0 ? g.score[0] : 3, 2, false, ""};
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_ShootoutResult(&g, &sors, 0); End(); Save("shootout-result");

    GameSetup ds;
    Game_DefaultSetup(&ds, daily.seed);
    ds.twist = (uint8_t)daily.twist;
    ds.periodSeconds = 60;
    for (int p = 0; p < MAX_PLAYERS; p++) ds.slotTeam[p] = -1;
    Game_Init(&g, &ds);
    Render_NewGame();
    PlayOut(&g);
    RunScore drs = {1450, 1, true, "First Faceoff"};
    ri.banner = "Daily pond: Wind";
    Render_Prepare(&g, 0.0f);
    Begin(); Render_Game(&g, &ri); Screen_DailyResult(&g, &daily, &drs, 0); End(); Save("daily-result");

    /* online and the rival crews */
    static const char *const kNet[NETUI_PREVIEW_COUNT] = {"online-notice", "online-menu", "online-host", "online-join-code", "online-room-code",
                                                         "online-connecting", "online-not-ready", "crews", "crews-add-code"};
    for (int i = 0; i < NETUI_PREVIEW_COUNT; i++) {
        NetUi_Preview(i, &settings);
        Begin(); NetUi_Draw(); End(); Save(kNet[i]);
    }

    SoloScreens(&settings);

    NetUi_Shutdown();
    Render_Shutdown();
    UnloadRenderTexture(sTarget);
    CloseWindow();
    printf("%d pictures in %s\n", sCount, sOut);
    return sCount >= 78 ? 0 : 1; /* 80, or 78 when the Journey's win offered nobody to sign */
}
