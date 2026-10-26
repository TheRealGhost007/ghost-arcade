#define _POSIX_C_SOURCE 200809L
#include "stats.h"
#include "safefile.h"
#include "teams.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define STATS_MAX 100000000L    /* no total goes past this, in memory or on file */

/* Printable ASCII without '|', '=' and anything in drop, spaces trimmed at
 * both ends, at most size-1 characters, reading at most inMax bytes of in
 * (a field filled in by hand may not end in '\0'). Returns the length. */
static size_t CleanText(const char *in, size_t inMax, char *out, size_t size, const char *drop) {
    if (!out || size == 0) return 0;
    size_t n = 0;
    for (size_t i = 0; in && i < inMax && in[i] && n + 1 < size; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c < 32 || c > 126 || c == '|' || c == '=' || strchr(drop, c)) continue;
        if (c == ' ' && n == 0) continue;
        out[n++] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = '\0';
    return n;
}

/* Kids' and goalies' names, like the locker room's: no , ; either. */
static size_t CleanName(const char *in, size_t inMax, char *out, size_t size) { return CleanText(in, inMax, out, size, ",;"); }

/* Digits and '-' only ("2026-10-22"), reading at most inMax bytes of in. */
static void CleanDate(const char *in, size_t inMax, char *out, size_t size) {
    size_t n = 0;
    for (size_t i = 0; in && i < inMax && in[i] && n + 1 < size; i++) if ((in[i] >= '0' && in[i] <= '9') || in[i] == '-') out[n++] = in[i];
    if (size) out[n] = '\0';
}

static int16_t Count16(long v) { return (int16_t)(v < 0 ? 0 : v > INT16_MAX ? INT16_MAX : v); }

/* ------------------------------------------------------------ the report */

