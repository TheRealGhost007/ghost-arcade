#ifndef SCREENS_H
#define SCREENS_H

#include <stdbool.h>
#include "game.h"
#include "journey.h"
#include "persist.h"
#include "render.h"
#include "season.h"
#include "ladder.h"
#include "profile.h"
#include "stats.h"
#include "board.h"

/* The menus, in Pond Kings' own look: boards of planks painted with the
 * words, hung or planted at the night-time pond (or the venue you're about
 * to play), the crew standing about on the ice behind the title and the
 * main menu. Nothing in the picture moves. Pure drawing from the state
 * main.c passes in, so tools/shots.c can draw every screen too. */

/* The crew whose kids stand on the ice behind the title and the menu (the
 * locker room's colours and gear); NULL draws the plain Rink Rats. */
void Screen_SetCrew(const Profile *p);

typedef struct {
    bool joined;
    int device; /* Device */
    int team;   /* 0 the Rink Rats, 1 the rivals */
    bool goalie; /* wants to play in goal (on the rinks; on the pond they skate) */
} JoinSlot;

/* The main menu: one sign, four groups: PLAY, CHALLENGES, YOUR CREW and
 * MORE. Up/Down walk the list, Left/Right jump a group. */
typedef enum {
    MI_JOURNEY, MI_SEASON, MI_LADDER, MI_QUICK, MI_ONLINE,
    MI_DRILLS, MI_SHOOTOUT, MI_KEEPER, MI_DAILY,
    MI_LOCKER, MI_BOARD, MI_SCRAPBOOK, MI_CREWS,
    MI_HOWTO, MI_SETTINGS, MI_QUIT,
    MENU_ITEMS
} MenuItem;
/* Where each group starts. */
#define MENU_GROUP_STARTS {MI_JOURNEY, MI_DRILLS, MI_LOCKER, MI_HOWTO}
#define MENU_GROUPS 4

/* Today's pond: everyone plays the same game. */
typedef struct {
    char date[16];     /* "2026-10-22" */
    char mode[24];     /* the board: "daily-20261022" */
    uint64_t seed;
    int rival, twist;
    long best;         /* your best today, 0 if none */
} DailyInfo;

/* A finished run's place on the boards. */
typedef struct {
    long score;
    int rank;          /* 1..10 on your local board, 0 if it didn't make it */
    bool newBest;
    char toast[48];    /* a trophy just won, or "" */
} RunScore;

/* What a finished game did for the records: gear earned, notes done,
 * scrapbook firsts. Shown on a card of its own before the results. */
#define NEWS_LINES 7
typedef struct {
    char line[NEWS_LINES][128];
    int item[NEWS_LINES];        /* the gear a line is about, or -1 */
    int count;
    int more;                    /* lines that didn't fit */
} NewsLines;

/* The keys to name in lessons and hints, for the player's own device. */
typedef struct {
    const char *move, *shoot, *pass, *check;
} KeyNames;

void Screen_Title(void);
void Screen_Menu(int sel);
/* teams=false: everyone plays for the crew (the Journey, the season, the
 * ladder). goalies: each player can pick skater or goalie (Up/Down). */
void Screen_Join(const JoinSlot slots[MAX_PLAYERS], int rivals, const bool deviceFree[], int deviceCount, bool teams, bool goalies, const char *title);
void Screen_Setup(int sel, const Settings *s, const JoinSlot slots[MAX_PLAYERS]);
void Screen_ShootoutSetup(int sel, const Settings *s);
void Screen_Daily(const DailyInfo *d, int sel);
void Screen_JourneyHub(const Journey *j, bool haveRun, int sel, bool confirmNew, int periodMinutes);
void Screen_Sign(const Journey *j, int step, int theirs, int sel);
void Screen_JourneyResult(const Journey *j, const JourneyResult *r, const Game *g, const RenderInfo *ri);
void Screen_JourneyEnd(const Journey *j, const RunScore *rs);
void Screen_ShootoutResult(const Game *g, const RunScore *rs, int sel);
void Screen_DailyResult(const Game *g, const DailyInfo *d, const RunScore *rs, int sel);
void Screen_HowTo(int page);
void Screen_Settings(int sel, const Settings *s);
void Screen_Keys(int row, int col, const Settings *s, bool waiting);
/* The pause menu: Resume, Restart, Controls, then Quit. Online there's no
 * Restart and Quit leaves; in King of the pond there's no Restart and Quit
 * gives the game up (a loss). dropIn: friends can join this game mid-way. */
typedef enum { PAUSE_LOCAL, PAUSE_ONLINE, PAUSE_GIVE_UP } PauseKind;
void Screen_Pause(int sel, int kind, bool dropIn);
/* Every key and button, for skating and in goal: the pause menu's Controls. */
void Screen_Controls(bool dropIn);
void Screen_Results(const Game *g, const RenderInfo *ri, int sel);
/* Gear, notes and firsts a game earned: a card of its own, with the new
 * gear on one of your kids. */
void Screen_News(const NewsLines *n, const Profile *p);

/* ------------------------------------------------------------ single player (1.1) */

/* Skills drills: the list, a drill's lesson, and how it went. */
typedef struct {
    long best[DRILL_COUNT];      /* your best score in each, 0 if none */
    bool lessonSeen[DRILL_COUNT];
} DrillsView;
#define DRILLS_ROWS (DRILL_COUNT) /* the five drills, then Back */
void Screen_Drills(const DrillsView *v, int sel, int col);
void Screen_Lesson(int drill, const KeyNames *k, int sel);
void Screen_DrillResult(const Game *g, const RunScore *rs, long best, int sel);
#define DRILL_RESULT_ITEMS 3     /* Again, Drills, Menu */
/* The lesson's line of help during a drill's first go (static storage). */
const char *Screen_DrillHint(int drill, const KeyNames *k);

