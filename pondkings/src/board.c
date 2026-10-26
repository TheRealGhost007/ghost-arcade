#define _POSIX_C_SOURCE 200809L
#include "board.h"
#include "gear.h"
#include "safefile.h"
#include "teams.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* The notes in board order: index i is note i + 1. gear.c quotes each text
 * in its reward's "how", so change both together. */
static const NoteDef kNotes[BOARD_NOTES] = {
    {"Score a goal on the pond", GEAR_TOQUE_STRIPED, 1},
    {"Win a game", GEAR_STICK_BLACK, 1},
    {"Score a one-timer goal", GEAR_SCARF_STRIPED, 1},
    {"Knock down 5 cans in Tin cans", GEAR_STICK_WHITE, 1},
    {"Finish the Boot slalom", GEAR_TOQUE_BEANIE, 1},
    {"Land a body check", GEAR_JERSEY_YOKE, 1},
    {"Win 5 faceoffs in one game", GEAR_SCARF_CHECKED, 1},
    {"Play a Daily pond", GEAR_TOQUE_HEADBAND, 1},
    {"Make 10 saves in goal", GEAR_TOQUE_BOBBLE, 1},
    {"Score a slapshot goal", GEAR_STICK_GRAPHITE, 2},
    {"Win a game at the town rink", GEAR_JERSEY_HOOPS, 2},
    {"Win by three or more", GEAR_SCARF_LONG, 2},
    {"Win without letting one in", GEAR_TOQUE_EARFLAP, 2},
    {"Score a hat trick", GEAR_TOQUE_TWOTONE, 2},
    {"Win in sudden death", GEAR_SCARF_DOTS, 2},
    {"Win 3 in a row: King of the pond", GEAR_TOQUE_BEAR, 2},
    {"Keep the puck 20 s in Keep-away", GEAR_SCARF_FRINGE, 2},
    {"Score 5 one-timers in the drill", GEAR_JERSEY_SASH, 2},
    {"Score 3 in a row in the Shootout", GEAR_STICK_CANDY, 2},
    {"Win 7 in the Faceoffs drill", GEAR_JERSEY_LACES, 2},
    {"Win a game in the arena", GEAR_JERSEY_STAR, 3},
    {"Come back from 2 down to win", GEAR_JERSEY_CHEVRON, 3},
    {"Score from your own half", GEAR_TOQUE_SNOWFLAKE, 3},
    {"Beat a Hard team", GEAR_JERSEY_PINSTRIPE, 3},
    {"Make the Winter season playoffs", GEAR_JERSEY_HALVES, 3},
    {"Win a gold medal in a drill", GEAR_SCARF_RAINBOW, 3},
    {"Bury 5 pucks in snowbanks in a game", GEAR_TOQUE_LONG, 3},
    {"Stop 10 shooters in one In goal", GEAR_STICK_GREEN, 3},
    {"Beat all five town teams", GEAR_STICK_GOLD, 3},
    {"Score 100 goals with your crew", GEAR_SCARF_GOLD, 3},
};

#define TIERS 3
/* The counting notes (indexes) and what they count to. */
enum { NOTE_SAVES = 8, NOTE_TOWN = 28, NOTE_GOALS = 29 };
enum { SAVES_WANTED = 10, GOALS_WANTED = 100 };
#define ALL_TOWN ((1u << RIVAL_COUNT) - 1u)
#define ALL_GOLDS (((1u << DRILL_COUNT) - 1u) & ~(1u << DRILL_NONE))
#define COUNT_MAX 100000000L

/* The big wins that pay gear without a note, in milestone bit order. */
enum { MILESTONE_JOURNEY, MILESTONE_SEASON, MILESTONE_LADDER, MILESTONE_GOLDS, MILESTONES };
static const uint8_t kMilestoneGear[MILESTONES] = {GEAR_TOQUE_CROWN, GEAR_JERSEY_CHAMPS, GEAR_TOQUE_VIKING, GEAR_STICK_GLOW};
#define LADDER_MILESTONE 10     /* wins in a row on the pond */

const NoteDef *Board_Note(int i) { return i >= 0 && i < BOARD_NOTES ? &kNotes[i] : NULL; }

void Board_Clear(NoticeBoard *b) { memset(b, 0, sizeof(*b)); }