void Report_FromGame(GameReport *r, const Game *g, int kind, const char *const kidNames[TEAM_SIZE], const char *goalieName, const char *date) {
    memset(r, 0, sizeof(*r));
    r->kind = (uint8_t)(kind >= 0 && kind < REPORT_KIND_COUNT ? kind : REPORT_QUICK);
    r->opponent = -1;   /* main knows which town team it was */
    r->lastScorer = -1;
    for (int k = 0; k < TEAM_SIZE; k++) CleanName(kidNames ? kidNames[k] : NULL, SIZE_MAX, r->kidName[k], sizeof(r->kidName[k]));
    CleanName(goalieName, SIZE_MAX, r->goalieName, sizeof(r->goalieName));
    CleanDate(date, SIZE_MAX, r->date, sizeof(r->date));
    if (!g) return;
    const GameSetup *s = &g->setup;
    kind = r->kind;
    r->venue = s->venue;
    r->twist = s->twist;
    r->theirLevel = s->teamLevel[1];
    r->match = kind == REPORT_QUICK || kind == REPORT_JOURNEY || kind == REPORT_SEASON || kind == REPORT_LADDER || kind == REPORT_DAILY;
    bool onCrew = s->goalieBy[0] != 0;
    for (int p = 0; p < MAX_PLAYERS; p++) if (s->slotTeam[p] == 0) onCrew = true;
    r->crewPlayed = onCrew || (r->match && kind != REPORT_QUICK); /* every mode but a quick game puts its players on the crew */
    r->won = r->match && g->phase == PH_OVER && g->winner == 0;
    r->shutout = r->won && g->score[1] == 0;
    r->suddenDeath = r->match && s->goalsToWin == 0 && g->period > s->periods;
    r->goalsFor = Count16(g->score[0]);
    r->goalsAgainst = Count16(g->score[1]);
    r->maxDeficit = Count16(g->maxDeficit[0]);
    for (int k = 0; k < TEAM_SIZE; k++) {
        const Skater *sk = &g->sk[k];
        r->kidGoals[k] = Count16(sk->goals);
        r->kidAssists[k] = Count16(sk->assists);
        r->kidShots[k] = Count16(sk->shots);
        r->kidOneTimers[k] = Count16(sk->oneTimerGoals);
        r->kidSlaps[k] = Count16(sk->slapGoals);
        r->kidHits[k] = Count16(sk->hits);
    }
    if (g->lastGoalTeam == 0 && g->lastScorer >= 0 && g->lastScorer < TEAM_SIZE) r->lastScorer = g->lastScorer;
    /* the crew's players' own doings, and who did each thing first */
    const Credits *c = &g->credit;
    for (int p = 0; p < MAX_PLAYERS; p++) {
        if (s->slotTeam[p] != 0) continue;
        r->youGoals = Count16((long)r->youGoals + c->goals[p]);
        r->youOneTimers = Count16((long)r->youOneTimers + c->oneTimers[p]);
        r->youSlaps = Count16((long)r->youSlaps + c->slaps[p]);
        r->youOwnHalf = Count16((long)r->youOwnHalf + c->ownHalf[p]);
        r->youHits = Count16((long)r->youHits + c->hits[p]);
        r->youFaceoffs = Count16((long)r->youFaceoffs + c->faceoffs[p]);
        if (c->goals[p] > r->youBestGoals) r->youBestGoals = Count16(c->goals[p]);
    }
    r->crewBuries = Count16(c->buries[0]);
    r->firstGoal = c->firstGoal[0] >= 0 && c->firstGoal[0] < TEAM_SIZE ? c->firstGoal[0] : -1;
    r->firstOneTimer = c->firstOneTimer[0] >= 0 && c->firstOneTimer[0] < TEAM_SIZE ? c->firstOneTimer[0] : -1;
    r->firstSlap = c->firstSlap[0] >= 0 && c->firstSlap[0] < TEAM_SIZE ? c->firstSlap[0] : -1;
    r->firstOwnHalf = c->firstOwnHalf[0] >= 0 && c->firstOwnHalf[0] < TEAM_SIZE ? c->firstOwnHalf[0] : -1;
    r->firstHit = c->firstHit[0] >= 0 && c->firstHit[0] < TEAM_SIZE ? c->firstHit[0] : -1;
    r->ownHalfGoals = Count16(g->ownHalfGoals[0]);
    r->faceoffsWon = Count16(g->faceoffsWon[0]);
    r->buries = Count16(g->buries);
    if (r->match && s->goalieBy[0] != 0) {
        r->inGoal = true;
        r->goalieSaves = Count16(g->gk[0].saves);
        r->goalieAgainst = Count16(g->score[1]);
    }
    if (kind == REPORT_SHOOTOUT) {
        r->points = g->score[0] > 0 ? g->score[0] : 0;
        r->streak = Count16(g->soBestStreak);
    } else if (kind == REPORT_INGOAL) {
        /* the player is the goalie and the town's kids skate in: team 0 is the shooters.
         * Saves are the ones he made; points, the shooters who didn't score (wide ones too) */
        r->inGoal = true;
        r->goalieSaves = Count16(g->gk[1].saves);
        r->goalieAgainst = Count16(g->score[0]);
        r->points = g->soMisses > 0 ? g->soMisses : 0;
    } else if (kind == REPORT_DRILL) {
        r->drill = (uint8_t)(s->drill < DRILL_COUNT ? s->drill : DRILL_NONE);
        r->medal = (uint8_t)(g->drill.medal < MEDAL_COUNT ? g->drill.medal : MEDAL_NONE);
        r->points = g->drill.points > 0 ? g->drill.points : 0;
        r->count = r->drill == DRILL_KEEPAWAY ? Count16(g->drill.held) : Count16(g->drill.count);
        r->drillFinished = g->drill.finished != 0;
    }
}

/* ------------------------------------------------------------ each kid's numbers */

void Stats_Clear(CrewStats *s) { memset(s, 0, sizeof(*s)); }

static void Bump(int32_t *v, long n) {
    if (n <= 0) return;
    long long t = (long long)*v + n;
    *v = (int32_t)(t > STATS_MAX ? STATS_MAX : t < 0 ? 0 : t);
}

static int KidCount(const CrewStats *s) { return s->count < 0 ? 0 : s->count > STATS_KIDS ? STATS_KIDS : s->count; }

