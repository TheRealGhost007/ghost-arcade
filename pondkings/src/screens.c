#include "screens.h"
#include "render.h"
#include "input.h"
#include "teams.h"
#include "prefs.h"
#include "version.h"
#include "raylib.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(LOCKER_GOALIE == LOCKER_KID0 + TEAM_SIZE, "the locker room has a tab for every kid");

/* The paint on the boards. */
static const Color kText = {240, 232, 214, 255};      /* cream */
static const Color kDim = {196, 178, 146, 255};       /* cream, faded */
static const Color kGold = {250, 206, 84, 255};
static const Color kRed = {240, 110, 110, 255};
static const Color kGreen = {120, 230, 150, 255};
static const Color kPanelEdge = {196, 178, 146, 255}; /* lines drawn on a board: boxes, tabs */
static const Color kInk = {30, 36, 60, 255};          /* writing on the snow */
/* The wood. */
static const Color kWoodEdge = {40, 26, 18, 255};
static const Color kWoodA = {110, 74, 46, 255}, kWoodB = {100, 66, 40, 255};
static const Color kWoodSeam = {72, 46, 28, 255};
static const Color kWoodShine = {146, 104, 68, 255};
static const Color kRope = {64, 48, 34, 255};
static const Color kSnowCap = {246, 249, 255, 255};

static const Profile *sCrew; /* whose kids stand on the ice */
void Screen_SetCrew(const Profile *p) { sCrew = p; }
static void MenuScene(bool kids) { Render_MenuScene(sCrew, kids); }

/* A board of planks, framed, nails in the corners, snow lying along the
 * top. Everything in the menus is painted on one of these. */
static void Board(int x, int y, int w, int h) {
    DrawRectangle(x + 5, y + 8, w, h, (Color){0, 0, 0, 60}); /* its shadow on the snow */
    DrawRectangle(x - 3, y - 3, w + 6, h + 6, kWoodEdge);
    const int plank = 24;
    for (int k = 0, py = y; py < y + h; py += plank, k++) {
        int ph = py + plank > y + h ? y + h - py : plank;
        DrawRectangle(x, py, w, ph, k % 2 ? kWoodB : kWoodA);
        DrawRectangle(x, py, w, 1, kWoodShine);
        if (ph == plank && py + plank < y + h) DrawRectangle(x, py + plank - 1, w, 1, kWoodSeam);
        if (k % 3 == 1 && w > 60) { /* a knot now and then */
            int kx = x + 20 + (k * 97) % (w - 40);
            DrawEllipse(kx, py + ph / 2, 5, 3, kWoodSeam);
            DrawEllipse(kx, py + ph / 2, 2, 1, kWoodB);
        }
    }
    DrawRectangle(x - 3, y - 7, w + 6, 5, kSnowCap);
    for (int sx = x + 8; sx < x + w - 8; sx += 37) DrawCircle(sx, y - 6, 4, kSnowCap);
    const int nx[4] = {x + 7, x + w - 7, x + 7, x + w - 7}, ny[4] = {y + 7, y + 7, y + h - 7, y + h - 7};
    for (int i = 0; i < 4; i++) {
        DrawCircle(nx[i], ny[i], 2.3f, kWoodEdge);
        DrawCircle(nx[i] - 1, ny[i] - 1, 0.9f, kWoodShine);
    }
}

static void Panel(int x, int y, int w, int h) { Board(x, y, w, h); }

/* A board hung on two ropes from above. */
static void Hung(int x, int y, int w, int h) {
    DrawRectangle(x + 14, 0, 3, y, kRope);
    DrawRectangle(x + w - 17, 0, 3, y, kRope);
    Board(x, y, w, h);
}

/* A board on two posts, planted in the snow. */
static void Planted(int x, int y, int w, int h) {
    for (int k = 0; k < 2; k++) {
        int px = k == 0 ? x + 12 : x + w - 22;
        DrawRectangle(px, y + h, 10, 30, kWoodEdge);
        DrawRectangle(px + 2, y + h, 2, 30, kWoodSeam);
        DrawEllipse(px + 5, y + h + 30, 14, 5, kSnowCap);
    }
    Board(x, y, w, h);
}

/* A little pixel crown: the "Kings". */
static void Crown(int cx, int y, int s) {
    Color c = kGold, dark = {170, 120, 30, 255};
    DrawRectangle(cx - 6 * s, y + 4 * s, 12 * s, 4 * s, c);
    for (int k = -1; k <= 1; k++) {
        DrawTriangle((Vector2){(float)(cx + k * 4 * s - 2 * s), (float)(y + 4 * s)}, (Vector2){(float)(cx + k * 4 * s + 2 * s), (float)(y + 4 * s)},
                     (Vector2){(float)(cx + k * 4 * s), (float)(y + (k == 0 ? -2 : 0) * s)}, c);
    }
    DrawRectangle(cx - 6 * s, y + 7 * s, 12 * s, s, dark);
    DrawRectangle(cx - s, y + 5 * s, 2 * s, 2 * s, (Color){220, 60, 70, 255});
}

/* A puck, for the Journey's chances. */
static void PuckIcon(int x, int y, bool full) {
    DrawEllipse(x, y, 9, 5, full ? (Color){20, 22, 34, 255} : (Color){60, 66, 96, 255});
    if (full) DrawEllipse(x - 2, y - 2, 4, 2, (Color){90, 96, 120, 255});
}

/* The puck that marks the chosen line. */
static void PuckMark(int x, int y) {
    DrawEllipse(x, y, 7, 4, (Color){20, 22, 34, 255});
    DrawEllipse(x - 2, y - 1, 3, 1, (Color){90, 96, 120, 255});
}

/* The name, painted on a board hung over the pond at cx, its top at y; with
 * a line under it when there is one. */
static void Logo(int cx, int y, const char *line) {
    const char *t = "POND KINGS";
    int size = 56, w = MeasureText(t, size), x = cx - w / 2;
    int h = line ? 134 : 106;
    Hung(cx - 280, y, 560, h);
    Crown(cx, y + 10, 3);
    for (int dx = -4; dx <= 4; dx += 4)
        for (int dy = -4; dy <= 4; dy += 4) DrawText(t, x + dx, y + 40 + dy, size, kWoodEdge);
    DrawText(t, x, y + 40, size, kText);
    if (line) Render_TextCentred(line, cx, y + 106, 20, kGold);
}

/* A venue behind a menu: the rinks' signs and crowds are busy, so the band
 * the title and its line sit on is darkened to keep them readable. */
static void MenuBackdrop(int venue) {
    Render_VenueBackdrop(venue);
    if (venue != VENUE_POND) {
        DrawRectangle(0, 0, SCREEN_W, 128, (Color){6, 10, 30, 196});
        DrawRectangleGradientV(0, 128, SCREEN_W, 24, (Color){6, 10, 30, 196}, (Color){6, 10, 30, 0});
    }
}

/* A screen's title: on a board hung from above. */
static void Title(const char *t, int y) {
    int w = Render_TextWidth(t, 40) + 64;
    Hung(SCREEN_W / 2 - w / 2, y - 12, w, 64);
    Render_TextCentred(t, SCREEN_W / 2, y, 40, kText);
}

/* The keys, along the foot of the screen. */
static void Hint(const char *text) {
    DrawRectangle(0, SCREEN_H - 40, SCREEN_W, 40, (Color){8, 12, 30, 170});
    Render_TextCentred(text, SCREEN_W / 2, SCREEN_H - 26, 10, kDim);
}

/* A screen's title painted straight on a board that's already there (no ropes). */
static void TitleOn(const char *t, int y) {
    int w = Render_TextWidth(t, 40) + 64;
    Board(SCREEN_W / 2 - w / 2, y - 12, w, 64);
    Render_TextCentred(t, SCREEN_W / 2, y, 40, kText);
}

/* Lettering with a dark edge, so a line of the menu reads on the ice and
 * the snow as well as on a board. */
static void Lettering(const char *text, int cx, int y, int size, Color c) {
    int x = cx - Render_TextWidth(text, size) / 2;
    Color edge = {24, 28, 48, 255};
    Render_Text(text, x - 1, y, size, edge);
    Render_Text(text, x + 1, y, size, edge);
    Render_Text(text, x, y - 1, size, edge);
    Render_Text(text, x, y + 1, size, edge);
    Render_Text(text, x, y, size, c);
}

static void Item(const char *label, int cx, int y, bool sel) {
    Lettering(label, cx, y, 20, sel ? kGold : kText);
    if (sel) PuckMark(cx - Render_TextWidth(label, 20) / 2 - 18, y + 10);
}

/* The hubs' games use Quick game's period length: say so. */
static void PeriodNote(int minutes) {
    char line[80];
    snprintf(line, sizeof(line), "Periods of %d minute%s (set in Quick game)", minutes, minutes == 1 ? "" : "s");
    Lettering(line, SCREEN_W / 2, 582, 10, kText);
}


static void Row(const char *label, const char *value, int x, int w, int y, bool sel) {
    Color c = sel ? kGold : kText;
    Render_Text(label, x, y, 20, c);
    char v[64];
    snprintf(v, sizeof(v), "<  %s  >", value);
    Render_Text(v, x + w - Render_TextWidth(v, 20), y, 20, sel ? kGold : kDim);
}

static const char *DiffName(int d) { return d == DIFF_EASY ? "Easy" : d == DIFF_HARD ? "Hard" : "Normal"; }

/* "The town league" in the middle of a sentence: "the town league". */
static const char *InSentence(const char *name) {
    static char buf[64];
    snprintf(buf, sizeof(buf), "%s", name ? name : "");
    if (buf[0] >= 'A' && buf[0] <= 'Z') buf[0] = (char)(buf[0] - 'A' + 'a');
    return buf;
}

/* ------------------------------------------------------------ title, menu */

void Screen_Title(void) {
    MenuScene(true);
    Logo(SCREEN_W / 2, 26, "Pond hockey with your friends");
    const char *go = "Press A or Enter";
    int w = Render_TextWidth(go, 20) + 64;
    Planted(SCREEN_W / 2 - w / 2, 536, w, 44);
    Render_TextCentred(go, SCREEN_W / 2, 548, 20, kText);
    Render_Text("v" POND_KINGS_VERSION, SCREEN_W - 70, SCREEN_H - 24, 10, kInk);
}

void Screen_Menu(int sel) {
    MenuScene(true);
    Logo(636, 22, NULL);
    static const char *const kItems[MENU_ITEMS] = {
        "Journey", "Winter season", "King of the pond", "Quick game", "Online",
        "Skills drills", "Shootout", "In goal", "Daily pond",
        "Locker room", "Notice board", "Scrapbook", "Rival crews",
        "How to play", "Settings", "Quit",
    };
    static const char *const kWhat[MENU_ITEMS] = {
        "From the pond to the arena with your crew",
        "A winter in the town league: the table, the scorers, the playoffs",
        "Winners stay on: how many in a row can you win?",
        "Any venue, any teams, co-op or versus",
        "Play a friend on their computer, by room code",
        "Tin cans, boot slalom, keep-away, one-timers and faceoffs",
        "You against the goalie: three misses and you're out",
        "You're the goalie: three goals and you're out",
        "Today's game, the same for everyone",
        "Your crew's name, colours, numbers and gear",
        "Little jobs around town; each one pays out gear",
        "Your kids' numbers and a book of firsts",
        "Share your crew; meet your friends' crews",
        "The rules and the controls",
        "Sound, fullscreen and keyboard keys",
        "Back to the arcade",
    };
    static const int kStart[MENU_GROUPS] = MENU_GROUP_STARTS;
    static const char *const kHead[MENU_GROUPS] = {"PLAY", "CHALLENGES", "YOUR CREW", "MORE"};
    /* one tall sign planted in the snow at the left end of the pond */
    const int sx = 40, sw = 286, sy = 58, sh = 508, cx = sx + sw / 2;
    Planted(sx, sy, sw, sh);
    int y = sy + 10;
    for (int i = 0; i < MENU_ITEMS; i++) {
        for (int gq = 0; gq < MENU_GROUPS; gq++) {
            if (kStart[gq] != i) continue;
            if (i) y += 4;
            Render_TextCentred(kHead[gq], cx, y, 10, kDim);
            y += 16;
        }
        Item(kItems[i], cx, y, i == sel);
        y += 26;
    }
    Render_TextCentred(kWhat[sel >= 0 && sel < MENU_ITEMS ? sel : 0], 636, 584, 10, kInk);
    Hint("Up/Down choose   Left/Right jump a group   A/Enter pick   B/Esc back");
}

/* ------------------------------------------------------------ who's playing */

void Screen_Join(const JoinSlot slots[MAX_PLAYERS], int rivals, const bool deviceFree[], int deviceCount, bool teams, bool goalies, const char *title) {
    MenuScene(false);
    Title(title ? title : "WHO'S PLAYING?", 40);
    Render_TextCentred("Each player presses their join button", SCREEN_W / 2, 92, 20, kDim);
    int cardW = 200, gap = 20, x0 = (SCREEN_W - (cardW * 4 + gap * 3)) / 2;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        int x = x0 + p * (cardW + gap), y = 140;
        Panel(x, y, cardW, 250);
        Color pc = Render_PlayerColor(p);
        DrawRectangle(x + 2, y + 2, cardW - 4, 34, (Color){pc.r, pc.g, pc.b, 200});
        char t[12];
        snprintf(t, sizeof(t), "P%d", p + 1);
        Render_TextCentred(t, x + cardW / 2, y + 8, 20, kText);
        if (!slots[p].joined) {
            Render_TextCentred("Not playing", x + cardW / 2, y + 110, 20, kDim);
            continue;
        }
        Render_TextCentred(Input_DeviceName(slots[p].device), x + cardW / 2, y + 52, 10, kText);
        int team = teams ? slots[p].team : 0;
        Color tc = Render_TeamColor(team, rivals);
        DrawRectangle(x + 20, y + 96, cardW - 40, 54, (Color){tc.r, tc.g, tc.b, 230});
        Render_TextCentred(Team_ForSide(team, rivals)->name, x + cardW / 2, y + 106, 20, kText);
        Render_TextCentred(teams ? "<   team   >" : "the crew", x + cardW / 2, y + 132, 10, kText);
        char keys[48];
        static const int kBtn[3] = {BTN_SHOOT, BTN_PASS, BTN_CHECK};
        static const char *const kWhat[3] = {"Shoot", "Pass", "Check"};
        for (int b = 0; b < 3; b++) { /* one a line: long key names still fit the card */
            snprintf(keys, sizeof(keys), "%s %s", kWhat[b], Input_ButtonName(slots[p].device, kBtn[b], false));
            Render_TextCentred(keys, x + cardW / 2, y + 162 + b * 16, 10, kDim);
        }
        if (goalies) {
            Render_TextCentred(slots[p].goalie ? "^  In goal  v" : "^  Skater  v", x + cardW / 2, y + 220, 10, slots[p].goalie ? kGold : kText);
        }
    }
    Panel(x0, 412, cardW * 4 + gap * 3, 110);
    Render_Text("Join with:", x0 + 18, 426, 20, kText);
    int col = 0;
    for (int d = 0; d < deviceCount; d++) {
        if (!deviceFree[d]) continue;
        char line[64];
        if (d == DEV_KEYS_LEFT) snprintf(line, sizeof(line), "Keyboard (WASD): %s", Input_KeyLabel(Input_Keys(0)[KA_SHOOT]));
        else if (d == DEV_KEYS_RIGHT) snprintf(line, sizeof(line), "Keyboard (arrows): %s", Input_KeyLabel(Input_Keys(1)[KA_SHOOT]));
        else snprintf(line, sizeof(line), "%s: A", Input_DeviceName(d));
        Render_Text(line, x0 + 18 + (col % 3) * 300, 460 + (col / 3) * 24, 10, kGold);
        col++;
    }
    if (col == 0) Render_Text("Everyone who can is in!", x0 + 18, 460, 10, kGold);
    if (goalies) Hint(teams ? "Left/Right: team   Up/Down: skater or goalie (rinks)   B/Esc: drop out   Start/Enter: next"
                            : "Up/Down: skater or goalie (rinks)   B/Esc: drop out   Start/Enter: next");
    else Hint(teams ? "Left/Right: pick a team   B/Esc: drop out   Start/Enter: next" : "B/Esc: drop out   Start/Enter: next");
}