static int Bits(unsigned v) {
    int n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

static void Bump(int32_t *v, long n) {
    if (n <= 0) return;
    long long t = (long long)*v + n;
    *v = (int32_t)(t > COUNT_MAX ? COUNT_MAX : t < 0 ? 0 : t);
}

/* Whether a note is done by this game (the counters already include it).
 * "Win" always means a match the crew played and won. */
static bool Did(const NoticeBoard *b, const GameReport *r, int note) {
    bool crew = r->match && r->crewPlayed, won = crew && r->won, drill = r->kind == REPORT_DRILL;
    switch (note + 1) {
        /* the "you" notes count what the players did, not the computer beside them */
        case 1: return crew && r->venue == VENUE_POND && r->youGoals >= 1;
        case 2: return won;
        case 3: return crew && r->youOneTimers >= 1;
        case 4: return drill && r->drill == DRILL_CANS && r->count >= 5;
        case 5: return drill && r->drill == DRILL_SLALOM && r->drillFinished;
        case 6: return crew && r->youHits >= 1;
        case 7: return crew && r->youFaceoffs >= 5;
        case 8: return r->kind == REPORT_DAILY;
        case 9: return b->saves >= SAVES_WANTED;
        case 10: return crew && r->youSlaps >= 1;
        case 11: return won && r->venue == VENUE_RINK;
        case 12: return won && r->goalsFor - r->goalsAgainst >= 3;
        case 13: return won && r->goalsAgainst == 0;
        case 14: return crew && r->youBestGoals >= 3;
        case 15: return won && r->suddenDeath;
        case 16: return r->kind == REPORT_LADDER && won && r->ladderWins >= 3;
        case 17: return drill && r->drill == DRILL_KEEPAWAY && r->count >= 20 * TICK_HZ;
        case 18: return drill && r->drill == DRILL_ONETIMER && r->count >= 5;
        case 19: return r->kind == REPORT_SHOOTOUT && r->streak >= 3;
        case 20: return drill && r->drill == DRILL_FACEOFF && r->count >= 7;
        case 21: return won && r->venue == VENUE_ARENA;
        case 22: return won && r->maxDeficit >= 2;
        case 23: return crew && r->youOwnHalf >= 1;
        case 24: return won && r->theirLevel == DIFF_HARD;
        case 25: return r->playoffs;
        case 26: return drill && r->medal == MEDAL_GOLD;
        case 27: return crew && r->crewBuries >= 5;
        case 28: return r->kind == REPORT_INGOAL && r->points >= 10; /* shooters stopped: saved, or kept wide */
        case 29: return (b->beaten & ALL_TOWN) == ALL_TOWN;
        case 30: return b->crewGoals >= GOALS_WANTED;
        default: return false;
    }
}

/* Digits and '-' only ("2026-10-22"), reading at most inMax bytes of in. */
static void CleanDate(const char *in, size_t inMax, char *out, size_t size) {
    size_t n = 0;
    for (size_t i = 0; in && i < inMax && in[i] && n + 1 < size; i++) if ((in[i] >= '0' && in[i] <= '9') || in[i] == '-') out[n++] = in[i];
    if (size) out[n] = '\0';
}

void Board_Check(NoticeBoard *b, const GameReport *r, BoardNews *news) {
    BoardNews none;
    if (!news) news = &none;
    memset(news, 0, sizeof(*news));
    if (!b || !r) return;
    bool crew = r->match && r->crewPlayed, won = crew && r->won;
    /* the counters first: their notes look at the totals */
    if (r->inGoal) Bump(&b->saves, r->goalieSaves);
    if (crew) Bump(&b->crewGoals, r->goalsFor);
    if (won && r->opponent >= 0 && r->opponent < RIVAL_COUNT) b->beaten = (uint8_t)(b->beaten | 1u << r->opponent);
    if (r->kind == REPORT_DRILL && r->medal == MEDAL_GOLD && r->drill > DRILL_NONE && r->drill < DRILL_COUNT)
        b->golds = (uint8_t)(b->golds | 1u << r->drill);
    for (int i = 0; i < BOARD_NOTES; i++) {
        if (b->done[i] || !Did(b, r, i)) continue;
        b->done[i] = 1;
        CleanDate(r->date, sizeof(r->date), b->doneDate[i], sizeof(b->doneDate[i]));
        news->note[news->notes++] = i;
        news->gear[news->gears++] = kNotes[i].reward;
    }
    bool reached[MILESTONES] = {
        [MILESTONE_JOURNEY] = r->journeyChampion,
        [MILESTONE_SEASON] = r->seasonChampion,
        [MILESTONE_LADDER] = r->kind == REPORT_LADDER && won && r->ladderWins >= LADDER_MILESTONE,
        [MILESTONE_GOLDS] = (b->golds & ALL_GOLDS) == ALL_GOLDS,
    };
    for (int m = 0; m < MILESTONES; m++) {
        if (!reached[m] || (b->milestones >> m & 1u)) continue;
        b->milestones = (uint8_t)(b->milestones | 1u << m);
        news->gear[news->gears++] = kMilestoneGear[m];
    }
}

int Board_Pinned(const NoticeBoard *b, int out[], int max) {
    int n = 0;
    for (int tier = 1; tier <= TIERS; tier++)
        for (int i = 0; i < BOARD_NOTES; i++) {
            if (kNotes[i].tier != tier || (b && b->done[i])) continue;
            if (n >= BOARD_PINNED || (out && n >= max)) return n;
            if (out) out[n] = i;
            n++;
        }
    return n;
}

int Board_OwedGear(const NoticeBoard *b, int out[], int max) {
    int n = 0;
    if (!b) return 0;
    for (int i = 0; i < BOARD_NOTES; i++)
        if (b->done[i] && (!out || n < max)) { if (out) out[n] = kNotes[i].reward; n++; }
    for (int m = 0; m < MILESTONES; m++)
        if ((b->milestones >> m & 1u) && (!out || n < max)) { if (out) out[n] = kMilestoneGear[m]; n++; }
    return n;
}

int Board_DoneCount(const NoticeBoard *b) {
    int n = 0;
    for (int i = 0; i < BOARD_NOTES; i++) if (b->done[i]) n++;
    return n;
}

void Board_Progress(const NoticeBoard *b, int note, char *out, int size) {
    if (!out || size <= 0) return;
    out[0] = '\0';
    if (!b) return;
    long have, want;
    if (note == NOTE_SAVES) {
        have = b->saves;
        want = SAVES_WANTED;
    } else if (note == NOTE_TOWN) {
        have = Bits(b->beaten & ALL_TOWN);
        want = RIVAL_COUNT;
    } else if (note == NOTE_GOALS) {
        have = b->crewGoals;
        want = GOALS_WANTED;
    } else {
        return;
    }
    snprintf(out, (size_t)size, "%ld of %ld", have < 0 ? 0 : have > want ? want : have, want);
}

/* ------------------------------------------------------------ the file */

static bool DataPath(const char *file, char *out, size_t size, bool make) {
    const char *xdg = getenv("XDG_DATA_HOME");
    char base[512];
    if (xdg && xdg[0]) snprintf(base, sizeof(base), "%s", xdg);
    else {
        const char *home = getenv("HOME");
        if (!home || !home[0]) return false;
        snprintf(base, sizeof(base), "%s/.local/share", home);
    }
    char dir[600];
    snprintf(dir, sizeof(dir), "%s/pondkings", base);
    if (make) {
        if (!SafeFile_MakeDirs(dir)) return false; /* and any folder above it that is missing */
    }
    int n = snprintf(out, size, "%s/%s", dir, file);
    return n > 0 && (size_t)n < size;
}

/* One line, without its line break; a line too long for buf is skipped whole. */
static bool ReadLine(FILE *f, char *buf, int size) {
    for (;;) {
        /* found by looking for the line break itself, not by strlen: a stray
         * NUL byte in a damaged file would make a whole line look too long,
         * and skipping its "rest" would eat the next line */
        memset(buf, ' ', (size_t)size);
        if (!fgets(buf, size, f)) return false;
        if (memchr(buf, '\n', (size_t)size - 1) || feof(f)) {
            buf[strcspn(buf, "\r\n")] = '\0';
            return true;
        }
        int c;
        while ((c = fgetc(f)) != EOF && c != '\n') {}
    }
}

/* A whole number and nothing else: false (and *out untouched) otherwise. */
static bool ParseLong(const char *v, long *out) {
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v) return false;
    while (*end == ' ' || *end == '\t') end++;
    if (*end) return false;
    *out = n;
    return true;
}