static int FindKid(const CrewStats *s, const char *name) {
    for (int i = 0; i < KidCount(s); i++) if (!strncmp(s->kid[i].name, name, STATS_NAME_LEN)) return i;
    return -1;
}

/* A kid's row: theirs, a new one, or with the list full the row of whoever
 * has played least and isn't in this game. -1 when there's no room at all. */
static int KidRow(CrewStats *s, const char *name, char playing[TEAM_SIZE][STATS_NAME_LEN]) {
    int i = FindKid(s, name);
    if (i >= 0) return i;
    s->count = KidCount(s);
    if (s->count < STATS_KIDS) {
        i = s->count++;
    } else {
        for (int k = 0; k < STATS_KIDS; k++) {
            bool now = false;
            for (int m = 0; m < TEAM_SIZE; m++) if (!strcmp(s->kid[k].name, playing[m])) now = true;
            if (!now && (i < 0 || s->kid[k].games < s->kid[i].games)) i = k;
        }
        if (i < 0) return -1;
    }
    memset(&s->kid[i], 0, sizeof(s->kid[i]));
    snprintf(s->kid[i].name, sizeof(s->kid[i].name), "%.*s", STATS_NAME_LEN - 1, name);
    s->kid[i].bestAgainst = -1;
    return i;
}

void Stats_Add(CrewStats *s, const GameReport *r) {
    if (!s || !r) return;
    if (r->match && r->crewPlayed) {
        Bump(&s->games, 1);
        if (r->won) Bump(&s->wins, 1);
        Bump(&s->crewGoals, r->goalsFor);
        char names[TEAM_SIZE][STATS_NAME_LEN];
        for (int k = 0; k < TEAM_SIZE; k++) CleanName(r->kidName[k], sizeof(r->kidName[k]), names[k], sizeof(names[k]));
        for (int k = 0; k < TEAM_SIZE; k++) {
            if (!names[k][0]) continue;
            bool again = false; /* two places with one name: one game, both kids' numbers */
            for (int m = 0; m < k; m++) if (!strcmp(names[m], names[k])) again = true;
            int i = KidRow(s, names[k], names);
            if (i < 0) continue;
            KidStats *ks = &s->kid[i];
            if (!again) {
                Bump(&ks->games, 1);
                if (r->won) Bump(&ks->wins, 1);
            }
            Bump(&ks->goals, r->kidGoals[k]);
            Bump(&ks->assists, r->kidAssists[k]);
            Bump(&ks->shots, r->kidShots[k]);
            Bump(&ks->oneTimers, r->kidOneTimers[k]);
            Bump(&ks->slaps, r->kidSlaps[k]);
            Bump(&ks->hits, r->kidHits[k]);
            if (r->kidGoals[k] >= 3) Bump(&ks->hatTricks, 1);
            int points = (r->kidGoals[k] > 0 ? r->kidGoals[k] : 0) + (r->kidAssists[k] > 0 ? r->kidAssists[k] : 0);
            if (points > ks->bestPoints) {
                ks->bestPoints = Count16(points);
                CleanDate(r->date, sizeof(r->date), ks->bestDate, sizeof(ks->bestDate));
                ks->bestAgainst = (int8_t)(r->opponent >= 0 && r->opponent < RIVAL_COUNT ? r->opponent : -1);
            }
        }
    }
    if (r->match && r->inGoal) {
        Bump(&s->goalieGames, 1);
        Bump(&s->goalieSaves, r->goalieSaves);
        Bump(&s->goalieAgainst, r->goalieAgainst);
        if (r->won && r->goalieAgainst == 0) Bump(&s->goalieShutouts, 1);
    }
    if (r->kind == REPORT_INGOAL) { /* In goal is a game in goal too: "0 games, 12 saves" made no sense */
        Bump(&s->goalieGames, 1);
        Bump(&s->goalieSaves, r->goalieSaves);
        Bump(&s->goalieAgainst, r->goalieAgainst);
    }
}