/* ------------------------------------------------------------ quick game */

void Screen_Setup(int sel, const Settings *s, const JoinSlot slots[MAX_PLAYERS]) {
    MenuBackdrop(s->venue);
    Title("QUICK GAME", 40);
    int crew = 0, rival = 0;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        if (!slots[p].joined) continue;
        if (slots[p].team == 0) crew++;
        else rival++;
    }
    const char *rivalName = Team_Rival(s->rivals)->name;
    char mode[96];
    const char *crewName = Team_Crew()->name;
    if (crew && rival) snprintf(mode, sizeof(mode), "Versus: %s against %s", crewName, rivalName);
    else if (crew > 1) snprintf(mode, sizeof(mode), "Co-op: %d players on the %s", crew, crewName);
    else if (rival > 1) snprintf(mode, sizeof(mode), "Co-op: %d players on the %s", rival, rivalName);
    else snprintf(mode, sizeof(mode), "%s against the computer", crew ? crewName : rivalName);
    Render_TextCentred(mode, SCREEN_W / 2, 94, 20, kGold);
    int x = 230, w = 500;
    Panel(x - 30, 140, w + 60, 340);
    char per[32];
    snprintf(per, sizeof(per), "%d minute%s x 2", s->periodMinutes, s->periodMinutes == 1 ? "" : "s");
    Row("Where", Game_VenueName(s->venue), x, w, 168, sel == 0);
    Row("Rivals", rivalName, x, w, 224, sel == 1);
    Row("Periods", per, x, w, 280, sel == 2);
    Row("Their skill", DiffName(s->difficulty), x, w, 336, sel == 3);
    Item("Face off!", SCREEN_W / 2, 412, sel == 4);
    static const char *const kVenue[VENUE_COUNT] = {
        "No goalies, low nets, snowbanks that swallow the puck", "Boards, goalies and slapshots, in the town's old barn",
        "The big time: the crowd, the lights, the replays",
    };
    Lettering(kVenue[s->venue % VENUE_COUNT], SCREEN_W / 2, 500, 10, kText);
    Hint("Up/Down choose   Left/Right change   A/Enter start   B/Esc back");
}

void Screen_ShootoutSetup(int sel, const Settings *s) {
    MenuBackdrop(s->soVenue);
    Title("SHOOTOUT", 40);
    Render_TextCentred("Skate in alone and beat the goalie. Three misses and you're out.", SCREEN_W / 2, 100, 10, kGold);
    Render_TextCentred("He learns where you like to shoot, and gets sharper as you score.", SCREEN_W / 2, 118, 10, kDim);
    int x = 230, w = 500;
    Panel(x - 30, 180, w + 60, 200);
    Row("Where", Game_VenueName(s->soVenue), x, w, 220, sel == 0);
    Item("Start", SCREEN_W / 2, 300, sel == 1);
    Hint("Left/Right change   A/Enter start   B/Esc back");
}

/* ------------------------------------------------------------ daily */

void Screen_Daily(const DailyInfo *d, int sel) {
    MenuScene(false);
    Title("DAILY POND", 40);
    Render_TextCentred(d->date, SCREEN_W / 2, 92, 20, kGold);
    Panel(200, 140, 560, 300);
    char line[96];
    snprintf(line, sizeof(line), "Today: the %s against the %s", Team_Crew()->name, Team_Rival(d->rival)->name);
    Render_TextCentred(line, SCREEN_W / 2, 166, 20, kText);
    snprintf(line, sizeof(line), "Today's twist: %s", Game_TwistName(d->twist));
    Render_TextCentred(line, SCREEN_W / 2, 206, 20, kGold);
    static const char *const kTwist[TWIST_COUNT] = {"", "A wind blows the puck across the pond", "The snow comes down twice as fast",
                                                    "Glassy ice: everything glides further", "Tiny nets: aim small"};
    Render_TextCentred(kTwist[d->twist % TWIST_COUNT], SCREEN_W / 2, 236, 10, kDim);
    Render_TextCentred("Two one-minute periods. Points for goals, one-timers and the win.", SCREEN_W / 2, 262, 10, kDim);
    if (d->best > 0) snprintf(line, sizeof(line), "Your best today: %ld", d->best);
    else snprintf(line, sizeof(line), "No game today yet");
    Render_TextCentred(line, SCREEN_W / 2, 298, 20, kText);
    Item("Play", SCREEN_W / 2 - 100, 370, sel == 0);
    Item("Back", SCREEN_W / 2 + 100, 370, sel == 1);
    Hint("Left/Right choose   A/Enter pick   B/Esc back");
}

/* ------------------------------------------------------------ the journey */

static void KidLine(const CrewKid *k, int x, int y, Color c) {
    char line[64];
    snprintf(line, sizeof(line), "%s  (%s)", k->name, Game_BuildName(k->build));
    Render_Text(line, x, y, 20, c);
    if (k->trait != TRAIT_NONE) {
        snprintf(line, sizeof(line), "%s: %s", Game_TraitName(k->trait), Game_TraitWords(k->trait));
        Render_Text(line, x + 16, y + 24, 10, kGold);
    }
}

void Screen_JourneyHub(const Journey *j, bool haveRun, int sel, bool confirmNew, int periodMinutes) {
    int venue = haveRun && j->active ? Journey_Venue(j) : VENUE_POND;
    MenuBackdrop(venue);
    Title("THE JOURNEY", 30);
    if (!haveRun || !j->active) {
        Panel(160, 110, 640, 330);
        static const char *const kAbout[] = {
            "Your crew starts on the pond, and plays its way up",
            "through the town rink to the arena: three games at each.",
            "",
            "Win to go on. Lose, and it costs one of three chances:",
            "you play that game again. Run out, and the run is over.",
            "",
            "Every win lets you sign one of the kids you just beat,",
            "signature move and all. Beat a team badly and it remembers:",
            "it'll be back, sharper and rougher.",
        };
        for (unsigned k = 0; k < sizeof(kAbout) / sizeof(kAbout[0]); k++) Render_TextCentred(kAbout[k], SCREEN_W / 2, 132 + (int)k * 28, 10, kText);
        if (haveRun && j->finished) {
            char line[64];
            snprintf(line, sizeof(line), j->champion ? "Your last run: champions, %d points" : "Your last run: %d wins, %d points", j->wins, j->points);
            Render_TextCentred(line, SCREEN_W / 2, 400, 10, kGold);
        }
        Item("Start a Journey", SCREEN_W / 2, 470, sel == 0);
        Item("Back", SCREEN_W / 2, 510, sel != 0);
        PeriodNote(periodMinutes);
        Hint("A/Enter pick   B/Esc back");
        return;
    }
    char line[96];
    snprintf(line, sizeof(line), "%s: %s", Journey_StageName(j->stage), Journey_GameName(j));
    Render_TextCentred(line, SCREEN_W / 2, 80, 20, kGold);
    Panel(80, 116, 380, 330);
    Render_Text("YOUR CREW", 100, 132, 20, kText);
    for (int k = 0; k < TEAM_SIZE; k++) KidLine(&j->crew[k], 100, 176 + k * 52, kText); /* five rows fit the 330 panel */
    Panel(500, 116, 380, 330);
    int opp = Journey_Opponent(j);
    Render_Text("NEXT", 520, 132, 20, kText);
    snprintf(line, sizeof(line), "%s", Journey_OpponentName(j, opp));
    Render_Text(line, 520, 172, 20, opp == JOURNEY_FRIEND ? kGreen : kGold);
    Render_Text(Game_VenueName(Journey_Venue(j)), 520, 204, 10, kDim);
    if (opp >= 0 && opp < RIVAL_COUNT && j->grudge[opp] >= 2) Render_Text("They remember you. They'll be rough.", 520, 226, 10, kRed);
    if (opp == JOURNEY_FRIEND) Render_Text("A friend's crew, played their way", 520, 226, 10, kGreen);
    Render_Text("Chances", 520, 270, 10, kDim);
    for (int c = 0; c < JOURNEY_CHANCES; c++) PuckIcon(620 + c * 24, 276, c < j->chances);
    snprintf(line, sizeof(line), "Points  %d", j->points);
    Render_Text(line, 520, 304, 20, kText);
    snprintf(line, sizeof(line), "Wins %d   Goals %d - %d", j->wins, j->goalsFor, j->goalsAgainst);
    Render_Text(line, 520, 340, 10, kDim);
    if (confirmNew) {
        Render_TextCentred("Start over? This run will be lost.", SCREEN_W / 2, 470, 20, kRed);
        Item("Yes, start over", SCREEN_W / 2 - 150, 510, sel == 0);
        Item("No", SCREEN_W / 2 + 150, 510, sel != 0);
    } else {
        static const char *const kItems[HUB_ITEMS] = {"Play", "New Journey", "Back"};
        for (int i = 0; i < HUB_ITEMS; i++) Item(kItems[i], SCREEN_W / 2 - 260 + i * 260, 480, i == sel);
    }
    PeriodNote(periodMinutes);
    Hint("Left/Right choose   A/Enter pick   B/Esc back");
}

void Screen_Sign(const Journey *j, int step, int theirs, int sel) {
    MenuScene(false);
    Title("SIGN A PLAYER", 30);
    CrewKid options[TEAM_SIZE];
    Journey_SignOptions(j, options);
    char line[96];
    /* five rows of 66 between the line under the title and the one item at the foot */
    enum { ROW_Y = 110, ROW_STEP = 76, ROW_H = 66, ITEM_Y = 522 };
    if (step == 0) {
        snprintf(line, sizeof(line), "You beat the %s. One of them can join your crew.", Journey_OpponentName(j, j->lastOpponent));
        Render_TextCentred(line, SCREEN_W / 2, 84, 10, kGold);
        for (int k = 0; k < TEAM_SIZE; k++) {
            int y = ROW_Y + k * ROW_STEP;
            Panel(110, y, 740, ROW_H);
            bool have = Journey_OnCrew(j, &options[k]);
            KidLine(&options[k], 140, y + 14, have ? kDim : sel == k ? kGold : kText);
            if (have) Render_Text("already on your crew", 620, y + 20, 10, kDim);
            if (sel == k) DrawRectangleLinesEx((Rectangle){110, (float)y, 740, ROW_H}, 3, kGold);
        }
        Item("Keep my crew as it is", SCREEN_W / 2, ITEM_Y, sel == TEAM_SIZE);
    } else {
        snprintf(line, sizeof(line), "%s joins. Who makes room?", options[theirs].name);
        Render_TextCentred(line, SCREEN_W / 2, 84, 10, kGold);
        for (int k = 0; k < TEAM_SIZE; k++) {
            int y = ROW_Y + k * ROW_STEP;
            Panel(110, y, 740, ROW_H);
            KidLine(&j->crew[k], 140, y + 14, sel == k ? kGold : kText);
            if (sel == k) DrawRectangleLinesEx((Rectangle){110, (float)y, 740, ROW_H}, 3, kGold);
        }
        Item("Back", SCREEN_W / 2, ITEM_Y, sel == TEAM_SIZE);
    }
    Hint("Up/Down choose   A/Enter pick");
}

void Screen_JourneyResult(const Journey *j, const JourneyResult *r, const Game *g, const RenderInfo *ri) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    Panel(180, 100, 600, 400);
    TitleOn(r->won ? "A WIN!" : "A LOSS", 124);
    char line[96];
    snprintf(line, sizeof(line), "%s %d  -  %d %s", Team_Crew()->name, g->score[0], g->score[1], ri && ri->rivalName ? ri->rivalName : Team_Rival(ri ? ri->rivals : 0)->name);
    Render_TextCentred(line, SCREEN_W / 2, 186, 20, kText);
    snprintf(line, sizeof(line), "+%ld points   (%d in all)", r->points, j->points);
    Render_TextCentred(line, SCREEN_W / 2, 226, 20, kGold);
    if (r->champion) Render_TextCentred("You won the arena playoffs!", SCREEN_W / 2, 270, 20, kGreen);
    else if (r->stageCleared) {
        snprintf(line, sizeof(line), "On to %s!", InSentence(Journey_StageName(j->stage)));
        Render_TextCentred(line, SCREEN_W / 2, 270, 20, kGreen);
    } else if (r->out) Render_TextCentred("That was your last chance.", SCREEN_W / 2, 270, 20, kRed);
    else if (!r->won) {
        snprintf(line, sizeof(line), "%d chance%s left: you'll play them again.", j->chances, j->chances == 1 ? "" : "s");
        Render_TextCentred(line, SCREEN_W / 2, 270, 20, kRed);
    }
    for (int c = 0; c < JOURNEY_CHANCES; c++) PuckIcon(SCREEN_W / 2 - 24 + c * 24, 320, c < j->chances);
    Item("Continue", SCREEN_W / 2, 420, true);
}

void Screen_JourneyEnd(const Journey *j, const RunScore *rs) {
    MenuBackdrop(j->champion ? VENUE_ARENA : VENUE_POND);
    Panel(160, 90, 640, 440);
    if (j->champion) {
        Crown(SCREEN_W / 2, 112, 5);
        TitleOn("THE POND KINGS!", 170);
        Render_TextCentred("From the pond to the arena: champions.", SCREEN_W / 2, 224, 20, kGold);
    } else {
        Title("THE RUN ENDS HERE", 130);
        char line[64];
        snprintf(line, sizeof(line), "You got as far as %s.", InSentence(Journey_StageName(j->stage)));
        Render_TextCentred(line, SCREEN_W / 2, 196, 20, kText);
    }
    char line[96];
    snprintf(line, sizeof(line), "%d points   %d wins   goals %d - %d", j->points, j->wins, j->goalsFor, j->goalsAgainst);
    Render_TextCentred(line, SCREEN_W / 2, 280, 20, kText);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 320, 20, kGold);
    }
    if (rs && rs->toast[0]) {
        snprintf(line, sizeof(line), "Trophy: %s", rs->toast);
        Render_TextCentred(line, SCREEN_W / 2, 360, 20, kGreen);
    }
    Item("Menu", SCREEN_W / 2, 460, true);
}

