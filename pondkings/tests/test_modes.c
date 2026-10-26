/* The Winter season (season.c) and King of the pond (ladder.c): the
 * schedule, the simulated games, the table, the playoffs, the ladder's
 * challengers and both save files. Compiled by inclusion from test_main.c
 * (it shares CHECK); the file tests run in a throwaway XDG_DATA_HOME. Every
 * helper here is named Modes... so it can't meet another test file's. */
#include "../src/season.h"
#include "../src/ladder.h"
#include "../src/teams.h"

/* A finished game from the crew's side; sd: it went to sudden death. */
static void ModesGame(Game *g, int us, int them, bool sd) {
    memset(g, 0, sizeof(*g));
    g->phase = PH_OVER;
    g->score[0] = us;
    g->score[1] = them;
    g->winner = (int8_t)(us > them ? 0 : 1);
    g->setup.periods = 2;
    g->period = sd ? 3 : 2;
}

static void ModesRecord(Season *s, int us, int them, bool sd, SeasonResult *r) {
    Game g;
    ModesGame(&g, us, them, sd);
    Season_Record(s, &g, r);
}

/* The crew's result in its own game, from the crew's side. */
static void ModesCrewScore(const SeasonGame *x, int *us, int *them) {
    *us = x->home == 0 ? x->homeGoals : x->awayGoals;
    *them = x->home == 0 ? x->awayGoals : x->homeGoals;
}

static bool ModesTableAddsUp(const Season *s) {
    int games = 0, wins = 0, sdl = 0, gf = 0, ga = 0;
    bool rows = true;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) games += s->games[w][i].played;
    for (int t = 0; t < SEASON_TEAMS; t++) {
        const SeasonRow *r = &s->table[t];
        if (r->played != r->wins + r->losses + r->sdLosses || r->points != 2 * r->wins + r->sdLosses) rows = false;
        wins += r->wins;
        sdl += r->sdLosses;
        gf += r->goalsFor;
        ga += r->goalsAgainst;
    }
    int sds = 0;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) sds += s->games[w][i].played && s->games[w][i].suddenDeath;
    return rows && wins == games && sdl == sds && gf == ga;
}

static bool ModesScheduleOk(const Season *s) {
    int met[SEASON_TEAMS][SEASON_TEAMS];
    memset(met, 0, sizeof(met));
    for (int w = 0; w < SEASON_WEEKS; w++) {
        int seen[SEASON_TEAMS] = {0}, crew = 0;
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            int h = s->games[w][i].home, a = s->games[w][i].away;
            if (h < 0 || h >= SEASON_TEAMS || a < 0 || a >= SEASON_TEAMS || h == a) return false;
            seen[h]++;
            seen[a]++;
            met[h][a]++;
            crew += h == 0 || a == 0;
        }
        for (int t = 0; t < SEASON_TEAMS; t++) if (seen[t] != 1) return false;
        if (crew != 1 || (s->games[w][0].home != 0 && s->games[w][0].away != 0)) return false;
    }
    for (int h = 0; h < SEASON_TEAMS; h++)
        for (int a = 0; a < SEASON_TEAMS; a++) if (h != a && met[h][a] != 1) return false;
    return true;
}

/* ------------------------------------------------------------ the season */

static void test_modes_schedule(void) {
    bool shape = true, halves = true, apart = true, form = true, same = true, differ = false;
    for (uint64_t seed = 1; seed <= 60; seed++) {
        Season s, t;
        Season_New(&s, seed * 7919, DIFF_NORMAL);
        Season_New(&t, seed * 7919, DIFF_NORMAL);
        if (memcmp(&s, &t, sizeof(s)) != 0) same = false;
        if (!ModesScheduleOk(&s)) shape = false;
        /* everyone once before anyone twice, and never the same team two weeks running */
        for (int half = 0; half < 2; half++) {
            bool met[SEASON_TEAMS] = {false};
            for (int w = half * 5; w < half * 5 + 5; w++) {
                int opp = s.games[w][0].home == 0 ? s.games[w][0].away : s.games[w][0].home;
                if (opp < 1 || opp >= SEASON_TEAMS || met[opp]) halves = false;
                else met[opp] = true;
            }
        }
        for (int w = 1; w < SEASON_WEEKS; w++) {
            const SeasonGame *a = &s.games[w - 1][0], *b = &s.games[w][0];
            int oa = a->home == 0 ? a->away : a->home, ob = b->home == 0 ? b->away : b->home;
            if (oa == ob) apart = false;
        }
        int sum = 0, seen = 0;
        for (int k = 1; k < SEASON_TEAMS; k++) {
            if (s.form[k] < -2 || s.form[k] > 2) form = false;
            else seen |= 1 << (s.form[k] + 2);
            sum += s.form[k];
        }
        if (s.form[0] != 0 || seen != 31 || sum != 0) form = false;
        Season u;
        Season_New(&u, seed * 7919 + 1, DIFF_NORMAL);
        if (memcmp(u.games, s.games, sizeof(s.games)) != 0) differ = true;
    }
    CHECK(shape, "season: ten weeks of three games, everyone once a week, every pair twice (once at each home), your crew first");
    CHECK(halves, "season: you meet every town team once in each half of the winter");
    CHECK(apart, "season: never the same team two weeks running");
    CHECK(form, "season: form runs -2..+2 across the town teams, yours is 0");
    CHECK(same && differ, "season: the same seed draws the same season, another seed another one");

    Season s;
    Season_New(&s, 0, 7);
    CHECK(s.active && !s.finished && s.seed == 1 && s.difficulty == DIFF_HARD && s.stage == SEASON_REGULAR && s.week == 0 && s.winner == -1 &&
              s.semi[0].home == -1 && s.final.away == -1 && s.points == 0,
          "season: a fresh season (a zero seed and a wild difficulty kept sane)");
    int opp = -1, venue = -1;
    CHECK(Season_Next(&s, &opp, &venue) && opp >= 1 && opp < SEASON_TEAMS && venue == VENUE_RINK &&
              (s.games[0][0].home == opp || s.games[0][0].away == opp),
          "season: your first game is at the town rink against this week's town team");
    CHECK(strcmp(Season_StageName(&s), "Week 1 of 10") == 0, "season: it starts in week 1");
}

