#define _POSIX_C_SOURCE 200809L
#include "season.h"
#include "safefile.h"
#include "teams.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* A double round robin of six teams is ten weeks of three games. */
_Static_assert(SEASON_TEAMS == RIVAL_COUNT + 1, "the crew and the town's teams");
_Static_assert(SEASON_WEEKS == 2 * (SEASON_TEAMS - 1) && SEASON_PER_WEEK * 2 == SEASON_TEAMS, "a double round robin");
_Static_assert(SEASON_WEEKS == 10, "the week names below");

#define GOALS_MAX 99           /* one side's goals in one game, as saved */
#define LINE_MAX 9999          /* a kid's goals or assists over the season */
#define POINTS_MAX 100000000

/* The streams of the season's randomness: one for each thing drawn, so a
 * simulated game comes out the same whatever was drawn before it. */
enum { KEY_FORM = 1, KEY_SCHEDULE = 2, KEY_WEEK = 100, KEY_SEMI = 200, KEY_FINAL = 210 };

/* The simulated games. Each side makes chances and puts some of them away
 * (per mille): signature moves make a side sharper in front of the net
 * (Cannon, Sniper, a little Dangler and Playmaker) or harder to score on
 * (Wall, Pest), form is worth a chance and some finish a step, and the home
 * side gets a small edge. Measured over 4000 winters: 3.5 goals a side at
 * the town rink (94% of scores 0-6), 4.7 on the pond weeks, 3.6 in the
 * arena; one game in seven goes to sudden death; the home side wins 53%,
 * a +2 team beats a -2 team 77% of the time. Real games with two-minute
 * periods score a little more. */
static const int8_t kAttack[TRAIT_COUNT] = {0, 2, 2, 1, 0, 1, 0};
static const int8_t kDefend[TRAIT_COUNT] = {0, 0, 0, 0, 1, 0, 2};
static const int16_t kChances[VENUE_COUNT] = {18, 16, 16};
static const int16_t kFinish[VENUE_COUNT] = {225, 180, 168};
#define HOME_EDGE 12
/* Who scores (by build: quick, balanced, big, and by signature move) and who
 * sets it up. Most goals have an assist. */
static const int8_t kGoalBuild[BUILD_COUNT] = {36, 34, 30};
static const int8_t kGoalTrait[TRAIT_COUNT] = {0, 18, 22, 8, -4, -6, -10};
static const int8_t kAssistBuild[BUILD_COUNT] = {32, 36, 32};
static const int8_t kAssistTrait[TRAIT_COUNT] = {0, -4, 0, 6, 0, 26, 0};
#define ASSISTED 80

static int Clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }

static uint64_t Stream(uint64_t seed, uint64_t key) {
    uint64_t z = seed + 0x9E3779B97F4A7C15ull * (key + 1);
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

static bool PondWeek(int week) { return week == 2 || week == 7; } /* weeks 3 and 8 */
static int WeekVenue(int week) { return PondWeek(week) ? VENUE_POND : VENUE_RINK; }

static bool Has(const SeasonGame *g, int team) { return g->home == team || g->away == team; }
static bool TeamOk(int team) { return team >= 0 && team < SEASON_TEAMS; }
static bool Decided(const SeasonGame *g) { return g->played && TeamOk(g->home) && TeamOk(g->away) && g->homeGoals != g->awayGoals; }
static int WinnerOf(const SeasonGame *g) { return !Decided(g) ? -1 : g->homeGoals > g->awayGoals ? g->home : g->away; }
static SeasonGame Pairing(int home, int away) { return (SeasonGame){(int8_t)home, (int8_t)away, 0, 0, 0, 0}; }

static int TraitOf(int team, int kid) {
    if (team < 1 || team >= SEASON_TEAMS) return TRAIT_NONE; /* your crew plays as it comes */
    int t = Team_Rival(team - 1)->traits[kid];
    return t < TRAIT_COUNT ? t : TRAIT_NONE;
}

static void AddLine(SeasonLine *l, long goals, long assists) {
    l->goals = (int16_t)Clampi(l->goals + goals, 0, LINE_MAX);
    l->assists = (int16_t)Clampi(l->assists + assists, 0, LINE_MAX);
}

/* ------------------------------------------------------------ the schedule */

static void Shuffle(uint64_t *r, int *a, int n) {
    for (int i = 0; i < n; i++) a[i] = i;
    for (int i = n - 1; i > 0; i--) {
        int k = Below(r, i + 1);
        int t = a[i]; a[i] = a[k]; a[k] = t;
    }
}

/* The circle method: five rounds in which every pair of six places meets
 * once (place 5 stays put, the others turn round it). The seed says who
 * stands in each place, who is at home, and which round falls in which
 * week. The second half of the winter is the first turned round (the other
 * team at home) in an order of its own, never the same games two weeks
 * running. Your crew's game is listed first every week. */
static void DrawSchedule(uint64_t seed, SeasonGame games[SEASON_WEEKS][SEASON_PER_WEEK]) {
    enum { ROUNDS = SEASON_TEAMS - 1 };
    uint64_t r = Stream(seed, KEY_SCHEDULE);
    int place[SEASON_TEAMS];
    Shuffle(&r, place, SEASON_TEAMS);
    SeasonGame round[ROUNDS][SEASON_PER_WEEK];
    for (int n = 0; n < ROUNDS; n++) {
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            int a = place[(n + i) % ROUNDS], b = place[i == 0 ? ROUNDS : (ROUNDS - i + n) % ROUNDS];
            round[n][i] = Below(&r, 2) ? Pairing(b, a) : Pairing(a, b);
        }
        for (int i = 1; i < SEASON_PER_WEEK; i++)
            if (Has(&round[n][i], 0)) { SeasonGame t = round[n][0]; round[n][0] = round[n][i]; round[n][i] = t; }
    }
    int first[ROUNDS], second[ROUNDS];
    Shuffle(&r, first, ROUNDS);
    Shuffle(&r, second, ROUNDS);
    if (second[0] == first[ROUNDS - 1]) { int t = second[0]; second[0] = second[1]; second[1] = t; }
    for (int w = 0; w < ROUNDS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            games[w][i] = round[first[w]][i];
            const SeasonGame *m = &round[second[w]][i];
            games[ROUNDS + w][i] = Pairing(m->away, m->home);
        }
}

/* Everyone plays once a week, and every team is at every other team's home once. */
static bool ScheduleOk(const Season *s) {
    bool met[SEASON_TEAMS][SEASON_TEAMS] = {{false}};
    for (int w = 0; w < SEASON_WEEKS; w++) {
        bool busy[SEASON_TEAMS] = {false};
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            int h = s->games[w][i].home, a = s->games[w][i].away;
            if (!TeamOk(h) || !TeamOk(a) || h == a || busy[h] || busy[a] || met[h][a]) return false;
            busy[h] = busy[a] = met[h][a] = true;
        }
    }
    return true;
}

/* This winter's form: one team flying (+2), one struggling (-2), the rest between. */
static void DrawForm(Season *s) {
    uint64_t r = Stream(s->seed, KEY_FORM);
    int order[RIVAL_COUNT];
    Shuffle(&r, order, RIVAL_COUNT);
    s->form[0] = 0;
    for (int t = 1; t < SEASON_TEAMS; t++) s->form[t] = (int8_t)(order[t - 1] - 2);
}

static void ClearPlayoffs(Season *s) {
    s->semi[0] = s->semi[1] = s->final = Pairing(-1, -1);
}

void Season_New(Season *s, uint64_t seed, int difficulty) {
    memset(s, 0, sizeof(*s));
    s->active = 1;
    s->seed = seed ? seed : 1;
    s->difficulty = (uint8_t)Clampi(difficulty, DIFF_EASY, DIFF_HARD);
    s->stage = SEASON_REGULAR;
    s->winner = -1;
    DrawForm(s);
    DrawSchedule(s->seed, s->games);
    ClearPlayoffs(s);
}

/* ------------------------------------------------------------ the games */