void Screen_ShootoutResult(const Game *g, const RunScore *rs, int sel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    Panel(200, 110, 560, 380);
    TitleOn("SHOOTOUT OVER", 134);
    char line[64];
    snprintf(line, sizeof(line), "%d goal%s", g->score[0], g->score[0] == 1 ? "" : "s");
    Render_TextCentred(line, SCREEN_W / 2, 200, 40, kGold);
    snprintf(line, sizeof(line), "Best streak %d   Tries %d", g->soBestStreak, g->soAttempts);
    Render_TextCentred(line, SCREEN_W / 2, 260, 20, kText);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 300, 20, kGold);
    }
    if (rs && rs->toast[0]) {
        snprintf(line, sizeof(line), "Trophy: %s", rs->toast);
        Render_TextCentred(line, SCREEN_W / 2, 336, 10, kGreen);
    }
    Item("Again", SCREEN_W / 2 - 120, 420, sel == 0);
    Item("Menu", SCREEN_W / 2 + 120, 420, sel == 1);
}

void Screen_DailyResult(const Game *g, const DailyInfo *d, const RunScore *rs, int sel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    Panel(200, 110, 560, 380);
    TitleOn("DAILY POND", 134);
    char line[96];
    snprintf(line, sizeof(line), "%s %d  -  %d %s", Team_Crew()->name, g->score[0], g->score[1], Team_Rival(d->rival)->name);
    Render_TextCentred(line, SCREEN_W / 2, 192, 20, kText);
    snprintf(line, sizeof(line), "%ld points", rs ? rs->score : 0L);
    Render_TextCentred(line, SCREEN_W / 2, 236, 40, kGold);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best today! #%d" : "#%d today", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 300, 20, kGold);
    }
    Render_TextCentred(d->date, SCREEN_W / 2, 336, 10, kDim);
    Item("Again", SCREEN_W / 2 - 120, 420, sel == 0);
    Item("Menu", SCREEN_W / 2 + 120, 420, sel == 1);
}

/* ------------------------------------------------------------ how to play */

void Screen_HowTo(int page) {
    MenuScene(false);
    Title("HOW TO PLAY", 34);
    Panel(60, 90, 840, 500);
    int x = 90, y = 110;
    if (page == 0) {
        static const char *const kRules[] = {
            "Five a side. Skate with the stick or the keys; pass, shoot, and check the puck carrier.",
            "Press Shoot just before a pass reaches you for a one-timer: the hardest shot there is.",
            "Check with nobody close by to switch to the skater nearest the puck.",
            "Faceoffs: press Pass the moment the puck drops. Too early, and you wait.",
            "",
            "THE POND: no goalies, low narrow nets, wrist shots only. Hard pucks bury themselves in the",
            "snowbanks, snow piles up and slows everything, and between periods everyone shovels.",
            "",
            "THE TOWN RINK AND THE ARENA: boards bounce the puck, goalies stand in the nets, and",
            "slapshots are allowed: hold Shoot to wind up, let go to fire. The computer's goalie holds a",
            "puck he stops: press Pass for it, Shoot to send it up the ice. The arena replays every goal.",
            "",
            "Friends can join any time: press A on a free pad. Hold View for a second to drop out.",
        };
        for (unsigned k = 0; k < sizeof(kRules) / sizeof(kRules[0]); k++) Render_Text(kRules[k], x, y + (int)k * 26, 10, kText);
    } else if (page == 1) {
        Render_Text("CONTROLS", x, y, 20, kGold);
        y += 34;
        static const char *const kHead[4] = {"", "Shoot", "Pass", "Check / switch"};
        int cols[4] = {x, x + 230, x + 420, x + 600};
        for (int c = 0; c < 4; c++) Render_Text(kHead[c], cols[c], y, 10, kDim);
        const int *L = Input_Keys(0), *R = Input_Keys(1);
        char l1[16], l2[16], l3[16], r1[16], r2[16], r3[16];
        snprintf(l1, sizeof(l1), "%s", Input_KeyLabel(L[KA_SHOOT]));
        snprintf(l2, sizeof(l2), "%s", Input_KeyLabel(L[KA_PASS]));
        snprintf(l3, sizeof(l3), "%s", Input_KeyLabel(L[KA_CHECK]));
        snprintf(r1, sizeof(r1), "%s", Input_KeyLabel(R[KA_SHOOT]));
        snprintf(r2, sizeof(r2), "%s", Input_KeyLabel(R[KA_PASS]));
        snprintf(r3, sizeof(r3), "%s", Input_KeyLabel(R[KA_CHECK]));
        char e1[24], e2[24], e3[24]; /* the lone keyboard's extras, less any a binding took */
        snprintf(e1, sizeof(e1), "%s", Input_AloneExtras(BTN_SHOOT));
        snprintf(e2, sizeof(e2), "%s", Input_AloneExtras(BTN_PASS));
        snprintf(e3, sizeof(e3), "%s", Input_AloneExtras(BTN_CHECK));
        const char *rows[4][4] = {
            {"Pad", "X (or RT)", "A", "B"},
            {"Keyboard WASD side", l1, l2, l3},
            {"Keyboard arrows side", r1, r2, r3},
            {"One keyboard: also", e1, e2, e3},
        };
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++) Render_Text(rows[r][c], cols[c], y + 24 + r * 24, 10, c == 0 ? kGold : kText);
        Render_Text("Pause: Start or Esc.   Fullscreen: F11.   Change the keyboard keys in Settings.", x, y + 140, 10, kDim);
    } else if (page == 2) {
        static const char *const kModes[] = {
            "JOURNEY: your crew from the pond to the arena. Win to go on; lose and it costs a chance.",
            "  Sign a kid from each team you beat. Beat a team badly and it comes back for you.",
            "",
            "WINTER SEASON: ten weeks in the town league against all five teams, twice each. A win is two",
            "  points, a sudden-death loss one. The top four go to the playoffs in the arena.",
            "",
            "KING OF THE POND: winners stay on. First to three goals; every win brings a tougher crew.",
            "  One loss and it's over: how many in a row can you win?",
            "",
            "QUICK GAME: any venue, any rivals. Everyone on your crew is co-op; players on both teams is versus.",
            "",
            "ONLINE: one of you hosts and reads out a room code; the other types it in. RIVAL CREWS: share",
            "  your crew's code; friends meet it in their Journey's final, played the way you play.",
        };
        for (unsigned k = 0; k < sizeof(kModes) / sizeof(kModes[0]); k++) Render_Text(kModes[k], x, y + (int)k * 26, 10, kText);
    } else {
        static const char *const kMore[] = {
            "IN GOAL: on the rinks, a player can pick goalie on the who's-playing screen (Up/Down).",
            "  Move with the stick or the keys. Hold Shoot to drop into the butterfly: you cover more net",
            "  but move slower. Check pokes the puck off a skater close by. Freeze a slow puck, then Pass",
            "  to play it out to a teammate, or Shoot (or wait) for the whistle.",
            "",
            "SKILLS DRILLS: tin cans, the boot slalom, keep-away, one-timers and faceoffs. Each has a medal",
            "  to win and its own board. SHOOTOUT and IN GOAL: three misses, or three goals, and you're out.",
            "DAILY POND: one game a day with a twist, the same for everyone.",
            "",
            "LOCKER ROOM: name your crew and your kids, pick numbers and colours, and dress them in the",
            "  gear you've earned. Gear is for looks only: it never changes how anyone plays.",
            "NOTICE BOARD: little jobs around town. Each one done pays out a piece of gear.",
            "SCRAPBOOK: every kid's numbers, and the first time your crew did each big thing.",
        };
        for (unsigned k = 0; k < sizeof(kMore) / sizeof(kMore[0]); k++) Render_Text(kMore[k], x, y + (int)k * 26, 10, kText);
    }
    char pg[16];
    snprintf(pg, sizeof(pg), "%d / %d", page + 1, HOWTO_PAGES);
    Render_TextCentred(pg, SCREEN_W / 2, 560, 10, kDim);
    Hint("Left/Right: page   B/Esc back");
}

/* ------------------------------------------------------------ settings */

void Screen_Settings(int sel, const Settings *s) {
    MenuScene(false);
    Title("SETTINGS", 44);
    int x = 230, w = 500;
    Panel(x - 30, 110, w + 60, 424);
    char v[16];
    snprintf(v, sizeof(v), "%d%%", s->sfxVolume);
    Row("Effects volume", v, x, w, 136, sel == 0);
    snprintf(v, sizeof(v), "%d%%", Prefs_Get()->musicVolume);
    Row("Music volume", v, x, w, 188, sel == 1);
    Row("Sound", s->sound ? "On" : "Off", x, w, 240, sel == 2);
    Row("Fullscreen", Prefs_Get()->fullscreen ? "On" : "Off", x, w, 292, sel == 3);
    snprintf(v, sizeof(v), "%d%%%s", s->gameSpeed, s->gameSpeed == GAME_SPEED_MAX ? " (full)" : "");
    Row("Game speed", v, x, w, 344, sel == 4);
    if (sel == 4) Render_TextCentred("Slower gives you time to see the play: everyone and the clock slow down together.", SCREEN_W / 2, 372, 10, kGold);
    Item("Keyboard keys", SCREEN_W / 2, 412, sel == 5);
    Item("Back", SCREEN_W / 2, 462, sel == 6);
    Render_TextCentred("Music volume and fullscreen are shared with every Ghost Arcade game.", SCREEN_W / 2, 506, 10, kDim);
    Hint("Up/Down choose   Left/Right change   B/Esc back");
}

void Screen_Keys(int row, int col, const Settings *s, bool waiting) {
    MenuScene(false);
    Title("KEYBOARD KEYS", 40);
    Panel(140, 100, 680, 420);
    static const char *const kAct[KA_COUNT] = {"Up", "Down", "Left", "Right", "Shoot", "Pass", "Check"};
    Render_Text("WASD side", 400, 120, 20, kDim);
    Render_Text("Arrows side", 600, 120, 20, kDim);
    for (int a = 0; a < KA_COUNT; a++) {
        int y = 160 + a * 40;
        Render_Text(kAct[a], 180, y, 20, kText);
        for (int h = 0; h < 2; h++) {
            bool sel = row == a && col == h;
            const char *label = sel && waiting ? "press a key" : Input_KeyLabel(s->keys[h][a]);
            Render_Text(label, 400 + h * 200, y, 20, sel ? kGold : kText);
            if (sel) DrawRectangleLines(392 + h * 200, y - 6, 180, 32, kGold);
        }
    }
    Item("Reset to the usual keys", SCREEN_W / 2, 456, row == KA_COUNT);
    Hint(waiting ? "Press the new key   Esc keeps the old one" : "Arrows choose   Enter changes   Esc back");
}

/* ------------------------------------------------------------ in game */

void Screen_Pause(int sel, int kind, bool dropIn) {
    bool online = kind == PAUSE_ONLINE;
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 150});
    Panel(330, 176, 300, 270);
    Render_TextCentred(online ? "MENU" : "PAUSED", SCREEN_W / 2, 196, 30, kText);
    static const char *const kItems[PAUSE_ITEMS] = {"Resume", "Restart", "Controls", "Quit"};
    static const char *const kOnline[PAUSE_ITEMS] = {"Back to the game", "", "Controls", "Leave the game"};
    static const char *const kGiveUp[PAUSE_ITEMS] = {"Resume", "", "Controls", "Give up (a loss)"};
    for (int i = 0, row = 0; i < PAUSE_ITEMS; i++) {
        const char *label = online ? kOnline[i] : kind == PAUSE_GIVE_UP ? kGiveUp[i] : kItems[i];
        if (!label[0]) continue;
        Item(label, SCREEN_W / 2, 252 + row * 44, i == sel);
        row++;
    }
    Hint(online ? "The game keeps going online while this is open." : dropIn ? "A free pad can join with A.   A pad holding View drops out." : "Up/Down choose   A/Enter pick   B/Esc resume");
}

void Screen_Controls(bool dropIn) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 200});
    Panel(70, 60, 820, 520);
    Render_TextCentred("CONTROLS", SCREEN_W / 2, 76, 30, kText);
    const int *L = Input_Keys(0), *R = Input_Keys(1);
    char l[3][16], r[3][16];
    static const int kAct[3] = {KA_SHOOT, KA_PASS, KA_CHECK};
    for (int i = 0; i < 3; i++) {
        snprintf(l[i], sizeof(l[i]), "%s", Input_KeyLabel(L[kAct[i]]));
        snprintf(r[i], sizeof(r[i]), "%s", Input_KeyLabel(R[kAct[i]]));
    }
    char lMove[48], rMove[48];
    snprintf(lMove, sizeof(lMove), "%s %s %s %s", Input_KeyLabel(L[KA_UP]), Input_KeyLabel(L[KA_LEFT]), Input_KeyLabel(L[KA_DOWN]), Input_KeyLabel(L[KA_RIGHT]));
    bool arrows = R[KA_UP] == KEY_UP && R[KA_DOWN] == KEY_DOWN && R[KA_LEFT] == KEY_LEFT && R[KA_RIGHT] == KEY_RIGHT;
    bool wasd = L[KA_UP] == KEY_W && L[KA_DOWN] == KEY_S && L[KA_LEFT] == KEY_A && L[KA_RIGHT] == KEY_D;
    if (arrows) snprintf(rMove, sizeof(rMove), "arrows");
    else snprintf(rMove, sizeof(rMove), "%s %s %s %s", Input_KeyLabel(R[KA_UP]), Input_KeyLabel(R[KA_LEFT]), Input_KeyLabel(R[KA_DOWN]), Input_KeyLabel(R[KA_RIGHT]));
    char e[3][24]; /* the lone keyboard's extras, less any a binding took */
    for (int i = 0; i < 3; i++) snprintf(e[i], sizeof(e[i]), "%s", Input_AloneExtras(i == 0 ? BTN_SHOOT : i == 1 ? BTN_PASS : BTN_CHECK));
    int cols[5] = {96, 300, 440, 580, 730};
    static const char *const kHead[5] = {"", "Pad", "Keyboard, WASD side", "Keyboard, arrows side", "One keyboard: also"};
    int y = 124;
    for (int c = 0; c < 5; c++) Render_Text(kHead[c], cols[c], y, 10, kDim);
    const char *rows[4][5] = {
        {"Skate", "stick or d-pad", lMove, rMove, wasd && arrows ? "WASD or arrows" : "either side's"},
        {"Shoot (hold on a rink: slapshot)", "X or RT", l[0], r[0], e[0]},
        {"Pass, and faceoffs", "A", l[1], r[1], e[1]},
        {"Check, or switch skater", "B", l[2], r[2], e[2]},
    };
    for (int i = 0; i < 4; i++)
        for (int c = 0; c < 5; c++) Render_Text(rows[i][c], cols[c], y + 24 + i * 26, 10, c == 0 ? kGold : kText);
    y += 140;
    Render_Text("IN GOAL", 96, y, 20, kGold);
    static const char *const kGoalie[] = {
        "Move with the same keys or the stick, in front of your net.",
        "Hold Shoot: drop into the butterfly. You cover more net but move slower.",
        "Check: a poke check, for a skater who comes in close with the puck.",
        "Holding the puck after a save: Pass plays it out to a teammate; Shoot (or waiting) blows the whistle.",
    };
    for (unsigned i = 0; i < sizeof(kGoalie) / sizeof(kGoalie[0]); i++) Render_Text(kGoalie[i], 96, y + 30 + (int)i * 24, 10, kText);
    y += 140;
    Render_Text("Pause: Esc or Start.   Fullscreen: F11.   Change the keyboard keys in Settings.", 96, y, 10, kDim);
    if (dropIn) Render_Text("A free pad can join this game with A; a pad holding View for a second drops out.", 96, y + 22, 10, kDim);
    Item("Back", SCREEN_W / 2, 532, true);
}