static void test_modes_setup(void) {
    Season s;
    Season_New(&s, 2024, DIFF_NORMAL);
    bool venues = true, sides = true;
    SeasonResult r;
    for (int w = 0; w < SEASON_WEEKS; w++) {
        int opp = 0, venue = -1;
        Season_Next(&s, &opp, &venue);
        GameSetup gs;
        int8_t slots[MAX_PLAYERS] = {1, 0, -1, -1}; /* a player who picked the rivals still plays for the crew */
        Season_Setup(&s, &gs, slots, 77 + (uint64_t)w, 2);
        int want = (w == 2 || w == 7) ? VENUE_POND : VENUE_RINK;
        if (venue != want || gs.venue != want) venues = false;
        const TeamStyle *t = Team_Rival(opp - 1);
        for (int k = 0; k < TEAM_SIZE; k++)
            if (gs.build[0][k] != Game_RosterBuild(k) || gs.build[1][k] != Game_RosterBuild(k) || gs.trait[0][k] != TRAIT_NONE || gs.trait[1][k] != t->traits[k]) sides = false;
        if (gs.goalieStyle[1] != t->goalieStyle || gs.goalieStyle[0] != Team_Crew()->goalieStyle || gs.teamLevel[0] != DIFF_NORMAL) sides = false;
        if (gs.seed != 77 + (uint64_t)w || gs.periodSeconds != 120 || gs.periods != 2 || gs.mode != MODE_MATCH || gs.twist != TWIST_NONE) sides = false;
        if (gs.slotTeam[0] != 0 || gs.slotTeam[1] != 0 || gs.slotTeam[2] != -1 || gs.slotTeam[3] != -1) sides = false;
        if (gs.goalieBy[0] || gs.goalieBy[1] || gs.goalsToWin || gs.drill) sides = false;
        ModesRecord(&s, 4, 1, false, &r);
    }
    CHECK(venues, "season setup: the town rink, but weeks 3 and 8 on the pond");
    CHECK(sides, "season setup: your crew as it comes, the town team with its moves and goalie, everyone on the crew, nothing extra switched on");
    int opp = 0, venue = -1;
    GameSetup gs;
    CHECK(s.stage == SEASON_SEMI && Season_Next(&s, &opp, &venue) && venue == VENUE_ARENA, "season setup: the playoffs are in the arena");
    Season_Setup(&s, &gs, NULL, 5, 9);
    CHECK(gs.venue == VENUE_ARENA && gs.periodSeconds == 180 && gs.slotTeam[0] == 0, "season setup: the period is clamped to three minutes");
    Season_Setup(&s, &gs, NULL, 5, 0);
    CHECK(gs.periodSeconds == 60, "season setup: and to one at least");

    /* how sharp: the season's difficulty, a level up on a roll or in the final, down in a slump */
    Season a;
    Season_New(&a, 2025, DIFF_NORMAL);
    Season_Next(&a, &opp, &venue);
    struct { int diff, form, stage, want; } cases[] = {
        {DIFF_NORMAL, 0, SEASON_REGULAR, DIFF_NORMAL}, {DIFF_NORMAL, 2, SEASON_REGULAR, DIFF_HARD}, {DIFF_NORMAL, -2, SEASON_REGULAR, DIFF_EASY},
        {DIFF_NORMAL, 1, SEASON_REGULAR, DIFF_NORMAL}, {DIFF_NORMAL, -1, SEASON_REGULAR, DIFF_NORMAL}, {DIFF_HARD, 2, SEASON_REGULAR, DIFF_HARD},
        {DIFF_EASY, -2, SEASON_REGULAR, DIFF_EASY}, {DIFF_EASY, 2, SEASON_REGULAR, DIFF_NORMAL}, {DIFF_EASY, 0, SEASON_FINAL, DIFF_NORMAL},
        {DIFF_HARD, 0, SEASON_FINAL, DIFF_HARD}, {DIFF_NORMAL, -2, SEASON_FINAL, DIFF_NORMAL}, {DIFF_NORMAL, 2, SEASON_FINAL, DIFF_HARD},
        {DIFF_EASY, 0, SEASON_SEMI, DIFF_EASY},
    };
    bool levels = true;
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        Season b = a;
        b.difficulty = (uint8_t)cases[c].diff;
        b.stage = (uint8_t)cases[c].stage;
        if (b.stage == SEASON_FINAL) b.final = (SeasonGame){0, (int8_t)opp, 0, 0, 0, 0};
        if (b.stage == SEASON_SEMI) b.semi[0] = (SeasonGame){0, (int8_t)opp, 0, 0, 0, 0};
        b.form[opp] = (int8_t)cases[c].form;
        Season_Setup(&b, &gs, NULL, 1, 2);
        if (gs.teamLevel[1] != cases[c].want || gs.teamLevel[0] != DIFF_NORMAL) {
            levels = false;
            printf("  level case %zu: got %d, want %d\n", c, gs.teamLevel[1], cases[c].want);
        }
    }
    CHECK(levels, "season setup: levels by difficulty, form and the final");
}

static void test_modes_record(void) {
    Season s;
    Season_New(&s, 99, DIFF_NORMAL);
    int opp = 0, venue = 0;
    Season_Next(&s, &opp, &venue);
    Season before;
    memcpy(&before, &s, sizeof(s)); /* a byte copy: padding too, for memcmp */
    Game g;
    ModesGame(&g, 3, 1, false);
    g.phase = PH_PLAY;
    SeasonResult r;
    Season_Record(&s, &g, &r);
    CHECK(memcmp(&s, &before, sizeof(s)) == 0 && !r.won && r.points == 0, "season record: a game still going changes nothing");

    ModesGame(&g, 3, 1, false);
    g.sk[0].goals = 2; g.sk[0].assists = 1;
    g.sk[1].goals = 1; g.sk[2].assists = 2;
    g.sk[TEAM_SIZE].goals = 1; g.sk[TEAM_SIZE + 2].assists = 1; /* their kids: the town team's own line */
    Season_Record(&s, &g, &r);
    const SeasonGame *mine = &s.games[0][0];
    int us = 0, them = 0;
    ModesCrewScore(mine, &us, &them);
    CHECK(mine->played && us == 3 && them == 1 && !mine->suddenDeath && s.week == 1, "season record: your score goes in, the right way round");
    CHECK(r.won && !r.suddenDeath && r.points == 100 + 3 * 25 && s.points == 175 && !r.madePlayoffs && !r.out, "season record: a win is 100 and 25 a goal");
    const SeasonRow *you = &s.table[0], *they = &s.table[opp];
    CHECK(you->played == 1 && you->wins == 1 && you->losses == 0 && you->points == 2 && you->goalsFor == 3 && you->goalsAgainst == 1,
          "season record: your row in the table");
    CHECK(they->played == 1 && they->losses == 1 && they->wins == 0 && they->points == 0 && they->goalsFor == 1 && they->goalsAgainst == 3,
          "season record: and theirs");
    CHECK(s.line[0][0].goals == 2 && s.line[0][0].assists == 1 && s.line[0][1].goals == 1 && s.line[0][2].assists == 2 &&
              s.line[opp][0].goals == 1 && s.line[opp][2].assists == 1 && s.line[opp][1].goals == 0,
          "season record: the kids' lines, yours and theirs");
    bool others = true;
    for (int i = 1; i < SEASON_PER_WEEK; i++) {
        const SeasonGame *x = &s.games[0][i];
        int lg[2] = {0, 0};
        for (int k = 0; k < TEAM_SIZE; k++) { lg[0] += s.line[x->home][k].goals; lg[1] += s.line[x->away][k].goals; }
        if (!x->played || x->homeGoals == x->awayGoals || x->homeGoals < 0 || x->awayGoals < 0) others = false;
        if (lg[0] != x->homeGoals || lg[1] != x->awayGoals) others = false; /* every goal went to one of their kids */
        if (s.table[x->home].played != 1 || s.table[x->away].played != 1) others = false;
    }
    for (int i = 0; i < SEASON_PER_WEEK; i++) if (s.games[1][i].played) others = false;
    CHECK(others, "season record: the week's other two games are played out, and next week's wait");
    CHECK(ModesTableAddsUp(&s), "season record: the table adds up");

    /* a sudden-death loss is a point and 30; a loss in regulation nothing but the goals */
    ModesRecord(&s, 2, 3, true, &r);
    ModesCrewScore(&s.games[1][0], &us, &them);
    CHECK(!r.won && r.suddenDeath && r.points == 30 + 2 * 25 && s.table[0].sdLosses == 1 && s.table[0].points == 3 && s.games[1][0].suddenDeath && us == 2 && them == 3,
          "season record: a sudden-death loss is worth a point in the table and 30");
    ModesRecord(&s, 1, 4, false, &r);
    CHECK(!r.won && !r.suddenDeath && r.points == 25 && s.table[0].losses == 1 && s.table[0].points == 3 && s.table[0].played == 3,
          "season record: a loss in regulation is worth nothing but the goal");
    ModesRecord(&s, 0, 2, false, &r);
    CHECK(r.points == 0 && s.points == 175 + 80 + 25, "season record: points add up over the season");
    /* a level score at the end can't happen in a real game; it never leaves a tie in the table */
    ModesGame(&g, 2, 2, false);
    g.winner = 0;
    Season_Record(&s, &g, &r);
    ModesCrewScore(&s.games[4][0], &us, &them);
    CHECK(r.won && us == 3 && them == 2 && s.games[4][0].suddenDeath && ModesTableAddsUp(&s), "season record: a level score goes to the winner in sudden death");
    CHECK(strcmp(Season_StageName(&s), "Week 6 of 10") == 0, "season record: five weeks gone");
}