/* Your crew's next game, or NULL when the season is over for you. */
static const SeasonGame *YourGame(const Season *s) {
    if (!s->active || s->finished) return NULL;
    const SeasonGame *g = NULL;
    if (s->stage == SEASON_REGULAR) g = &s->games[s->week < SEASON_WEEKS ? s->week : SEASON_WEEKS - 1][0];
    else if (s->stage == SEASON_SEMI) g = Has(&s->semi[0], 0) ? &s->semi[0] : &s->semi[1];
    else if (s->stage == SEASON_FINAL) g = &s->final;
    return g && Has(g, 0) && !g->played && TeamOk(g->home) && TeamOk(g->away) ? g : NULL;
}

bool Season_Next(const Season *s, int *opponent, int *venue) {
    const SeasonGame *g = YourGame(s);
    if (!g) return false;
    if (opponent) *opponent = g->home == 0 ? g->away : g->home;
    if (venue) *venue = s->stage == SEASON_REGULAR ? WeekVenue(s->week) : VENUE_ARENA;
    return true;
}

const char *Season_StageName(const Season *s) {
    static const char *const kWeeks[SEASON_WEEKS] = {"Week 1 of 10", "Week 2 of 10", "Week 3 of 10", "Week 4 of 10", "Week 5 of 10",
                                                     "Week 6 of 10", "Week 7 of 10", "Week 8 of 10", "Week 9 of 10", "Week 10 of 10"};
    if (s->finished || s->stage == SEASON_OVER) return "The season is over";
    if (s->stage == SEASON_SEMI) return "The semifinal";
    if (s->stage == SEASON_FINAL) return "The final";
    return kWeeks[s->week < SEASON_WEEKS ? s->week : SEASON_WEEKS - 1];
}

void Season_Setup(const Season *s, GameSetup *gs, const int8_t slotTeam[MAX_PLAYERS], uint64_t seed, int periodMinutes) {
    int opp = 1, venue = VENUE_RINK;
    if (!Season_Next(s, &opp, &venue) || opp < 1 || opp >= SEASON_TEAMS) { opp = 1; venue = VENUE_RINK; }
    Game_DefaultSetup(gs, seed);
    gs->venue = (uint8_t)venue;
    gs->periodSeconds = Clampi(periodMinutes, 1, 3) * 60;
    gs->periods = 2;
    if (slotTeam)
        for (int p = 0; p < MAX_PLAYERS; p++) gs->slotTeam[p] = (int8_t)(slotTeam[p] >= 0 ? 0 : -1);
    const TeamStyle *crew = Team_Crew(), *them = Team_Rival(opp - 1);
    for (int k = 0; k < TEAM_SIZE; k++) {
        gs->build[0][k] = gs->build[1][k] = (uint8_t)Game_RosterBuild(k);
        gs->trait[0][k] = TRAIT_NONE;
        gs->trait[1][k] = (uint8_t)TraitOf(opp, k);
    }
    gs->teamLevel[0] = DIFF_NORMAL;
    gs->goalieStyle[0] = crew->goalieStyle < GOALIE_STYLE_COUNT ? crew->goalieStyle : GOALIE_BUTTERFLY;
    gs->goalieStyle[1] = them->goalieStyle < GOALIE_STYLE_COUNT ? them->goalieStyle : GOALIE_BUTTERFLY;
    /* a team on a roll, or in the final, is a level sharper; one in a slump a level easier */
    int form = s->form[opp];
    int level = Clampi(s->difficulty, DIFF_EASY, DIFF_HARD) + (form >= 2 || s->stage == SEASON_FINAL) - (form <= -2);
    gs->teamLevel[1] = (uint8_t)Clampi(level, DIFF_EASY, DIFF_HARD);
}

static int PickKid(uint64_t *r, const int w[TEAM_SIZE], int skip) {
    int total = 0;
    for (int k = 0; k < TEAM_SIZE; k++) if (k != skip) total += w[k];
    int x = Below(r, total);
    for (int k = 0; k < TEAM_SIZE; k++) {
        if (k == skip) continue;
        if (x < w[k]) return k;
        x -= w[k];
    }
    return skip == 0 ? 1 : 0;
}