void Screen_Results(const Game *g, const RenderInfo *ri, int sel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    int rivals = ri ? ri->rivals : 0;
    int winner = g->winner < 0 ? 0 : g->winner;
    const char *winName = winner == 0 ? Team_Crew()->name : (ri && ri->rivalName ? ri->rivalName : Team_Rival(rivals)->name);
    char title[64];
    snprintf(title, sizeof(title), "The %s win!", winName);
    Panel(150, 60, 660, 520);
    Crown(SCREEN_W / 2, 74, 3);
    Render_TextCentred(title, SCREEN_W / 2, 110, 40, Render_TeamGlow(winner, rivals)); /* a navy crew's title still reads */
    char score[64];
    snprintf(score, sizeof(score), "%s %d  -  %d %s", Team_Crew()->name, g->score[0], g->score[1], ri && ri->rivalName ? ri->rivalName : Team_Rival(rivals)->name);
    Render_TextCentred(score, SCREEN_W / 2, 164, 20, kText);
    if (g->winner >= 0 && g->period > g->setup.periods) Render_TextCentred("in sudden death", SCREEN_W / 2, 192, 10, kGold);
    int y = 226;
    Render_Text("Skater", 200, y, 10, kDim);
    Render_Text("Goals", 480, y, 10, kDim);
    Render_Text("Assists", 560, y, 10, kDim);
    Render_Text("Shots", 660, y, 10, kDim);
    for (int i = 0; i < SKATERS; i++) {
        int row = y + 24 + i * 24;
        const Skater *s = &g->sk[i];
        DrawRectangle(200, row + 2, 10, 10, Render_TeamColor(s->team, rivals));
        char name[64];
        snprintf(name, sizeof(name), "%s  (%s)", Render_SkaterNameIn(g, i, ri), Game_BuildName(s->build));
        Render_Text(name, 220, row, 10, s->player >= 0 ? Render_PlayerColor(s->player) : kText);
        char n[8];
        snprintf(n, sizeof(n), "%d", s->goals);
        Render_Text(n, 490, row, 10, kText);
        snprintf(n, sizeof(n), "%d", s->assists);
        Render_Text(n, 580, row, 10, kText);
        snprintf(n, sizeof(n), "%d", s->shots);
        Render_Text(n, 670, row, 10, kText);
    }
    if (g->gk[0].present || g->gk[1].present) {
        char sv[64];
        snprintf(sv, sizeof(sv), "Saves: %s %d, %s %d", Team_Crew()->goalie, g->gk[0].saves, Team_Rival(rivals)->goalie, g->gk[1].saves);
        Render_TextCentred(sv, SCREEN_W / 2, 492, 10, kDim);
    }
    if (ri && ri->pingMs >= 0) { /* online: the only way on is out */
        Item("Menu", SCREEN_W / 2, 530, true);
        return;
    }
    static const char *const kItems[RESULT_ITEMS] = {"Play again", "Menu"};
    for (int i = 0; i < RESULT_ITEMS; i++) Item(kItems[i], SCREEN_W / 2 - 120 + i * 240, 530, i == sel);
}

/* ------------------------------------------------------------ online and the rival crews */

/* Centred text wrapped to width; returns the y under it. */
static int Wrapped(const char *text, int cx, int y, int width, int size, Color c) {
    char line[160] = "";
    size_t len = 0;
    const char *p = text;
    while (*p) {
        size_t word = strcspn(p, " ");
        size_t wl = word < 100 ? word : 100;
        char tryLine[264];
        size_t tl = len;
        memcpy(tryLine, line, len);
        if (len) tryLine[tl++] = ' ';
        memcpy(tryLine + tl, p, wl);
        tl += wl;
        tryLine[tl] = '\0';
        if (len && (Render_TextWidth(tryLine, size) > width || tl >= sizeof(line))) {
            Render_TextCentred(line, cx, y, size, c);
            y += size + 8;
            memcpy(line, p, wl);
            len = wl;
            line[len] = '\0';
        } else if (tl < sizeof(line)) {
            memcpy(line, tryLine, tl + 1);
            len = tl;
        }
        p += word;
        while (*p == ' ') p++;
    }
    if (len) {
        Render_TextCentred(line, cx, y, size, c);
        y += size + 8;
    }
    return y;
}

static void Spinner(int cx, int y) {
    float t = (float)GetTime();
    for (int k = 0; k < 3; k++) {
        float phase = fmodf(t * 2.4f - k * 0.35f, 2.0f);
        float lift = phase < 1.0f ? sinf(phase * PI) * 6.0f : 0.0f;
        DrawEllipse(cx + (k - 1) * 22, y - (int)lift, 8, 5, (Color){20, 22, 34, 255});
        DrawEllipse(cx + (k - 1) * 22 - 2, y - (int)lift - 2, 3, 2, (Color){90, 96, 120, 255});
    }
}

static void CodeBoxes(const char *code, int len, int y, bool typing) {
    int box = 50, gap = 10, total = len * box + (len - 1) * gap, x0 = SCREEN_W / 2 - total / 2;
    int filled = code ? (int)strlen(code) : 0;
    for (int i = 0; i < len; i++) {
        int x = x0 + i * (box + gap);
        bool cursor = typing && i == filled && fmodf((float)GetTime(), 1.0f) < 0.6f;
        DrawRectangle(x, y, box, 60, (Color){8, 12, 30, 230});
        DrawRectangleLinesEx((Rectangle){(float)x, (float)y, (float)box, 60}, 2, cursor || (typing && i == filled) ? kGold : kPanelEdge);
        if (i < filled) {
            char ch[2] = {code[i], 0};
            Render_TextCentred(ch, x + box / 2, y + 12, 40, kText);
        }
    }
}

static void CodeGrid(int sel, int y) {
    const char *alpha = CODE_ALPHABET;
    int n = (int)strlen(alpha), cols = CODE_GRID_COLS, cw = 46, ch = 32, x0 = SCREEN_W / 2 - cols * cw / 2;
    for (int i = 0; i < n; i++) {
        int x = x0 + (i % cols) * cw, yy = y + (i / cols) * ch;
        if (i == sel) DrawRectangle(x + 3, yy + 2, cw - 6, ch - 4, (Color){250, 206, 84, 70});
        char c[2] = {alpha[i], 0};
        Render_TextCentred(c, x + cw / 2, yy + 7, 20, i == sel ? kGold : kDim);
    }
}

void Screen_Net(const NetView *v) {
    if (v->backdrop >= 0 && v->backdrop < VENUE_COUNT) MenuBackdrop(v->backdrop);
    else MenuScene(false);
    Title(v->title ? v->title : "ONLINE", 36);
    Panel(130, 100, 700, 470);
    int y = 124;
    for (int i = 0; i < v->lineCount && i < NETVIEW_LINES; i++) {
        if (!v->lines[i]) continue;
        Color c = v->error ? (i == 0 ? kRed : kText) : (i == 0 ? kGold : kText);
        y = Wrapped(v->lines[i], SCREEN_W / 2, y, 640, i == 0 ? 20 : 20, c) + (i == 0 ? 6 : 0);
    }
    if (v->lineCount > 0) y += 10;
    int rowX = 190, rowW = 580;
    for (int r = 0; r < v->rowCount && r < NETVIEW_ROWS; r++) {
        Row(v->rowLabel[r], v->rowValue[r], rowX, rowW, y, v->sel == r);
        y += 46;
    }
    if (v->code && v->codeLen > 0) {
        CodeBoxes(v->code, v->codeLen, y, v->typing);
        y += 76;
        if (v->typing) {
            CodeGrid(v->gridSel, y);
            y += ((int)strlen(CODE_ALPHABET) / CODE_GRID_COLS) * 32 + 10;
        }
    }
    int items = v->itemCount < NETVIEW_ITEMS ? v->itemCount : NETVIEW_ITEMS;
    if (items > 0) {
        int iy = y > 470 ? y : 470;
        if (iy > 520) iy = 520;
        for (int i = 0; i < items; i++) {
            int cx = SCREEN_W / 2 + (int)((i - (items - 1) / 2.0f) * 220);
            Item(v->items[i], cx, iy, v->sel == v->rowCount + i);
        }
    }
    if (v->status && v->status[0]) {
        int sy = 586;
        if (v->busy) {
            Spinner(SCREEN_W / 2 - Render_TextWidth(v->status, 20) / 2 - 50, sy + 10);
        }
        Render_TextCentred(v->status, SCREEN_W / 2 + (v->busy ? 20 : 0), sy, 20, v->error && !v->lineCount ? kRed : kDim);
    }
    Hint(v->hint ? v->hint : "Up/Down choose   A/Enter pick   B/Esc back");
}

/* A crew's name and its five kids, one line each in a block w wide: the
 * name and build, with the signature move's name against the right edge. */
static void CrewBlock(const CrewCard *c, int x, int y, int w, Color nameColour) {
    Render_Text(c->name, x, y, 20, nameColour);
    for (int k = 0; k < TEAM_SIZE; k++) {
        const CrewKid *kid = &c->kids[k];
        char line[64];
        snprintf(line, sizeof(line), "%s  (%s)", kid->name, Game_BuildName(kid->build));
        int ky = y + 32 + k * 26;
        Render_Text(line, x + 10, ky, 20, kText);
        if (kid->trait != TRAIT_NONE) {
            const char *move = Game_TraitName(kid->trait);
            Render_Text(move, x + w - Render_TextWidth(move, 10), ky + 6, 10, kGold);
        }
    }
}

void Screen_Crews(const CrewsView *v) {
    MenuScene(false);
    Title("RIVAL CREWS", 30);
    Render_TextCentred("Share your crew by code. Friends' crews can turn up in your Journey's final,", SCREEN_W / 2, 78, 10, kDim);
    Render_TextCentred("played by the computer the way their owner plays.", SCREEN_W / 2, 92, 10, kDim);

    Panel(30, 116, 440, 330);
    Render_Text("YOUR CREW", 50, 130, 20, kGold);
    if (v->mine) CrewBlock(v->mine, 50, 164, 400, kText);
    Render_Text(v->myStyle ? v->myStyle : "", 50, 334, 10, kDim);
    if (v->myCode && v->myCode[0]) {
        Render_Text("Code:", 50, 366, 20, kText);
        Render_Text(v->myCode, 130, 360, 30, kGold);
        Render_Text("Friends add your crew with this.", 50, 404, 10, kDim);
    } else {
        Render_Text("Not shared yet.", 50, 372, 20, kDim);
    }

    Panel(490, 116, 440, 330);
    Render_Text("FRIENDS' CREWS", 510, 130, 20, kGold);
    int friendBase = v->itemCount;
    if (v->friendCount == 0) {
        Render_Text("None yet. Add one with", 510, 180, 20, kDim);
        Render_Text("a friend's crew code.", 510, 206, 20, kDim);
    }
    for (int i = 0; i < v->friendCount && i < CREWS_VIEW_MAX; i++) {
        int y = 162 + i * 34;
        bool sel = v->sel == friendBase + i;
        if (sel) DrawTriangle((Vector2){500, (float)y + 2}, (Vector2){500, (float)y + 18}, (Vector2){510, (float)y + 10}, kGold);
        Render_Text(v->friends[i].name, 516, y, 20, sel ? kGold : kText);
        /* its play style under the name, cut to the panel */
        char words[96];
        snprintf(words, sizeof(words), "%s", v->removing == i ? "Remove this crew?  A yes, B no" : (v->friendStyle[i] ? v->friendStyle[i] : ""));
        while (words[0] && Render_TextWidth(words, 10) > 396) words[strlen(words) - 1] = '\0';
        Render_Text(words, 532, y + 21, 10, v->removing == i ? kRed : kDim);
    }

    int n = v->itemCount + 1;
    for (int i = 0; i < n; i++) {
        int cx = SCREEN_W * (i + 1) / (n + 1);
        const char *label = i < v->itemCount ? v->items[i] : "Back";
        int selIndex = i < v->itemCount ? i : v->itemCount + v->friendCount;
        Item(label, cx, 476, v->sel == selIndex);
    }
    if (v->status && v->status[0]) {
        if (v->busy) Spinner(SCREEN_W / 2 - Render_TextWidth(v->status, 20) / 2 - 50, 540);
        Render_TextCentred(v->status, SCREEN_W / 2 + (v->busy ? 20 : 0), 530, 20, v->error ? kRed : kDim);
    }
    Hint("Left/Right or Up/Down choose   A/Enter pick   B/Esc back");
}

/* ------------------------------------------------------------ single player (1.1) */

static const Color kBronze = {206, 132, 66, 255};
static const Color kSilver = {200, 208, 222, 255};

static Color MedalColour(int medal) {
    return medal == MEDAL_GOLD ? kGold : medal == MEDAL_SILVER ? kSilver : medal == MEDAL_BRONZE ? kBronze : (Color){70, 78, 110, 255};
}

static const char *MedalName(int medal) {
    static const char *const kNames[MEDAL_COUNT] = {"No medal", "Bronze", "Silver", "Gold"};
    return medal >= 0 && medal < MEDAL_COUNT ? kNames[medal] : "";
}

/* A medal on its ribbon; with none won, an empty ring. r is the disc's radius. */
static void MedalIcon(int cx, int cy, int r, int medal) {
    if (medal == MEDAL_NONE) {
        DrawCircleLines(cx, cy, (float)r, (Color){90, 100, 140, 255});
        DrawCircleLines(cx, cy, (float)r - 1, (Color){90, 100, 140, 160});
        return;
    }
    Color c = MedalColour(medal);
    float fr = (float)r;
    DrawLineEx((Vector2){cx - fr * 0.9f, cy - fr * 2.1f}, (Vector2){cx - fr * 0.15f, cy - fr * 0.6f}, fr * 0.7f, (Color){200, 54, 66, 255});
    DrawLineEx((Vector2){cx + fr * 0.9f, cy - fr * 2.1f}, (Vector2){cx + fr * 0.15f, cy - fr * 0.6f}, fr * 0.7f, (Color){46, 84, 196, 255});
    DrawCircle(cx, cy, fr, (Color){(unsigned char)(c.r * 0.62f), (unsigned char)(c.g * 0.62f), (unsigned char)(c.b * 0.62f), 255});
    DrawCircle(cx, cy, fr - 2.0f, c);
    DrawCircle(cx, cy, fr * 0.55f, (Color){(unsigned char)(c.r * 0.85f), (unsigned char)(c.g * 0.85f), (unsigned char)(c.b * 0.85f), 255});
    DrawCircle(cx - (int)(fr * 0.35f), cy - (int)(fr * 0.35f), fr * 0.2f, (Color){255, 255, 255, 120});
}

static void Upper(const char *in, char *out, size_t size) {
    size_t n = 0;
    for (; in && in[n] && n + 1 < size; n++) out[n] = (in[n] >= 'a' && in[n] <= 'z') ? (char)(in[n] - 32) : in[n];
    out[n] = '\0';
}