bool Stats_Rename(CrewStats *s, const char *from, const char *to) {
    if (!s || !from || !to || !to[0] || strcmp(from, to) == 0) return false;
    int i = FindKid(s, from);
    if (i < 0 || FindKid(s, to) >= 0) return false; /* nothing to move, or that name has numbers of its own */
    snprintf(s->kid[i].name, sizeof(s->kid[i].name), "%s", to);
    return true;
}

const KidStats *Stats_Kid(const CrewStats *s, const char *name) {
    if (!s || !name || !name[0]) return NULL;
    int i = FindKid(s, name);
    return i >= 0 ? &s->kid[i] : NULL;
}

/* Points, then goals, most first; then the order they joined, so it's total. */
static bool Ahead(const KidStats *a, int ia, const KidStats *b, int ib) {
    long pa = (long)a->goals + a->assists, pb = (long)b->goals + b->assists;
    if (pa != pb) return pa > pb;
    if (a->goals != b->goals) return a->goals > b->goals;
    return ia < ib;
}

int Stats_Order(const CrewStats *s, int order[], int max) {
    int all[STATS_KIDS], n = KidCount(s);
    for (int i = 0; i < n; i++) {
        int j = i;
        while (j > 0 && Ahead(&s->kid[i], i, &s->kid[all[j - 1]], all[j - 1])) {
            all[j] = all[j - 1];
            j--;
        }
        all[j] = i;
    }
    if (!order) return n;
    if (n > max) n = max < 0 ? 0 : max;
    for (int i = 0; i < n; i++) order[i] = all[i];
    return n;
}

/* ------------------------------------------------------------ the scrapbook */

static const char *const kFirstTitle[FIRST_COUNT] = {
    "First goal", "First win", "First one-timer goal", "First slapshot goal", "First hat trick", "First shutout",
    "First win at the town rink", "First win in the arena", "First comeback", "First sudden-death winner",
    "First goal from your own half", "First body check", "First save in goal", "First win in goal", "First shootout goal",
    "First Daily pond", "First medal", "First gold medal", "First King of the pond win", "First playoffs",
    "First Winter season title", "First Journey title",
};

/* scrapbook.txt's keys: names, so the file reads well and never depends on the enum's order */
static const char *const kFirstKey[FIRST_COUNT] = {
    "goal", "win", "onetimer", "slapshot", "hattrick", "shutout", "rinkwin", "arenawin", "comeback", "suddendeath", "ownhalf",
    "bodycheck", "save", "goaliewin", "shootoutgoal", "daily", "medal", "gold", "ladder", "playoffs", "season", "journey",
};

void Scrapbook_Clear(Scrapbook *b) { memset(b, 0, sizeof(*b)); }

const char *Scrapbook_Title(int kind) { return kind >= 0 && kind < FIRST_COUNT ? kFirstTitle[kind] : ""; }

int Scrapbook_Count(const Scrapbook *b) {
    int n = 0;
    for (int k = 0; k < FIRST_COUNT; k++) if (b->e[k].have) n++;
    return n;
}

static const char *VenueWords(int venue) {
    static const char *const kWords[VENUE_COUNT] = {"the pond", "the town rink", "the arena"};
    return venue >= 0 && venue < VENUE_COUNT ? kWords[venue] : "the pond";
}

/* "against the Snowplows at the pond"; "at the pond" for a friend's or an all-star crew */
static void Against(const GameReport *r, char *out, size_t size) {
    if (r->opponent >= 0 && r->opponent < RIVAL_COUNT) snprintf(out, size, "against the %s at %s", Team_Rival(r->opponent)->name, VenueWords(r->venue));
    else snprintf(out, size, "at %s", VenueWords(r->venue));
}

/* "3-1 against the Snowplows"; "3-1 at the pond" */
static void ScoreLine(const GameReport *r, char *out, size_t size) {
    if (r->opponent >= 0 && r->opponent < RIVAL_COUNT) snprintf(out, size, "%d-%d against the %s", r->goalsFor, r->goalsAgainst, Team_Rival(r->opponent)->name);
    else snprintf(out, size, "%d-%d at %s", r->goalsFor, r->goalsAgainst, VenueWords(r->venue));
}