/* A goal for one of a side's kids, and most of the time an assist for another. */
static void Credit(Season *s, uint64_t *r, int team) {
    int gw[TEAM_SIZE], aw[TEAM_SIZE];
    for (int k = 0; k < TEAM_SIZE; k++) {
        int t = TraitOf(team, k);
        int b = Game_RosterBuild(k); /* the roster's place says the build */
        gw[k] = kGoalBuild[b] + kGoalTrait[t];
        aw[k] = kAssistBuild[b] + kAssistTrait[t];
    }
    int scorer = PickKid(r, gw, -1);
    AddLine(&s->line[team][scorer], 1, 0);
    if (Below(r, 100) < ASSISTED) AddLine(&s->line[team][PickKid(r, aw, scorer)], 0, 1);
}

/* A game the computer plays out: the score first, then who got the goals
 * (credit false leaves the kids' lines alone: a damaged file being mended). */
static void Simulate(Season *s, SeasonGame *g, int venue, uint64_t key, bool credit) {
    if (!TeamOk(g->home) || !TeamOk(g->away) || g->home == g->away) return;
    uint64_t r = Stream(s->seed, key);
    int team[2] = {g->home, g->away}, goals[2];
    long expect[2];
    for (int i = 0; i < 2; i++) {
        int form = s->form[team[i]];
        int chances = kChances[venue] + form + Below(&r, 5) - 2;
        int finish = kFinish[venue] + 12 * form + (i == 0 ? HOME_EDGE : 0);
        for (int k = 0; k < TEAM_SIZE; k++) finish += 12 * (kAttack[TraitOf(team[i], k)] - kDefend[TraitOf(team[1 - i], k)]);
        finish = Clampi(finish, 60, 500);
        goals[i] = 0;
        for (int c = 0; c < chances; c++) goals[i] += Below(&r, 1000) < finish;
        expect[i] = (long)chances * finish;
    }
    g->suddenDeath = goals[0] == goals[1];
    if (g->suddenDeath) goals[Below(&r, (int)(expect[0] + expect[1])) < expect[0] ? 0 : 1]++; /* the stronger side more likely */
    g->homeGoals = (int8_t)goals[0];
    g->awayGoals = (int8_t)goals[1];
    g->played = 1;
    if (!credit) return;
    for (int i = 0; i < 2; i++)
        for (int n = 0; n < goals[i]; n++) Credit(s, &r, team[i]);
}

/* The table is the regular season's games added up: a win two points, a
 * loss in sudden death one. */
static void AddRow(SeasonRow *r, int gf, int ga, bool sd) {
    r->played++;
    r->goalsFor = (int16_t)(r->goalsFor + gf);
    r->goalsAgainst = (int16_t)(r->goalsAgainst + ga);
    if (gf > ga) { r->wins++; r->points += 2; }
    else if (sd) { r->sdLosses++; r->points += 1; }
    else r->losses++;
}

static void RebuildTable(Season *s) {
    memset(s->table, 0, sizeof(s->table));
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            const SeasonGame *g = &s->games[w][i];
            if (!Decided(g)) continue;
            AddRow(&s->table[g->home], g->homeGoals, g->awayGoals, g->suddenDeath);
            AddRow(&s->table[g->away], g->awayGoals, g->homeGoals, g->suddenDeath);
        }
}

static bool Ahead(const Season *s, int a, int b) {
    const SeasonRow *x = &s->table[a], *y = &s->table[b];
    if (x->points != y->points) return x->points > y->points;
    if (x->wins != y->wins) return x->wins > y->wins;
    int dx = x->goalsFor - x->goalsAgainst, dy = y->goalsFor - y->goalsAgainst;
    if (dx != dy) return dx > dy;
    if (x->goalsFor != y->goalsFor) return x->goalsFor > y->goalsFor;
    return a < b;
}

void Season_Order(const Season *s, int order[SEASON_TEAMS]) {
    for (int t = 0; t < SEASON_TEAMS; t++) {
        int k = t;
        while (k > 0 && Ahead(s, t, order[k - 1])) { order[k] = order[k - 1]; k--; }
        order[k] = t;
    }
}

int Season_Place(const Season *s, int team) {
    if (!TeamOk(team)) return 0;
    int order[SEASON_TEAMS];
    Season_Order(s, order);
    for (int i = 0; i < SEASON_TEAMS; i++) if (order[i] == team) return i + 1;
    return 0;
}

/* ------------------------------------------------------------ the playoffs */

