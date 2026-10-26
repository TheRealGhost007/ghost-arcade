#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "stats.h"

/* The town's notice board: thirty small challenges pinned up a few at a
 * time, easy ones first. Each one done pays out a piece of gear (gear.h).
 * A few big wins pay gear without a note: the Journey, the Winter season,
 * ten wins in a row on the pond, a gold medal in every drill. Saved to
 * $XDG_DATA_HOME/pondkings/board.txt. No raylib. */

#define BOARD_NOTES 30
#define BOARD_PINNED 9          /* notes up on the board at once */

typedef struct {
    const char *text;           /* "Win a game at the town rink" (fits a note: 30 characters or so) */
    uint8_t reward;             /* the gear it pays (gear.h id) */
    uint8_t tier;               /* 1 easy .. 3 hard: easier ones get pinned first */
} NoteDef;

typedef struct {
    uint8_t done[BOARD_NOTES];
    char doneDate[BOARD_NOTES][STATS_DATE_LEN];
    int32_t saves;              /* in goal, all time (one note wants ten) */
    int32_t crewGoals;          /* the crew's, all time (one note wants a hundred) */
    uint8_t beaten;             /* bit r: town team r beaten */
    uint8_t golds;              /* bit d: a gold medal in drill d */
    uint8_t milestones;         /* bit m: milestone m's gear given */
} NoticeBoard;

/* What a game did on the board. */
typedef struct {
    int note[BOARD_NOTES];      /* notes newly done */
    int notes;
    int gear[BOARD_NOTES + 4];  /* gear newly earned: the notes' and the milestones' */
    int gears;
} BoardNews;

const NoteDef *Board_Note(int i);          /* NULL out of range */
void Board_Clear(NoticeBoard *b);
/* After any finished game or drill: what it did. Changes b; the caller gives the gear and saves. */
void Board_Check(NoticeBoard *b, const GameReport *r, BoardNews *news);
int Board_Pinned(const NoticeBoard *b, int out[], int max); /* the notes up now, in board order */
int Board_DoneCount(const NoticeBoard *b);
/* Every piece of gear the board has paid out so far (done notes, milestones
 * reached), to give back to a profile that lost some. Returns how many. */
int Board_OwedGear(const NoticeBoard *b, int out[], int max);
/* How far along a counting note is ("4 of 10"), into out; "" when it doesn't count. */
void Board_Progress(const NoticeBoard *b, int note, char *out, int size);
bool Board_Load(NoticeBoard *b);           /* false, cleared, when there's no file */
bool Board_Save(const NoticeBoard *b);

#endif
