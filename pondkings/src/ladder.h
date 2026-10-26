#ifndef LADDER_H
#define LADDER_H

#include <stdbool.h>
#include <stdint.h>
#include "game.h"

/* King of the pond: winners stay on. Your crew holds the pond and challenger
 * after challenger steps on, first to three goals. Every win brings a
 * tougher crew: the town teams first, then all-star crews of the town's best,
 * sharper and rougher every rung, with the weather turning now and then.
 * One loss and the run is over.
 *
 * No raylib: rules and bookkeeping, tested headlessly, saved to
 * $XDG_DATA_HOME/pondkings/ladder.txt so a run survives quitting. */

#define LADDER_GOALS 3          /* first to three */
#define LADDER_NAME_LEN 16

typedef struct {
    char name[LADDER_NAME_LEN + 8];         /* "Snowplows", "Night Owls" */
    int8_t colours;                         /* whose colours they wear (Team_Rival index) */
    int8_t town;                            /* the town team it is (Team_Rival index), -1 for an all-star crew */
    char kid[TEAM_SIZE][LADDER_NAME_LEN];
    uint8_t build[TEAM_SIZE], trait[TEAM_SIZE];
    uint8_t level;                          /* Difficulty */
    AiLean lean;
    uint8_t twist;                          /* Twist, TWIST_NONE most rungs */
} LadderFoe;

typedef struct {
    uint8_t active;                         /* a run in progress */
    uint8_t over;                           /* it ended with a loss */
    int16_t wins;                           /* rungs climbed: the next challenger is rung wins + 1 */
    int32_t points;
    uint64_t seed;
    int16_t lastFor, lastAgainst;           /* the last game's score */
    int16_t best;                           /* the most wins in a run on this computer */
} Ladder;

typedef struct {
    bool won;
    long points;                            /* this game's */
    int wins;                               /* in a row now (0 after a loss; Ladder.wins keeps how far the run got) */
    bool over;                              /* that loss ended the run */
} LadderResult;

void Ladder_New(Ladder *l, uint64_t seed);  /* keeps best */
/* The challenger at a rung (1-based). The same seed gives the same ladder. */
void Ladder_Foe(const Ladder *l, int rung, LadderFoe *out);
/* The next game: the pond, first to three, your crew as it comes against the rung's challenger. */
void Ladder_Setup(const Ladder *l, GameSetup *s, const int8_t slotTeam[MAX_PLAYERS], uint64_t seed);
void Ladder_Record(Ladder *l, const Game *g, LadderResult *out);
/* Giving up a game mid-way: a loss like any other, so the run is over. */
void Ladder_Forfeit(Ladder *l, LadderResult *out);
bool Ladder_Save(const Ladder *l);
bool Ladder_Load(Ladder *l);                /* false: no run saved (l is then empty but for best, 0 with no file) */
void Ladder_Delete(void);                   /* forgets the run, keeps best */

#endif