/* The top four after week ten: 1 v 4 and 2 v 3, the better seed at home. */
static void SeedPlayoffs(Season *s) {
    int order[SEASON_TEAMS];
    Season_Order(s, order);
    s->semi[0] = Pairing(order[0], order[3]);
    s->semi[1] = Pairing(order[1], order[2]);
    s->final = Pairing(-1, -1);
}

static SeasonGame FinalOf(const Season *s, int a, int b) {
    return Season_Place(s, b) < Season_Place(s, a) ? Pairing(b, a) : Pairing(a, b);
}

/* What is left of the playoffs, without your crew in it, played out so the
 * winter has its champions. */
static void PlayOut(Season *s, bool credit) {
    for (int k = 0; k < 2; k++) if (!Decided(&s->semi[k])) Simulate(s, &s->semi[k], VENUE_ARENA, KEY_SEMI + (uint64_t)k, credit);
    if (!Decided(&s->final)) {
        s->final = FinalOf(s, WinnerOf(&s->semi[0]), WinnerOf(&s->semi[1]));
        Simulate(s, &s->final, VENUE_ARENA, KEY_FINAL, credit);
    }
    s->winner = (int8_t)WinnerOf(&s->final);
}

static void Finish(Season *s) {
    s->finished = 1;
    s->active = 0;
    s->stage = SEASON_OVER;
    s->champion = s->winner == 0;
}

void Season_Record(Season *s, const Game *g, SeasonResult *out) {
    memset(out, 0, sizeof(*out));
    SeasonGame *mine = (SeasonGame *)YourGame(s);
    if (!mine || g->phase != PH_OVER) return;
    int us = Clampi(g->score[0], 0, GOALS_MAX), them = Clampi(g->score[1], 0, GOALS_MAX);
    bool sd = g->period > g->setup.periods;
    bool won = us != them ? us > them : g->winner == 0;
    if (us == them) { /* a real game never ends level: the winner's goal in sudden death */
        if (won) us++;
        else them++;
        sd = true;
    }
    int opp = mine->home == 0 ? mine->away : mine->home;
    mine->homeGoals = (int8_t)(mine->home == 0 ? us : them);
    mine->awayGoals = (int8_t)(mine->home == 0 ? them : us);
    mine->played = 1;
    mine->suddenDeath = sd;
    for (int k = 0; k < TEAM_SIZE; k++) {
        AddLine(&s->line[0][k], g->sk[k].goals, g->sk[k].assists);
        AddLine(&s->line[opp][k], g->sk[TEAM_SIZE + k].goals, g->sk[TEAM_SIZE + k].assists);
    }
    out->won = won;
    out->suddenDeath = sd;
    long raw = (won ? 100 : sd ? 30 : 0) + 25L * us;
    if (s->stage == SEASON_REGULAR) {
        int w = s->week;
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            SeasonGame *x = &s->games[w][i];
            if (x != mine && !x->played) Simulate(s, x, WeekVenue(w), KEY_WEEK + (uint64_t)(w * SEASON_PER_WEEK + i), true);
        }
        RebuildTable(s);
        if (w + 1 < SEASON_WEEKS) {
            s->week = (uint8_t)(w + 1);
        } else {
            SeedPlayoffs(s);
            if (Season_Place(s, 0) <= SEASON_PLAYOFF_TEAMS) {
                s->madePlayoffs = 1;
                s->stage = SEASON_SEMI;
                out->madePlayoffs = true;
                raw += 300;
            } else {
                out->missedPlayoffs = out->out = true;
                PlayOut(s, true);
                Finish(s);
            }
        }
    } else if (s->stage == SEASON_SEMI) {
        int other = mine == &s->semi[0] ? 1 : 0;
        if (!Decided(&s->semi[other])) Simulate(s, &s->semi[other], VENUE_ARENA, KEY_SEMI + (uint64_t)other, true);
        if (won) {
            s->final = FinalOf(s, 0, WinnerOf(&s->semi[other]));
            s->stage = SEASON_FINAL;
            raw += 500;
        } else {
            out->out = true;
            PlayOut(s, true);
            Finish(s);
        }
    } else {
        s->winner = (int8_t)(won ? 0 : opp);
        if (won) raw += 1000;
        out->champion = won;
        out->out = !won;
        Finish(s);
    }
    out->points = raw * (Clampi(s->difficulty, DIFF_EASY, DIFF_HARD) + 1) / 2; /* a half on Easy, one and a half on Hard */
    s->points = Clampi(s->points + out->points, 0, POINTS_MAX);
}