static void test_modes_order(void) {
    Season s;
    Season_New(&s, 5, DIFF_NORMAL);
    memset(s.table, 0, sizeof(s.table));
    /* points first, then wins, then goal difference, then goals for, then team number */
    s.table[0] = (SeasonRow){4, 2, 2, 0, 4, 10, 10};
    s.table[1] = (SeasonRow){4, 1, 1, 2, 4, 12, 9};  /* the same points, fewer wins */
    s.table[2] = (SeasonRow){4, 2, 2, 0, 4, 9, 8};   /* the same points and wins, a better difference than 0 */
    s.table[3] = (SeasonRow){4, 2, 2, 0, 4, 11, 10}; /* the same difference as 2, more goals */
    s.table[4] = (SeasonRow){4, 3, 1, 0, 6, 5, 9};   /* the most points */
    s.table[5] = (SeasonRow){4, 2, 2, 0, 4, 11, 10}; /* level with 3 in everything: the lower number first */
    int order[SEASON_TEAMS];
    Season_Order(&s, order);
    CHECK(order[0] == 4 && order[1] == 3 && order[2] == 5 && order[3] == 2 && order[4] == 0 && order[5] == 1,
          "season order: points, wins, goal difference, goals for, then the team number");
    CHECK(Season_Place(&s, 4) == 1 && Season_Place(&s, 1) == 6 && Season_Place(&s, 0) == 5 && Season_Place(&s, 9) == 0 && Season_Place(&s, -1) == 0,
          "season order: places, 1-based");
    memset(s.table, 0, sizeof(s.table));
    Season_Order(&s, order);
    bool plain = true;
    for (int t = 0; t < SEASON_TEAMS; t++) if (order[t] != t) plain = false;
    CHECK(plain, "season order: before a game, in team order");
}

/* Plays the regular season out: win every game by `us` to `them` (a loss when them > us). */
static void ModesRegular(Season *s, int us, int them, SeasonResult *r) {
    for (int w = 0; w < SEASON_WEEKS && s->stage == SEASON_REGULAR && s->active; w++) ModesRecord(s, us, them, false, r);
}

static void test_modes_playoffs(void) {
    /* win them all: top of the table, then the semifinal and the final */
    Season s;
    Season_New(&s, 31, DIFF_NORMAL);
    SeasonResult r;
    ModesRegular(&s, 6, 0, &r);
    int order[SEASON_TEAMS];
    Season_Order(&s, order);
    CHECK(r.won && r.madePlayoffs && !r.missedPlayoffs && !r.out && s.madePlayoffs && s.stage == SEASON_SEMI && s.week == SEASON_WEEKS - 1 && s.active && !s.finished,
          "season playoffs: the top four go on");
    CHECK(r.points == 100 + 6 * 25 + 300, "season playoffs: making them is worth 300");
    CHECK(order[0] == 0 && s.table[0].wins == 10 && s.semi[0].home == 0 && s.semi[0].away == order[3] && s.semi[1].home == order[1] && s.semi[1].away == order[2] &&
              !s.semi[0].played && !s.semi[1].played && s.final.home == -1,
          "season playoffs: 1 v 4 and 2 v 3, the better seed at home");
    bool regularPlayed = true;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) if (!s.games[w][i].played) regularPlayed = false;
    CHECK(regularPlayed && ModesTableAddsUp(&s) && s.table[0].played == 10, "season playoffs: every regular-season game played, the table adds up");
    int opp = 0, venue = 0;
    CHECK(Season_Next(&s, &opp, &venue) && opp == order[3] && venue == VENUE_ARENA && strcmp(Season_StageName(&s), "The semifinal") == 0,
          "season playoffs: the semifinal, in the arena");
    Season table = s;
    ModesRecord(&s, 3, 2, true, &r);
    CHECK(r.won && r.suddenDeath && r.points == 100 + 75 + 500 && s.stage == SEASON_FINAL && s.semi[0].played && s.semi[1].played &&
              s.semi[1].homeGoals != s.semi[1].awayGoals,
          "season playoffs: win the semifinal (500) and the other one is played");
    int other = s.semi[1].homeGoals > s.semi[1].awayGoals ? s.semi[1].home : s.semi[1].away;
    CHECK(s.final.home == 0 && s.final.away == other && !s.final.played && Season_Next(&s, &opp, &venue) && opp == other && venue == VENUE_ARENA &&
              strcmp(Season_StageName(&s), "The final") == 0,
          "season playoffs: the final against the other winner, you at home as the top seed");
    CHECK(memcmp(s.table, table.table, sizeof(s.table)) == 0, "season playoffs: the table is the regular season's alone");
    GameSetup gs;
    Season_Setup(&s, &gs, NULL, 1, 2);
    int wantLevel = DIFF_NORMAL + 1 - (s.form[other] <= -2);
    CHECK(gs.teamLevel[1] == wantLevel && gs.venue == VENUE_ARENA, "season playoffs: the final is a level sharper");
    long pointsBefore = s.points;
    ModesRecord(&s, 4, 1, false, &r);
    CHECK(r.won && r.champion && !r.out && r.points == 100 + 100 + 1000 && s.points == pointsBefore + r.points, "season playoffs: the title is worth 1000");
    CHECK(s.champion && s.winner == 0 && s.finished && !s.active && s.stage == SEASON_OVER && s.final.played && !Season_Next(&s, &opp, &venue) &&
              strcmp(Season_StageName(&s), "The season is over") == 0,
          "season playoffs: champions, and the season is over");
    Season done;
    memcpy(&done, &s, sizeof(s));
    ModesRecord(&s, 4, 1, false, &r);
    CHECK(memcmp(&s, &done, sizeof(s)) == 0 && r.points == 0, "season playoffs: nothing more to record");

    /* lose them all: no playoffs, but the town plays them out */
    Season_New(&s, 32, DIFF_NORMAL);
    ModesRegular(&s, 0, 3, &r);
    Season_Order(&s, order);
    CHECK(r.missedPlayoffs && r.out && !r.madePlayoffs && !s.madePlayoffs && s.finished && !s.active && s.stage == SEASON_OVER && Season_Place(&s, 0) == 6,
          "season playoffs: last place misses them, and the season is over");
    bool bracket = s.semi[0].home == order[0] && s.semi[0].away == order[3] && s.semi[1].home == order[1] && s.semi[1].away == order[2];
    bool played = s.semi[0].played && s.semi[1].played && s.final.played && s.final.homeGoals != s.final.awayGoals;
    int champ = s.final.homeGoals > s.final.awayGoals ? s.final.home : s.final.away;
    CHECK(bracket && played && s.winner == champ && s.winner >= 1 && s.winner < SEASON_TEAMS && !s.champion, "season playoffs: played out without you, so someone won it");
    CHECK(r.points == 0 && !Season_Next(&s, &opp, &venue), "season playoffs: nothing left to play");

    /* in, then out in the semifinal */
    Season_New(&s, 33, DIFF_NORMAL);
    ModesRegular(&s, 5, 1, &r);
    ModesRecord(&s, 1, 2, false, &r);
    bool crewInFinal = s.final.home == 0 || s.final.away == 0;
    CHECK(!r.won && r.out && !r.champion && s.finished && s.stage == SEASON_OVER && !crewInFinal && s.final.played && s.winner > 0 && !s.champion,
          "season playoffs: lose the semifinal and you're out; the final is played without you");
    int semiWinners[2] = {s.semi[0].homeGoals > s.semi[0].awayGoals ? s.semi[0].home : s.semi[0].away,
                          s.semi[1].homeGoals > s.semi[1].awayGoals ? s.semi[1].home : s.semi[1].away};
    CHECK((s.final.home == semiWinners[0] && s.final.away == semiWinners[1]) || (s.final.home == semiWinners[1] && s.final.away == semiWinners[0]),
          "season playoffs: the final is the two semifinal winners");
    CHECK(Season_Place(&s, s.final.home) < Season_Place(&s, s.final.away), "season playoffs: the better seed at home in the final");

    /* in, through the semifinal, then beaten in the final */
    Season_New(&s, 34, DIFF_NORMAL);
    ModesRegular(&s, 5, 1, &r);
    ModesRecord(&s, 2, 1, false, &r);
    Season_Next(&s, &opp, &venue);
    ModesRecord(&s, 2, 3, true, &r);
    CHECK(!r.won && r.out && r.suddenDeath && r.points == 30 + 50 && s.finished && s.winner == opp && !s.champion && s.madePlayoffs,
          "season playoffs: lose the final and they're the champions");

    /* seeding from every place in the top four, over many winters */
    int seeds[5] = {0, 0, 0, 0, 0};
    bool seeding = true, finals = true;
    for (uint64_t seed = 1; seed <= 80; seed++) {
        Season_New(&s, seed * 104729, DIFF_NORMAL);
        for (int w = 0; w < SEASON_WEEKS; w++) {
            uint64_t x = seed * 31 + (uint64_t)w * 17;
            ModesRecord(&s, (int)(x % 5), (int)((x / 5) % 4), x % 7 == 0, &r);
        }
        Season_Order(&s, order);
        int place = Season_Place(&s, 0);
        if (s.madePlayoffs != (place <= SEASON_PLAYOFF_TEAMS)) seeding = false;
        if (s.semi[0].home != order[0] || s.semi[0].away != order[3] || s.semi[1].home != order[1] || s.semi[1].away != order[2]) seeding = false;
        if (!s.madePlayoffs) { if (!s.finished || s.winner < 1) seeding = false; continue; }
        seeds[place]++;
        const SeasonGame *semi = s.semi[0].home == 0 || s.semi[0].away == 0 ? &s.semi[0] : &s.semi[1];
        Season_Next(&s, &opp, &venue);
        int wantOpp = semi->home == 0 ? semi->away : semi->home;
        if (opp != wantOpp || (place <= 2) != (semi->home == 0)) seeding = false;
        ModesRecord(&s, 3, 1, false, &r);
        if (s.stage != SEASON_FINAL || Season_Place(&s, s.final.home) > Season_Place(&s, s.final.away)) finals = false;
        if ((s.final.home == 0) != (place < Season_Place(&s, s.final.home == 0 ? s.final.away : s.final.home))) finals = false;
    }
    CHECK(seeding, "season playoffs: whoever makes it, 1 v 4 and 2 v 3 with the better seed at home");
    CHECK(finals, "season playoffs: and the better seed hosts the final");
    CHECK(seeds[1] > 0 && seeds[2] + seeds[3] + seeds[4] > 0 && seeds[3] + seeds[4] > 0, "season playoffs: (the crew was seeded high and low in those winters)");
}