/* The first of the crew's kids with at least `least` of something, or -1. */
static int KidWith(const int16_t v[TEAM_SIZE], int least) {
    for (int k = 0; k < TEAM_SIZE; k++) if (v[k] >= least) return k;
    return -1;
}

static void Who(char *who, const char *name) { CleanName(name, STATS_NAME_LEN, who, STATS_NAME_LEN); }

/* Did this game make a first of this kind? Then who it was about and what happened. */
static bool Happened(const GameReport *r, int kind, char *who, char *what, size_t whatSize) {
    bool crew = r->match && r->crewPlayed, won = crew && r->won;
    int k = -1;
    switch (kind) {
        /* the kid who did it first in the game (the game keeps who), or a kid who did it */
        case FIRST_GOAL: k = crew ? (r->firstGoal >= 0 ? r->firstGoal : KidWith(r->kidGoals, 1)) : -1; break;
        case FIRST_ONE_TIMER: k = crew ? (r->firstOneTimer >= 0 ? r->firstOneTimer : KidWith(r->kidOneTimers, 1)) : -1; break;
        case FIRST_SLAPSHOT: k = crew ? (r->firstSlap >= 0 ? r->firstSlap : KidWith(r->kidSlaps, 1)) : -1; break;
        case FIRST_HAT_TRICK: k = crew ? KidWith(r->kidGoals, 3) : -1; break;
        case FIRST_BODY_CHECK: k = crew ? (r->firstHit >= 0 ? r->firstHit : KidWith(r->kidHits, 1)) : -1; break;
        case FIRST_OWN_HALF:
            if (!crew || r->ownHalfGoals < 1) return false;
            k = r->firstOwnHalf;
            if (k >= 0) Who(who, r->kidName[k]);
            Against(r, what, whatSize);
            return true;
        case FIRST_WIN: if (!won) return false; break;
        case FIRST_SHUTOUT: if (!won || r->goalsAgainst != 0) return false; break;
        case FIRST_RINK_WIN: if (!won || r->venue != VENUE_RINK) return false; break;
        case FIRST_ARENA_WIN: if (!won || r->venue != VENUE_ARENA) return false; break;
        case FIRST_COMEBACK: if (!won || r->maxDeficit < 2) return false; break;
        case FIRST_SUDDEN_DEATH:
            if (!won || !r->suddenDeath) return false;
            if (r->lastScorer >= 0 && r->lastScorer < TEAM_SIZE) Who(who, r->kidName[r->lastScorer]);
            break;
        case FIRST_SAVE:
            if (!r->inGoal || r->goalieSaves < 1) return false;
            Who(who, r->goalieName);
            if (r->kind == REPORT_INGOAL) snprintf(what, whatSize, "against the town's shooters");
            else Against(r, what, whatSize);
            return true;
        case FIRST_GOALIE_WIN:
            if (!won || !r->inGoal) return false;
            Who(who, r->goalieName);
            break;
        case FIRST_SHOOTOUT_GOAL:
            if (r->kind != REPORT_SHOOTOUT || r->points < 1) return false;
            Who(who, r->kidName[0]);
            snprintf(what, whatSize, "%ld goal%s in the Shootout", r->points, r->points == 1 ? "" : "s");
            return true;
        case FIRST_DAILY: if (r->kind != REPORT_DAILY) return false; break;
        case FIRST_MEDAL:
        case FIRST_GOLD: {
            static const char *const kMedal[MEDAL_COUNT] = {"", "Bronze", "Silver", "Gold"};
            bool any = r->medal > MEDAL_NONE && r->medal < MEDAL_COUNT;
            if (r->kind != REPORT_DRILL || r->drill <= DRILL_NONE || r->drill >= DRILL_COUNT || !any) return false;
            if (kind == FIRST_GOLD && r->medal != MEDAL_GOLD) return false;
            const char *drill = Game_DrillName(r->drill);
            Who(who, r->kidName[0]);
            snprintf(what, whatSize, "%s in %s", kMedal[r->medal], drill ? drill : "a drill");
            return true;
        }
        case FIRST_LADDER: if (r->kind != REPORT_LADDER || !won || r->ladderWins < 1) return false; break;
        case FIRST_PLAYOFFS: if (!r->playoffs) return false; break;
        case FIRST_SEASON: if (!r->seasonChampion) return false; break;
        case FIRST_JOURNEY: if (!r->journeyChampion) return false; break;
        default: return false;
    }
    switch (kind) {
        case FIRST_GOAL: case FIRST_ONE_TIMER: case FIRST_SLAPSHOT: case FIRST_HAT_TRICK: case FIRST_BODY_CHECK:
            if (k < 0) return false;
            Who(who, r->kidName[k]);
            Against(r, what, whatSize);
            return true;
        default:
            ScoreLine(r, what, whatSize); /* a win, a title, a daily: the game that did it */
            return true;
    }
}