/* In goal: you're the goalie, the town's kids shoot. */
void Screen_KeeperSetup(int sel, const Settings *s, const KeyNames *k);
void Screen_KeeperResult(const Game *g, const RunScore *rs, int sel);
#define KEEPER_SETUP_ROWS 2      /* Rink, Start */

/* The Winter season. sel: the hub's items; confirm: asking before a new
 * season; diff: the difficulty picked for a new one. */
void Screen_SeasonHub(const Season *s, bool have, int sel, int diff, bool confirmNew, int periodMinutes);
#define SEASON_HUB_ITEMS 3       /* Play, New season, Back; or Start, Difficulty, Back with none running */
void Screen_SeasonResult(const Season *s, const SeasonResult *r, const Game *g, const RenderInfo *ri);
void Screen_SeasonEnd(const Season *s, const RunScore *rs);

/* King of the pond. */
void Screen_LadderHub(const Ladder *l, bool have, const LadderFoe *next, int sel, bool confirmNew);
#define LADDER_HUB_ITEMS 3       /* Play, Start over, Back */
void Screen_LadderResult(const Ladder *l, const LadderResult *r, const Game *g, const RenderInfo *ri);
void Screen_LadderEnd(const Ladder *l, const RunScore *rs);

/* The locker room. Tabs: the crew, the five kids (LOCKER_KID0 + place), the goalie. */
typedef enum { LOCKER_CREW, LOCKER_KID0, LOCKER_KID1, LOCKER_KID2, LOCKER_KID3, LOCKER_KID4, LOCKER_GOALIE, LOCKER_TABS } LockerTab;
typedef struct {
    const Profile *p;
    int tab;                     /* LockerTab */
    int row;                     /* -1: the tabs; then the tab's rows; the last is Back */
    int tryItem;                 /* gear being looked at that isn't yours (-1 none) */
    const char *status;          /* a line under the rows, or NULL */
} LockerView;
int Screen_LockerRows(int tab);  /* rows on a tab, Back included */
void Screen_Locker(const LockerView *v);

/* Typing a name: keyboards type, pads pick from the grid. */
#define NAME_GRID "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -.'"
#define NAME_GRID_COLS 14
#define NAME_GRID_CELLS ((int)sizeof(NAME_GRID) - 1 + 2) /* the letters, then Delete and Done */
void Screen_NameEntry(const char *title, const char *text, int maxLen, int gridSel);

/* The notice board: the pinned notes (sel 0..8), then the done list (sel BOARD_PINNED). */
void Screen_Board(const NoticeBoard *b, int sel, bool doneList, int scroll);

/* The scrapbook: page 0 is the kids' numbers, then the firsts. */
int Screen_ScrapbookPages(void);
void Screen_Scrapbook(const CrewStats *st, const Scrapbook *b, int page);

#define SETUP_ROWS 5      /* Venue, Rivals, Periods, Computer players, Face off */
#define SO_SETUP_ROWS 2   /* Rink, Start */
#define DAILY_ITEMS 2     /* Play, Back */
#define HUB_ITEMS 3       /* Play (or Start), New Journey, Back */
#define SETTINGS_ROWS 7   /* Effects volume, Music volume, Sound, Fullscreen, Game speed, Keyboard keys, Back */
#define KEYS_ROWS (KA_COUNT + 1) /* the seven keys, then Reset */
#define PAUSE_ITEMS 4     /* Resume, Restart, Controls, Quit to menu */
#define RESULT_ITEMS 2    /* Play again, Menu */
#define HOWTO_PAGES 4

/* ------------------------------------------------------------ online and the rival crews
 * netui.c runs these screens; it fills a view and these draw it. */

#define CODE_ALPHABET "ABCDEFGHJKLMNPQRSTUVWXYZ23456789" /* room and crew codes: no I, O, 0 or 1 */
#define CODE_GRID_COLS 8
#define NETVIEW_LINES 7
#define NETVIEW_ROWS 5
#define NETVIEW_ITEMS 3

typedef struct {
    const char *title;
    int backdrop;               /* a Venue to show, or -1 for the pond at night */
    const char *lines[NETVIEW_LINES];
    int lineCount;
    bool error;                 /* the lines are bad news */
    const char *rowLabel[NETVIEW_ROWS], *rowValue[NETVIEW_ROWS];
    int rowCount;
    const char *items[NETVIEW_ITEMS];
    int itemCount;
    int sel;                    /* the rows first, then the items */
    const char *code;           /* a code shown or being typed (NULL: none) */
    int codeLen;                /* its boxes */
    bool typing;                /* a cursor in the next box, and the letter grid for pads */
    int gridSel;                /* the grid's chosen letter */
    bool busy;                  /* waiting on the network: a spinner by the status */
    const char *status;
    const char *hint;
} NetView;

void Screen_Net(const NetView *v);

#define CREWS_VIEW_MAX 8
typedef struct {
    const CrewCard *mine;
    const char *myStyle;        /* how this machine's players play, in words */
    const char *myCode;         /* "" until shared */
    const CrewCard *friends;
    const char *friendStyle[CREWS_VIEW_MAX];
    int friendCount;
    const char *items[3];       /* the actions (share, add, stop sharing) */
    int itemCount;
    int sel;                    /* the actions, then the friends, then Back */
    int removing;               /* the friend being asked about, or -1 */
    const char *status;
    bool busy, error;
} CrewsView;

void Screen_Crews(const CrewsView *v);

#endif