/* "1st", "2nd", "3rd", "4th" ... */
static const char *Ordinal(int n) {
    static char buf[8];
    const char *suffix = (n % 100 >= 11 && n % 100 <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
    snprintf(buf, sizeof(buf), "%d%s", n, suffix);
    return buf;
}

static const char *LevelName(int level) { return DiffName(level); }

/* ------------------------------------------------------------ something new */

void Screen_News(const NewsLines *n, const Profile *p) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 190});
    int firstGear = -1;
    for (int i = 0; n && i < n->count; i++) if (n->item[i] >= 0) { firstGear = n->item[i]; break; }
    bool preview = firstGear >= 0 && p;
    int panelX = preview ? 90 : 180, panelW = preview ? 780 : 600;
    Panel(panelX, 110, panelW, 400);
    TitleOn("SOMETHING NEW!", 132);
    int textCx = preview ? panelX + 260 : SCREEN_W / 2;
    int y = 200, more = n ? n->more : 0;
    bool big = n && n->count <= 3; /* a busy game's news goes in the small letters */
    for (int i = 0; n && i < n->count; i++) {
        if (y > 400) { more += n->count - i; break; } /* the rest wait on the board and in the scrapbook */
        bool gear = n->item[i] >= 0;
        y = Wrapped(n->line[i], textCx, y, preview ? 460 : 540, gear && big ? 20 : 10, gear ? kGold : kText) + 6;
    }
    if (more > 0) {
        char line[80];
        snprintf(line, sizeof(line), "and %d more: see the notice board and the scrapbook", more);
        Render_TextCentred(line, textCx, y + 4, 10, kDim);
    }
    if (preview) {
        const GearItem *it = Gear_Item(firstGear);
        int kid = 0;
        DrawRectangle(panelX + 540, 186, 210, 270, (Color){8, 12, 30, 200});
        Render_KidPreview(p, kid, firstGear, panelX + 645, 378, 3, (float)GetTime());
        if (it) Render_TextCentred(it->name, panelX + 645, 424, 10, kGold);
        if (it && it->slot == GEAR_JERSEY) Render_TextCentred("for the whole crew", panelX + 645, 438, 10, kText);
    }
    Item("On we go", SCREEN_W / 2, 470, true);
    Hint("Wear new gear in the locker room");
}

/* ------------------------------------------------------------ skills drills */

void Screen_Drills(const DrillsView *v, int sel, int col) {
    MenuScene(false);
    Title("SKILLS DRILLS", 30);
    Render_TextCentred("Practise on your own: win a medal, then beat your best.", SCREEN_W / 2, 78, 10, kGold);
    Panel(90, 104, 780, 404);
    for (int d = 1; d < DRILL_COUNT; d++) {
        int i = d - 1, y = 118 + i * 78;
        bool on = sel == i;
        if (on) DrawRectangle(96, y - 6, 768, 70, (Color){250, 206, 84, 26});
        long best = v->best[d];
        int medal = best > 0 ? Game_DrillMedal(d, best) : MEDAL_NONE;
        MedalIcon(134, y + 34, 15, medal);
        Render_Text(Game_DrillName(d), 172, y + 6, 20, on ? kGold : kText);
        Render_Text(Game_VenueName(Game_DrillVenue(d)), 172, y + 34, 10, kDim);
        char line[64];
        if (best > 0) snprintf(line, sizeof(line), "Best %ld", best);
        else snprintf(line, sizeof(line), "Not tried yet");
        Render_Text(line, 420, y + 6, 20, best > 0 ? kText : kDim);
        int next = medal + 1;
        if (next <= MEDAL_GOLD) snprintf(line, sizeof(line), "%s at %ld", MedalName(next), Game_DrillTarget(d, next));
        else snprintf(line, sizeof(line), "Gold. Nothing beats it.");
        Render_Text(line, 420, y + 34, 10, next <= MEDAL_GOLD ? MedalColour(next) : kGold);
        Color c0 = on && col == 0 ? kGold : kDim, c1 = on && col == 1 ? kGold : kDim;
        Render_Text("Play", 668, y + 14, 20, c0);
        Render_Text("Lesson", 748, y + 14, 20, c1);
        if (on) {
            int ux = col == 0 ? 668 : 748, uw = Render_TextWidth(col == 0 ? "Play" : "Lesson", 20);
            DrawRectangle(ux, y + 38, uw, 2, kGold);
        }
        if (!v->lessonSeen[d]) Render_Text("new", 806, y + 44, 10, kGreen);
    }
    Item("Back", SCREEN_W / 2, 528, sel == DRILLS_ROWS - 1);
    Hint("Up/Down choose   Left/Right: play or the lesson   A/Enter pick   B/Esc back");
}

/* The lesson's lines for a drill, with the player's own keys. */
static int LessonLines(int drill, const KeyNames *k, char out[6][160]) {
    int n = 0;
    switch (drill) {
        case DRILL_CANS:
            snprintf(out[n++], 160, "Tin cans sit on the net. Knock them off before the clock runs out.");
            snprintf(out[n++], 160, "SHOOT with %s. The puck goes where your stick points: push toward the can you want as you shoot.", k->shoot);
            snprintf(out[n++], 160, "Up close is surer; far out is quicker.");
            snprintf(out[n++], 160, "Cans in a row score more. Clear a rack for a bonus and a new rack.");
            snprintf(out[n++], 160, "Spare pucks wait on the ice: skate over one to pick it up.");
            break;
        case DRILL_SLALOM:
            snprintf(out[n++], 160, "Carry the puck through each pair of boots, in order, then score.");
            snprintf(out[n++], 160, "SKATE with %s. Push hard against the way you're going to dig in and stop.", k->move);
            snprintf(out[n++], 160, "Only the lit pair counts, and only with the puck on your stick.");
            snprintf(out[n++], 160, "Knock a boot over and it costs two seconds. The quicker, the more points.");
            break;
        case DRILL_KEEPAWAY:
            snprintf(out[n++], 160, "Three kids want the puck. Keep it away from them as long as you can.");
            snprintf(out[n++], 160, "Every second it's on your stick scores. They speed up as the clock runs.");
            snprintf(out[n++], 160, "Lost it? CHECK with %s right next to the kid who has it to knock it loose.", k->check);
            snprintf(out[n++], 160, "Skate hard into them for a body check.");
            break;
        case DRILL_ONETIMER:
            snprintf(out[n++], 160, "Skate into the lit circle and your friend passes you the puck.");
            snprintf(out[n++], 160, "Press SHOOT (%s) just before the pass reaches you: a one-timer, straight off the pass.", k->shoot);
            snprintf(out[n++], 160, "It's in before the goalie can get across.");
            snprintf(out[n++], 160, "One-timer goals score big, and more for each in a row.");
            break;
        case DRILL_FACEOFF:
            snprintf(out[n++], 160, "Ten faceoffs against a centre who gets quicker every time.");
            snprintf(out[n++], 160, "Watch the puck: press PASS (%s) the moment it drops.", k->pass);
            snprintf(out[n++], 160, "Go too early and you're locked out. The quicker you go, the more points.");
            break;
        default: break;
    }
    return n;
}

void Screen_Lesson(int drill, const KeyNames *k, int sel) {
    MenuBackdrop(Game_DrillVenue(drill));
    char title[32];
    Upper(Game_DrillName(drill), title, sizeof(title));
    Title(title, 36);
    Render_TextCentred("THE LESSON", SCREEN_W / 2, 84, 10, kGold);
    Panel(130, 110, 700, 340);
    char lines[6][160];
    int n = LessonLines(drill, k, lines);
    int y = 136;
    for (int i = 0; i < n; i++) y = Wrapped(lines[i], SCREEN_W / 2, y, 640, 20, i == 0 ? kGold : kText) + 8;
    char targets[96];
    snprintf(targets, sizeof(targets), "Bronze %ld     Silver %ld     Gold %ld", Game_DrillTarget(drill, MEDAL_BRONZE), Game_DrillTarget(drill, MEDAL_SILVER),
             Game_DrillTarget(drill, MEDAL_GOLD));
    Render_TextCentred(targets, SCREEN_W / 2, 420, 10, kDim);
    Item("Go!", SCREEN_W / 2 - 110, 480, sel == 0);
    Item("Back", SCREEN_W / 2 + 110, 480, sel == 1);
    Hint("Left/Right choose   A/Enter pick   B/Esc back");
}

const char *Screen_DrillHint(int drill, const KeyNames *k) {
    static char buf[96];
    switch (drill) {
        case DRILL_CANS: snprintf(buf, sizeof(buf), "Push toward a can and press %s", k->shoot); break;
        case DRILL_SLALOM: snprintf(buf, sizeof(buf), "Carry the puck through the lit boots, then score"); break;
        case DRILL_KEEPAWAY: snprintf(buf, sizeof(buf), "Keep moving! %s right next to them knocks it loose", k->check); break;
        case DRILL_ONETIMER: snprintf(buf, sizeof(buf), "Into the circle, then %s just before the pass arrives", k->shoot); break;
        case DRILL_FACEOFF: snprintf(buf, sizeof(buf), "Press %s the moment the puck drops", k->pass); break;
        default: buf[0] = '\0'; break;
    }
    return buf;
}

/* Tenths of a second from ticks: "21.4". */
static void Seconds(char *out, size_t size, long ticks) {
    if (ticks < 0) ticks = 0;
    long tenths = (ticks * 10 + TICK_HZ / 2) / TICK_HZ;
    snprintf(out, size, "%ld.%ld", tenths / 10, tenths % 10);
}

void Screen_DrillResult(const Game *g, const RunScore *rs, long best, int sel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 215}); /* the medal banner underneath stays out of the way */
    Panel(200, 86, 560, 452);
    int d = g->setup.drill, medal = g->drill.medal;
    char line[96];
    Upper(Game_DrillName(d), line, sizeof(line));
    TitleOn(line, 104);
    MedalIcon(SCREEN_W / 2, 206, 28, medal);
    Render_TextCentred(medal == MEDAL_NONE ? "No medal this time" : medal == MEDAL_GOLD ? "GOLD!" : MedalName(medal), SCREEN_W / 2, 246, 20,
                       medal == MEDAL_NONE ? kDim : MedalColour(medal));
    snprintf(line, sizeof(line), "%ld points", (long)g->drill.points);
    Render_TextCentred(line, SCREEN_W / 2, 276, 40, kGold);
    char t[16], pen[16];
    switch (d) {
        case DRILL_CANS: snprintf(line, sizeof(line), "%d cans   best run %d", g->drill.count, g->drill.bestStreak); break;
        case DRILL_SLALOM:
            Seconds(t, sizeof(t), (long)g->drill.clock + g->drill.penalty);
            Seconds(pen, sizeof(pen), g->drill.penalty);
            if (g->drill.finished) snprintf(line, sizeof(line), "Time %s s   (boots +%s s)", t, pen);
            else snprintf(line, sizeof(line), "Out of time: %d of 5 gates", g->drill.count);
            break;
        case DRILL_KEEPAWAY:
            Seconds(t, sizeof(t), g->drill.held);
            snprintf(line, sizeof(line), "You kept it %s seconds", t);
            break;
        case DRILL_ONETIMER: snprintf(line, sizeof(line), "%d one-timer goal%s from %d passes", g->drill.count, g->drill.count == 1 ? "" : "s", g->drill.tries); break;
        case DRILL_FACEOFF: snprintf(line, sizeof(line), "Won %d of %d faceoffs", g->drill.count, g->drill.tries); break;
        default: line[0] = '\0'; break;
    }
    Render_TextCentred(line, SCREEN_W / 2, 330, 20, kText);
    if (medal < MEDAL_GOLD) snprintf(line, sizeof(line), "%s at %ld points", MedalName(medal + 1), Game_DrillTarget(d, medal + 1));
    else snprintf(line, sizeof(line), "Nothing beats gold.");
    Render_TextCentred(line, SCREEN_W / 2, 362, 10, medal < MEDAL_GOLD ? MedalColour(medal + 1) : kGold);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 390, 20, kGold);
    } else if (best > 0) {
        snprintf(line, sizeof(line), "Your best: %ld", best);
        Render_TextCentred(line, SCREEN_W / 2, 390, 20, kDim);
    }
    if (rs && rs->toast[0]) {
        snprintf(line, sizeof(line), "Trophy: %s", rs->toast);
        Render_TextCentred(line, SCREEN_W / 2, 422, 10, kGreen);
    }
    static const char *const kItems[DRILL_RESULT_ITEMS] = {"Again", "Drills", "Menu"};
    for (int i = 0; i < DRILL_RESULT_ITEMS; i++) Item(kItems[i], SCREEN_W / 2 - 170 + i * 170, 480, i == sel);
}

/* ------------------------------------------------------------ in goal */

void Screen_KeeperSetup(int sel, const Settings *s, const KeyNames *k) {
    MenuBackdrop(s->keeperVenue);
    Title("IN GOAL", 40);
    Render_TextCentred("The town's kids skate in one at a time. Stop as many as you can.", SCREEN_W / 2, 100, 10, kGold);
    Render_TextCentred("Three goals and you're out. They get sharper the longer you last.", SCREEN_W / 2, 118, 10, kDim);
    int x = 230, w = 500;
    Panel(x - 30, 160, w + 60, 280);
    char line[128];
    snprintf(line, sizeof(line), "Move: %s", k->move);
    Render_TextCentred(line, SCREEN_W / 2, 182, 10, kText);
    snprintf(line, sizeof(line), "Hold %s: drop into the butterfly (more net, less speed)", k->shoot);
    Render_TextCentred(line, SCREEN_W / 2, 202, 10, kText);
    snprintf(line, sizeof(line), "%s: poke the puck off a shooter who comes too close", k->check);
    Render_TextCentred(line, SCREEN_W / 2, 222, 10, kText);
    Row("Where", Game_VenueName(s->keeperVenue), x, w, 284, sel == 0);
    Item("Start", SCREEN_W / 2, 364, sel == 1);
    Hint("Left/Right change   A/Enter start   B/Esc back");
}

void Screen_KeeperResult(const Game *g, const RunScore *rs, int sel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    Panel(200, 110, 560, 380);
    TitleOn("IN GOAL", 134);
    int saves = Game_KeeperSaves(g);
    char line[96];
    snprintf(line, sizeof(line), "%d stopped", saves);
    Render_TextCentred(line, SCREEN_W / 2, 196, 40, kGold);
    snprintf(line, sizeof(line), "%d shooters   %d goals against", g->soAttempts, g->score[0]);
    Render_TextCentred(line, SCREEN_W / 2, 256, 20, kText);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 296, 20, kGold);
    }
    if (rs && rs->toast[0]) {
        snprintf(line, sizeof(line), "Trophy: %s", rs->toast);
        Render_TextCentred(line, SCREEN_W / 2, 332, 10, kGreen);
    }
    Item("Again", SCREEN_W / 2 - 120, 420, sel == 0);
    Item("Menu", SCREEN_W / 2 + 120, 420, sel == 1);
}