int Season_Leaders(const Season *s, int team[], int kid[], int max) {
    if (!team || !kid || max <= 0) return 0;
    enum { ALL = SEASON_TEAMS * TEAM_SIZE };
    int order[ALL];
    for (int n = 0; n < ALL; n++) {
        const SeasonLine *l = &s->line[n / TEAM_SIZE][n % TEAM_SIZE];
        int k = n;
        /* by points, then goals; ties stay in team and kid order */
        while (k > 0) {
            const SeasonLine *o = &s->line[order[k - 1] / TEAM_SIZE][order[k - 1] % TEAM_SIZE];
            int pl = l->goals + l->assists, po = o->goals + o->assists;
            if (pl < po || (pl == po && l->goals <= o->goals)) break;
            order[k] = order[k - 1];
            k--;
        }
        order[k] = n;
    }
    int count = max < ALL ? max : ALL;
    for (int i = 0; i < count; i++) {
        team[i] = order[i] / TEAM_SIZE;
        kid[i] = order[i] % TEAM_SIZE;
    }
    return count;
}

const char *Season_TeamName(int team) {
    if (!TeamOk(team)) return "?";
    const char *name = team == 0 ? Team_Crew()->name : Team_Rival(team - 1)->name;
    return name ? name : "?";
}

const char *Season_KidName(int team, int kid) {
    if (!TeamOk(team) || kid < 0 || kid >= TEAM_SIZE) return "?";
    const TeamStyle *t = team == 0 ? Team_Crew() : Team_Rival(team - 1);
    return t->kids[kid] ? t->kids[kid] : "?";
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
    snprintf(out, size, "%s/season.txt", dir);
    return true;
}

static void PutGame(FILE *f, const SeasonGame *g) {
    fprintf(f, "%d,%d,%d,%d,%u,%u", g->home, g->away, g->homeGoals, g->awayGoals, g->played, g->suddenDeath);
}