bool Board_Save(const NoticeBoard *b) {
    if (!b) return false;
    char path[700];
    if (!DataPath("board.txt", path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    fprintf(f, "# Pond Kings: the notice board (noteN=the day it was done)\nversion=1\n");
    for (int i = 0; i < BOARD_NOTES; i++) {
        if (!b->done[i]) continue;
        char date[STATS_DATE_LEN];
        CleanDate(b->doneDate[i], sizeof(b->doneDate[i]), date, sizeof(date));
        fprintf(f, "note%d=%s\n", i + 1, date);
    }
    fprintf(f, "saves=%d\ngoals=%d\nbeaten=%u\ngolds=%u\nmilestones=%u\n", b->saves, b->crewGoals, b->beaten & ALL_TOWN, b->golds & ALL_GOLDS,
            b->milestones & ((1u << MILESTONES) - 1u));
    return SafeFile_Close(f);
}

bool Board_Load(NoticeBoard *b) {
    Board_Clear(b);
    char path[700];
    if (!DataPath("board.txt", path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool any = false;
    while (ReadLine(f, line, sizeof(line))) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        long n = 0;
        bool num = ParseLong(v, &n);
        any = true;
        if (!strncmp(k, "note", 4)) {
            long note = 0;
            if (k[4] >= '1' && k[4] <= '9' && ParseLong(k + 4, &note) && note >= 1 && note <= BOARD_NOTES) {
                b->done[note - 1] = 1;
                CleanDate(v, SIZE_MAX, b->doneDate[note - 1], sizeof(b->doneDate[note - 1]));
            }
            continue;
        }
        if (!num) continue; /* the rest are counts and bits: a bad one stays 0 */
        if (n < 0) n = 0;
        if (!strcmp(k, "saves")) b->saves = (int32_t)(n > COUNT_MAX ? COUNT_MAX : n);
        else if (!strcmp(k, "goals")) b->crewGoals = (int32_t)(n > COUNT_MAX ? COUNT_MAX : n);
        else if (!strcmp(k, "beaten")) b->beaten = (uint8_t)((unsigned long)n & ALL_TOWN);
        else if (!strcmp(k, "golds")) b->golds = (uint8_t)((unsigned long)n & ALL_GOLDS);
        else if (!strcmp(k, "milestones")) b->milestones = (uint8_t)((unsigned long)n & ((1u << MILESTONES) - 1u));
    }
    fclose(f);
    return any;
}
