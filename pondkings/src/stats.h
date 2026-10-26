#ifndef STATS_H
#define STATS_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* The crew's records: what one finished game says (GameReport), each kid's
 * numbers over every game (CrewStats), and the scrapbook of firsts. The
 * report is read from the game's final state alone, so it needs nothing
 * from the screen or the clock. Saved to $XDG_DATA_HOME/pondkings/stats.txt
 * and scrapbook.txt. No raylib. */

#define STATS_NAME_LEN 16       /* a kid's name with its '\0' (Journey names fit) */
#define STATS_DATE_LEN 12       /* "2026-10-22" */

typedef enum {
    REPORT_QUICK, REPORT_JOURNEY, REPORT_SEASON, REPORT_LADDER, REPORT_DAILY,
    REPORT_SHOOTOUT, REPORT_INGOAL, REPORT_DRILL, REPORT_KIND_COUNT
} ReportKind;

/* One finished game, from the crew's side (team 0). */
typedef struct {
    uint8_t kind;              /* ReportKind */
    uint8_t venue, twist;
    uint8_t drill, medal;      /* REPORT_DRILL: DrillKind and the Medal won */
    bool match;                /* a game against a team (not a drill or a shootout) */
    bool crewPlayed;           /* a player was on the crew's side, skating or in goal: the kids' numbers count */
    bool won, shutout, suddenDeath;
    int8_t opponent;           /* the town team played (Team_Rival index), -1 for none (a friend's crew, an all-star crew) */
    uint8_t theirLevel;        /* the other side's Difficulty */
    int16_t goalsFor, goalsAgainst;
    int16_t maxDeficit;        /* the most the crew was behind by */
    int16_t kidGoals[TEAM_SIZE], kidAssists[TEAM_SIZE], kidShots[TEAM_SIZE];
    int16_t kidOneTimers[TEAM_SIZE], kidSlaps[TEAM_SIZE], kidHits[TEAM_SIZE];
    int8_t lastScorer;         /* the crew kid (0..2) who scored the crew's last goal, -1 */
    /* what the crew's players did themselves, not the computer beside them (the notice board's "you") */
    int16_t youGoals, youOneTimers, youSlaps, youOwnHalf, youHits, youFaceoffs;
    int16_t youBestGoals;      /* the most goals one of them scored */
    int16_t crewBuries;        /* pucks the crew put in a snowbank */
    int8_t firstGoal, firstOneTimer, firstSlap, firstOwnHalf, firstHit; /* the crew kid (0..2) who did it first this game, -1 */
    int16_t ownHalfGoals;      /* the crew's */
    int16_t faceoffsWon;       /* the crew's */
    int16_t buries;            /* pucks buried in snowbanks, by anyone */
    bool inGoal;               /* a player was the crew's goalie (or the goalie in "In goal") */
    int16_t goalieSaves, goalieAgainst;
    long points;               /* drills: the score; a shootout: goals; in goal: saves */
    int16_t count;             /* drills: cans, gates, one-timer goals, faceoffs won; keep-away: ticks held */
    bool drillFinished;        /* drills: the slalom skated through every gate and into the net */
    int16_t streak;            /* the shootout's best run of goals */
    int16_t ladderWins;        /* King of the pond: wins in a row, this game's included (main sets it) */
    bool playoffs, seasonChampion, journeyChampion; /* main sets these */
    char kidName[TEAM_SIZE][STATS_NAME_LEN];
    char goalieName[STATS_NAME_LEN];
    char date[STATS_DATE_LEN];
} GameReport;

/* What the final state says. kind says what was played; the names are who
 * played the crew's five places and its goal; date is today. The mode's
 * own facts (playoffs, champions, ladder wins) are for the caller to set. */
void Report_FromGame(GameReport *r, const Game *g, int kind, const char *const kidNames[TEAM_SIZE], const char *goalieName, const char *date);

/* ------------------------------------------------------------ each kid's numbers */

#define STATS_KIDS 32           /* the crew's kids and everyone ever signed */

typedef struct {
    char name[STATS_NAME_LEN];
    int32_t games, wins, goals, assists, shots, oneTimers, slaps, hits, hatTricks;
    int16_t bestPoints;         /* most goals + assists in one game */
    char bestDate[STATS_DATE_LEN];
    int8_t bestAgainst;         /* who that was against (Team_Rival index, -1 none) */
} KidStats;

typedef struct {
    KidStats kid[STATS_KIDS];
    int count;
    int32_t games, wins, crewGoals;                    /* the crew's match games */
    int32_t goalieGames, goalieSaves, goalieAgainst, goalieShutouts; /* a player in goal for the crew */
} CrewStats;

void Stats_Clear(CrewStats *s);
/* A finished game into the totals: match games the crew played count for
 * the kids; a player in goal counts for the goalie. Others change nothing. */
void Stats_Add(CrewStats *s, const GameReport *r);
const KidStats *Stats_Kid(const CrewStats *s, const char *name);
/* A kid renamed in the locker room keeps their numbers. False if there was nothing to move. */
bool Stats_Rename(CrewStats *s, const char *from, const char *to);
int Stats_Order(const CrewStats *s, int order[], int max); /* kids by points, then goals, most first */
bool Stats_Load(CrewStats *s);             /* false, cleared, when there's no file */
bool Stats_Save(const CrewStats *s);

/* ------------------------------------------------------------ the scrapbook */

typedef enum {
    FIRST_GOAL, FIRST_WIN, FIRST_ONE_TIMER, FIRST_SLAPSHOT, FIRST_HAT_TRICK, FIRST_SHUTOUT,
    FIRST_RINK_WIN, FIRST_ARENA_WIN, FIRST_COMEBACK, FIRST_SUDDEN_DEATH, FIRST_OWN_HALF, FIRST_BODY_CHECK,
    FIRST_SAVE, FIRST_GOALIE_WIN, FIRST_SHOOTOUT_GOAL, FIRST_DAILY, FIRST_MEDAL, FIRST_GOLD,
    FIRST_LADDER, FIRST_PLAYOFFS, FIRST_SEASON, FIRST_JOURNEY, FIRST_COUNT
} FirstKind;

typedef struct {
    uint8_t have;
    char date[STATS_DATE_LEN];
    char who[STATS_NAME_LEN];   /* the kid (or goalie) it's about, "" for the crew */
    char what[48];              /* "against the Snowplows at the pond", "Gold in Tin cans" */
} ScrapEntry;

typedef struct {
    ScrapEntry e[FIRST_COUNT];
} Scrapbook;

void Scrapbook_Clear(Scrapbook *b);
/* The firsts a game made: kept, and their kinds put in fresh[] (up to max). Returns how many. */
int Scrapbook_Note(Scrapbook *b, const GameReport *r, int fresh[], int max);
const char *Scrapbook_Title(int kind);     /* "First slapshot goal" */
int Scrapbook_Count(const Scrapbook *b);
bool Scrapbook_Load(Scrapbook *b);
bool Scrapbook_Save(const Scrapbook *b);

#endif
