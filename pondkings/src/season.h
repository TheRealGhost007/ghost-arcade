#ifndef SEASON_H
#define SEASON_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* The Winter season: your crew and the town's five teams in a league.
 * Everyone plays everyone twice (ten weeks, three games a week); you play
 * your game and the week's other two are played out from the season's seed
 * and each team's form. A win is two points, a loss in sudden death one.
 * The top four go to the playoffs in the arena: a semifinal, then the final.
 * The regular season is at the town rink, except two weeks on the pond.
 *
 * Teams are numbered 0 (your crew) and 1..5 (the town teams, Team_Rival(t - 1)).
 * No raylib: rules and bookkeeping, tested headlessly, saved to
 * $XDG_DATA_HOME/pondkings/season.txt between sessions. */

#define SEASON_TEAMS 6
#define SEASON_WEEKS 10
#define SEASON_PER_WEEK 3
#define SEASON_PLAYOFF_TEAMS 4

typedef enum { SEASON_REGULAR, SEASON_SEMI, SEASON_FINAL, SEASON_OVER } SeasonStage;

typedef struct {
    int8_t home, away;
    int8_t homeGoals, awayGoals;
    uint8_t played, suddenDeath;
} SeasonGame;

/* The regular season only. losses are in regulation time, sdLosses in
 * sudden death: played = wins + losses + sdLosses. */
typedef struct {
    int16_t played, wins, losses, sdLosses, points, goalsFor, goalsAgainst;
} SeasonRow;

typedef struct {
    int16_t goals, assists;
} SeasonLine;

typedef struct {
    uint8_t active;                         /* a season in progress */
    uint8_t finished;                       /* over for you: champions, out in the playoffs, or missed them */
    uint8_t champion;                       /* you won it all */
    uint8_t madePlayoffs;
    uint8_t difficulty;                     /* the Difficulty the town teams play at */
    uint8_t stage;                          /* SeasonStage */
    uint8_t week;                           /* the next week, 0..SEASON_WEEKS-1 (stays at the last once the regular season is over) */
    uint64_t seed;
    int8_t form[SEASON_TEAMS];              /* each town team's form this winter, -2..+2 (yours is 0) */
    SeasonGame games[SEASON_WEEKS][SEASON_PER_WEEK]; /* your crew's game first each week: games[w][0] */
    SeasonRow table[SEASON_TEAMS];
    SeasonLine line[SEASON_TEAMS][TEAM_SIZE]; /* every kid's goals and assists, playoffs included */
    SeasonGame semi[2];                     /* 1 v 4 and 2 v 3, the better seed at home (home and away -1 until drawn) */
    SeasonGame final;                       /* the better seed at home */
    int8_t winner;                          /* the team that won it all, -1 until then */
    int32_t points;                         /* your season's score, for the board */
} Season;

typedef struct {
    bool won, suddenDeath;
    long points;                            /* this game's, toward Season.points */
    bool madePlayoffs;                      /* that was the last week and you're in */
    bool missedPlayoffs;                    /* that was the last week and you're not */
    bool champion;                          /* that was the final, and you won it */
    bool out;                               /* the season is over for you (missed, or lost a playoff game) */
} SeasonResult;

void Season_New(Season *s, uint64_t seed, int difficulty);
/* Your next game: the town team (1..5) and the venue. False when the season is over for you. */
bool Season_Next(const Season *s, int *opponent, int *venue);
const char *Season_StageName(const Season *s);   /* "Week 3 of 10", "The semifinal", "The final", "The season is over" */
/* Your next game's setup: your crew as it comes (no signature moves), the
 * town team with theirs, as sharp as the season's difficulty and their form. */
void Season_Setup(const Season *s, GameSetup *gs, const int8_t slotTeam[MAX_PLAYERS], uint64_t seed, int periodMinutes);
/* After your game (g at PH_OVER): your result, the week's other games, the
 * table, the kids' lines, and the playoffs when the regular season ends. */
void Season_Record(Season *s, const Game *g, SeasonResult *out);
void Season_Order(const Season *s, int order[SEASON_TEAMS]);  /* the standings, first place first */
int Season_Place(const Season *s, int team);                  /* 1..6 */
/* The top scorers by points (then goals): team and kid of each, best first. Returns how many. */
int Season_Leaders(const Season *s, int team[], int kid[], int max);
const char *Season_TeamName(int team);          /* 0: your crew's name as it is now */
const char *Season_KidName(int team, int kid);  /* 0's are your kids' names as they are now */
bool Season_Save(const Season *s);
bool Season_Load(Season *s);                    /* false: no season saved (s is then empty) */
void Season_Delete(void);

#endif
