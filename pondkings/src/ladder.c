#define _POSIX_C_SOURCE 200809L
#include "ladder.h"
#include "safefile.h"
#include "teams.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define TOWN_RUNGS RIVAL_COUNT  /* rungs 1..5: the town's teams, once each */
#define WEATHER_FROM 4          /* the weather turns on rung 4, 7, 10, ... */
#define WEATHER_EVERY 3
#define RUNG_MAX 30000
#define WINS_MAX 9999
#define POINTS_MAX 1000000000L

/* The all-star crews, in turn from rung 6 (then round again). */
static const char *const kAllStars[] = {"Night Owls", "Old-Timers", "Hat Trick Club", "Black Ice", "Icebreakers", "Snowdrift Kings", "Last Light", "The Champs"};
#define ALL_STARS (int)(sizeof(kAllStars) / sizeof(kAllStars[0]))

/* The streams of the ladder's randomness. Every rung is worked out from the
 * seed alone, so any rung can be asked for in any order and comes out the same. */
enum { KEY_TOWN = 1, KEY_COLOURS = 2, KEY_KIDS = 3, KEY_TWIST = 4 };

static int Clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }

static uint64_t Stream(uint64_t seed, int kind, int index) {
    uint64_t z = seed + 0x9E3779B97F4A7C15ull * (((uint64_t)kind << 32) + (uint32_t)index + 1);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return z ? z : 1;
}

static uint32_t Next(uint64_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    return (uint32_t)(*s >> 32);
}

static int Below(uint64_t *s, int n) { return n > 0 ? (int)(Next(s) % (uint32_t)n) : 0; }

static void Shuffle(uint64_t r, int *a, int n) {
    for (int i = 0; i < n; i++) a[i] = i;
    for (int i = n - 1; i > 0; i--) {
        int k = Below(&r, i + 1);
        int t = a[i]; a[i] = a[k]; a[k] = t;
    }
}

static void Copy(char *dst, size_t size, const char *src) { snprintf(dst, size, "%s", src ? src : ""); }

/* The order the town's teams come out in. */
static void TownOrder(uint64_t seed, int order[RIVAL_COUNT]) { Shuffle(Stream(seed, KEY_TOWN, 0), order, RIVAL_COUNT); }

/* Whose colours an all-star crew wears: every town team's once in each run
 * of five rungs, and never the colours the crew before it wore. Only a
 * block's first two places ever swap, so the last of the block before is
 * known without working out the whole ladder below. */
static int AllStarColours(uint64_t seed, int rung) {
    int n = rung - TOWN_RUNGS - 1, block = n / RIVAL_COUNT;
    int now[RIVAL_COUNT], before[RIVAL_COUNT];
    Shuffle(Stream(seed, KEY_COLOURS, block), now, RIVAL_COUNT);
    if (block == 0) TownOrder(seed, before);
    else Shuffle(Stream(seed, KEY_COLOURS, block - 1), before, RIVAL_COUNT);
    if (now[0] == before[RIVAL_COUNT - 1]) { int t = now[0]; now[0] = now[1]; now[1] = t; }
    return now[n % RIVAL_COUNT];
}

/* Five of the town's twenty-five kids, nobody twice, lined up quick to big. */
static void AllStarKids(uint64_t seed, int rung, LadderFoe *f) {
    enum { TOWN_KIDS = RIVAL_COUNT * TEAM_SIZE };
    uint64_t r = Stream(seed, KEY_KIDS, rung);
    int pool[TOWN_KIDS];
    for (int i = 0; i < TOWN_KIDS; i++) pool[i] = i;
    for (int k = 0; k < TEAM_SIZE; k++) {
        int j = k + Below(&r, TOWN_KIDS - k);
        int t = pool[k]; pool[k] = pool[j]; pool[j] = t;
    }
    /* in roster order (their places on their own teams), so the line-up reads like any other */
    for (int k = 1; k < TEAM_SIZE; k++)
        for (int j = k; j > 0 && pool[j] % TEAM_SIZE < pool[j - 1] % TEAM_SIZE; j--) {
            int t = pool[j]; pool[j] = pool[j - 1]; pool[j - 1] = t;
        }
    for (int k = 0; k < TEAM_SIZE; k++) {
        const TeamStyle *t = Team_Rival(pool[k] / TEAM_SIZE);
        int place = pool[k] % TEAM_SIZE; /* a kid's build goes with their place on their team's roster */
        Copy(f->kid[k], LADDER_NAME_LEN, t->kids[place]);
        f->build[k] = (uint8_t)Game_RosterBuild(place);
        f->trait[k] = t->traits[place] < TRAIT_COUNT ? t->traits[place] : TRAIT_NONE;
    }
}