/* A dark band across the screen, so a row of choices reads over ice and boards. */
static void ItemBand(int y) {
    DrawRectangle(0, y - 12, SCREEN_W, 44, (Color){6, 10, 30, 200});
    DrawRectangle(0, y - 12, SCREEN_W, 1, (Color){150, 190, 240, 120});
    DrawRectangle(0, y + 31, SCREEN_W, 1, (Color){150, 190, 240, 120});
}

/* ------------------------------------------------------------ the winter season */

static const char *VenueWords(int venue) {
    return venue == VENUE_POND ? "on the pond" : venue == VENUE_ARENA ? "in the arena" : "at the town rink";
}

/* The table: place, team, games, wins, losses, sudden-death losses, points. */
static void SeasonTable(const Season *s, int x, int y, bool playoffLine) {
    int order[SEASON_TEAMS];
    Season_Order(s, order);
    static const char *const kHead[] = {"Team", "GP", "W", "L", "SDL", "PTS"};
    int cols[] = {x + 34, x + 230, x + 270, x + 306, x + 342, x + 388};
    for (int c = 0; c < 6; c++) Render_Text(kHead[c], cols[c], y, 10, kDim);
    for (int r = 0; r < SEASON_TEAMS; r++) {
        int t = order[r], yy = y + 22 + r * 30;
        const SeasonRow *row = &s->table[t];
        bool you = t == 0;
        if (you) DrawRectangle(x - 4, yy - 5, 430, 26, (Color){250, 206, 84, 34});
        Color c = you ? kGold : kText;
        char n[16];
        snprintf(n, sizeof(n), "%d", r + 1);
        Render_Text(n, x + 6, yy, 20, kDim);
        Color tc = t == 0 ? Render_TeamColor(0, 0) : Render_TeamColor(1, t - 1);
        DrawRectangle(cols[0], yy + 4, 10, 10, tc);
        const char *name = Season_TeamName(t);
        bool fits = Render_TextWidth(name, 20) <= cols[1] - cols[0] - 24;
        Render_Text(name, cols[0] + 16, fits ? yy : yy + 5, fits ? 20 : 10, c);
        int v[5] = {row->played, row->wins, row->losses, row->sdLosses, row->points};
        for (int k = 0; k < 5; k++) {
            snprintf(n, sizeof(n), "%d", v[k]);
            Render_Text(n, cols[k + 1], yy, 20, k == 4 ? c : kText);
        }
        if (playoffLine && r == SEASON_PLAYOFF_TEAMS - 1)
            for (int dx = 0; dx < 420; dx += 12) DrawRectangle(x + dx, yy + 23, 6, 2, (Color){120, 230, 150, 160});
    }
}

static void SeasonLeaders(const Season *s, int x, int y, int max) {
    int team[8], kid[8];
    int n = Season_Leaders(s, team, kid, max < 8 ? max : 8);
    for (int i = 0; i < n; i++) /* best first: the first without a point ends the list */
        if (s->line[team[i]][kid[i]].goals + s->line[team[i]][kid[i]].assists == 0) { n = i; break; }
    Render_Text("SCORING LEADERS", x, y, 10, kDim);
    Render_Text("G", x + 300, y, 10, kDim);
    Render_Text("A", x + 330, y, 10, kDim);
    Render_Text("P", x + 360, y, 10, kDim);
    for (int i = 0; i < n; i++) {
        int yy = y + 20 + i * 22;
        const SeasonLine *l = &s->line[team[i]][kid[i]];
        char name[48];
        snprintf(name, sizeof(name), "%s (%s)", Season_KidName(team[i], kid[i]), Season_TeamName(team[i]));
        Render_Text(name, x, yy, 10, team[i] == 0 ? kGold : kText);
        char n2[8];
        snprintf(n2, sizeof(n2), "%d", l->goals);
        Render_Text(n2, x + 300, yy, 10, kText);
        snprintf(n2, sizeof(n2), "%d", l->assists);
        Render_Text(n2, x + 330, yy, 10, kText);
        snprintf(n2, sizeof(n2), "%d", l->goals + l->assists);
        Render_Text(n2, x + 360, yy, 10, kGold);
    }
    if (n == 0) Render_Text("Nobody has scored yet.", x, y + 20, 10, kDim);
}

void Screen_SeasonHub(const Season *s, bool have, int sel, int diff, bool confirmNew, int periodMinutes) {
    bool running = have && s->active && !s->finished;
    int opp = 0, venue = VENUE_RINK;
    if (running && !Season_Next(s, &opp, &venue)) running = false;
    MenuBackdrop(running ? venue : VENUE_RINK);
    Title("WINTER SEASON", 28);
    if (!running) {
        Panel(160, 100, 640, 360);
        static const char *const kAbout[] = {
            "Ten weeks in the town league: every team twice,",
            "three games a week, and you play one of them.",
            "",
            "A win is two points; a loss in sudden death still gets one.",
            "Two weeks are outdoors on the pond. The top four go to",
            "the playoffs in the arena: a semifinal, then the final.",
        };
        for (unsigned k = 0; k < sizeof(kAbout) / sizeof(kAbout[0]); k++) Render_TextCentred(kAbout[k], SCREEN_W / 2, 124 + (int)k * 28, 10, kText);
        if (have && s->finished) {
            char line[96];
            int place = Season_Place(s, 0);
            if (s->champion) snprintf(line, sizeof(line), "Last winter: champions! %d points", s->points);
            else if (s->madePlayoffs) snprintf(line, sizeof(line), "Last winter: out in the playoffs, %d points", s->points);
            else snprintf(line, sizeof(line), "Last winter: %s place, %d points", Ordinal(place), s->points);
            Render_TextCentred(line, SCREEN_W / 2, 296, 10, kGold);
        }
        Item("Start a season", SCREEN_W / 2, 332, sel == 0);
        Row("Town teams", DiffName(diff), 300, 360, 376, sel == 1);
        Item("Back", SCREEN_W / 2, 420, sel == 2);
        PeriodNote(periodMinutes);
        Hint("Up/Down choose   Left/Right change   A/Enter pick   B/Esc back");
        return;
    }
    char line[96];
    snprintf(line, sizeof(line), "%s: the %s %s", Season_StageName(s), Season_TeamName(opp), VenueWords(venue));
    Render_TextCentred(line, SCREEN_W / 2, 76, 20, kGold);
    Panel(30, 108, 460, 236);
    SeasonTable(s, 46, 120, s->stage == SEASON_REGULAR);
    Panel(510, 108, 420, 236);
    Render_Text("NEXT", 526, 120, 10, kDim);
    Render_Text(Season_TeamName(opp), 526, 140, 20, kGold);
    int place = Season_Place(s, opp);
    snprintf(line, sizeof(line), "%s in the table, %d points", Ordinal(place), s->table[opp].points);
    Render_Text(line, 526, 168, 10, kText);
    int form = opp >= 0 && opp < SEASON_TEAMS ? s->form[opp] : 0;
    const char *formWords = form >= 2 ? "Flying this winter: they'll be sharp" : form == 1 ? "In good form" : form == -1 ? "Not at their best" : form <= -2 ? "Struggling this winter" : "";
    Render_Text(formWords, 526, 186, 10, form > 0 ? kRed : kGreen);
    const TeamStyle *t = Team_Rival(opp - 1);
    for (int k = 0; k < TEAM_SIZE; k++) {
        snprintf(line, sizeof(line), "%s%s%s", t->kids[k], t->traits[k] ? ", " : "", Game_TraitName(t->traits[k]));
        Render_Text(line, 526, 206 + k * 18, 10, kDim); /* five kids */
    }
    snprintf(line, sizeof(line), "Your season: %d points so far", s->points);
    Render_Text(line, 526, 300, 10, kText);
    snprintf(line, sizeof(line), "Town teams: %s", DiffName(s->difficulty));
    Render_Text(line, 526, 318, 10, kDim);
    Panel(30, 356, 900, 156);
    SeasonLeaders(s, 46, 368, 5);
    /* this week's other games, once played */
    int last = s->stage == SEASON_REGULAR ? s->week - 1 : SEASON_WEEKS - 1;
    if (last >= 0 && s->stage == SEASON_REGULAR) {
        Render_Text("LAST WEEK", 520, 368, 10, kDim);
        int row = 0;
        for (int gi = 0; gi < SEASON_PER_WEEK; gi++) {
            const SeasonGame *sg = &s->games[last][gi];
            if (!sg->played) continue;
            snprintf(line, sizeof(line), "%s %d - %d %s%s", Season_TeamName(sg->home), sg->homeGoals, sg->awayGoals, Season_TeamName(sg->away), sg->suddenDeath ? " (SD)" : "");
            Render_Text(line, 520, 388 + row * 22, 10, sg->home == 0 || sg->away == 0 ? kGold : kText);
            row++;
        }
    }
    if (confirmNew) {
        ItemBand(546);
        Render_TextCentred("Start over? This season will be lost.", SCREEN_W / 2, 524, 20, kRed);
        Item("Yes, start over", SCREEN_W / 2 - 150, 552, sel == 0);
        Item("No", SCREEN_W / 2 + 150, 552, sel != 0);
    } else {
        ItemBand(546);
        static const char *const kItems[SEASON_HUB_ITEMS] = {"Play", "New season", "Back"};
        for (int i = 0; i < SEASON_HUB_ITEMS; i++) Item(kItems[i], SCREEN_W / 2 - 260 + i * 260, 546, i == sel);
    }
    PeriodNote(periodMinutes);
    Hint("Left/Right choose   A/Enter pick   B/Esc back");
}

void Screen_SeasonResult(const Season *s, const SeasonResult *r, const Game *g, const RenderInfo *ri) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 170});
    Panel(150, 80, 660, 470);
    TitleOn(r->won ? "A WIN!" : r->suddenDeath ? "LOST IN SUDDEN DEATH" : "A LOSS", 100);
    char line[128];
    snprintf(line, sizeof(line), "%s %d  -  %d %s", Team_Crew()->name, g->score[0], g->score[1], Team_Rival(ri ? ri->rivals : 0)->name);
    Render_TextCentred(line, SCREEN_W / 2, 158, 20, kText);
    snprintf(line, sizeof(line), "+%ld points   (%d this season)", r->points, s->points);
    Render_TextCentred(line, SCREEN_W / 2, 190, 20, kGold);
    const char *news = NULL;
    Color nc = kGreen;
    if (r->champion) news = "Champions of the town league!";
    else if (r->madePlayoffs) news = "You're in the playoffs!";
    else if (r->missedPlayoffs) { news = "You missed the playoffs."; nc = kRed; }
    else if (r->out) { news = "Knocked out. The season is over."; nc = kRed; }
    if (news) Render_TextCentred(news, SCREEN_W / 2, 226, 20, nc);
    else {
        snprintf(line, sizeof(line), "Now %s in the table", Ordinal(Season_Place(s, 0)));
        Render_TextCentred(line, SCREEN_W / 2, 226, 20, kText);
    }
    SeasonTable(s, 270, 266, s->stage == SEASON_REGULAR);
    Item("Continue", SCREEN_W / 2, 500, true);
}

void Screen_SeasonEnd(const Season *s, const RunScore *rs) {
    MenuBackdrop(s->champion ? VENUE_ARENA : VENUE_RINK);
    Panel(140, 70, 680, 500);
    char line[96];
    if (s->champion) {
        Crown(SCREEN_W / 2, 92, 5);
        TitleOn("TOWN CHAMPIONS!", 146);
        Render_TextCentred("The best team in town this winter.", SCREEN_W / 2, 196, 20, kGold);
    } else {
        Title("THE SEASON IS OVER", 104);
        bool inFinal = s->final.home == 0 || s->final.away == 0;
        if (!s->madePlayoffs) snprintf(line, sizeof(line), "You finished %s: the top four went on.", Ordinal(Season_Place(s, 0)));
        else if (inFinal) snprintf(line, sizeof(line), "You made it to the final.");
        else snprintf(line, sizeof(line), "Out in the semifinal.");
        Render_TextCentred(line, SCREEN_W / 2, 164, 20, kText);
        if (s->winner > 0) {
            snprintf(line, sizeof(line), "The %s won it all.", Season_TeamName(s->winner));
            Render_TextCentred(line, SCREEN_W / 2, 196, 10, kDim);
        }
    }
    SeasonTable(s, 270, 236, false);
    snprintf(line, sizeof(line), "%d points", s->points);
    Render_TextCentred(line, SCREEN_W / 2, 446, 20, kGold);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 476, 10, kGold);
    }
    Item("Menu", SCREEN_W / 2, 516, true);
}

/* ------------------------------------------------------------ king of the pond */

/* The ladder: rungs from the bottom of the panel up, the crew's flag on the
 * one it stands on, the next one lit. */
static void LadderArt(int x, int y, int h, int wins) {
    int rungs = 8, first = wins > 4 ? wins - 4 : 0;
    Color rail = {150, 110, 70, 255}, rung = {186, 140, 90, 255};
    DrawRectangle(x, y, 8, h, rail);
    DrawRectangle(x + 120, y, 8, h, rail);
    int gap = h / rungs;
    for (int i = 0; i < rungs; i++) {
        int n = first + i + 1; /* rung number */
        int ry = y + h - gap / 2 - i * gap;
        bool next = n == wins + 1, done = n <= wins;
        DrawRectangle(x + 8, ry, 112, 6, next ? kGold : done ? rung : (Color){90, 70, 50, 255});
        char num[12];
        snprintf(num, sizeof(num), "%d", n);
        Render_Text(num, x - 34, ry - 4, 10, next ? kGold : done ? kText : kDim);
        if (n == wins && wins > 0) {
            Color fl = Render_TeamColor(0, 0);
            DrawRectangle(x + 140, ry - 26, 3, 30, kText);
            DrawTriangle((Vector2){(float)x + 143, (float)ry - 26}, (Vector2){(float)x + 143, (float)ry - 12}, (Vector2){(float)x + 165, (float)ry - 19}, fl);
        }
    }
    if (wins == 0) Render_Text("Start at the bottom", x + 140, y + h - 20, 10, kDim);
}