static void test_modes_points(void) {
    /* the same games on each difficulty: a half on Easy, one and a half on Hard, rounded down */
    long total[DIFF_COUNT] = {0, 0, 0};
    bool each = true;
    for (int d = DIFF_EASY; d < DIFF_COUNT; d++) {
        Season s;
        Season_New(&s, 808, d);
        SeasonResult r;
        long raw[] = {125, 30 + 50, 25, 100 + 75};
        ModesRecord(&s, 1, 0, false, &r);
        if (r.points != raw[0] * (d + 1) / 2) each = false;
        ModesRecord(&s, 2, 3, true, &r);
        if (r.points != raw[1] * (d + 1) / 2) each = false;
        ModesRecord(&s, 1, 2, false, &r);
        if (r.points != raw[2] * (d + 1) / 2) each = false;
        ModesRecord(&s, 3, 2, false, &r);
        if (r.points != raw[3] * (d + 1) / 2) each = false;
        total[d] = s.points;
    }
    CHECK(each, "season points: per game, a half on Easy (rounded down), whole on Normal, one and a half on Hard");
    CHECK(total[DIFF_EASY] == 62 + 40 + 12 + 87 && total[DIFF_NORMAL] == 125 + 80 + 25 + 175 && total[DIFF_HARD] == 187 + 120 + 37 + 262,
          "season points: the totals");
    Season s;
    Season_New(&s, 809, DIFF_HARD);
    SeasonResult r;
    ModesRegular(&s, 2, 0, &r);
    CHECK(r.madePlayoffs && r.points == (100 + 50 + 300) * 3 / 2, "season points: the playoff bonus scales too");
}

static void test_modes_leaders(void) {
    Season s;
    Season_New(&s, 3, DIFF_NORMAL);
    memset(s.line, 0, sizeof(s.line));
    s.line[2][1] = (SeasonLine){5, 5};  /* 10 points, 5 goals */
    s.line[0][2] = (SeasonLine){7, 3};  /* 10 points, 7 goals: ahead */
    s.line[4][0] = (SeasonLine){12, 0}; /* 12 points */
    s.line[1][0] = (SeasonLine){5, 5};  /* level with 2/1: the lower team first */
    s.line[1][2] = (SeasonLine){5, 5};  /* and the lower kid next */
    s.line[5][2] = (SeasonLine){0, 1};
    int team[SEASON_TEAMS * TEAM_SIZE], kid[SEASON_TEAMS * TEAM_SIZE];
    int n = Season_Leaders(&s, team, kid, 6);
    CHECK(n == 6 && team[0] == 4 && kid[0] == 0 && team[1] == 0 && kid[1] == 2 && team[2] == 1 && kid[2] == 0 && team[3] == 1 && kid[3] == 2 &&
              team[4] == 2 && kid[4] == 1 && team[5] == 5 && kid[5] == 2,
          "season leaders: points, then goals, then team, then kid");
    n = Season_Leaders(&s, team, kid, 100);
    CHECK(n == SEASON_TEAMS * TEAM_SIZE && team[6] == 0 && kid[6] == 0 && team[SEASON_TEAMS * TEAM_SIZE - 1] == 5 && kid[SEASON_TEAMS * TEAM_SIZE - 1] == 4,
          "season leaders: every kid, the scoreless in order at the end");
    CHECK(Season_Leaders(&s, team, kid, 0) == 0 && Season_Leaders(&s, NULL, kid, 3) == 0, "season leaders: asking for none gets none");

    CHECK(strcmp(Season_TeamName(0), Team_Crew()->name) == 0 && strcmp(Season_TeamName(3), Team_Rival(2)->name) == 0 && strcmp(Season_TeamName(6), "?") == 0 &&
              strcmp(Season_KidName(0, 0), Team_Crew()->kids[0]) == 0 && strcmp(Season_KidName(5, 2), Team_Rival(4)->kids[2]) == 0 &&
              strcmp(Season_KidName(1, TEAM_SIZE), "?") == 0 && strcmp(Season_KidName(-1, 0), "?") == 0,
          "season names: the crew and the town teams, and nonsense asked politely");
    /* the locker room renames the crew: the season follows */
    TeamStyle look = *Team_Crew();
    look.name = "Ice Hogs";
    look.kids[1] = "Robin";
    Team_SetCrew(&look);
    bool renamed = strcmp(Season_TeamName(0), "Ice Hogs") == 0 && strcmp(Season_KidName(0, 1), "Robin") == 0;
    Team_SetCrew(NULL);
    CHECK(renamed && strcmp(Season_TeamName(0), "Rink Rats") == 0 && strcmp(Season_KidName(0, 1), "Sam") == 0, "season names: your crew as the locker room has it now");
}