static int TwistAt(uint64_t seed, int rung) {
    if (rung < WEATHER_FROM || (rung - WEATHER_FROM) % WEATHER_EVERY != 0) return TWIST_NONE;
    uint64_t r = Stream(seed, KEY_TWIST, rung);
    return 1 + Below(&r, TWIST_COUNT - 1);
}

void Ladder_Foe(const Ladder *l, int rung, LadderFoe *out) {
    memset(out, 0, sizeof(*out));
    rung = Clampi(rung, 1, RUNG_MAX);
    uint64_t seed = l->seed ? l->seed : 1;
    if (rung <= TOWN_RUNGS) {
        int order[RIVAL_COUNT];
        TownOrder(seed, order);
        int r = order[rung - 1];
        const TeamStyle *t = Team_Rival(r);
        Copy(out->name, sizeof(out->name), t->name);
        out->colours = out->town = (int8_t)r;
        for (int k = 0; k < TEAM_SIZE; k++) {
            Copy(out->kid[k], LADDER_NAME_LEN, t->kids[k]);
            out->build[k] = (uint8_t)Game_RosterBuild(k);
            out->trait[k] = t->traits[k] < TRAIT_COUNT ? t->traits[k] : TRAIT_NONE;
        }
        out->level = rung <= 2 ? DIFF_EASY : DIFF_NORMAL;
    } else {
        int steps = rung - TOWN_RUNGS; /* rougher every rung, up to a point */
        Copy(out->name, sizeof(out->name), kAllStars[(rung - TOWN_RUNGS - 1) % ALL_STARS]);
        out->colours = (int8_t)AllStarColours(seed, rung);
        out->town = -1;
        AllStarKids(seed, rung, out);
        out->level = DIFF_HARD;
        out->lean.check = out->lean.shoot = (int8_t)(4 * steps < 30 ? 4 * steps : 30);
        out->lean.pass = (int8_t)(2 * steps < 20 ? 2 * steps : 20);
    }
    out->twist = (uint8_t)TwistAt(seed, rung);
}

void Ladder_New(Ladder *l, uint64_t seed) {
    int16_t best = (int16_t)Clampi(l->best, 0, WINS_MAX);
    memset(l, 0, sizeof(*l));
    l->active = 1;
    l->seed = seed ? seed : 1;
    l->best = best;
}

void Ladder_Setup(const Ladder *l, GameSetup *s, const int8_t slotTeam[MAX_PLAYERS], uint64_t seed) {
    LadderFoe foe;
    Ladder_Foe(l, l->wins + 1, &foe);
    Game_DefaultSetup(s, seed);
    s->venue = VENUE_POND;
    s->mode = MODE_MATCH;
    s->goalsToWin = LADDER_GOALS;
    s->periods = 1;
    s->periodSeconds = 180; /* no clock runs; the snow piles up as over three minutes */
    s->twist = foe.twist;
    if (slotTeam)
        for (int p = 0; p < MAX_PLAYERS; p++) s->slotTeam[p] = (int8_t)(slotTeam[p] >= 0 ? 0 : -1);
    for (int k = 0; k < TEAM_SIZE; k++) {
        s->build[0][k] = (uint8_t)Game_RosterBuild(k);
        s->trait[0][k] = TRAIT_NONE;
        s->build[1][k] = foe.build[k];
        s->trait[1][k] = foe.trait[k];
    }
    s->teamLevel[0] = DIFF_NORMAL;
    s->teamLevel[1] = foe.level;
    s->lean[1] = foe.lean;
}