void Screen_LadderHub(const Ladder *l, bool have, const LadderFoe *next, int sel, bool confirmNew) {
    MenuScene(false);
    Title("KING OF THE POND", 44);
    Crown(SCREEN_W / 2, 6, 2);
    bool running = have && l->active && next;
    if (!running) {
        Panel(160, 110, 640, 330);
        static const char *const kAbout[] = {
            "Winners stay on. Your crew holds the pond and challenger",
            "after challenger steps on: first to three goals.",
            "",
            "Every win brings a tougher crew: the town's teams first,",
            "then all-star crews of the best kids in town. The weather",
            "turns now and then. One loss, and the run is over.",
        };
        for (unsigned k = 0; k < sizeof(kAbout) / sizeof(kAbout[0]); k++) Render_TextCentred(kAbout[k], SCREEN_W / 2, 136 + (int)k * 28, 10, kText);
        char line[96];
        if (have && l->over) {
            snprintf(line, sizeof(line), "Your last run: %d in a row, %d points", l->wins, l->points);
            Render_TextCentred(line, SCREEN_W / 2, 330, 10, kGold);
        }
        snprintf(line, sizeof(line), "Your best: %d in a row", have ? l->best : 0);
        Render_TextCentred(line, SCREEN_W / 2, 344, 10, kDim);
        Item("Take the ice", SCREEN_W / 2, 378, sel == 0);
        Item("Back", SCREEN_W / 2, 414, sel != 0);
        Hint("A/Enter pick   B/Esc back");
        return;
    }
    Panel(40, 92, 300, 420);
    LadderArt(110, 112, 380, l->wins);
    Panel(360, 92, 560, 420);
    char line[96];
    snprintf(line, sizeof(line), "RUNG %d: THE NEXT CHALLENGER", l->wins + 1);
    Render_Text(line, 380, 108, 10, kDim);
    Render_Text(next->name, 380, 128, 30, kGold);
    snprintf(line, sizeof(line), "First to %d   %s", LADDER_GOALS, LevelName(next->level));
    Render_Text(line, 380, 166, 20, kText);
    for (int k = 0; k < TEAM_SIZE; k++) {
        snprintf(line, sizeof(line), "%s  (%s)%s%s", next->kid[k], Game_BuildName(next->build[k]), next->trait[k] ? "  " : "", Game_TraitName(next->trait[k]));
        Render_Text(line, 380, 204 + k * 20, 10, kText); /* five kids */
    }
    int y = 306;
    if (next->lean.check >= 12) { Render_Text("They hit hard.", 380, y, 10, kRed); y += 18; }
    if (next->lean.shoot >= 12) { Render_Text("They shoot from anywhere.", 380, y, 10, kRed); y += 18; }
    if (next->twist != TWIST_NONE) {
        snprintf(line, sizeof(line), "The weather: %s", Game_TwistName(next->twist));
        Render_Text(line, 380, y, 10, kGold);
        y += 18;
    }
    snprintf(line, sizeof(line), "%d in a row   %d points", l->wins, l->points);
    Render_Text(line, 380, 420, 20, kText);
    snprintf(line, sizeof(line), "Your best: %d in a row", l->best);
    Render_Text(line, 380, 452, 10, kDim);
    if (confirmNew) {
        ItemBand(552);
        Render_TextCentred("Start over? This run will end.", SCREEN_W / 2, 526, 20, kRed);
        Item("Yes, start over", SCREEN_W / 2 - 150, 556, sel == 0);
        Item("No", SCREEN_W / 2 + 150, 556, sel != 0);
    } else {
        ItemBand(552);
        static const char *const kItems[LADDER_HUB_ITEMS] = {"Play", "Start over", "Back"};
        for (int i = 0; i < LADDER_HUB_ITEMS; i++) Item(kItems[i], SCREEN_W / 2 - 260 + i * 260, 552, i == sel);
    }
    Hint("Left/Right choose   A/Enter pick   B/Esc back");
}

void Screen_LadderResult(const Ladder *l, const LadderResult *r, const Game *g, const RenderInfo *ri) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 160});
    Panel(180, 110, 600, 380);
    if (r->won) Crown(SCREEN_W / 2, 124, 3);
    TitleOn(r->won ? "STILL KING!" : "KNOCKED OFF", 160);
    char line[96];
    snprintf(line, sizeof(line), "%s %d  -  %d %s", Team_Crew()->name, g->score[0], g->score[1], ri && ri->rivalName ? ri->rivalName : "the challengers");
    Render_TextCentred(line, SCREEN_W / 2, 216, 20, kText);
    if (r->won) {
        snprintf(line, sizeof(line), "+%ld points", r->points);
        Render_TextCentred(line, SCREEN_W / 2, 256, 20, kGold);
        snprintf(line, sizeof(line), "%d in a row", r->wins);
        Render_TextCentred(line, SCREEN_W / 2, 292, 40, kGold);
    } else {
        snprintf(line, sizeof(line), "Your run: %d in a row, %d points", l->wins, l->points);
        Render_TextCentred(line, SCREEN_W / 2, 262, 20, kGold);
    }
    Item("Continue", SCREEN_W / 2, 420, true);
}

void Screen_LadderEnd(const Ladder *l, const RunScore *rs) {
    MenuScene(false);
    Panel(180, 110, 600, 380);
    TitleOn("THE RUN IS OVER", 134);
    char line[96];
    snprintf(line, sizeof(line), "%d in a row", l->wins);
    Render_TextCentred(line, SCREEN_W / 2, 196, 40, kGold);
    snprintf(line, sizeof(line), "%d points   your best: %d in a row", l->points, l->best);
    Render_TextCentred(line, SCREEN_W / 2, 256, 20, kText);
    if (rs && rs->rank > 0) {
        snprintf(line, sizeof(line), rs->newBest ? "A new best! #%d on your board" : "#%d on your board", rs->rank);
        Render_TextCentred(line, SCREEN_W / 2, 296, 20, kGold);
    }
    if (rs && rs->toast[0]) {
        snprintf(line, sizeof(line), "Trophy: %s", rs->toast);
        Render_TextCentred(line, SCREEN_W / 2, 332, 10, kGreen);
    }
    Item("Menu", SCREEN_W / 2, 420, true);
}

/* ------------------------------------------------------------ the locker room */

int Screen_LockerRows(int tab) { return tab == LOCKER_GOALIE ? 3 : 6; }

/* Lockers along a dim wall, a bench in front. */
static void LockerBackdrop(void) {
    DrawRectangleGradientV(0, 0, SCREEN_W, SCREEN_H, (Color){30, 26, 40, 255}, (Color){16, 14, 26, 255});
    for (int i = 0; i < 12; i++) {
        int x = 8 + i * 80;
        DrawRectangle(x, 90, 72, 420, (Color){44, 60, 92, 255});
        DrawRectangleLines(x, 90, 72, 420, (Color){24, 32, 54, 255});
        for (int v = 0; v < 4; v++) DrawRectangle(x + 18, 110 + v * 8, 36, 3, (Color){24, 32, 54, 255});
        DrawRectangle(x + 58, 290, 6, 20, (Color){150, 156, 178, 255});
    }
    DrawRectangle(0, 520, SCREEN_W, 26, (Color){120, 84, 52, 255});
    DrawRectangle(0, 546, SCREEN_W, 8, (Color){70, 48, 30, 255});
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 90});
}

static void Swatch(int x, int y, int colour) {
    const CrewColour *c = Profile_Colour(colour);
    DrawRectangle(x, y, 18, 18, (Color){c->r, c->g, c->b, 255});
    DrawRectangleLines(x, y, 18, 18, kText);
}

static void LockerRow(const char *label, const char *value, int y, bool sel, bool locked, int colour) {
    int x = 64, w = 420;
    Color c = sel ? kGold : kText;
    Render_Text(label, x, y, 20, c);
    char v[64];
    snprintf(v, sizeof(v), sel ? "<  %s  >" : "%s", value);
    int vw = Render_TextWidth(v, 20);
    Render_Text(v, x + w - vw, y, 20, locked ? kDim : sel ? kGold : kText);
    if (colour >= 0) Swatch(x + w - vw - 28, y + 1, colour);
    if (locked) Render_Text("locked", x + w - vw - 52, y + 6, 10, kRed);
}

void Screen_Locker(const LockerView *v) {
    const Profile *p = v->p;
    LockerBackdrop();
    Title("LOCKER ROOM", 22);
    const char *tabs[LOCKER_TABS];
    tabs[LOCKER_CREW] = "Crew";
    for (int k = 0; k < TEAM_SIZE; k++) tabs[LOCKER_KID0 + k] = p->kid[k];
    tabs[LOCKER_GOALIE] = p->goalie;
    for (int t = 0; t < LOCKER_TABS; t++) {
        int x = 36 + t * 128, w = 120; /* seven tabs across the 960 */
        bool on = v->tab == t;
        DrawRectangle(x, 68, w, 30, on ? (Color){40, 52, 100, 240} : (Color){14, 20, 48, 200});
        DrawRectangleLinesEx((Rectangle){(float)x, 68, (float)w, 30}, on && v->row < 0 ? 2 : 1, on ? kGold : kPanelEdge);
        char label[24];
        if (t == LOCKER_GOALIE) snprintf(label, sizeof(label), "%s (G)", tabs[t]);
        else snprintf(label, sizeof(label), "%s", tabs[t]);
        bool fits = Render_TextWidth(label, 20) <= w - 10;
        Render_TextCentred(label, x + w / 2, fits ? 74 : 79, fits ? 20 : 10, on ? kGold : kDim);
    }
    Panel(40, 110, 470, 400);
    int rows = Screen_LockerRows(v->tab);
    char val[64];
    int y = 132;
    if (v->tab == LOCKER_CREW) {
        LockerRow("Crew name", p->crew, y, v->row == 0, false, -1);
        LockerRow("Jersey colour", Profile_Colour(p->jersey)->name, y + 52, v->row == 1, false, p->jersey);
        LockerRow("Trim colour", Profile_Colour(p->trim)->name, y + 104, v->row == 2, false, p->trim);
        LockerRow("Toque colour", Profile_Colour(p->toque)->name, y + 156, v->row == 3, false, p->toque);
        bool trying = v->row == 4 && v->tryItem >= 0;
        const GearItem *it = Gear_Item(trying ? v->tryItem : p->jerseyStyle);
        LockerRow("Jersey", it ? it->name : "?", y + 208, v->row == 4, trying, -1);
    } else if (v->tab == LOCKER_GOALIE) {
        LockerRow("Name", p->goalie, y, v->row == 0, false, -1);
        snprintf(val, sizeof(val), "%d", p->goalieNumber);
        LockerRow("Number", val, y + 52, v->row == 1, false, -1);
    } else {
        int k = v->tab - LOCKER_KID0;
        LockerRow("Name", p->kid[k], y, v->row == 0, false, -1);
        snprintf(val, sizeof(val), "%d", p->number[k]);
        LockerRow("Number", val, y + 52, v->row == 1, false, -1);
        static const int kSlot[3] = {GEAR_TOQUE, GEAR_SCARF, GEAR_STICK};
        static const char *const kLabel[3] = {"Toque", "Scarf", "Stick"};
        for (int r = 0; r < 3; r++) {
            bool trying = v->row == r + 2 && v->tryItem >= 0;
            const GearItem *it = Gear_Item(trying ? v->tryItem : Profile_Wearing(p, k, kSlot[r]));
            LockerRow(kLabel[r], it ? it->name : "?", y + 104 + r * 52, v->row == r + 2, trying, -1);
        }
    }
    Item("Back", 275, 474, v->row == rows - 1);
    bool gearRow = (v->tab == LOCKER_CREW && v->row == 4) || (v->tab >= LOCKER_KID0 && v->tab < LOCKER_GOALIE && v->row >= 2 && v->row <= 4);
    if (v->status && v->status[0]) Wrapped(v->status, 275, 388, 420, 20, kGold);
    else if (gearRow) {
        int item = v->tryItem;
        if (item < 0) {
            if (v->tab == LOCKER_CREW) item = p->jerseyStyle;
            else item = Profile_Wearing(p, v->tab - LOCKER_KID0, v->row == 2 ? GEAR_TOQUE : v->row == 3 ? GEAR_SCARF : GEAR_STICK);
        }
        const GearItem *it = Gear_Item(item);
        if (v->tryItem >= 0 && it) {
            char line[128];
            snprintf(line, sizeof(line), "Not yours yet. %s", it->how);
            Wrapped(line, 275, 388, 420, 20, kRed);
        } else {
            Wrapped("Left/Right: try on everything. Locked ones say how to earn them.", 275, 388, 420, 10, kDim);
        }
    }
    Panel(530, 110, 390, 400);
    float t = (float)GetTime();
    if (v->tab == LOCKER_CREW) {
        /* the five kids in a row across the 390 panel, 76 apart, names cut to fit under them */
        for (int k = 0; k < TEAM_SIZE; k++) {
            int cx = 725 + (k - (TEAM_SIZE - 1) / 2) * 76;
            Render_KidPreview(p, k, v->row == 4 ? v->tryItem : -1, cx, 286, 2, t + k * 0.7f);
            char name[PROFILE_NAME_LEN];
            snprintf(name, sizeof(name), "%s", p->kid[k]);
            while (name[0] && Render_TextWidth(name, 10) > 72) name[strlen(name) - 1] = '\0';
            Render_TextCentred(name, cx, 310, 10, kText);
        }
        Render_KidPreview(p, TEAM_SIZE, -1, 725, 462, 2, t);
        Render_TextCentred(p->goalie, 725, 490, 10, kText);
        Render_TextCentred(p->crew, 725, 124, 20, kGold);
    } else if (v->tab == LOCKER_GOALIE) {
        Render_KidPreview(p, TEAM_SIZE, -1, 725, 398, 5, t);
        snprintf(val, sizeof(val), "#%d %s", p->goalieNumber, p->goalie);
        Render_TextCentred(val, 725, 458, 20, kGold);
        Render_TextCentred("in goal", 725, 484, 10, kText);
    } else {
        int k = v->tab - LOCKER_KID0;
        Render_KidPreview(p, k, v->tryItem, 725, 398, 5, t);
        snprintf(val, sizeof(val), "#%d %s", p->number[k], p->kid[k]);
        Render_TextCentred(val, 725, 458, 20, kGold);
        Render_TextCentred(Game_RosterWords(k), 725, 484, 10, kText);
    }
    Hint(v->row < 0 ? "Left/Right: crew, kids or goalie   Down: the rows   B/Esc back"
                    : "Up/Down choose   Left/Right change   A/Enter: type a name   B/Esc back");
}

void Screen_NameEntry(const char *title, const char *text, int maxLen, int gridSel) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){6, 10, 30, 228});
    Panel(150, 110, 660, 330);
    Render_TextCentred(title, SCREEN_W / 2, 128, 20, kGold);
    int boxW = 420, boxX = SCREEN_W / 2 - boxW / 2;
    DrawRectangle(boxX, 162, boxW, 48, (Color){8, 12, 30, 230});
    DrawRectangleLinesEx((Rectangle){(float)boxX, 162, (float)boxW, 48}, 2, kGold);
    char shown[40];
    snprintf(shown, sizeof(shown), "%s%s", text, fmodf((float)GetTime(), 1.0f) < 0.6f && (int)strlen(text) < maxLen ? "_" : "");
    Render_TextCentred(shown, SCREEN_W / 2, 174, 20, kText);
    char room[32];
    snprintf(room, sizeof(room), "%d / %d", (int)strlen(text), maxLen);
    Render_Text(room, boxX + boxW + 8, 192, 10, kDim);
    const char *grid = NAME_GRID;
    int letters = (int)strlen(grid), cw = 40, ch = 34, x0 = SCREEN_W / 2 - NAME_GRID_COLS * cw / 2, y0 = 236;
    for (int i = 0; i < NAME_GRID_CELLS; i++) {
        int x = x0 + (i % NAME_GRID_COLS) * cw, y = y0 + (i / NAME_GRID_COLS) * ch;
        bool on = i == gridSel;
        if (on) DrawRectangle(x + 2, y + 2, cw - 4, ch - 4, (Color){250, 206, 84, 70});
        char label[8];
        if (i < letters) {
            if (grid[i] == ' ') snprintf(label, sizeof(label), "sp");
            else snprintf(label, sizeof(label), "%c", grid[i]);
        } else {
            snprintf(label, sizeof(label), "%s", i == letters ? "Del" : "OK");
        }
        Render_TextCentred(label, x + cw / 2, y + (i < letters && grid[i] != ' ' ? 8 : 12), i < letters && grid[i] != ' ' ? 20 : 10,
                           on ? kGold : i >= letters ? kGreen : kText);
    }
    Hint("Type on the keyboard (Enter done, Esc cancel), or pick letters with a pad (B deletes, Start done)");
}