static void test_modes_simulated(void) {
    long sides = 0, goals = 0, upToSix = 0, overSix = 0, games = 0, sds = 0, assists = 0, lineGoals = 0, homeWins = 0;
    long rinkSides = 0, rinkUpToSix = 0;
    long formGames[2] = {0, 0}, formWins[2] = {0, 0}; /* the +2 team and the -2 team */
    long kidGoals[RIVAL_COUNT][TEAM_SIZE] = {{0}}, kidAssists[RIVAL_COUNT][TEAM_SIZE] = {{0}};
    /* goals the table and the kids' lines count differently: the town's against your crew (these
     * fake games credit nobody) are only in the table, the playoffs only in the lines */
    int offLines[SEASON_TEAMS];
    bool decided = true, credited = true, crewNeverSimulated = true;
    for (uint64_t seed = 1; seed <= 300; seed++) {
        Season s;
        Season_New(&s, seed * 6151, DIFF_NORMAL);
        long crewGoals = 0;
        memset(offLines, 0, sizeof(offLines));
        for (int w = 0; w < SEASON_WEEKS; w++) {
            int us = (int)((seed + (uint64_t)w) % 4), them = (int)((seed * 3 + (uint64_t)w) % 5);
            if (us == them) us++;
            Game g;
            ModesGame(&g, us, them, false);
            g.sk[0].goals = (uint16_t)us;
            crewGoals += us;
            SeasonResult r;
            Season_Record(&s, &g, &r);
            int u = 0, t = 0;
            ModesCrewScore(&s.games[w][0], &u, &t);
            if (u != us || t != them) crewNeverSimulated = false;
            offLines[s.games[w][0].home == 0 ? s.games[w][0].away : s.games[w][0].home] += them;
            for (int i = 1; i < SEASON_PER_WEEK; i++) {
                const SeasonGame *x = &s.games[w][i];
                if (!x->played || x->homeGoals == x->awayGoals) decided = false;
                int sc[2] = {x->homeGoals, x->awayGoals};
                for (int k = 0; k < 2; k++) {
                    sides++;
                    goals += sc[k];
                    upToSix += sc[k] <= 6;
                    overSix += sc[k] > 6;
                    if (w != 2 && w != 7) { rinkSides++; rinkUpToSix += sc[k] <= 6; }
                }
                games++;
                sds += x->suddenDeath;
                homeWins += x->homeGoals > x->awayGoals;
                for (int k = 0; k < 2; k++) {
                    int team = k ? x->away : x->home, won = sc[k] > sc[1 - k];
                    if (s.form[team] == 2) { formGames[0]++; formWins[0] += won; }
                    if (s.form[team] == -2) { formGames[1]++; formWins[1] += won; }
                }
            }
        }
        if (s.line[0][0].goals != crewGoals || s.line[0][1].goals != 0 || s.line[0][1].assists != 0) crewNeverSimulated = false;
        /* every town goal went to a kid (the lines count the playoffs too); assists to another kid */
        const SeasonGame *po[3] = {&s.semi[0], &s.semi[1], &s.final};
        for (int k = 0; k < 3; k++)
            if (po[k]->played) {
                offLines[po[k]->home] -= po[k]->homeGoals;
                offLines[po[k]->away] -= po[k]->awayGoals;
            }
        for (int t = 1; t < SEASON_TEAMS; t++) {
            long lg = 0, gf = s.table[t].goalsFor - offLines[t];
            for (int k = 0; k < TEAM_SIZE; k++) {
                lg += s.line[t][k].goals;
                lineGoals += s.line[t][k].goals;
                kidGoals[t - 1][k] += s.line[t][k].goals;
                kidAssists[t - 1][k] += s.line[t][k].assists;
                assists += s.line[t][k].assists;
            }
            if (lg != gf) credited = false;
        }
    }
    printf("  simulated games: %ld, %.2f goals a side (%.0f%% of sides 0-6, %.0f%% at the rink), %.0f%% sudden death, home wins %.0f%%, +2 form wins %.0f%%, -2 %.0f%%\n",
           games, (double)goals / sides, 100.0 * upToSix / sides, 100.0 * rinkUpToSix / rinkSides, 100.0 * sds / games, 100.0 * homeWins / games,
           100.0 * formWins[0] / formGames[0], 100.0 * formWins[1] / formGames[1]);
    CHECK(decided, "simulated: every game has a winner");
    CHECK(crewNeverSimulated, "simulated: your crew's games are only ever the ones you played");
    CHECK(credited, "simulated: every goal goes to one of the team's kids");
    CHECK(goals * 10 >= sides * 25 && goals * 10 <= sides * 50, "simulated: about three or four goals a side");
    CHECK(rinkUpToSix * 100 >= rinkSides * 90 && upToSix * 100 >= sides * 85 && overSix > 0, "simulated: mostly 0-6, sometimes more");
    CHECK(sds * 100 >= games * 5 && sds * 100 <= games * 30, "simulated: some go to sudden death");
    CHECK(assists * 100 >= lineGoals * 72 && assists * 100 <= lineGoals * 88, "simulated: most goals have an assist");
    CHECK(homeWins * 100 > games * 50 && homeWins * 100 < games * 58, "simulated: a small home edge");
    CHECK(formWins[0] * formGames[1] > formWins[1] * formGames[0] + formGames[0] * formGames[1] / 5, "simulated: a team on a roll wins a lot more than one in a slump");
    /* the Icicles: Flurry the Sniper and Boulder the Cannon score, Rory the Playmaker sets them up */
    CHECK(kidGoals[1][0] > kidGoals[1][1] && kidGoals[1][2] > kidGoals[1][1] && kidAssists[1][1] > kidAssists[1][0] && kidAssists[1][1] > kidAssists[1][2],
          "simulated: snipers and cannons score more, playmakers set up more");
    /* the Mitten Gang's Jo (Sniper) outscores Pip (Pest) and Hank (Wall) */
    CHECK(kidGoals[2][1] > kidGoals[2][0] && kidGoals[2][1] > kidGoals[2][2], "simulated: a sniper leads the scoring");

    /* the town's games come from the seed, the week and the game alone: your results don't change them */
    Season a, b;
    Season_New(&a, 4040, DIFF_NORMAL);
    Season_New(&b, 4040, DIFF_HARD);
    SeasonResult r;
    for (int w = 0; w < SEASON_WEEKS; w++) {
        ModesRecord(&a, 5, 0, false, &r);
        ModesRecord(&b, 0, 1, w % 2 == 0, &r);
    }
    bool same = true;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 1; i < SEASON_PER_WEEK; i++) if (memcmp(&a.games[w][i], &b.games[w][i], sizeof(SeasonGame)) != 0) same = false;
    CHECK(same, "simulated: the same seed plays the town's games the same, whatever your results");
    Season c;
    Season_New(&c, 4040, DIFF_NORMAL);
    for (int w = 0; w < SEASON_WEEKS; w++) ModesRecord(&c, 5, 0, false, &r);
    CHECK(memcmp(&a, &c, sizeof(a)) == 0, "simulated: the same season played the same way comes out identical");
}

/* Real games from the setups, played by the rules to the end and recorded. */
static void test_modes_real_games(void) {
    static Game g;
    Season s;
    Season_New(&s, 1717, DIFF_NORMAL);
    bool ended = true, recorded = true, lines = true;
    for (int w = 0; w < 2; w++) {
        int opp = 0, venue = 0;
        Season_Next(&s, &opp, &venue);
        GameSetup gs;
        int8_t slots[MAX_PLAYERS] = {-1, -1, -1, -1}; /* the computer plays both sides */
        Season_Setup(&s, &gs, slots, 500 + (uint64_t)w, 1);
        Game_Init(&g, &gs);
        for (int t = 0; t < 60 * 60 * 20 && g.phase != PH_OVER; t++) Game_Step(&g, kNone);
        if (g.phase != PH_OVER) ended = false;
        SeasonLine before[TEAM_SIZE], crewBefore[TEAM_SIZE];
        memcpy(before, s.line[opp], sizeof(before));
        memcpy(crewBefore, s.line[0], sizeof(crewBefore));
        SeasonResult r;
        Season_Record(&s, &g, &r);
        int us = 0, them = 0;
        ModesCrewScore(&s.games[w][0], &us, &them);
        if (r.won != (g.winner == 0) || us != g.score[0] || them != g.score[1] || r.suddenDeath != (g.period > g.setup.periods)) recorded = false;
        for (int k = 0; k < TEAM_SIZE; k++) {
            if (s.line[0][k].goals - crewBefore[k].goals != g.sk[k].goals || s.line[0][k].assists - crewBefore[k].assists != g.sk[k].assists) lines = false;
            if (s.line[opp][k].goals - before[k].goals != g.sk[TEAM_SIZE + k].goals || s.line[opp][k].assists - before[k].assists != g.sk[TEAM_SIZE + k].assists)
                lines = false;
        }
    }
    CHECK(ended && s.week == 2 && ModesTableAddsUp(&s), "season, for real: games set up by the season play to the end");
    CHECK(recorded && lines, "season, for real: the result, sudden death and every kid's goals and assists recorded");

    Ladder l;
    memset(&l, 0, sizeof(l));
    Ladder_New(&l, 2121);
    GameSetup gs;
    int8_t slots[MAX_PLAYERS] = {-1, -1, -1, -1};
    Ladder_Setup(&l, &gs, slots, 99);
    Game_Init(&g, &gs);
    for (int t = 0; t < 60 * 60 * 20 && g.phase != PH_OVER; t++) Game_Step(&g, kNone);
    LadderResult r;
    Ladder_Record(&l, &g, &r);
    CHECK(g.phase == PH_OVER && r.won == (g.winner == 0) && l.lastFor == g.score[0] && l.lastAgainst == g.score[1] && (r.won ? l.wins == 1 && l.active : l.over && !l.active),
          "ladder, for real: a game on the pond from the ladder's setup, played out and recorded");
}