bool Season_Save(const Season *s) {
    char path[700];
    if (!DataPath(path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    fprintf(f, "# Pond Kings: the Winter season\nversion=1\n");
    fprintf(f, "active=%u\nfinished=%u\nchampion=%u\nplayoffs=%u\ndifficulty=%u\nstage=%u\nweek=%u\n", s->active, s->finished, s->champion,
            s->madePlayoffs, s->difficulty, s->stage, s->week);
    fprintf(f, "seed=%llu\npoints=%d\nwinner=%d\nform=", (unsigned long long)s->seed, s->points, s->winner);
    for (int t = 0; t < SEASON_TEAMS; t++) fprintf(f, "%s%d", t ? "," : "", s->form[t]);
    fputc('\n', f);
    for (int w = 0; w < SEASON_WEEKS; w++) {
        fprintf(f, "w%d=", w);
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            if (i) fputc(';', f);
            PutGame(f, &s->games[w][i]);
        }
        fputc('\n', f);
    }
    for (int t = 0; t < SEASON_TEAMS; t++) {
        fprintf(f, "line%d=", t);
        for (int k = 0; k < TEAM_SIZE; k++) fprintf(f, "%s%d,%d", k ? "," : "", s->line[t][k].goals, s->line[t][k].assists);
        fputc('\n', f);
    }
    const SeasonGame *po[3] = {&s->semi[0], &s->semi[1], &s->final};
    static const char *const kKeys[3] = {"semi0", "semi1", "final"};
    for (int k = 0; k < 3; k++) {
        fprintf(f, "%s=", kKeys[k]);
        PutGame(f, po[k]);
        fputc('\n', f);
    }
    return SafeFile_Close(f);
}

/* Up to max whole numbers separated by commas; how many there were. */
static int ReadNums(const char *p, long out[], int max) {
    int n = 0;
    while (n < max) {
        char *end;
        long v = strtol(p, &end, 10);
        if (end == p) break;
        out[n++] = v;
        if (*end != ',') break;
        p = end + 1;
    }
    return n;
}

static void GetGame(const char *v, SeasonGame *g) {
    long n[6];
    if (ReadNums(v, n, 6) != 6) return;
    g->home = (int8_t)Clampi(n[0], -1, SEASON_TEAMS - 1);
    g->away = (int8_t)Clampi(n[1], -1, SEASON_TEAMS - 1);
    g->homeGoals = (int8_t)Clampi(n[2], 0, GOALS_MAX);
    g->awayGoals = (int8_t)Clampi(n[3], 0, GOALS_MAX);
    g->played = n[4] != 0;
    g->suddenDeath = n[5] != 0;
}

static bool SameTeams(const SeasonGame *a, const SeasonGame *b) { return a->home == b->home && a->away == b->away; }

/* The playoffs as the saved table says they must be, stage by stage. */
static bool PlayoffsOk(const Season *s) {
    int order[SEASON_TEAMS];
    Season_Order(s, order);
    bool crewIn = Season_Place(s, 0) <= SEASON_PLAYOFF_TEAMS;
    SeasonGame semi0 = Pairing(order[0], order[3]), semi1 = Pairing(order[1], order[2]);
    if (s->madePlayoffs != crewIn || !SameTeams(&s->semi[0], &semi0) || !SameTeams(&s->semi[1], &semi1)) return false;
    if (s->stage == SEASON_SEMI)
        return crewIn && !s->semi[0].played && !s->semi[1].played && !s->final.played && s->final.home == -1 && s->final.away == -1 &&
               s->winner == -1 && !s->champion && !s->finished;
    if (!Decided(&s->semi[0]) || !Decided(&s->semi[1])) return false;
    SeasonGame final = FinalOf(s, WinnerOf(&s->semi[0]), WinnerOf(&s->semi[1]));
    if (!SameTeams(&s->final, &final)) return false;
    if (s->stage == SEASON_FINAL)
        return crewIn && Has(&s->final, 0) && !s->final.played && s->winner == -1 && !s->champion && !s->finished;
    return Decided(&s->final) && s->winner == WinnerOf(&s->final) && s->champion == (s->winner == 0) && s->finished;
}

/* Playoffs a damaged file left in a muddle start again from the table. */
static void ResetPlayoffs(Season *s) {
    SeedPlayoffs(s);
    s->champion = 0;
    s->winner = -1;
    if (Season_Place(s, 0) <= SEASON_PLAYOFF_TEAMS) {
        s->madePlayoffs = 1;
        s->stage = SEASON_SEMI;
        s->finished = 0;
        s->active = 1;
    } else {
        s->madePlayoffs = 0;
        PlayOut(s, false);
        Finish(s);
    }
}

/* A loaded season made whole: a schedule drawn again if it's broken, every
 * week before this one played, nothing after it, the table added up again,
 * and playoffs that follow from it. */
static void Mend(Season *s) {
    if (s->seed == 0) s->seed = 1;
    s->form[0] = 0;
    if (!ScheduleOk(s)) {
        SeasonGame fresh[SEASON_WEEKS][SEASON_PER_WEEK];
        DrawSchedule(s->seed, fresh);
        for (int w = 0; w < SEASON_WEEKS; w++)
            for (int i = 0; i < SEASON_PER_WEEK; i++) {
                s->games[w][i].home = fresh[w][i].home;
                s->games[w][i].away = fresh[w][i].away;
            }
    }
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 1; i < SEASON_PER_WEEK; i++)
            if (Has(&s->games[w][i], 0)) { SeasonGame t = s->games[w][0]; s->games[w][0] = s->games[w][i]; s->games[w][i] = t; }
    if (s->finished) s->stage = SEASON_OVER;
    if (s->stage == SEASON_OVER) s->finished = 1;
    if (s->stage != SEASON_REGULAR) s->week = SEASON_WEEKS - 1;
    int done = s->stage == SEASON_REGULAR ? s->week : SEASON_WEEKS;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            SeasonGame *g = &s->games[w][i];
            if (w >= done) {
                g->homeGoals = g->awayGoals = 0;
                g->played = g->suddenDeath = 0;
            } else if (!Decided(g)) {
                if (g->homeGoals != g->awayGoals) {
                    g->played = 1; /* a score that lost its flag */
                } else if (!Has(g, 0)) {
                    Simulate(s, g, WeekVenue(w), KEY_WEEK + (uint64_t)(w * SEASON_PER_WEEK + i), false);
                } else { /* your result is lost: the visitors took it in sudden death */
                    if (g->homeGoals >= GOALS_MAX) g->homeGoals = GOALS_MAX - 1;
                    g->awayGoals = (int8_t)(g->homeGoals + 1);
                    g->played = g->suddenDeath = 1;
                }
            }
        }
    RebuildTable(s);
    if (s->stage == SEASON_REGULAR) {
        ClearPlayoffs(s);
        s->madePlayoffs = s->champion = 0;
        s->winner = -1;
    } else if (!PlayoffsOk(s)) {
        ResetPlayoffs(s);
    }
    if (s->finished) s->active = 0;
}