void Ladder_Forfeit(Ladder *l, LadderResult *out) {
    LadderResult none;
    if (!out) out = &none;
    memset(out, 0, sizeof(*out));
    if (!l || !l->active || l->over) return;
    l->active = 0;
    l->over = 1;
    out->won = false;
    out->over = true;
    out->wins = 0;
}

void Ladder_Record(Ladder *l, const Game *g, LadderResult *out) {
    memset(out, 0, sizeof(*out));
    if (!l->active || l->over || g->phase != PH_OVER) return;
    int rung = l->wins + 1;
    l->lastFor = (int16_t)Clampi(g->score[0], 0, 99);
    l->lastAgainst = (int16_t)Clampi(g->score[1], 0, 99);
    out->won = g->winner == 0;
    if (out->won) {
        out->points = 100L * rung + 50L * Clampi(g->score[0] - g->score[1], 0, 99);
        l->wins = (int16_t)Clampi(l->wins + 1, 0, WINS_MAX);
        l->points = (int32_t)(l->points + out->points < POINTS_MAX ? l->points + out->points : POINTS_MAX);
        if (l->wins > l->best) l->best = l->wins;
        out->wins = l->wins;
    } else {
        l->over = 1; /* l->wins stays: how far the run got */
        l->active = 0;
        out->over = true;
    }
}

/* ------------------------------------------------------------ the file */

static bool DataPath(char *out, size_t size, bool make) {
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
    snprintf(out, size, "%s/ladder.txt", dir);
    return true;
}

/* The best run always; the run itself only when there is one to keep. */
static bool Write(const Ladder *l, bool run) {
    char path[700];
    if (!DataPath(path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    fprintf(f, "# Pond Kings: King of the pond\nversion=1\nbest=%d\n", Clampi(l->best, 0, WINS_MAX));
    if (run)
        fprintf(f, "active=%u\nover=%u\nwins=%d\npoints=%d\nseed=%llu\nfor=%d\nagainst=%d\n", l->active, l->over, l->wins, l->points,
                (unsigned long long)l->seed, l->lastFor, l->lastAgainst);
    return SafeFile_Close(f);
}

bool Ladder_Save(const Ladder *l) { return Write(l, true); }

bool Ladder_Load(Ladder *l) {
    memset(l, 0, sizeof(*l));
    char path[700];
    if (!DataPath(path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        long n = strtol(v, NULL, 10);
        if (!strcmp(k, "best")) l->best = (int16_t)Clampi(n, 0, WINS_MAX);
        else if (!strcmp(k, "active")) l->active = n != 0;
        else if (!strcmp(k, "over")) l->over = n != 0;
        else if (!strcmp(k, "wins")) l->wins = (int16_t)Clampi(n, 0, WINS_MAX);
        else if (!strcmp(k, "points")) l->points = Clampi(n, 0, (int)POINTS_MAX);
        else if (!strcmp(k, "seed")) l->seed = strtoull(v, NULL, 10);
        else if (!strcmp(k, "for")) l->lastFor = (int16_t)Clampi(n, 0, 99);
        else if (!strcmp(k, "against")) l->lastAgainst = (int16_t)Clampi(n, 0, 99);
    }
    fclose(f);
    if (l->wins > l->best) l->best = l->wins;
    if (l->over) l->active = 0;
    if (!l->active && !l->over) { /* no run: only the best is kept */
        int16_t best = l->best;
        memset(l, 0, sizeof(*l));
        l->best = best;
        return false;
    }
    if (l->seed == 0) l->seed = 1;
    return true;
}

void Ladder_Delete(void) {
    Ladder l;
    Ladder_Load(&l);
    if (l.best > 0) {
        Write(&l, false);
    } else {
        char path[700];
        if (DataPath(path, sizeof(path), false)) remove(path);
    }
}