/* ------------------------------------------------------------ the files */

typedef struct {
    char dir[64];
    char saved[512];
    bool had;
} ModesHome;

static bool ModesHomeIn(ModesHome *h) {
    snprintf(h->dir, sizeof(h->dir), "/tmp/pondkings-modes-XXXXXX");
    if (!mkdtemp(h->dir)) return false;
    char *old = getenv("XDG_DATA_HOME");
    h->had = old != NULL;
    h->saved[0] = '\0';
    if (old) snprintf(h->saved, sizeof(h->saved), "%s", old);
    setenv("XDG_DATA_HOME", h->dir, 1);
    return true;
}

static void ModesHomeOut(ModesHome *h) {
    char path[600];
    static const char *const kFiles[] = {"season.txt", "season.txt.tmp", "ladder.txt", "ladder.txt.tmp"};
    for (size_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); i++) {
        snprintf(path, sizeof(path), "%s/pondkings/%s", h->dir, kFiles[i]);
        remove(path);
    }
    snprintf(path, sizeof(path), "%s/pondkings", h->dir);
    rmdir(path);
    rmdir(h->dir);
    if (h->had) setenv("XDG_DATA_HOME", h->saved, 1);
    else unsetenv("XDG_DATA_HOME");
}

static bool ModesWrite(const ModesHome *h, const char *name, const char *text) {
    char path[600];
    snprintf(path, sizeof(path), "%s/pondkings/%s", h->dir, name);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}

static long ModesRead(const ModesHome *h, const char *name, char *out, long size) {
    char path[600];
    snprintf(path, sizeof(path), "%s/pondkings/%s", h->dir, name);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    long n = (long)fread(out, 1, (size_t)(size - 1), f);
    fclose(f);
    out[n] = '\0';
    return n;
}

/* Everything a loaded season promises, however damaged its file was. */
static bool ModesSeasonSane(const Season *s) {
    if (!ModesScheduleOk(s) || !ModesTableAddsUp(s)) return false;
    if (s->stage > SEASON_OVER || s->week >= SEASON_WEEKS || s->difficulty >= DIFF_COUNT || s->seed == 0) return false;
    if (s->winner < -1 || s->winner >= SEASON_TEAMS || s->points < 0 || s->form[0] != 0) return false;
    if (s->finished != (s->stage == SEASON_OVER) || (s->finished && s->active) || (!s->finished && !s->active)) return false;
    for (int t = 0; t < SEASON_TEAMS; t++) {
        if (s->form[t] < -2 || s->form[t] > 2) return false;
        for (int k = 0; k < TEAM_SIZE; k++) if (s->line[t][k].goals < 0 || s->line[t][k].assists < 0) return false;
    }
    int done = s->stage == SEASON_REGULAR ? s->week : SEASON_WEEKS;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++) {
            const SeasonGame *g = &s->games[w][i];
            if (w < done && (!g->played || g->homeGoals == g->awayGoals)) return false;
            if (w >= done && g->played) return false;
        }
    int opp = 0, venue = 0;
    if (s->active != Season_Next(s, &opp, &venue)) return false;
    if (s->active && (opp < 1 || opp >= SEASON_TEAMS || venue < 0 || venue >= VENUE_COUNT)) return false;
    if (s->stage >= SEASON_SEMI && (s->semi[0].home < 0 || s->semi[1].away < 0)) return false;
    if (s->stage == SEASON_OVER && (s->winner < 0 || s->champion != (s->winner == 0))) return false;
    if (s->stage < SEASON_OVER && (s->winner != -1 || s->champion)) return false;
    return true;
}

static void test_modes_season_file(void) {
    ModesHome h;
    if (!ModesHomeIn(&h)) { CHECK(false, "season file: temp dir"); return; }
    Season a, b;
    CHECK(!Season_Load(&b) && !b.active && !b.finished && b.winner == -1, "season file: nothing saved yet");
    Season_New(&a, 31337, DIFF_HARD);
    SeasonResult r;
    for (int w = 0; w < 4; w++) {
        Game g;
        ModesGame(&g, 2 + w % 3, 1 + w % 2, w == 1);
        g.sk[1].goals = 2;
        g.sk[2].assists = 1;
        Season_Record(&a, &g, &r);
    }
    CHECK(Season_Save(&a) && Season_Load(&b), "season file: saved and read back");
    CHECK(memcmp(&a, &b, sizeof(a)) == 0, "season file: everything comes back the same mid-season");
    ModesRegular(&a, 6, 1, &r);
    CHECK(a.stage == SEASON_SEMI && Season_Save(&a) && Season_Load(&b) && memcmp(&a, &b, sizeof(a)) == 0, "season file: and at the semifinal");
    ModesRecord(&a, 3, 0, false, &r);
    CHECK(a.stage == SEASON_FINAL && Season_Save(&a) && Season_Load(&b) && memcmp(&a, &b, sizeof(a)) == 0, "season file: and at the final");
    ModesRecord(&a, 1, 2, false, &r);
    CHECK(a.finished && Season_Save(&a) && Season_Load(&b) && memcmp(&a, &b, sizeof(a)) == 0 && ModesSeasonSane(&b), "season file: and when it's over");
    Season missed;
    Season_New(&missed, 5150, DIFF_EASY);
    ModesRegular(&missed, 0, 2, &r);
    CHECK(missed.finished && Season_Save(&missed) && Season_Load(&b) && memcmp(&missed, &b, sizeof(b)) == 0, "season file: and a winter that missed the playoffs");
    Season outInSemi, champs;
    Season_New(&outInSemi, 5151, DIFF_NORMAL);
    ModesRegular(&outInSemi, 4, 1, &r);
    ModesRecord(&outInSemi, 0, 1, false, &r);
    CHECK(outInSemi.finished && Season_Save(&outInSemi) && Season_Load(&b) && memcmp(&outInSemi, &b, sizeof(b)) == 0, "season file: and one out in the semifinal");
    Season_New(&champs, 5252, DIFF_EASY);
    ModesRegular(&champs, 4, 1, &r);
    ModesRecord(&champs, 2, 1, false, &r);
    ModesRecord(&champs, 5, 4, true, &r);
    CHECK(champs.champion && Season_Save(&champs) && Season_Load(&b) && memcmp(&champs, &b, sizeof(b)) == 0 && b.champion && b.winner == 0,
          "season file: and the champions");

    /* a hand-edited file: values clamped, a broken schedule drawn again from the seed, nonsense ignored */
    char text[8192];
    ModesWrite(&h, "season.txt",
               "active=1\nstage=0\nweek=55\ndifficulty=9\nseed=777\npoints=-40\nwinner=12\nform=3,-9,1,x\n"
               "w0=0,0,1,2,1,0;9,9,9,9\nw3=1,2,300,-4,1,1\nline0=-5,99999,3,1\nline9=1,1\nnonsense\n=\n");
    CHECK(Season_Load(&b), "season file: a hand-edited file still loads");
    Season fresh;
    Season_New(&fresh, 777, DIFF_HARD);
    bool redrawn = true;
    for (int w = 0; w < SEASON_WEEKS; w++)
        for (int i = 0; i < SEASON_PER_WEEK; i++)
            if (b.games[w][i].home != fresh.games[w][i].home || b.games[w][i].away != fresh.games[w][i].away) redrawn = false;
    CHECK(redrawn, "season file: a broken schedule is drawn again from its seed");
    CHECK(b.week == SEASON_WEEKS - 1 && b.difficulty == DIFF_HARD && b.points == 0 && b.winner == -1 && b.form[0] == 0 && b.form[1] == -2 &&
              b.form[2] == 1 && b.line[0][0].goals == 0 && b.line[0][0].assists == 9999 && b.line[0][1].goals == 3 && b.line[0][1].assists == 1,
          "season file: every value is kept in range");
    CHECK(ModesSeasonSane(&b), "season file: and the season makes sense again (weeks before this one played, the table added up)");

    /* the playoffs in a muddle start again from the table */
    Season_New(&a, 2222, DIFF_NORMAL);
    ModesRegular(&a, 4, 0, &r);
    ModesRecord(&a, 2, 1, false, &r);
    CHECK(a.stage == SEASON_FINAL && Season_Save(&a), "season file: a season at its final");
    ModesRead(&h, "season.txt", text, sizeof(text));
    char *at = strstr(text, "final=");
    if (at) at[6] = at[6] == '0' ? '3' : '0'; /* someone else in the final */
    ModesWrite(&h, "season.txt", text);
    CHECK(Season_Load(&b) && b.stage == SEASON_SEMI && !b.semi[0].played && !b.semi[1].played && b.final.home == -1 && ModesSeasonSane(&b),
          "season file: a final that doesn't follow from the semifinals sends you back to the semifinal");
    ModesWrite(&h, "season.txt", "active=1\nstage=2\nweek=3\nseed=4\n");
    CHECK(Season_Load(&b) && ModesSeasonSane(&b), "season file: playoffs claimed in week 4 are mended into something whole");
    ModesWrite(&h, "season.txt", "finished=1\nseed=4\n");
    CHECK(Season_Load(&b) && ModesSeasonSane(&b) && (b.finished || b.stage == SEASON_SEMI), "season file: a season said to be over gets a winner or its playoffs back");
    ModesWrite(&h, "season.txt", "active=0\nfinished=0\nseed=9\nweek=4\n");
    CHECK(!Season_Load(&b) && !b.active && b.winner == -1, "season file: a season neither going nor over is no season");
    ModesWrite(&h, "season.txt", "");
    CHECK(!Season_Load(&b), "season file: an empty file is no season");
    char longLine[1200] = "active=1\nseed=8\nw0=";
    for (int k = 0; k < 300; k++) strcat(longLine, "1,");
    strcat(longLine, "\nweek=2\n");
    ModesWrite(&h, "season.txt", longLine);
    CHECK(Season_Load(&b) && b.week == 2 && ModesSeasonSane(&b), "season file: an overlong line is cut, not trusted");
    ModesWrite(&h, "season.txt", "\x01\x02garbage\xff\xfe=\n=====\n");
    CHECK(!Season_Load(&b), "season file: noise is no season");

    /* damage anywhere: a few hundred files with bytes changed at random all load into something sane */
    Season_New(&a, 6060, DIFF_NORMAL);
    ModesRegular(&a, 3, 2, &r);
    Season_Save(&a);
    char clean[8192];
    long len = ModesRead(&h, "season.txt", clean, sizeof(clean));
    uint32_t x = 2463534242u;
    int loaded = 0, sane = 0;
    for (int n = 0; n < 400 && len > 0; n++) {
        memcpy(text, clean, (size_t)len + 1);
        int changes = 1 + n % 6;
        for (int c = 0; c < changes; c++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            static const char kBytes[] = "0123456789,;=-\n x9";
            text[x % (uint32_t)len] = kBytes[(x >> 8) % (sizeof(kBytes) - 1)];
        }
        ModesWrite(&h, "season.txt", text);
        if (!Season_Load(&b)) continue;
        loaded++;
        if (ModesSeasonSane(&b)) sane++;
        /* and it plays on */
        for (int k = 0; k < 3 && b.active; k++) ModesRecord(&b, 2, 1, false, &r);
    }
    CHECK(loaded > 100 && sane == loaded, "season file: randomly damaged files always load into a season that makes sense");
    printf("  season file: %d of 400 damaged files loaded, %d sane\n", loaded, sane);

    Season_Delete();
    CHECK(!Season_Load(&b), "season file: deleted");
    ModesHomeOut(&h);
}