static void Empty(Season *s) {
    memset(s, 0, sizeof(*s));
    s->winner = -1;
    ClearPlayoffs(s);
}

bool Season_Load(Season *s) {
    Empty(s);
    char path[700];
    if (!DataPath(path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool any = false;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        long n = strtol(v, NULL, 10);
        any = true;
        if (!strcmp(k, "active")) s->active = n != 0;
        else if (!strcmp(k, "finished")) s->finished = n != 0;
        else if (!strcmp(k, "champion")) s->champion = n != 0;
        else if (!strcmp(k, "playoffs")) s->madePlayoffs = n != 0;
        else if (!strcmp(k, "difficulty")) s->difficulty = (uint8_t)Clampi(n, DIFF_EASY, DIFF_HARD);
        else if (!strcmp(k, "stage")) s->stage = (uint8_t)Clampi(n, SEASON_REGULAR, SEASON_OVER);
        else if (!strcmp(k, "week")) s->week = (uint8_t)Clampi(n, 0, SEASON_WEEKS - 1);
        else if (!strcmp(k, "seed")) s->seed = strtoull(v, NULL, 10);
        else if (!strcmp(k, "points")) s->points = Clampi(n, 0, POINTS_MAX);
        else if (!strcmp(k, "winner")) s->winner = (int8_t)Clampi(n, -1, SEASON_TEAMS - 1);
        else if (!strcmp(k, "form")) {
            long x[SEASON_TEAMS];
            int got = ReadNums(v, x, SEASON_TEAMS);
            for (int t = 0; t < got; t++) s->form[t] = (int8_t)Clampi(x[t], -2, 2);
        } else if (k[0] == 'w' && k[1] >= '0' && k[1] <= '9' && !k[2]) {
            const char *p = v;
            for (int i = 0; i < SEASON_PER_WEEK && p; i++) {
                GetGame(p, &s->games[k[1] - '0'][i]);
                p = strchr(p, ';');
                if (p) p++;
            }
        } else if (!strncmp(k, "line", 4) && k[4] >= '0' && k[4] < '0' + SEASON_TEAMS && !k[5]) {
            long x[2 * TEAM_SIZE];
            int got = ReadNums(v, x, 2 * TEAM_SIZE);
            for (int i = 0; i + 1 < got; i += 2) {
                SeasonLine *l = &s->line[k[4] - '0'][i / 2];
                l->goals = (int16_t)Clampi(x[i], 0, LINE_MAX);
                l->assists = (int16_t)Clampi(x[i + 1], 0, LINE_MAX);
            }
        } else if (!strcmp(k, "semi0")) GetGame(v, &s->semi[0]);
        else if (!strcmp(k, "semi1")) GetGame(v, &s->semi[1]);
        else if (!strcmp(k, "final")) GetGame(v, &s->final);
    }
    fclose(f);
    if (s->stage == SEASON_OVER) s->finished = 1;
    if (!any || (!s->active && !s->finished)) {
        Empty(s);
        return false;
    }
    Mend(s);
    return true;
}

void Season_Delete(void) {
    char path[700];
    if (DataPath(path, sizeof(path), false)) remove(path);
}