int Scrapbook_Note(Scrapbook *b, const GameReport *r, int fresh[], int max) {
    if (!b || !r) return 0;
    int n = 0;
    for (int kind = 0; kind < FIRST_COUNT; kind++) {
        ScrapEntry *e = &b->e[kind];
        if (e->have) continue;
        char who[STATS_NAME_LEN] = "", what[sizeof(e->what)] = "";
        if (!Happened(r, kind, who, what, sizeof(what))) continue;
        e->have = 1;
        CleanDate(r->date, sizeof(r->date), e->date, sizeof(e->date));
        memcpy(e->who, who, sizeof(who));
        memcpy(e->what, what, sizeof(what));
        if (!fresh) n++; /* with no fresh[], how many firsts it made */
        else if (n < max) fresh[n++] = kind;
    }
    return n;
}

/* ------------------------------------------------------------ the files */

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

/* A count from the file: 0..STATS_MAX, 0 when it isn't a number. */
static int32_t FileCount(const char *v) {
    long n = 0;
    if (!ParseLong(v, &n)) return 0;
    return (int32_t)(n < 0 ? 0 : n > STATS_MAX ? STATS_MAX : n);
}

/* Splits s in place at sep into at most max fields; returns how many. */
static int Split(char *s, char sep, char *field[], int max) {
    int n = 0;
    while (n < max) {
        field[n++] = s;
        char *at = strchr(s, sep);
        if (!at) break;
        *at = '\0';
        s = at + 1;
    }
    return n;
}