/* ------------------------------------------------------------ king of the pond */

static void test_modes_ladder_foes(void) {
    bool town = true, levels = true, leans = true, names = true, kids = true, colours = true, twists = true, same = true, differ = false, blocks = true;
    for (uint64_t seed = 1; seed <= 40; seed++) {
        Ladder l;
        memset(&l, 0, sizeof(l));
        Ladder_New(&l, seed * 3301);
        bool seen[RIVAL_COUNT] = {false};
        int lastColours = -1;
        for (int rung = 1; rung <= 64; rung++) {
            LadderFoe f, g;
            Ladder_Foe(&l, rung, &f);
            Ladder_Foe(&l, rung, &g);
            if (memcmp(&f, &g, sizeof(f)) != 0) same = false;
            if (f.colours < 0 || f.colours >= RIVAL_COUNT || f.colours == lastColours) colours = false;
            lastColours = f.colours;
            int wantLevel = rung <= 2 ? DIFF_EASY : rung <= 5 ? DIFF_NORMAL : DIFF_HARD;
            if (f.level != wantLevel) levels = false;
            bool weather = rung >= 4 && (rung - 4) % 3 == 0;
            if (weather != (f.twist != TWIST_NONE) || f.twist >= TWIST_COUNT) twists = false;
            if (rung <= RIVAL_COUNT) {
                const TeamStyle *t = Team_Rival(f.town);
                if (f.town < 0 || f.town >= RIVAL_COUNT || seen[f.town] || f.colours != f.town || strcmp(f.name, t->name) != 0) town = false;
                else seen[f.town] = true;
                for (int k = 0; k < TEAM_SIZE; k++)
                    if (strcmp(f.kid[k], t->kids[k]) != 0 || f.build[k] != Game_RosterBuild(k) || f.trait[k] != t->traits[k]) town = false;
                if (f.lean.shoot || f.lean.pass || f.lean.check || f.lean.side) leans = false;
            } else {
                int steps = rung - RIVAL_COUNT;
                int hard = 4 * steps < 30 ? 4 * steps : 30, soft = 2 * steps < 20 ? 2 * steps : 20;
                if (f.lean.check != hard || f.lean.shoot != hard || f.lean.pass != soft || f.lean.side != 0) leans = false;
                static const char *const kNames[] = {"Night Owls", "Old-Timers", "Hat Trick Club", "Black Ice", "Icebreakers", "Snowdrift Kings", "Last Light", "The Champs"};
                if (strcmp(f.name, kNames[(rung - 6) % 8]) != 0 || f.town != -1) names = false;
                /* five different kids of the town's twenty-five, with their builds and moves, in roster order */
                int who[TEAM_SIZE];
                for (int k = 0; k < TEAM_SIZE; k++) {
                    who[k] = -1;
                    for (int r = 0; r < RIVAL_COUNT; r++)
                        for (int p = 0; p < TEAM_SIZE; p++)
                            if (strcmp(f.kid[k], Team_Rival(r)->kids[p]) == 0) {
                                who[k] = r * TEAM_SIZE + p;
                                if (f.build[k] != Game_RosterBuild(p) || f.trait[k] != Team_Rival(r)->traits[p]) kids = false;
                            }
                    if (who[k] < 0) kids = false;
                    if (k > 0 && who[k] % TEAM_SIZE < who[k - 1] % TEAM_SIZE) kids = false;
                    for (int j = 0; j < k; j++) if (who[j] == who[k]) kids = false;
                }
                /* every town team's colours once in each run of five */
                if ((rung - 6) % 5 == 4) {
                    int mask = 0;
                    for (int q = rung - 4; q <= rung; q++) { LadderFoe e; Ladder_Foe(&l, q, &e); mask |= 1 << e.colours; }
                    if (mask != 31) blocks = false;
                }
            }
        }
        Ladder m;
        memset(&m, 0, sizeof(m));
        Ladder_New(&m, seed * 3301 + 1);
        LadderFoe f, g;
        for (int rung = 1; rung <= 8; rung++) {
            Ladder_Foe(&l, rung, &f);
            Ladder_Foe(&m, rung, &g);
            if (memcmp(&f, &g, sizeof(f)) != 0) differ = true;
        }
    }
    CHECK(town, "ladder: the first five challengers are the town's teams, once each, as they are");
    CHECK(levels, "ladder: easy for two rungs, normal to five, hard after");
    CHECK(leans, "ladder: rougher every rung from six, shots and checks to +30, passes to +20");
    CHECK(names, "ladder: the all-star crews in turn, round and round");
    CHECK(kids, "ladder: all-stars are five different town kids with their builds and moves");
    CHECK(colours && blocks, "ladder: colours from the town teams, never the last crew's");
    CHECK(twists, "ladder: the weather turns on rungs 4, 7, 10 and so on, only then");
    CHECK(same && differ, "ladder: the same seed and rung give the same challenger, another seed another ladder");
    Ladder l;
    memset(&l, 0, sizeof(l));
    Ladder_New(&l, 12);
    LadderFoe a, b;
    Ladder_Foe(&l, 1, &a);
    Ladder_Foe(&l, -3, &b);
    bool low = memcmp(&a, &b, sizeof(a)) == 0;
    Ladder_Foe(&l, 2000000000, &b);
    CHECK(low && b.level == DIFF_HARD && b.colours >= 0 && b.colours < RIVAL_COUNT && b.lean.check == 30 && b.name[0], "ladder: rungs out of range are kept sane");
}