/* ------------------------------------------------------------ the notice board */

static void Cork(int x, int y, int w, int h) {
    DrawRectangle(x - 12, y - 12, w + 24, h + 24, (Color){92, 60, 36, 255});
    DrawRectangleLinesEx((Rectangle){(float)x - 12, (float)y - 12, (float)w + 24, (float)h + 24}, 3, (Color){60, 38, 22, 255});
    DrawRectangle(x, y, w, h, (Color){176, 128, 80, 255});
    uint32_t seed = 12345;
    for (int i = 0; i < 700; i++) {
        seed = seed * 1664525u + 1013904223u;
        int px = x + (int)((seed >> 8) % (uint32_t)w);
        seed = seed * 1664525u + 1013904223u;
        int py = y + (int)((seed >> 8) % (uint32_t)h);
        DrawRectangle(px, py, 2, 2, (seed >> 4) & 1 ? (Color){150, 104, 62, 255} : (Color){196, 150, 98, 255});
    }
}

static void Pin(int x, int y) {
    DrawCircle(x + 1, y + 2, 5, (Color){0, 0, 0, 80});
    DrawCircle(x, y, 5, (Color){210, 50, 56, 255});
    DrawCircle(x - 1, y - 2, 2, (Color){255, 170, 170, 255});
}

void Screen_Board(const NoticeBoard *b, int sel, bool doneList, int scroll) {
    MenuScene(false);
    Title("NOTICE BOARD", 18);
    Cork(70, 72, 820, 468);
    char line[96];
    if (!doneList) {
        int pinned[BOARD_PINNED];
        int n = Board_Pinned(b, pinned, BOARD_PINNED);
        for (int i = 0; i < BOARD_PINNED; i++) {
            int col = i % 3, row = i / 3;
            int x = 86 + col * 268, y = 86 + row * 152, w = 250, h = 140;
            if (i >= n) continue;
            const NoteDef *note = Board_Note(pinned[i]);
            if (!note) continue;
            bool on = sel == i;
            int lift = on ? 3 : 0;
            DrawRectangle(x + 4, y + 6, w, h, (Color){0, 0, 0, on ? 110 : 70});
            DrawRectangle(x - lift, y - lift, w, h, (Color){250, 244, 226, 255});
            if (on) DrawRectangleLinesEx((Rectangle){(float)(x - lift - 2), (float)(y - lift - 2), (float)w + 4, (float)h + 4}, 2, kGold);
            Pin(x - lift + w / 2, y - lift + 8);
            int ty = y - lift + 22;
            ty = Wrapped(note->text, x - lift + w / 2, ty, w - 24, 20, (Color){40, 36, 52, 255});
            const GearItem *it = Gear_Item(note->reward);
            snprintf(line, sizeof(line), "Pays: %s", it ? it->name : "?");
            Render_TextCentred(line, x - lift + w / 2, y - lift + h - 36, 10, (Color){150, 90, 30, 255});
            char prog[32];
            Board_Progress(b, pinned[i], prog, sizeof(prog));
            if (prog[0]) Render_TextCentred(prog, x - lift + w / 2, y - lift + h - 20, 10, (Color){60, 110, 70, 255});
        }
        if (n == 0) Render_TextCentred("Every job in town is done. You're the talk of the town.", SCREEN_W / 2, 290, 20, (Color){40, 36, 52, 255});
    } else {
        DrawRectangle(130, 90, 700, 432, (Color){250, 244, 226, 255});
        Pin(480, 98);
        Render_TextCentred("DONE", SCREEN_W / 2, 110, 20, (Color){40, 36, 52, 255});
        int shown = 0, idx = 0;
        for (int i = 0; i < BOARD_NOTES; i++) {
            if (!b->done[i]) continue;
            if (idx++ < scroll) continue;
            if (shown >= 12) break;
            const NoteDef *note = Board_Note(i);
            const GearItem *it = note ? Gear_Item(note->reward) : NULL;
            int y = 144 + shown * 30;
            snprintf(line, sizeof(line), "%s", note ? note->text : "?");
            Render_Text(line, 150, y, 10, (Color){40, 36, 52, 255});
            Render_Text(it ? it->name : "", 520, y, 10, (Color){150, 90, 30, 255});
            Render_Text(b->doneDate[i], 720, y, 10, (Color){110, 104, 120, 255});
            shown++;
        }
        if (shown == 0) Render_TextCentred("Nothing yet. Pick a note and get to it!", SCREEN_W / 2, 200, 10, (Color){40, 36, 52, 255});
    }
    ItemBand(566);
    snprintf(line, sizeof(line), "%d of %d done", Board_DoneCount(b), BOARD_NOTES);
    Render_Text(line, 72, 572, 10, kGold);
    Item(doneList ? "Back to the board" : "What's done", SCREEN_W / 2, 566, sel == BOARD_PINNED);
    if (!doneList && sel >= 0 && sel < BOARD_PINNED) {
        int pinned[BOARD_PINNED];
        int n = Board_Pinned(b, pinned, BOARD_PINNED);
        if (sel < n) {
            const NoteDef *note = Board_Note(pinned[sel]);
            const GearItem *it = note ? Gear_Item(note->reward) : NULL;
            if (it && it->slot == GEAR_JERSEY) Render_Text("(the whole crew wears jerseys)", 660, 572, 10, kDim);
        }
    }
    Hint(doneList ? "Up/Down scroll   A/Enter or B/Esc: back to the board" : "Arrows choose a note   Down past the notes: what's done   B/Esc back");
}

/* ------------------------------------------------------------ the scrapbook */

#define SCRAP_PER_PAGE 6 /* firsts on each two-page spread */

int Screen_ScrapbookPages(void) { return 1 + (FIRST_COUNT + SCRAP_PER_PAGE - 1) / SCRAP_PER_PAGE; }

static void Book(void) {
    DrawRectangleGradientV(0, 0, SCREEN_W, SCREEN_H, (Color){38, 28, 22, 255}, (Color){20, 14, 12, 255});
    DrawRectangle(52, 62, 856, 520, (Color){90, 40, 34, 255});
    DrawRectangle(60, 70, 412, 504, (Color){246, 238, 220, 255});
    DrawRectangle(488, 70, 412, 504, (Color){246, 238, 220, 255});
    DrawRectangleGradientH(452, 70, 20, 504, (Color){246, 238, 220, 0}, (Color){120, 100, 80, 120});
    DrawRectangleGradientH(488, 70, 20, 504, (Color){120, 100, 80, 120}, (Color){246, 238, 220, 0});
}

static const Color kInkBook = {52, 44, 60, 255};

/* A little picture for a first, inside a photo frame. */
static void FirstPicture(int kind, int x, int y, int w, int h, bool have) {
    DrawRectangle(x - 6, y - 6, w + 12, h + 22, have ? (Color){255, 255, 252, 255} : (Color){232, 224, 206, 255});
    DrawRectangleLines(x - 6, y - 6, w + 12, h + 22, (Color){200, 190, 170, 255});
    if (!have) {
        for (int dx = 0; dx < w; dx += 10) DrawRectangle(x + dx, y, 5, 1, (Color){180, 170, 150, 255});
        for (int dx = 0; dx < w; dx += 10) DrawRectangle(x + dx, y + h - 1, 5, 1, (Color){180, 170, 150, 255});
        Render_TextCentred("?", x + w / 2, y + h / 2 - 10, 20, (Color){180, 170, 150, 255});
        return;
    }
    DrawRectangleGradientV(x, y, w, h, (Color){30, 40, 90, 255}, (Color){150, 186, 222, 255});
    int cx = x + w / 2, cy = y + h / 2 + 4;
    switch (kind) {
        case FIRST_WIN: case FIRST_RINK_WIN: case FIRST_ARENA_WIN: case FIRST_COMEBACK: case FIRST_PLAYOFFS: case FIRST_GOALIE_WIN: {
            Color cup = kGold;
            DrawRectangle(cx - 10, cy - 14, 20, 14, cup);
            DrawCircle(cx, cy - 1, 10, cup);
            DrawRectangle(cx - 2, cy + 6, 4, 8, cup);
            DrawRectangle(cx - 8, cy + 14, 16, 4, (Color){170, 120, 30, 255});
            DrawCircleLines(cx - 13, cy - 7, 5, cup);
            DrawCircleLines(cx + 13, cy - 7, 5, cup);
            break;
        }
        case FIRST_SEASON: case FIRST_JOURNEY: case FIRST_LADDER: Crown(cx, cy - 14, 3); break;
        case FIRST_MEDAL: MedalIcon(cx, cy + 4, 12, MEDAL_BRONZE); break;
        case FIRST_GOLD: MedalIcon(cx, cy + 4, 12, MEDAL_GOLD); break;
        case FIRST_SAVE: {
            DrawRectangle(cx - 10, cy - 14, 20, 24, (Color){236, 238, 242, 255});
            for (int k = 0; k < 3; k++) DrawRectangle(cx - 7 + k * 6, cy - 6, 2, 14, (Color){50, 54, 70, 255});
            DrawRectangle(cx - 8, cy, 16, 2, (Color){50, 54, 70, 255});
            break;
        }
        case FIRST_DAILY: {
            for (int k = 0; k < 4; k++) {
                float a = (float)k * PI / 4.0f;
                DrawLineEx((Vector2){cx - cosf(a) * 14, cy - sinf(a) * 14}, (Vector2){cx + cosf(a) * 14, cy + sinf(a) * 14}, 3, kText);
            }
            break;
        }
        case FIRST_BODY_CHECK: {
            for (int k = 0; k < 5; k++) {
                float a = (float)GetTime() * 3.0f + (float)k * 1.26f;
                DrawPoly((Vector2){cx + cosf(a) * 12, cy + sinf(a) * 8}, 4, 4, a * 57.0f, kGold);
            }
            break;
        }
        default: { /* goals: a puck flying into a net */
            DrawRectangleLines(cx + 2, cy - 12, 22, 22, kText);
            for (int k = 1; k < 4; k++) DrawLine(cx + 2 + k * 5, cy - 12, cx + 2 + k * 5, cy + 10, (Color){236, 242, 255, 140});
            DrawEllipse(cx - 12, cy + 2, 6, 3, (Color){20, 22, 34, 255});
            for (int k = 1; k <= 3; k++) DrawRectangle(cx - 20 - k * 6, cy + 1, 4, 2, (Color){236, 242, 255, (unsigned char)(200 - k * 50)});
            break;
        }
    }
}

void Screen_Scrapbook(const CrewStats *st, const Scrapbook *b, int page) {
    Book();
    char line[128];
    if (page == 0) {
        Render_TextCentred("THE KIDS", 266, 86, 20, kInkBook);
        static const char *const kHead[] = {"GP", "G", "A", "P", "S"};
        int cols[] = {260, 300, 336, 372, 410};
        for (int c = 0; c < 5; c++) Render_Text(kHead[c], cols[c], 120, 10, (Color){110, 100, 90, 255});
        int order[STATS_KIDS];
        int n = Stats_Order(st, order, 12);
        for (int i = 0; i < n; i++) {
            const KidStats *k = &st->kid[order[i]];
            int y = 140 + i * 30;
            Render_Text(k->name, 80, y, 20, kInkBook);
            int v[5] = {k->games, k->goals, k->assists, k->goals + k->assists, k->shots};
            for (int c = 0; c < 5; c++) {
                snprintf(line, sizeof(line), "%d", v[c]);
                Render_Text(line, cols[c], y + 4, 10, c == 3 ? (Color){150, 90, 30, 255} : kInkBook);
            }
        }
        if (n == 0) Render_Text("No games yet. Go play!", 80, 150, 10, kInkBook);
        Render_TextCentred("BEST GAMES", 694, 86, 20, kInkBook);
        int y = 124;
        for (int i = 0; i < n && i < 7; i++) {
            const KidStats *k = &st->kid[order[i]];
            if (k->bestPoints <= 0) continue;
            if (k->bestAgainst >= 0) snprintf(line, sizeof(line), "%s: %d point%s against the %s", k->name, k->bestPoints, k->bestPoints == 1 ? "" : "s", Team_Rival(k->bestAgainst)->name);
            else snprintf(line, sizeof(line), "%s: %d point%s in a game", k->name, k->bestPoints, k->bestPoints == 1 ? "" : "s");
            Render_Text(line, 508, y, 10, kInkBook);
            Render_Text(k->bestDate, 508, y + 14, 10, (Color){130, 120, 110, 255});
            y += 36;
        }
        y = 400;
        Render_Text("THE CREW", 508, y, 10, (Color){110, 100, 90, 255});
        snprintf(line, sizeof(line), "%d games, %d wins, %d goals", st->games, st->wins, st->crewGoals);
        Render_Text(line, 508, y + 18, 10, kInkBook);
        int hats = 0;
        for (int i = 0; i < st->count; i++) hats += st->kid[i].hatTricks;
        snprintf(line, sizeof(line), "Hat tricks: %d", hats);
        Render_Text(line, 508, y + 36, 10, kInkBook);
        Render_Text("IN GOAL", 508, y + 66, 10, (Color){110, 100, 90, 255});
        snprintf(line, sizeof(line), "%s: %d game%s, %d saves, %d shutout%s", Team_Crew()->goalie, st->goalieGames, st->goalieGames == 1 ? "" : "s",
                 st->goalieSaves, st->goalieShutouts, st->goalieShutouts == 1 ? "" : "s");
        Render_Text(line, 508, y + 84, 10, kInkBook);
    } else {
        int first = (page - 1) * SCRAP_PER_PAGE;
        for (int i = 0; i < SCRAP_PER_PAGE; i++) {
            int kind = first + i;
            if (kind >= FIRST_COUNT) break;
            const ScrapEntry *e = &b->e[kind];
            int side = i / 3, slot = i % 3;
            int x = side == 0 ? 92 : 520, y = 96 + slot * 160;
            FirstPicture(kind, x, y, 120, 96, e->have);
            int tx = x + 142;
            Render_Text(Scrapbook_Title(kind), tx, y + 4, 10, e->have ? kInkBook : (Color){170, 160, 140, 255});
            if (e->have) {
                if (e->who[0]) Render_Text(e->who, tx, y + 24, 20, (Color){150, 60, 50, 255});
                int ty = y + (e->who[0] ? 52 : 26);
                Render_Text(e->what, tx, ty, 10, kInkBook);
                Render_Text(e->date, tx, ty + 18, 10, (Color){130, 120, 110, 255});
            } else {
                Render_Text("not yet", tx, y + 26, 10, (Color){170, 160, 140, 255});
            }
        }
    }
    snprintf(line, sizeof(line), "%d / %d", page + 1, Screen_ScrapbookPages());
    Render_TextCentred(line, SCREEN_W / 2, 590, 10, kText);
    snprintf(line, sizeof(line), "%d of %d firsts", Scrapbook_Count(b), FIRST_COUNT);
    Render_Text(line, 60, 590, 10, kDim);
    Hint("Left/Right: turn the page   B/Esc back");
}