bool Stats_Save(const CrewStats *s) {
    if (!s) return false;
    char path[700];
    if (!DataPath("stats.txt", path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    fprintf(f, "# Pond Kings: the crew's numbers\nversion=1\n");
    fprintf(f, "games=%d\nwins=%d\ngoals=%d\ngoaliegames=%d\ngoaliesaves=%d\ngoalieagainst=%d\ngoalieshutouts=%d\n", s->games, s->wins,
            s->crewGoals, s->goalieGames, s->goalieSaves, s->goalieAgainst, s->goalieShutouts);
    /* name,games,wins,goals,assists,shots,one-timers,slapshots,hits,hat tricks,best points,best date,best against */
    for (int i = 0; i < KidCount(s); i++) {
        const KidStats *k = &s->kid[i];
        char name[STATS_NAME_LEN], date[STATS_DATE_LEN];
        if (!CleanName(k->name, sizeof(k->name), name, sizeof(name))) continue;
        CleanDate(k->bestDate, sizeof(k->bestDate), date, sizeof(date));
        fprintf(f, "kid=%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s,%d\n", name, k->games, k->wins, k->goals, k->assists, k->shots, k->oneTimers,
                k->slaps, k->hits, k->hatTricks, k->bestPoints, date, k->bestAgainst);
    }
    return SafeFile_Close(f);
}

static void LoadKid(CrewStats *s, char *v) {
    char *field[13];
    int n = Split(v, ',', field, 13);
    char name[STATS_NAME_LEN];
    if (s->count >= STATS_KIDS || !CleanName(field[0], SIZE_MAX, name, sizeof(name)) || FindKid(s, name) >= 0) return;
    KidStats *k = &s->kid[s->count++];
    memset(k, 0, sizeof(*k));
    snprintf(k->name, sizeof(k->name), "%s", name);
    int32_t *counts[9] = {&k->games, &k->wins, &k->goals, &k->assists, &k->shots, &k->oneTimers, &k->slaps, &k->hits, &k->hatTricks};
    for (int i = 0; i < 9 && i + 1 < n; i++) *counts[i] = FileCount(field[i + 1]);
    if (k->wins > k->games) k->wins = k->games;
    if (k->hatTricks > k->games) k->hatTricks = k->games;
    k->bestPoints = n > 10 ? Count16(FileCount(field[10])) : 0;
    if (n > 11) CleanDate(field[11], SIZE_MAX, k->bestDate, sizeof(k->bestDate));
    long against = -1;
    k->bestAgainst = (int8_t)(n > 12 && ParseLong(field[12], &against) && against >= 0 && against < RIVAL_COUNT ? against : -1);
}

bool Stats_Load(CrewStats *s) {
    Stats_Clear(s);
    char path[700];
    if (!DataPath("stats.txt", path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool any = false;
    while (ReadLine(f, line, sizeof(line))) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *k = line;
        char *v = eq + 1;
        any = true;
        if (!strcmp(k, "kid")) LoadKid(s, v);
        else if (!strcmp(k, "games")) s->games = FileCount(v);
        else if (!strcmp(k, "wins")) s->wins = FileCount(v);
        else if (!strcmp(k, "goals")) s->crewGoals = FileCount(v);
        else if (!strcmp(k, "goaliegames")) s->goalieGames = FileCount(v);
        else if (!strcmp(k, "goaliesaves")) s->goalieSaves = FileCount(v);
        else if (!strcmp(k, "goalieagainst")) s->goalieAgainst = FileCount(v);
        else if (!strcmp(k, "goalieshutouts")) s->goalieShutouts = FileCount(v);
    }
    fclose(f);
    if (s->wins > s->games) s->wins = s->games;
    if (s->goalieShutouts > s->goalieGames) s->goalieShutouts = s->goalieGames;
    return any;
}

bool Scrapbook_Save(const Scrapbook *b) {
    if (!b) return false;
    char path[700];
    if (!DataPath("scrapbook.txt", path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    fprintf(f, "# Pond Kings: the scrapbook of firsts (date|who|what)\nversion=1\n");
    for (int kind = 0; kind < FIRST_COUNT; kind++) {
        const ScrapEntry *e = &b->e[kind];
        if (!e->have) continue;
        char date[STATS_DATE_LEN], who[STATS_NAME_LEN], what[sizeof(e->what)];
        CleanDate(e->date, sizeof(e->date), date, sizeof(date));
        CleanName(e->who, sizeof(e->who), who, sizeof(who));
        CleanText(e->what, sizeof(e->what), what, sizeof(what), "");
        fprintf(f, "%s=%s|%s|%s\n", kFirstKey[kind], date, who, what);
    }
    return SafeFile_Close(f);
}

bool Scrapbook_Load(Scrapbook *b) {
    Scrapbook_Clear(b);
    char path[700];
    if (!DataPath("scrapbook.txt", path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool any = false;
    while (ReadLine(f, line, sizeof(line))) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        any = true;
        for (int kind = 0; kind < FIRST_COUNT; kind++) {
            if (strcmp(line, kFirstKey[kind]) != 0) continue;
            ScrapEntry *e = &b->e[kind];
            char *field[3] = {"", "", ""};
            Split(eq + 1, '|', field, 3);
            e->have = 1;
            CleanDate(field[0], SIZE_MAX, e->date, sizeof(e->date));
            CleanName(field[1], SIZE_MAX, e->who, sizeof(e->who));
            CleanText(field[2], SIZE_MAX, e->what, sizeof(e->what), "");
        }
    }
    fclose(f);
    return any;
}