static void test_modes_ladder_play(void) {
    Ladder l;
    memset(&l, 0, sizeof(l));
    l.best = 6;
    Ladder_New(&l, 0);
    CHECK(l.active && !l.over && l.wins == 0 && l.points == 0 && l.seed == 1 && l.best == 6, "ladder: a new run keeps the best");
    bool setups = true;
    for (int wins = 0; wins < 9; wins++) {
        l.wins = (int16_t)wins;
        LadderFoe f;
        Ladder_Foe(&l, wins + 1, &f);
        GameSetup s;
        int8_t slots[MAX_PLAYERS] = {-1, 1, 0, -1};
        Ladder_Setup(&l, &s, slots, 4242);
        if (s.venue != VENUE_POND || s.mode != MODE_MATCH || s.goalsToWin != LADDER_GOALS || s.periods != 1 || s.seed != 4242) setups = false;
        if (s.slotTeam[0] != -1 || s.slotTeam[1] != 0 || s.slotTeam[2] != 0 || s.slotTeam[3] != -1 || s.goalieBy[0] || s.goalieBy[1] || s.drill) setups = false;
        if (s.teamLevel[0] != DIFF_NORMAL || s.teamLevel[1] != f.level || s.twist != f.twist) setups = false;
        if (memcmp(&s.lean[1], &f.lean, sizeof(f.lean)) != 0 || s.lean[0].shoot || s.lean[0].check) setups = false;
        for (int k = 0; k < TEAM_SIZE; k++)
            if (s.build[0][k] != Game_RosterBuild(k) || s.trait[0][k] != TRAIT_NONE || s.build[1][k] != f.build[k] || s.trait[1][k] != f.trait[k]) setups = false;
    }
    CHECK(setups, "ladder setup: the pond, first to three, your crew as it comes, the challenger as drawn");
    l.wins = 0;

    Game g;
    LadderResult r;
    ModesGame(&g, 3, 1, false);
    g.phase = PH_PLAY;
    Ladder_Record(&l, &g, &r);
    CHECK(l.wins == 0 && !r.won && r.points == 0, "ladder: a game still going changes nothing");
    ModesGame(&g, 3, 1, false);
    Ladder_Record(&l, &g, &r);
    CHECK(r.won && r.points == 100 + 2 * 50 && r.wins == 1 && !r.over && l.wins == 1 && l.points == 200 && l.lastFor == 3 && l.lastAgainst == 1 && l.best == 6,
          "ladder: a win is 100 a rung and 50 a goal of margin");
    ModesGame(&g, 3, 0, false);
    Ladder_Record(&l, &g, &r);
    CHECK(r.points == 200 + 150 && l.wins == 2 && l.points == 550, "ladder: the second rung is worth more");
    for (int k = 0; k < 5; k++) { ModesGame(&g, 3, 2, false); Ladder_Record(&l, &g, &r); }
    CHECK(l.wins == 7 && l.best == 7 && r.wins == 7 && r.points == 700 + 50, "ladder: the best run goes up with the wins");
    ModesGame(&g, 2, 3, false);
    Ladder_Record(&l, &g, &r);
    CHECK(!r.won && r.over && r.points == 0 && r.wins == 0 && l.over && !l.active && l.wins == 7 && l.best == 7 && l.lastFor == 2 && l.lastAgainst == 3,
          "ladder: one loss and it's over (the run's wins stay to be shown)");
    Ladder done;
    memcpy(&done, &l, sizeof(l));
    ModesGame(&g, 3, 0, false);
    Ladder_Record(&l, &g, &r);
    CHECK(memcmp(&l, &done, sizeof(l)) == 0 && !r.won && r.points == 0, "ladder: nothing more to record after a loss");
}

static void test_modes_ladder_file(void) {
    ModesHome h;
    if (!ModesHomeIn(&h)) { CHECK(false, "ladder file: temp dir"); return; }
    Ladder a, b;
    CHECK(!Ladder_Load(&b) && b.best == 0 && !b.active, "ladder file: nothing saved yet");
    memset(&a, 0, sizeof(a));
    Ladder_New(&a, 9001);
    Game g;
    LadderResult r;
    for (int k = 0; k < 4; k++) { ModesGame(&g, 3, k % 3, false); Ladder_Record(&a, &g, &r); }
    CHECK(Ladder_Save(&a) && Ladder_Load(&b) && memcmp(&a, &b, sizeof(a)) == 0, "ladder file: a run saved and read back the same");
    Ladder_Delete();
    CHECK(!Ladder_Load(&b) && b.best == 4 && !b.active && !b.over && b.wins == 0 && b.points == 0, "ladder file: deleting forgets the run but keeps the best");
    Ladder_New(&b, 77);
    CHECK(b.best == 4 && b.active && b.seed == 77, "ladder file: and a new run starts with it");
    for (int k = 0; k < 2; k++) { ModesGame(&g, 3, 1, false); Ladder_Record(&b, &g, &r); }
    ModesGame(&g, 0, 3, false);
    Ladder_Record(&b, &g, &r);
    CHECK(Ladder_Save(&b) && Ladder_Load(&a) && a.over && !a.active && a.wins == 2 && a.best == 4, "ladder file: a finished run loads as over, the best still 4");
    Ladder_Delete();
    CHECK(!Ladder_Load(&a) && a.best == 4, "ladder file: and the best survives another delete");

    ModesWrite(&h, "ladder.txt", "active=1\nover=1\nwins=-5\nbest=99999\npoints=-1\nseed=0\nfor=400\nagainst=-2\nrubbish\n==\n");
    CHECK(Ladder_Load(&a) && a.over && !a.active && a.wins == 0 && a.best == 9999 && a.points == 0 && a.seed == 1 && a.lastFor == 99 && a.lastAgainst == 0,
          "ladder file: a hand-edited file is kept in range");
    ModesWrite(&h, "ladder.txt", "active=1\nwins=12\nbest=3\nseed=5\n");
    CHECK(Ladder_Load(&a) && a.active && a.wins == 12 && a.best == 12, "ladder file: the best is never below the run");
    ModesWrite(&h, "ladder.txt", "\xff\xfe\x01junk\n");
    CHECK(!Ladder_Load(&a) && a.best == 0 && !a.active, "ladder file: noise is no run");
    ModesWrite(&h, "ladder.txt", "best=0\n");
    Ladder_Delete();
    CHECK(!Ladder_Load(&a) && a.best == 0, "ladder file: nothing to keep, nothing kept");
    ModesHomeOut(&h);
}

static void test_modes(void) {
    test_modes_schedule();
    test_modes_setup();
    test_modes_record();
    test_modes_order();
    test_modes_playoffs();
    test_modes_points();
    test_modes_leaders();
    test_modes_simulated();
    test_modes_real_games();
    test_modes_season_file();
    test_modes_ladder_foes();
    test_modes_ladder_play();
    test_modes_ladder_file();
}
