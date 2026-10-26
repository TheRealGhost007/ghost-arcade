/* The records: the gear catalogue (gear.c), the locker room and crew.txt
 * (profile.c), a finished game's report, each kid's numbers and the
 * scrapbook (stats.c), the notice board and its milestones (board.c), and
 * the crew's look in teams.c (Team_SetCrew, away jerseys). Compiled by
 * inclusion from test_main.c (it shares CHECK); the file tests run in a
 * throwaway XDG_DATA_HOME. Every test leaves the crew as the plain Rink
 * Rats, which the Journey's tests expect. */
#include "../src/board.h"
#include "../src/gear.h"
#include "../src/profile.h"
#include "../src/stats.h"

/* The four big wins that pay gear without a note, and how gear.c says so. */
static const int kRecMilestoneGear[4] = {GEAR_TOQUE_CROWN, GEAR_JERSEY_CHAMPS, GEAR_TOQUE_VIKING, GEAR_STICK_GLOW};
static const char *const kRecMilestoneHow[4] = {"Win the Journey", "Win the Winter season", "Win 10 in a row in King of the pond",
                                                "Gold in all five drills"};

static bool RecSameRGB(TeamRGB a, TeamRGB b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
static bool RecColourIs(const CrewColour *c, TeamRGB t) { return c->r == t.r && c->g == t.g && c->b == t.b; }

/* A report as Report_FromGame would leave it for this kind of game: the
 * Rink Rats' names, today's date, nothing happened yet. */
static GameReport RecReport(int kind) {
    GameReport r;
    memset(&r, 0, sizeof(r));
    r.kind = (uint8_t)kind;
    r.match = kind <= REPORT_DAILY;
    r.crewPlayed = r.match;
    r.opponent = -1;
    r.lastScorer = -1;
    r.firstGoal = r.firstOneTimer = r.firstSlap = r.firstOwnHalf = r.firstHit = -1;
    r.theirLevel = DIFF_NORMAL;
    for (int k = 0; k < TEAM_SIZE; k++) snprintf(r.kidName[k], sizeof(r.kidName[k]), "%s", Team_Crew()->kids[k]); /* Zippy, Sam, Tank and the other two */
    snprintf(r.goalieName, sizeof(r.goalieName), "Mo");
    snprintf(r.date, sizeof(r.date), "2026-10-22");
    return r;
}

/* A quick game the crew played: us against them at a venue. */
static GameReport RecMatch(int venue, int us, int them) {
    GameReport r = RecReport(REPORT_QUICK);
    r.venue = (uint8_t)venue;
    r.goalsFor = (int16_t)us;
    r.goalsAgainst = (int16_t)them;
    r.won = us > them;
    r.shutout = r.won && them == 0;
    return r;
}

static GameReport RecDrill(int drill, int count) {
    GameReport r = RecReport(REPORT_DRILL);
    r.drill = (uint8_t)drill;
    r.count = (int16_t)count;
    r.venue = drill == DRILL_ONETIMER || drill == DRILL_FACEOFF ? VENUE_RINK : VENUE_POND;
    return r;
}

static bool RecHasGear(const BoardNews *n, int item) {
    for (int k = 0; k < n->gears; k++) if (n->gear[k] == item) return true;
    return false;
}

static bool RecHasNote(const BoardNews *n, int note) {
    for (int k = 0; k < n->notes; k++) if (n->note[k] == note) return true;
    return false;
}

/* A finished game filled in by hand: the crew (team 0, player slot 0) us, the rivals them. */
static void RecFinished(Game *g, int venue, int us, int them) {
    memset(g, 0, sizeof(*g));
    g->setup.venue = (uint8_t)venue;
    g->setup.periods = 2;
    g->setup.teamLevel[0] = g->setup.teamLevel[1] = DIFF_NORMAL;
    for (int p = 0; p < MAX_PLAYERS; p++) g->setup.slotTeam[p] = -1;
    g->setup.slotTeam[0] = 0;
    g->period = 2;
    g->phase = PH_OVER;
    g->score[0] = us;
    g->score[1] = them;
    g->winner = (int8_t)(us > them ? 0 : 1);
    g->lastGoalTeam = g->lastScorer = g->lastAssist = -1;
    g->soShooter = -1;
    for (int t = 0; t < 2; t++) /* nobody did anything first yet (Game_Init's way) */
        g->credit.firstGoal[t] = g->credit.firstOneTimer[t] = g->credit.firstSlap[t] = g->credit.firstOwnHalf[t] = g->credit.firstHit[t] = -1;
}

/* ------------------------------------------------------------ the catalogue */

static void test_records_gear(void) {
    int perSlot[GEAR_SLOTS] = {0};
    bool described = true;
    for (int i = 0; i < GEAR_COUNT; i++) {
        const GearItem *it = Gear_Item(i);
        if (!it || !it->name || !it->name[0] || !it->how || it->slot >= GEAR_SLOTS) { described = false; continue; }
        perSlot[it->slot]++;
        for (int j = 0; j < i; j++) if (!strcmp(Gear_Item(j)->name, it->name)) described = false;
    }
    CHECK(described, "gear: every item has a slot, its own name and a how");
    CHECK(Gear_Item(-1) == NULL && Gear_Item(GEAR_COUNT) == NULL, "gear: nothing out of range");
    CHECK(perSlot[GEAR_TOQUE] == 12 && perSlot[GEAR_SCARF] == 9 && perSlot[GEAR_STICK] == 8 && perSlot[GEAR_JERSEY] == 10,
          "gear: 12 toques, 9 scarves, 8 sticks and 10 jerseys");

    bool inOrder = true;
    for (int s = 0; s < GEAR_SLOTS; s++) {
        int items[GEAR_COUNT];
        int n = Gear_InSlot(s, items, GEAR_COUNT);
        if (n != perSlot[s] || Gear_InSlot(s, NULL, 0) != n) inOrder = false;
        for (int k = 0; k < n; k++) if (Gear_Item(items[k])->slot != s || (k > 0 && items[k] <= items[k - 1])) inOrder = false;
    }
    CHECK(inOrder, "gear: each slot's items in catalogue order");
    int two[2] = {-1, -1};
    CHECK(Gear_InSlot(GEAR_TOQUE, two, 2) == 2 && two[0] == GEAR_TOQUE_CLASSIC && two[1] == GEAR_TOQUE_STRIPED, "gear: a short list stops when it's full");
    CHECK(Gear_InSlot(GEAR_SLOTS, two, 2) == 0 && Gear_InSlot(-1, two, 2) == 0, "gear: no such slot, no items");

    bool starters = true;
    for (int i = 0; i < GEAR_COUNT; i++) {
        const GearItem *it = Gear_Item(i);
        bool want = i == GEAR_TOQUE_CLASSIC || i == GEAR_SCARF_CLASSIC || i == GEAR_SCARF_NONE || i == GEAR_STICK_WOOD || i == GEAR_JERSEY_PLAIN;
        if (it->starter != want || (want != (it->how[0] == '\0'))) starters = false;
    }
    CHECK(starters, "gear: the five starters, and only they, are had from the start (and need no how)");
    CHECK(Gear_Starter(GEAR_TOQUE) == GEAR_TOQUE_CLASSIC && Gear_Starter(GEAR_SCARF) == GEAR_SCARF_CLASSIC && Gear_Starter(GEAR_STICK) == GEAR_STICK_WOOD &&
              Gear_Starter(GEAR_JERSEY) == GEAR_JERSEY_PLAIN && Gear_Starter(GEAR_SLOTS) == -1,
          "gear: what each slot starts with");
    CHECK(!strcmp(Gear_SlotName(GEAR_TOQUE), "Toque") && !strcmp(Gear_SlotName(GEAR_SCARF), "Scarf") && !strcmp(Gear_SlotName(GEAR_STICK), "Stick") &&
              !strcmp(Gear_SlotName(GEAR_JERSEY), "Jersey") && !strcmp(Gear_SlotName(GEAR_SLOTS), ""),
          "gear: the slots' names");
    CHECK(!strcmp(Gear_Item(GEAR_TOQUE_STRIPED)->name, "Striped toque") && !strcmp(Gear_Item(GEAR_TOQUE_BEAR)->name, "Bear-ears hat") &&
              !strcmp(Gear_Item(GEAR_SCARF_NONE)->name, "No scarf") && !strcmp(Gear_Item(GEAR_STICK_CANDY)->name, "Candy cane stick") &&
              !strcmp(Gear_Item(GEAR_JERSEY_HOOPS)->name, "Hoops jersey"),
          "gear: short names");

    /* every item to earn has exactly one source, and says which */
    int sources[GEAR_COUNT] = {0};
    bool howMatches = true, notesFit = true;
    for (int i = 0; i < BOARD_NOTES; i++) {
        const NoteDef *n = Board_Note(i);
        if (!n || !n->text || n->reward >= GEAR_COUNT) { howMatches = notesFit = false; continue; }
        sources[n->reward]++;
        char want[80];
        snprintf(want, sizeof(want), "Notice board: %s", n->text);
        if (strcmp(Gear_Item(n->reward)->how, want) != 0) howMatches = false;
        if (!n->text[0] || strlen(n->text) > 36 || n->tier < 1 || n->tier > 3 || (i > 0 && n->tier < Board_Note(i - 1)->tier)) notesFit = false;
    }
    for (int m = 0; m < 4; m++) {
        sources[kRecMilestoneGear[m]]++;
        if (strcmp(Gear_Item(kRecMilestoneGear[m])->how, kRecMilestoneHow[m]) != 0) howMatches = false;
    }
    bool oneSource = true;
    for (int i = 0; i < GEAR_COUNT; i++) if (sources[i] != (Gear_Item(i)->starter ? 0 : 1)) oneSource = false;
    CHECK(oneSource, "gear: every item to earn has exactly one source, a note or a big win");
    CHECK(howMatches, "gear: each how-to-earn quotes its note word for word, or names its big win");
    CHECK(notesFit && Board_Note(-1) == NULL && Board_Note(BOARD_NOTES) == NULL, "board: thirty notes that fit on a card, easy ones first");
    CHECK(!strcmp(Board_Note(0)->text, "Score a goal on the pond") && Board_Note(0)->reward == GEAR_TOQUE_STRIPED &&
              !strcmp(Board_Note(29)->text, "Score 100 goals with your crew") && Board_Note(29)->reward == GEAR_SCARF_GOLD && Board_Note(29)->tier == 3,
          "board: the notes in their order");
}

/* ------------------------------------------------------------ the locker room */

static void test_records_profile(void) {
    Team_SetCrew(NULL);
    const TeamStyle *rats = Team_Crew();
    Profile p;
    Profile_Default(&p);
    CHECK(!strcmp(p.crew, rats->name) && !strcmp(p.kid[0], rats->kids[0]) && !strcmp(p.kid[1], rats->kids[1]) && !strcmp(p.kid[2], rats->kids[2]) &&
              !strcmp(p.goalie, rats->goalie),
          "profile: the default crew has the Rink Rats' names");
    CHECK(RecColourIs(Profile_Colour(p.jersey), rats->jersey) && RecColourIs(Profile_Colour(p.trim), rats->trim) && RecColourIs(Profile_Colour(p.toque), rats->toque),
          "profile: and exactly their colours");
    CHECK(!strcmp(Profile_Colour(p.jersey)->name, "Red") && !strcmp(Profile_Colour(p.trim)->name, "Cream") && !strcmp(Profile_Colour(p.toque)->name, "Dark red"),
          "profile: red, cream and dark red");
    CHECK(!strcmp(p.crew, "Rink Rats") && p.number[0] == 7 && p.number[1] == 12 && p.number[2] == 44 && !strcmp(p.goalie, "Mo") && p.goalieNumber == 31,
          "profile: Zippy 7, Sam 12, Tank 44, and Mo 31 in goal");
    bool worn = p.jerseyStyle == GEAR_JERSEY_PLAIN;
    for (int k = 0; k < TEAM_SIZE; k++)
        if (p.toqueStyle[k] != GEAR_TOQUE_CLASSIC || p.scarf[k] != GEAR_SCARF_CLASSIC || p.stick[k] != GEAR_STICK_WOOD) worn = false;
    CHECK(worn, "profile: the starter gear on");
    bool owned = true;
    for (int i = 0; i < GEAR_COUNT; i++) if (Profile_Owns(&p, i) != Gear_Item(i)->starter) owned = false;
    CHECK(owned, "profile: the starters owned, nothing else");

    Profile_Apply(&p);
    const TeamStyle *c = Team_Crew();
    bool same = !strcmp(c->name, "Rink Rats") && RecSameRGB(c->jersey, (TeamRGB){196, 44, 52}) && RecSameRGB(c->trim, (TeamRGB){244, 240, 232}) &&
                RecSameRGB(c->toque, (TeamRGB){170, 30, 40}) && !strcmp(c->goalie, "Mo") && c->goalieStyle == GOALIE_BUTTERFLY;
    for (int k = 0; k < TEAM_SIZE; k++) if (strcmp(c->kids[k], p.kid[k]) || c->traits[k] != TRAIT_NONE) same = false;
    CHECK(same, "profile: applied as it comes, the crew looks just like the built-in Rink Rats");
    Profile_Apply(NULL);

    bool colours = true;
    for (int i = 0; i < CREW_COLOURS; i++) {
        const CrewColour *a = Profile_Colour(i);
        if (!a->name || !a->name[0]) colours = false;
        for (int j = 0; j < i; j++) if (!strcmp(Profile_Colour(j)->name, a->name)) colours = false;
    }
    CHECK(colours, "profile: sixteen colours, each with its own name");
    CHECK(Profile_Colour(CREW_COLOURS) == Profile_Colour(0) && Profile_Colour(-1) == Profile_Colour(CREW_COLOURS - 1) &&
              Profile_Colour(7)->r == 240 && Profile_Colour(7)->g == 190 && !strcmp(Profile_Colour(7)->name, "Gold"),
          "profile: colours wrap round");
}

static void test_records_wear(void) {
    Profile p;
    Profile_Default(&p);
    CHECK(!Profile_Owns(&p, GEAR_TOQUE_BEAR) && !Profile_Wear(&p, 0, GEAR_TOQUE_BEAR) && p.toqueStyle[0] == GEAR_TOQUE_CLASSIC,
          "profile: gear you haven't earned stays on the shelf");
    CHECK(Profile_Give(&p, GEAR_TOQUE_BEAR) && !Profile_Give(&p, GEAR_TOQUE_BEAR) && Profile_Owns(&p, GEAR_TOQUE_BEAR), "profile: given once, new only the first time");
    CHECK(Profile_Wear(&p, 1, GEAR_TOQUE_BEAR) && p.toqueStyle[1] == GEAR_TOQUE_BEAR && p.toqueStyle[0] == GEAR_TOQUE_CLASSIC &&
              Profile_Wearing(&p, 1, GEAR_TOQUE) == GEAR_TOQUE_BEAR,
          "profile: one kid puts it on");
    CHECK(!Profile_Give(&p, GEAR_SCARF_NONE) && Profile_Wear(&p, 2, GEAR_SCARF_NONE) && Profile_Wearing(&p, 2, GEAR_SCARF) == GEAR_SCARF_NONE,
          "profile: the starters were always yours");
    Profile_Give(&p, GEAR_JERSEY_STAR);
    CHECK(Profile_Wear(&p, 99, GEAR_JERSEY_STAR) && p.jerseyStyle == GEAR_JERSEY_STAR && Profile_Wearing(&p, 0, GEAR_JERSEY) == GEAR_JERSEY_STAR &&
              Profile_Wearing(&p, 2, GEAR_JERSEY) == GEAR_JERSEY_STAR,
          "profile: a jersey is the whole crew's");
    Profile_Give(&p, GEAR_STICK_GOLD);
    CHECK(!Profile_Wear(&p, TEAM_SIZE, GEAR_STICK_GOLD) && !Profile_Wear(&p, -1, GEAR_STICK_GOLD) && Profile_Wear(&p, 0, GEAR_STICK_GOLD) &&
              p.stick[0] == GEAR_STICK_GOLD && p.stick[1] == GEAR_STICK_WOOD,
          "profile: a stick goes to one of the three kids");
    CHECK(!Profile_Give(&p, GEAR_COUNT) && !Profile_Give(&p, -1) && !Profile_Wear(&p, 0, GEAR_COUNT) && !Profile_Owns(&p, -3) && !Profile_Owns(NULL, 0),
          "profile: no such gear");
    p.scarf[0] = GEAR_STICK_GOLD; /* filled in wrong by hand */
    p.toqueStyle[2] = 200;
    CHECK(Profile_Wearing(&p, 0, GEAR_SCARF) == GEAR_SCARF_CLASSIC && Profile_Wearing(&p, 2, GEAR_TOQUE) == GEAR_TOQUE_CLASSIC &&
              Profile_Wearing(&p, 7, GEAR_TOQUE) == GEAR_TOQUE_CLASSIC && Profile_Wearing(&p, 0, GEAR_SLOTS) == -1,
          "profile: what a kid has on is always something for that slot");

    char out[PROFILE_NAME_LEN];
    Profile_CleanName("  Zi|p,p=y; ", out, sizeof(out));
    CHECK(!strcmp(out, "Zippy"), "profile: names lose the file's separators and their spaces at the ends");
    Profile_CleanName("Bartholomew the Great", out, sizeof(out));
    CHECK(!strcmp(out, "Bartholomew"), "profile: and are cut to fit");
    Profile_CleanName("Zo\xc3\xab\t", out, sizeof(out));
    CHECK(!strcmp(out, "Zo"), "profile: printable ASCII only");
    Profile_CleanName("", out, sizeof(out));
    bool empty1 = !strcmp(out, "?");
    Profile_CleanName(" ,|=; ", out, sizeof(out));
    bool empty2 = !strcmp(out, "?");
    Profile_CleanName(NULL, out, sizeof(out));
    CHECK(empty1 && empty2 && !strcmp(out, "?"), "profile: a name is never empty");
}

/* ------------------------------------------------------------ the crew's look */

static void test_records_crew_look(void) {
    Team_SetCrew(NULL);
    bool home = true;
    for (int r = 0; r < RIVAL_COUNT; r++) if (Team_ForSide(1, r) != Team_Rival(r)) home = false;
    CHECK(home, "teams: the Rink Rats as they come never send a town team to its away jersey");
    Profile p;
    Profile_Default(&p);
    Profile_Apply(&p);
    home = true;
    for (int r = 0; r < RIVAL_COUNT; r++) if (Team_ForSide(1, r) != Team_Rival(r)) home = false;
    CHECK(home, "teams: nor does the locker room's default crew");

    snprintf(p.crew, sizeof(p.crew), "Night Owls");
    snprintf(p.kid[0], sizeof(p.kid[0]), "Ace");
    snprintf(p.kid[2], sizeof(p.kid[2]), "Moose Jr");
    snprintf(p.goalie, sizeof(p.goalie), "Bo");
    p.jersey = 7; /* gold */
    p.trim = 3;   /* navy */
    p.toque = 10; /* black */
    Profile_Apply(&p);
    const TeamStyle *c = Team_Crew();
    CHECK(!strcmp(c->name, "Night Owls") && !strcmp(c->kids[0], "Ace") && !strcmp(c->kids[1], "Sam") && !strcmp(c->kids[2], "Moose Jr") &&
              !strcmp(c->goalie, "Bo") && RecColourIs(Profile_Colour(7), c->jersey) && RecColourIs(Profile_Colour(3), c->trim) &&
              RecColourIs(Profile_Colour(10), c->toque) && c->goalieStyle == GOALIE_BUTTERFLY && c->traits[0] == TRAIT_NONE,
          "teams: the locker room's crew is the crew everywhere");
    CHECK(Team_ForSide(0, 3) == c, "teams: side 0 is the crew");
    snprintf(p.crew, sizeof(p.crew), "Changed");
    p.kid[0][0] = 'X';
    CHECK(!strcmp(Team_Crew()->name, "Night Owls") && !strcmp(Team_Crew()->kids[0], "Ace"), "teams: the crew keeps its own copy of the names");

    const TeamStyle *plows = Team_Rival(0), *away = Team_ForSide(1, 0);
    CHECK(away != plows && RecSameRGB(away->jersey, plows->trim) && RecSameRGB(away->trim, plows->jersey) && !strcmp(away->name, plows->name) &&
              !strcmp(away->kids[2], plows->kids[2]) && away->traits[0] == plows->traits[0] && away->goalieStyle == plows->goalieStyle,
          "teams: a crew in gold sends the Snowplows to their away jersey");
    CHECK(RecSameRGB(Team_Rival(0)->jersey, (TeamRGB){236, 186, 40}) && RecSameRGB(Team_Rival(0)->trim, (TeamRGB){36, 32, 40}),
          "teams: Team_Rival itself stays the home look");
    CHECK(Team_ForSide(1, 1) == Team_Rival(1) && Team_ForSide(1, 2) == Team_Rival(2) && Team_ForSide(1, 5) == away && Team_ForSide(1, -5) == away,
          "teams: the teams that don't clash stay at home; rival indexes wrap round");

    /* each town team changes when the crew wears a colour like theirs */
    const int clash[RIVAL_COUNT] = {7 /* gold: Snowplows */, 5 /* sky blue: Icicles */, 6 /* forest green: Mitten Gang */,
                                    9 /* purple: Frostbites */, 8 /* orange: Toque Squad */};
    bool swapped = true;
    for (int r = 0; r < RIVAL_COUNT; r++) {
        p.jersey = (uint8_t)clash[r];
        Profile_Apply(&p);
        const TeamStyle *a = Team_ForSide(1, r), *h = Team_Rival(r);
        TeamRGB crew = Team_Crew()->jersey;
        int dHome = (crew.r - h->jersey.r) * (crew.r - h->jersey.r) + (crew.g - h->jersey.g) * (crew.g - h->jersey.g) + (crew.b - h->jersey.b) * (crew.b - h->jersey.b);
        int dAway = (crew.r - a->jersey.r) * (crew.r - a->jersey.r) + (crew.g - a->jersey.g) * (crew.g - a->jersey.g) + (crew.b - a->jersey.b) * (crew.b - a->jersey.b);
        if (a == h || !RecSameRGB(a->jersey, h->trim) || dAway <= dHome) swapped = false;
    }
    CHECK(swapped, "teams: every town team has an away jersey for a crew in its colour, and it's further off");

    Profile_Apply(NULL);
    CHECK(!strcmp(Team_Crew()->name, "Rink Rats") && !strcmp(Team_Crew()->kids[0], "Zippy") && RecSameRGB(Team_Crew()->jersey, (TeamRGB){196, 44, 52}) &&
              Team_ForSide(1, 4) == Team_Rival(4),
          "teams: NULL brings back the plain Rink Rats");

    TeamStyle odd = *Team_Rival(2);
    odd.name = NULL;
    odd.kids[1] = "";
    odd.goalie = NULL;
    odd.goalieStyle = 77;
    odd.traits[0] = 99;
    Team_SetCrew(&odd);
    c = Team_Crew();
    CHECK(!strcmp(c->name, "Rink Rats") && !strcmp(c->kids[0], "Pip") && !strcmp(c->kids[1], "Sam") && !strcmp(c->goalie, "Mo") &&
              c->goalieStyle < GOALIE_STYLE_COUNT && c->traits[0] == TRAIT_NONE && c->traits[1] == TRAIT_SNIPER,
          "teams: a crew with gaps is filled in from the Rink Rats");
    Team_SetCrew(Team_Crew());
    CHECK(!strcmp(Team_Crew()->kids[0], "Pip") && !strcmp(Team_Crew()->name, "Rink Rats"), "teams: setting the crew to itself changes nothing");
    Team_SetCrew(NULL);
}

/* ------------------------------------------------------------ a game's report */

static void test_records_report(void) {
    static Game g;
    GameReport r;
    RecFinished(&g, VENUE_RINK, 4, 3);
    g.period = 3; /* past the last of two: it went to sudden death */
    g.setup.slotTeam[1] = 0;
    g.setup.goalieBy[0] = 3; /* player slot 2 in the crew's goal */
    g.setup.slotTeam[2] = 0;
    g.setup.teamLevel[1] = DIFF_HARD;
    g.setup.twist = TWIST_WIND;
    g.sk[0].goals = 3; g.sk[0].assists = 1; g.sk[0].shots = 9; g.sk[0].oneTimerGoals = 1; g.sk[0].hits = 2;
    g.sk[1].goals = 1; g.sk[1].assists = 2; g.sk[1].slapGoals = 1;
    g.sk[2].hits = 4;
    g.sk[3].goals = 2; /* theirs */
    g.lastGoalTeam = 0;
    g.lastScorer = 1;
    g.maxDeficit[0] = 2;
    g.maxDeficit[1] = 1;
    g.ownHalfGoals[0] = 1;
    g.ownHalfGoals[1] = 2;
    g.faceoffsWon[0] = 6;
    g.faceoffsWon[1] = 4;
    g.buries = 3;
    g.gk[0].saves = 17;
    g.gk[1].saves = 11;
    const char *names[TEAM_SIZE] = {"Zippy", "Sa|m", NULL};
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(r.kind == REPORT_QUICK && r.match && r.crewPlayed && r.won && !r.shutout && r.suddenDeath && r.venue == VENUE_RINK && r.twist == TWIST_WIND,
          "report: a quick game won in sudden death");
    CHECK(r.goalsFor == 4 && r.goalsAgainst == 3 && r.maxDeficit == 2 && r.ownHalfGoals == 1 && r.faceoffsWon == 6 && r.buries == 3 && r.lastScorer == 1,
          "report: the crew's side of the game");
    CHECK(r.kidGoals[0] == 3 && r.kidAssists[0] == 1 && r.kidShots[0] == 9 && r.kidOneTimers[0] == 1 && r.kidHits[0] == 2 && r.kidGoals[1] == 1 &&
              r.kidAssists[1] == 2 && r.kidSlaps[1] == 1 && r.kidHits[2] == 4 && r.kidGoals[2] == 0,
          "report: each kid's numbers");
    CHECK(r.inGoal && r.goalieSaves == 17 && r.goalieAgainst == 3, "report: a player in the crew's goal, and how it went");
    CHECK(r.opponent == -1 && r.theirLevel == DIFF_HARD && r.points == 0 && r.count == 0 && r.ladderWins == 0 && !r.playoffs && !r.seasonChampion &&
              !r.journeyChampion,
          "report: the opponent and the mode's own facts are main's to fill in");
    CHECK(!strcmp(r.kidName[0], "Zippy") && !strcmp(r.kidName[1], "Sam") && !strcmp(r.kidName[2], "") && !strcmp(r.goalieName, "Mo") &&
              !strcmp(r.date, "2026-10-22"),
          "report: names cleaned up, a missing one empty");

    /* who was on the crew */
    g.setup.goalieBy[0] = 0;
    g.setup.slotTeam[0] = 1;
    g.setup.slotTeam[1] = g.setup.slotTeam[2] = -1;
    g.winner = 1;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(!r.crewPlayed && !r.won && !r.inGoal && r.goalieSaves == 0, "report: a quick game with nobody on the crew");
    g.setup.goalieBy[0] = 2;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(r.crewPlayed && r.inGoal, "report: a player only in the crew's goal still played");
    g.setup.goalieBy[0] = 0;
    g.setup.slotTeam[0] = -1;
    bool forced = true;
    const int modes[4] = {REPORT_JOURNEY, REPORT_SEASON, REPORT_LADDER, REPORT_DAILY};
    for (int m = 0; m < 4; m++) {
        Report_FromGame(&r, &g, modes[m], names, "Mo", "2026-10-22");
        if (!r.crewPlayed || !r.match || r.kind != modes[m]) forced = false;
    }
    CHECK(forced, "report: the Journey, the season, the ladder and the daily always have the crew playing");

    /* the clock and the result */
    RecFinished(&g, VENUE_POND, 3, 1);
    g.setup.goalsToWin = 3;
    g.setup.periods = 1;
    g.period = 2;
    Report_FromGame(&r, &g, REPORT_LADDER, names, "Mo", "2026-10-22");
    CHECK(r.won && !r.suddenDeath, "report: first to three has no sudden death");
    RecFinished(&g, VENUE_POND, 2, 0);
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(r.won && r.shutout && !r.suddenDeath && !r.inGoal, "report: a shutout in regulation");
    g.phase = PH_PLAY;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(!r.won && !r.shutout, "report: a game that isn't over isn't won");
    RecFinished(&g, VENUE_POND, 2, 2);
    g.lastGoalTeam = 1;
    g.lastScorer = TEAM_SIZE + 1;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    bool theirs = r.lastScorer == -1;
    g.lastGoalTeam = 0;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    CHECK(theirs && r.lastScorer == -1, "report: the last scorer only when it was one of the crew's kids");

    /* the shootout, in goal, the drills */
    RecFinished(&g, VENUE_RINK, 4, 0);
    g.setup.mode = MODE_SHOOTOUT;
    g.winner = 0;
    g.soBestStreak = 3;
    g.soMisses = 3;
    Report_FromGame(&r, &g, REPORT_SHOOTOUT, names, "Mo", "2026-10-22");
    CHECK(!r.match && !r.won && r.points == 4 && r.streak == 3 && !r.inGoal, "report: the shootout's goals and best run");
    RecFinished(&g, VENUE_ARENA, 3, 0);
    g.setup.mode = MODE_SHOOTOUT;
    g.setup.goalieBy[1] = 1;
    g.setup.slotTeam[0] = 1;
    g.soMisses = 7;
    g.gk[1].saves = 5; /* two of the seven went wide */
    g.winner = 0;
    Report_FromGame(&r, &g, REPORT_INGOAL, names, "Mo", "2026-10-22");
    CHECK(!r.match && !r.won && r.inGoal && r.goalieSaves == 5 && r.goalieAgainst == 3 && r.points == 7,
          "report: in goal, the saves he made, the goals against, and every shooter stopped");
    RecFinished(&g, VENUE_POND, 0, 0);
    g.setup.mode = MODE_DRILL;
    g.setup.drill = DRILL_CANS;
    g.drill.medal = MEDAL_SILVER;
    g.drill.points = 1234;
    g.drill.count = 9;
    g.drill.held = 40000;
    g.winner = 0;
    Report_FromGame(&r, &g, REPORT_DRILL, names, "Mo", "2026-10-22");
    CHECK(!r.match && !r.won && r.drill == DRILL_CANS && r.medal == MEDAL_SILVER && r.points == 1234 && r.count == 9 && !r.drillFinished,
          "report: a drill's score, medal and count");
    g.setup.drill = DRILL_KEEPAWAY;
    Report_FromGame(&r, &g, REPORT_DRILL, names, "Mo", "2026-10-22");
    bool clamped = r.count == INT16_MAX;
    g.drill.held = 1500;
    Report_FromGame(&r, &g, REPORT_DRILL, names, "Mo", "2026-10-22");
    CHECK(clamped && r.count == 1500 && r.drill == DRILL_KEEPAWAY, "report: keep-away counts the ticks held, kept in range");
    g.setup.drill = DRILL_SLALOM;
    g.drill.finished = 1;
    g.drill.count = 5;
    Report_FromGame(&r, &g, REPORT_DRILL, NULL, NULL, NULL);
    CHECK(r.drillFinished && r.count == 5 && !r.kidName[0][0] && !r.goalieName[0] && !r.date[0], "report: the slalom finished; no names, no date");
    Report_FromGame(&r, &g, 99, NULL, NULL, "2026-10-22");
    CHECK(r.kind == REPORT_QUICK, "report: an unknown kind is a quick game");
}

/* ------------------------------------------------------------ each kid's numbers */

static void test_records_stats(void) {
    static CrewStats s;
    Stats_Clear(&s);
    GameReport r = RecMatch(VENUE_POND, 5, 2);
    r.opponent = 2;
    r.kidGoals[0] = 3; r.kidAssists[0] = 1; r.kidShots[0] = 7; r.kidOneTimers[0] = 1; r.kidHits[0] = 2;
    r.kidGoals[1] = 2; r.kidAssists[1] = 2; r.kidSlaps[1] = 1;
    Stats_Add(&s, &r);
    const KidStats *z = Stats_Kid(&s, "Zippy"), *sam = Stats_Kid(&s, "Sam"), *tank = Stats_Kid(&s, "Tank");
    CHECK(s.games == 1 && s.wins == 1 && s.crewGoals == 5 && s.count == TEAM_SIZE && z && sam && tank, "stats: a win for the crew, five kids on the list");
    CHECK(z && z->games == 1 && z->wins == 1 && z->goals == 3 && z->assists == 1 && z->shots == 7 && z->oneTimers == 1 && z->hits == 2 && z->hatTricks == 1 &&
              sam && sam->slaps == 1 && sam->hatTricks == 0,
          "stats: each kid's numbers, a hat trick among them");
    CHECK(z && z->bestPoints == 4 && !strcmp(z->bestDate, "2026-10-22") && z->bestAgainst == 2, "stats: the best game, when and against whom");
    CHECK(tank && tank->games == 1 && tank->bestPoints == 0 && tank->bestAgainst == -1 && !tank->bestDate[0], "stats: a quiet game is still a game");

    r = RecMatch(VENUE_RINK, 1, 3);
    r.opponent = 4;
    snprintf(r.date, sizeof(r.date), "2026-10-23");
    r.kidGoals[0] = 1;
    r.kidAssists[2] = 5;
    Stats_Add(&s, &r);
    CHECK(s.games == 2 && s.wins == 1 && s.crewGoals == 6 && z->games == 2 && z->wins == 1 && z->goals == 4 && z->bestPoints == 4 &&
              !strcmp(z->bestDate, "2026-10-22") && z->bestAgainst == 2,
          "stats: a quieter game leaves the best alone");
    CHECK(tank->bestPoints == 5 && !strcmp(tank->bestDate, "2026-10-23") && tank->bestAgainst == 4, "stats: a bigger one takes its place");

    static CrewStats before;
    before = s;
    GameReport other = RecDrill(DRILL_CANS, 9);
    other.kidGoals[0] = 4;
    Stats_Add(&s, &other);
    other = RecReport(REPORT_SHOOTOUT);
    other.goalsFor = 3;
    other.kidGoals[0] = 3;
    Stats_Add(&s, &other);
    other = RecMatch(VENUE_POND, 6, 0);
    other.crewPlayed = false;
    other.kidGoals[0] = 6;
    Stats_Add(&s, &other);
    CHECK(memcmp(&before, &s, sizeof(s)) == 0, "stats: drills, shootouts and games the crew sat out change nothing");

    r = RecMatch(VENUE_RINK, 2, 0);
    r.inGoal = true;
    r.goalieSaves = 12;
    Stats_Add(&s, &r);
    CHECK(s.goalieGames == 1 && s.goalieSaves == 12 && s.goalieAgainst == 0 && s.goalieShutouts == 1 && s.games == 3, "stats: a player in goal, a shutout");
    r = RecMatch(VENUE_ARENA, 1, 2);
    r.inGoal = true;
    r.goalieSaves = 9;
    r.goalieAgainst = 2;
    Stats_Add(&s, &r);
    CHECK(s.goalieGames == 2 && s.goalieSaves == 21 && s.goalieAgainst == 2 && s.goalieShutouts == 1, "stats: and a loss in goal");
    r = RecReport(REPORT_INGOAL);
    r.inGoal = true;
    r.goalieSaves = 8;
    r.goalieAgainst = 3;
    Stats_Add(&s, &r);
    CHECK(s.goalieGames == 3 && s.goalieSaves == 29 && s.goalieAgainst == 5 && s.goalieShutouts == 1 && s.games == 4,
          "stats: In goal counts for the goalie (a game, its saves, the goals let in), not for the crew's games");

    int tankGames = tank->games, tankGoals = tank->goals;
    r = RecMatch(VENUE_POND, 2, 1);
    snprintf(r.kidName[1], sizeof(r.kidName[1]), "Tank");
    r.kidGoals[1] = 1;
    r.kidGoals[2] = 1;
    Stats_Add(&s, &r);
    CHECK(tank->games == tankGames + 1 && tank->goals == tankGoals + 2 && s.count == TEAM_SIZE, "stats: one name in two places is one game with both kids' goals");

    int order[STATS_KIDS];
    int n = Stats_Order(&s, order, STATS_KIDS);
    bool sorted = n == s.count;
    for (int k = 1; k < n; k++) {
        const KidStats *a = &s.kid[order[k - 1]], *b = &s.kid[order[k]];
        long pa = (long)a->goals + a->assists, pb = (long)b->goals + b->assists;
        if (pa < pb || (pa == pb && a->goals < b->goals)) sorted = false;
    }
    CHECK(sorted && order[0] == 2 && order[1] == 0 && order[2] == 1, "stats: the kids by points, then goals (Tank 7, Zippy 5, Sam 4)");
    CHECK(Stats_Order(&s, order, 1) == 1 && Stats_Order(&s, NULL, 0) == s.count && Stats_Kid(&s, "Nobody") == NULL && Stats_Kid(&s, "") == NULL,
          "stats: a short order, and kids that aren't there");
}

static void test_records_kid_list(void) {
    static CrewStats s;
    Stats_Clear(&s);
    GameReport r = RecMatch(VENUE_POND, 1, 0);
    for (int k = 0; k < 3; k++) Stats_Add(&s, &r);
    /* signed kids come and go: one game each, alongside the other four */
    for (int i = 0; i < STATS_KIDS - TEAM_SIZE; i++) {
        r = RecMatch(VENUE_POND, 1, 0);
        snprintf(r.kidName[0], sizeof(r.kidName[0]), "Kid%d", i);
        Stats_Add(&s, &r);
    }
    char lastKid[16];
    snprintf(lastKid, sizeof(lastKid), "Kid%d", STATS_KIDS - TEAM_SIZE - 1);
    CHECK(s.count == STATS_KIDS && Stats_Kid(&s, lastKid) && Stats_Kid(&s, "Zippy")->games == 3 && Stats_Kid(&s, "Sam")->games == STATS_KIDS - TEAM_SIZE + 3,
          "stats: the list fills up");
    r = RecMatch(VENUE_POND, 1, 0);
    snprintf(r.kidName[0], sizeof(r.kidName[0]), "Kid0");
    snprintf(r.kidName[2], sizeof(r.kidName[2]), "Newbie");
    r.kidGoals[2] = 2;
    Stats_Add(&s, &r);
    const KidStats *nb = Stats_Kid(&s, "Newbie");
    CHECK(s.count == STATS_KIDS && nb && nb->games == 1 && nb->goals == 2 && !Stats_Kid(&s, "Kid1") && Stats_Kid(&s, "Kid0")->games == 2 &&
              Stats_Kid(&s, "Zippy") && Stats_Kid(&s, "Kid2") && Stats_Kid(&s, "Tank"),
          "stats: a full list makes room by dropping whoever played least and isn't playing now");
}

/* ------------------------------------------------------------ the scrapbook */

static void test_records_scrapbook(void) {
    static Scrapbook b;
    Scrapbook_Clear(&b);
    int fresh[FIRST_COUNT];
    GameReport r = RecMatch(VENUE_POND, 3, 1);
    r.opponent = 0;
    r.kidGoals[1] = 2;
    r.kidGoals[2] = 1;
    int n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 2 && fresh[0] == FIRST_GOAL && fresh[1] == FIRST_WIN && Scrapbook_Count(&b) == 2, "scrapbook: a first goal and a first win");
    CHECK(!strcmp(b.e[FIRST_GOAL].who, "Sam") && !strcmp(b.e[FIRST_GOAL].what, "against the Snowplows at the pond") && !strcmp(b.e[FIRST_GOAL].date, "2026-10-22"),
          "scrapbook: who scored, against whom and where");
    CHECK(!b.e[FIRST_WIN].who[0] && !strcmp(b.e[FIRST_WIN].what, "3-1 against the Snowplows"), "scrapbook: the first win's score");
    r.kidGoals[0] = 1;
    snprintf(r.date, sizeof(r.date), "2026-11-01");
    CHECK(Scrapbook_Note(&b, &r, fresh, FIRST_COUNT) == 0 && !strcmp(b.e[FIRST_GOAL].date, "2026-10-22") && !strcmp(b.e[FIRST_GOAL].who, "Sam"),
          "scrapbook: a first happens once");

    /* a friend's crew at the town rink: Tank's one-timer, Zippy's slapshot, a body check */
    r = RecMatch(VENUE_RINK, 1, 2);
    r.kidGoals[2] = 1;
    r.kidOneTimers[2] = 1;
    r.kidSlaps[0] = 1;
    r.kidHits[1] = 3;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 3 && fresh[0] == FIRST_ONE_TIMER && fresh[1] == FIRST_SLAPSHOT && fresh[2] == FIRST_BODY_CHECK, "scrapbook: three firsts in a loss");
    CHECK(!strcmp(b.e[FIRST_ONE_TIMER].who, "Tank") && !strcmp(b.e[FIRST_ONE_TIMER].what, "at the town rink") && !strcmp(b.e[FIRST_SLAPSHOT].who, "Zippy") &&
              !strcmp(b.e[FIRST_BODY_CHECK].who, "Sam"),
          "scrapbook: each kid's own first, at the town rink");

    /* nobody from the crew on the ice: nothing for the crew */
    r = RecMatch(VENUE_ARENA, 5, 0);
    r.crewPlayed = false;
    r.kidGoals[0] = 3;
    r.maxDeficit = 3;
    CHECK(Scrapbook_Note(&b, &r, fresh, FIRST_COUNT) == 0, "scrapbook: a game the crew sat out makes no firsts");

    r = RecMatch(VENUE_ARENA, 4, 0);
    r.opponent = 3;
    r.kidGoals[0] = 3;
    r.kidGoals[2] = 1;
    r.ownHalfGoals = 1;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 4 && fresh[0] == FIRST_HAT_TRICK && fresh[1] == FIRST_SHUTOUT && fresh[2] == FIRST_ARENA_WIN && fresh[3] == FIRST_OWN_HALF,
          "scrapbook: a hat trick, a shutout and a win in the arena");
    CHECK(!strcmp(b.e[FIRST_HAT_TRICK].who, "Zippy") && !strcmp(b.e[FIRST_HAT_TRICK].what, "against the Frostbites at the arena") &&
              !strcmp(b.e[FIRST_SHUTOUT].what, "4-0 against the Frostbites") && !b.e[FIRST_OWN_HALF].who[0],
          "scrapbook: whose, and against whom (an own-half goal unnamed when two kids scored)");

    r = RecMatch(VENUE_RINK, 3, 2);
    r.opponent = 1;
    r.maxDeficit = 2;
    r.suddenDeath = true;
    r.lastScorer = 2;
    r.inGoal = true;
    r.goalieSaves = 14;
    r.goalieAgainst = 2;
    snprintf(r.goalieName, sizeof(r.goalieName), "Bo");
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 5 && fresh[0] == FIRST_RINK_WIN && fresh[1] == FIRST_COMEBACK && fresh[2] == FIRST_SUDDEN_DEATH && fresh[3] == FIRST_SAVE &&
              fresh[4] == FIRST_GOALIE_WIN,
          "scrapbook: a comeback in sudden death with a player in goal");
    CHECK(!strcmp(b.e[FIRST_SUDDEN_DEATH].who, "Tank") && !strcmp(b.e[FIRST_SAVE].who, "Bo") && !strcmp(b.e[FIRST_SAVE].what, "against the Icicles at the town rink") &&
              !strcmp(b.e[FIRST_GOALIE_WIN].who, "Bo") && !strcmp(b.e[FIRST_COMEBACK].what, "3-2 against the Icicles"),
          "scrapbook: the sudden-death scorer and the goalie by name");

    r = RecReport(REPORT_SHOOTOUT);
    r.points = 2;
    r.streak = 2;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 1 && fresh[0] == FIRST_SHOOTOUT_GOAL && !strcmp(b.e[FIRST_SHOOTOUT_GOAL].who, "Zippy") && !strcmp(b.e[FIRST_SHOOTOUT_GOAL].what, "2 goals in the Shootout"),
          "scrapbook: the first shootout goal");
    r = RecMatch(VENUE_POND, 1, 4);
    r.kind = REPORT_DAILY;
    r.opponent = 3;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 1 && fresh[0] == FIRST_DAILY && !strcmp(b.e[FIRST_DAILY].what, "1-4 against the Frostbites"), "scrapbook: the first daily, even a loss");

    char want[48];
    r = RecDrill(DRILL_CANS, 7);
    r.medal = MEDAL_BRONZE;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    snprintf(want, sizeof(want), "Bronze in %s", Game_DrillName(DRILL_CANS));
    CHECK(n == 1 && fresh[0] == FIRST_MEDAL && !strcmp(b.e[FIRST_MEDAL].what, want) && !strcmp(b.e[FIRST_MEDAL].who, "Zippy"), "scrapbook: the first medal");
    r = RecDrill(DRILL_SLALOM, 5);
    r.medal = MEDAL_GOLD;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    bool medalKept = !strcmp(b.e[FIRST_MEDAL].what, want);
    snprintf(want, sizeof(want), "Gold in %s", Game_DrillName(DRILL_SLALOM));
    CHECK(n == 1 && fresh[0] == FIRST_GOLD && !strcmp(b.e[FIRST_GOLD].what, want) && medalKept, "scrapbook: the first gold, the first medal kept");

    r = RecMatch(VENUE_POND, 3, 1);
    r.kind = REPORT_LADDER;
    r.ladderWins = 0;
    CHECK(Scrapbook_Note(&b, &r, fresh, FIRST_COUNT) == 0, "scrapbook: a ladder game that isn't a run's win is nothing new");
    r.ladderWins = 1;
    r.opponent = 4;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 1 && fresh[0] == FIRST_LADDER && !strcmp(b.e[FIRST_LADDER].what, "3-1 against the Toque Squad"), "scrapbook: the first King of the pond win");
    r = RecMatch(VENUE_RINK, 2, 1);
    r.kind = REPORT_SEASON;
    r.playoffs = true;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    bool playoffs = n == 1 && fresh[0] == FIRST_PLAYOFFS;
    r = RecMatch(VENUE_ARENA, 2, 1);
    r.kind = REPORT_SEASON;
    r.seasonChampion = true;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    bool season = n == 1 && fresh[0] == FIRST_SEASON;
    r.kind = REPORT_JOURNEY;
    r.seasonChampion = false;
    r.journeyChampion = true;
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(playoffs && season && n == 1 && fresh[0] == FIRST_JOURNEY && !strcmp(b.e[FIRST_JOURNEY].what, "2-1 at the arena"), "scrapbook: the playoffs and the two titles");
    CHECK(Scrapbook_Count(&b) == FIRST_COUNT, "scrapbook: every first, once each");

    bool titles = !strcmp(Scrapbook_Title(FIRST_SLAPSHOT), "First slapshot goal") && !strcmp(Scrapbook_Title(FIRST_JOURNEY), "First Journey title") &&
                  !strcmp(Scrapbook_Title(-1), "") && !strcmp(Scrapbook_Title(FIRST_COUNT), "");
    for (int k = 0; k < FIRST_COUNT; k++) {
        if (!Scrapbook_Title(k)[0]) titles = false;
        for (int j = 0; j < k; j++) if (!strcmp(Scrapbook_Title(j), Scrapbook_Title(k))) titles = false;
    }
    CHECK(titles, "scrapbook: every first has its own title");

    /* In goal's first save; fresh[] full; no fresh[] */
    Scrapbook_Clear(&b);
    r = RecReport(REPORT_INGOAL);
    r.inGoal = true;
    r.goalieSaves = 4;
    snprintf(r.goalieName, sizeof(r.goalieName), "Mo");
    n = Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(n == 1 && fresh[0] == FIRST_SAVE && !strcmp(b.e[FIRST_SAVE].who, "Mo") && !strcmp(b.e[FIRST_SAVE].what, "against the town's shooters"),
          "scrapbook: the first save can come in In goal");
    Scrapbook_Clear(&b);
    r = RecMatch(VENUE_RINK, 4, 0);
    r.kidGoals[0] = 4;
    int one[1] = {-1};
    n = Scrapbook_Note(&b, &r, one, 1);
    CHECK(n == 1 && one[0] == FIRST_GOAL && Scrapbook_Count(&b) == 5, "scrapbook: all the firsts kept, as many told as there's room for");
    Scrapbook_Clear(&b);
    CHECK(Scrapbook_Note(&b, &r, NULL, 0) == 5, "scrapbook: with nowhere to put them, how many");
}

/* ------------------------------------------------------------ the notice board */

/* Note n (1..30): a game that does it, or one that only just misses. */
static void RecNoteCase(int n, bool hit, NoticeBoard *b, GameReport *r) {
    Board_Clear(b);
    switch (n) {
        case 1: *r = RecMatch(hit ? VENUE_POND : VENUE_RINK, 1, 2); r->youGoals = 1; break;
        case 2: *r = RecMatch(VENUE_POND, hit ? 2 : 1, hit ? 1 : 2); break;
        case 3: *r = RecMatch(VENUE_POND, 2, 1); r->kidGoals[1] = 2; r->kidOneTimers[1] = 1; r->youOneTimers = hit; break;
        case 4: *r = RecDrill(DRILL_CANS, hit ? 5 : 4); break;
        case 5: *r = RecDrill(DRILL_SLALOM, 5); r->drillFinished = hit; break;
        case 6: *r = RecMatch(VENUE_POND, 1, 1); r->kidHits[2] = 1; r->youHits = hit; break; /* a computer teammate's check isn't yours */
        case 7: *r = RecMatch(VENUE_RINK, 1, 2); r->faceoffsWon = 6; r->youFaceoffs = hit ? 5 : 4; break;
        case 8: *r = RecMatch(VENUE_POND, 0, 3); r->kind = hit ? REPORT_DAILY : REPORT_QUICK; break;
        case 9: b->saves = hit ? 9 : 8; *r = RecMatch(VENUE_RINK, 1, 2); r->inGoal = true; r->goalieSaves = 1; break;
        case 10: *r = RecMatch(VENUE_RINK, 1, 2); r->kidSlaps[0] = 1; r->youSlaps = hit; break;
        case 11: *r = RecMatch(hit ? VENUE_RINK : VENUE_POND, 3, 2); break;
        case 12: *r = RecMatch(VENUE_POND, hit ? 4 : 3, 1); break;
        case 13: *r = RecMatch(VENUE_POND, 2, hit ? 0 : 1); break;
        case 14: *r = RecMatch(VENUE_POND, 6, 1); r->kidGoals[0] = 3; r->youBestGoals = hit ? 3 : 2; break;
        case 15: *r = RecMatch(VENUE_POND, hit ? 3 : 2, hit ? 2 : 3); r->suddenDeath = true; break;
        case 16: *r = RecMatch(VENUE_POND, 3, 1); r->kind = REPORT_LADDER; r->ladderWins = hit ? 3 : 2; break;
        case 17: *r = RecDrill(DRILL_KEEPAWAY, hit ? 20 * TICK_HZ : 20 * TICK_HZ - 1); break;
        case 18: *r = RecDrill(DRILL_ONETIMER, hit ? 5 : 4); break;
        case 19: *r = RecReport(REPORT_SHOOTOUT); r->points = 5; r->streak = hit ? 3 : 2; break;
        case 20: *r = RecDrill(DRILL_FACEOFF, hit ? 7 : 6); break;
        case 21: *r = RecMatch(VENUE_ARENA, hit ? 2 : 1, hit ? 1 : 2); break;
        case 22: *r = RecMatch(VENUE_RINK, 3, 2); r->maxDeficit = hit ? 2 : 1; break;
        case 23: *r = RecMatch(VENUE_POND, 1, 1); r->ownHalfGoals = 1; r->youOwnHalf = hit; break;
        case 24: *r = RecMatch(VENUE_RINK, 2, 1); r->theirLevel = hit ? DIFF_HARD : DIFF_NORMAL; break;
        case 25: *r = RecMatch(VENUE_RINK, 2, 1); r->kind = REPORT_SEASON; r->playoffs = hit; break;
        case 26: *r = RecDrill(DRILL_SLALOM, 5); r->medal = hit ? MEDAL_GOLD : MEDAL_SILVER; break;
        case 27: *r = RecMatch(VENUE_POND, 1, 2); r->buries = 9; r->crewBuries = hit ? 5 : 4; break; /* the other side's don't count */
        case 28: *r = RecReport(REPORT_INGOAL); r->inGoal = true; r->goalieSaves = hit ? 10 : 9; r->points = r->goalieSaves; break;
        case 29: b->beaten = 0x0F; *r = RecMatch(VENUE_POND, 2, 1); r->opponent = hit ? 4 : 3; break;
        case 30: b->crewGoals = hit ? 98 : 97; *r = RecMatch(VENUE_POND, 2, 3); break;
        default: *r = RecReport(REPORT_QUICK); break;
    }
}

static void test_records_notes(void) {
    static NoticeBoard b;
    for (int n = 1; n <= BOARD_NOTES; n++) {
        GameReport r;
        BoardNews news;
        char msg[96];
        RecNoteCase(n, true, &b, &r);
        Board_Check(&b, &r, &news);
        snprintf(msg, sizeof(msg), "board: note %d (%s) done by a game that does it", n, Board_Note(n - 1)->text);
        CHECK(b.done[n - 1] && RecHasNote(&news, n - 1) && RecHasGear(&news, Board_Note(n - 1)->reward) && !strcmp(b.doneDate[n - 1], "2026-10-22"), msg);
        RecNoteCase(n, false, &b, &r);
        Board_Check(&b, &r, &news);
        snprintf(msg, sizeof(msg), "board: note %d (%s) not done by a near miss", n, Board_Note(n - 1)->text);
        CHECK(!b.done[n - 1] && !RecHasNote(&news, n - 1), msg);
    }

    /* "win" means a game the crew played */
    GameReport r = RecMatch(VENUE_ARENA, 5, 0);
    r.crewPlayed = false;
    r.opponent = 1;
    r.kidGoals[0] = 3;
    BoardNews news;
    Board_Clear(&b);
    Board_Check(&b, &r, &news);
    CHECK(news.notes == 0 && news.gears == 0 && Board_DoneCount(&b) == 0 && b.beaten == 0 && b.crewGoals == 0, "board: a game the crew sat out does nothing");

    /* done is done, pinned or not; a game can do several */
    r = RecMatch(VENUE_RINK, 4, 0);
    r.opponent = 2;
    r.theirLevel = DIFF_HARD;
    Board_Check(&b, &r, &news);
    CHECK(b.done[1] && b.done[10] && b.done[11] && b.done[12] && b.done[23] && news.notes == 5 && news.gears == 5 && RecHasGear(&news, GEAR_JERSEY_PINSTRIPE),
          "board: one big win does five notes, the hard one before it's pinned");
    Board_Check(&b, &r, &news);
    CHECK(news.notes == 0 && news.gears == 0 && Board_DoneCount(&b) == 5, "board: and pays each of them once");

    /* the counting notes, across games */
    Board_Clear(&b);
    r = RecMatch(VENUE_RINK, 1, 2);
    r.inGoal = true;
    r.goalieSaves = 4;
    Board_Check(&b, &r, &news);
    char text[24];
    Board_Progress(&b, 8, text, sizeof(text));
    CHECK(!b.done[8] && !strcmp(text, "4 of 10"), "board: saves in a match count toward ten");
    r = RecReport(REPORT_INGOAL);
    r.inGoal = true;
    r.goalieSaves = 7;
    Board_Check(&b, &r, &news);
    Board_Progress(&b, 8, text, sizeof(text));
    CHECK(b.done[8] && b.saves == 11 && !strcmp(text, "10 of 10"), "board: and In goal's saves finish it");
    r = RecReport(REPORT_SHOOTOUT);
    r.goalsFor = 4;
    r.points = 4;
    Board_Check(&b, &r, &news);
    r = RecDrill(DRILL_CANS, 3);
    r.goalsFor = 3;
    Board_Check(&b, &r, &news);
    CHECK(b.crewGoals == 1, "board: shootout and drill goals aren't the crew's hundred (only the match's one)");
    r = RecMatch(VENUE_POND, 4, 4);
    Board_Check(&b, &r, &news);
    r = RecMatch(VENUE_POND, 1, 3);
    r.opponent = 2;
    Board_Check(&b, &r, &news);
    r = RecMatch(VENUE_POND, 3, 1);
    r.opponent = 0;
    Board_Check(&b, &r, &news);
    r.opponent = 3;
    Board_Check(&b, &r, &news);
    Board_Progress(&b, 29, text, sizeof(text));
    bool goals = !strcmp(text, "12 of 100");
    Board_Progress(&b, 28, text, sizeof(text));
    CHECK(goals && !strcmp(text, "2 of 5") && b.beaten == 0x09, "board: the crew's goals add up, and only wins mark a town team beaten");
    Board_Progress(&b, 0, text, sizeof(text));
    bool blank = text[0] == '\0';
    Board_Progress(&b, BOARD_NOTES, text, sizeof(text));
    CHECK(blank && text[0] == '\0', "board: other notes don't count");
}

static void test_records_milestones(void) {
    static NoticeBoard b;
    BoardNews news;
    Board_Clear(&b);
    GameReport r = RecMatch(VENUE_ARENA, 3, 1);
    r.kind = REPORT_JOURNEY;
    r.journeyChampion = true;
    Board_Check(&b, &r, &news);
    bool crown = RecHasGear(&news, GEAR_TOQUE_CROWN) && b.milestones == 1;
    Board_Check(&b, &r, &news);
    CHECK(crown && !RecHasGear(&news, GEAR_TOQUE_CROWN) && news.gears == 0, "board: the Journey's title pays the crown, once");

    r = RecMatch(VENUE_ARENA, 2, 1);
    r.kind = REPORT_SEASON;
    r.seasonChampion = true;
    Board_Check(&b, &r, &news);
    bool champs = RecHasGear(&news, GEAR_JERSEY_CHAMPS);
    Board_Check(&b, &r, &news);
    CHECK(champs && news.gears == 0, "board: the Winter season's title pays the champions' jersey, once");

    r = RecMatch(VENUE_POND, 3, 2);
    r.kind = REPORT_LADDER;
    r.ladderWins = 9;
    Board_Check(&b, &r, &news);
    bool notYet = !RecHasGear(&news, GEAR_TOQUE_VIKING) && b.done[15];
    r.ladderWins = 10;
    Board_Check(&b, &r, &news);
    bool viking = RecHasGear(&news, GEAR_TOQUE_VIKING) && news.gears == 1;
    r.ladderWins = 11;
    Board_Check(&b, &r, &news);
    CHECK(notYet && viking && news.gears == 0, "board: ten in a row on the pond pays the Viking toque, once");

    bool rainbow = false, early = false;
    for (int d = DRILL_CANS; d < DRILL_COUNT; d++) {
        r = RecDrill(d, 1);
        r.medal = MEDAL_GOLD;
        Board_Check(&b, &r, &news);
        if (d == DRILL_CANS) rainbow = RecHasGear(&news, GEAR_SCARF_RAINBOW);
        if (d < DRILL_FACEOFF && RecHasGear(&news, GEAR_STICK_GLOW)) early = true;
    }
    bool glow = RecHasGear(&news, GEAR_STICK_GLOW) && b.golds == 0x3E;
    Board_Check(&b, &r, &news);
    CHECK(rainbow && !early && glow && news.gears == 0, "board: gold in all five drills pays the glow stick, once");
    r = RecDrill(DRILL_CANS, 1);
    r.medal = MEDAL_SILVER;
    Board_Check(&b, &r, &news);
    CHECK(b.milestones == 0x0F && news.gears == 0, "board: every milestone paid");

    /* the pinned notes: the easiest not done, by tier then number */
    Board_Clear(&b);
    int pins[BOARD_NOTES];
    int n = Board_Pinned(&b, pins, BOARD_NOTES);
    bool first = n == BOARD_PINNED;
    for (int k = 0; k < n; k++) if (pins[k] != k) first = false;
    CHECK(first, "board: a new board pins the nine easiest notes");
    b.done[1] = 1;
    n = Board_Pinned(&b, pins, BOARD_NOTES);
    CHECK(n == BOARD_PINNED && pins[0] == 0 && pins[1] == 2 && pins[7] == 8 && pins[8] == 9, "board: a note done makes room for the next");
    for (int k = 0; k < 9; k++) b.done[k] = 1;
    n = Board_Pinned(&b, pins, BOARD_NOTES);
    CHECK(n == BOARD_PINNED && pins[0] == 9 && pins[8] == 17, "board: the second tier once the first is done");
    for (int k = 0; k < BOARD_NOTES; k++) b.done[k] = 1;
    b.done[29] = 0;
    b.done[0] = 0;
    b.done[12] = 0;
    n = Board_Pinned(&b, pins, BOARD_NOTES);
    CHECK(n == 3 && pins[0] == 0 && pins[1] == 12 && pins[2] == 29 && Board_DoneCount(&b) == BOARD_NOTES - 3, "board: the last few, easiest first");
    CHECK(Board_Pinned(&b, pins, 2) == 2 && Board_Pinned(&b, NULL, 0) == 3, "board: as many as asked for");
    b.done[29] = b.done[0] = b.done[12] = 1;
    CHECK(Board_Pinned(&b, pins, BOARD_NOTES) == 0 && Board_DoneCount(&b) == BOARD_NOTES, "board: all done, nothing pinned");
}

/* ------------------------------------------------------------ the files */

typedef struct {
    char dir[64];
    char saved[512];
    bool hadOld;
} RecTemp;

static bool RecTempBegin(RecTemp *t) {
    snprintf(t->dir, sizeof(t->dir), "/tmp/pondkings-records-XXXXXX");
    if (!mkdtemp(t->dir)) return false;
    const char *old = getenv("XDG_DATA_HOME");
    t->hadOld = old != NULL;
    snprintf(t->saved, sizeof(t->saved), "%s", old ? old : "");
    setenv("XDG_DATA_HOME", t->dir, 1);
    return true;
}

static void RecTempEnd(RecTemp *t) {
    const char *files[] = {"crew.txt", "stats.txt", "scrapbook.txt", "board.txt"};
    char path[600];
    for (int k = 0; k < 4; k++) {
        snprintf(path, sizeof(path), "%s/pondkings/%s", t->dir, files[k]);
        unlink(path);
    }
    snprintf(path, sizeof(path), "%s/pondkings", t->dir);
    rmdir(path);
    rmdir(t->dir);
    if (t->hadOld) setenv("XDG_DATA_HOME", t->saved, 1);
    else unsetenv("XDG_DATA_HOME");
}

static void RecWrite(const RecTemp *t, const char *file, const char *text) {
    char path[600];
    snprintf(path, sizeof(path), "%s/pondkings/%s", t->dir, file);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

/* Bytes, NULs and all (a damaged disk). */
static void RecWriteBytes(const RecTemp *t, const char *file, const char *bytes, size_t len) {
    char path[600];
    snprintf(path, sizeof(path), "%s/pondkings/%s", t->dir, file);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(bytes, 1, len, f);
        fclose(f);
    }
}

static bool RecSameProfile(const Profile *a, const Profile *b) {
    if (strcmp(a->crew, b->crew) || strcmp(a->goalie, b->goalie) || a->goalieNumber != b->goalieNumber) return false;
    if (a->jersey != b->jersey || a->trim != b->trim || a->toque != b->toque || a->jerseyStyle != b->jerseyStyle) return false;
    for (int k = 0; k < TEAM_SIZE; k++)
        if (strcmp(a->kid[k], b->kid[k]) || a->number[k] != b->number[k] || a->toqueStyle[k] != b->toqueStyle[k] || a->scarf[k] != b->scarf[k] ||
            a->stick[k] != b->stick[k])
            return false;
    return memcmp(a->owned, b->owned, GEAR_BYTES) == 0;
}

static void test_records_files(void) {
    RecTemp t;
    if (!RecTempBegin(&t)) { CHECK(false, "records files: a throwaway data folder"); return; }
    static Profile a, p;
    static CrewStats s, s2;
    static Scrapbook sb, sb2;
    static NoticeBoard nb, nb2;
    CHECK(!Profile_Load(&p) && !strcmp(p.crew, "Rink Rats") && p.number[2] == 44 && p.jerseyStyle == GEAR_JERSEY_PLAIN, "records files: no crew.txt, the Rink Rats as they come");
    CHECK(!Stats_Load(&s) && s.count == 0 && s.games == 0 && !Scrapbook_Load(&sb) && Scrapbook_Count(&sb) == 0 && !Board_Load(&nb) && Board_DoneCount(&nb) == 0,
          "records files: nothing saved yet, everything empty");

    /* the locker room */
    Profile_Default(&a);
    snprintf(a.crew, sizeof(a.crew), "Pond Hoppers");
    snprintf(a.kid[0], sizeof(a.kid[0]), "Ace");
    snprintf(a.kid[1], sizeof(a.kid[1]), "Lou-Lou");
    snprintf(a.goalie, sizeof(a.goalie), "Big Mo");
    a.number[0] = 0;
    a.number[1] = 99;
    a.goalieNumber = 1;
    a.jersey = 13;
    a.trim = 11;
    a.toque = 15;
    Profile_Give(&a, GEAR_TOQUE_VIKING);
    Profile_Give(&a, GEAR_SCARF_RAINBOW);
    Profile_Give(&a, GEAR_STICK_GLOW);
    Profile_Give(&a, GEAR_JERSEY_CHEVRON);
    Profile_Wear(&a, 2, GEAR_TOQUE_VIKING);
    Profile_Wear(&a, 0, GEAR_SCARF_RAINBOW);
    Profile_Wear(&a, 1, GEAR_SCARF_NONE);
    Profile_Wear(&a, 1, GEAR_STICK_GLOW);
    Profile_Wear(&a, 0, GEAR_JERSEY_CHEVRON);
    CHECK(Profile_Save(&a) && Profile_Load(&p), "records files: the locker room saved and read back");
    CHECK(RecSameProfile(&a, &p), "records files: the crew comes back exactly as it was");

    RecWrite(&t, "crew.txt",
             "garbage without an equals sign\n=\ncrew=   \nkid0=Ha|ck=er;,\nkid1=\x01\x02\nkid2=A very long name indeed\nkid3=Nope\n"
             "number0=150\nnumber1=-5\nnumber2=abc\ngoalie=,,,\ngoalienumber=31x\njersey=17\ntrim=-1\ntoque=99999999999999999999\n"
             "jerseystyle=38\ntoquestyle0=21\ntoquestyle1=999\nscarf2=-1\nstick0=24\nstick1=99\nowned=000000010000000\nversion=banana\n");
    CHECK(Profile_Load(&p), "records files: a damaged crew.txt still loads");
    CHECK(!strcmp(p.crew, "Rink Rats") && !strcmp(p.kid[0], "Hacker") && !strcmp(p.kid[1], "Sam") && !strcmp(p.kid[2], "A very long") && !strcmp(p.goalie, "Mo"),
          "records files: names cleaned, an empty one back to the default");
    CHECK(p.number[0] == 99 && p.number[1] == 0 && p.number[2] == 44 && p.goalieNumber == 31, "records files: numbers kept to 0..99, nonsense ignored");
    CHECK(p.jersey == 1 && p.trim == CREW_COLOURS - 1 && p.toque < CREW_COLOURS, "records files: colours wrap round");
    CHECK(p.jerseyStyle == GEAR_JERSEY_PLAIN && p.toqueStyle[0] == GEAR_TOQUE_CLASSIC && p.toqueStyle[1] == GEAR_TOQUE_CLASSIC && p.scarf[2] == GEAR_SCARF_CLASSIC &&
              p.stick[0] == GEAR_STICK_CANDY && p.stick[1] == GEAR_STICK_WOOD,
          "records files: worn gear must be owned and in its own slot");
    bool owned = Profile_Owns(&p, GEAR_STICK_CANDY);
    for (int i = 0; i < GEAR_COUNT; i++) if (i != GEAR_STICK_CANDY && Profile_Owns(&p, i) != Gear_Item(i)->starter) owned = false;
    CHECK(owned, "records files: owned gear as the file says, the starters always");
    RecWrite(&t, "crew.txt", "owned=ffffffffffffffff\ntoquestyle0=11\n");
    CHECK(Profile_Load(&p) && p.owned[3] == 0xff && p.owned[4] == (uint8_t)((1u << (GEAR_COUNT - 32)) - 1u) && p.owned[5] == 0 && p.owned[7] == 0 &&
              p.toqueStyle[0] == GEAR_TOQUE_VIKING,
          "records files: only gear that exists can be owned");
    RecWrite(&t, "crew.txt", "");
    CHECK(!Profile_Load(&p) && !strcmp(p.kid[0], "Zippy"), "records files: an empty crew.txt is the defaults");
    {
        static const char bytes[] = "kid0=Ab\0cd\nkid1=Lou\ncrew=Night Owls\n";
        RecWriteBytes(&t, "crew.txt", bytes, sizeof(bytes) - 1);
    }
    CHECK(Profile_Load(&p) && !strcmp(p.kid[0], "Ab") && !strcmp(p.kid[1], "Lou") && !strcmp(p.crew, "Night Owls"),
          "records files: a NUL byte in a line costs nothing after it on that line, and never the next line");

    /* the crew's numbers */
    Stats_Clear(&s);
    GameReport r = RecMatch(VENUE_RINK, 4, 1);
    r.opponent = 1;
    r.kidGoals[0] = 3; r.kidAssists[0] = 1; r.kidShots[0] = 8; r.kidOneTimers[0] = 1; r.kidSlaps[0] = 1; r.kidHits[0] = 2;
    r.kidGoals[2] = 1; r.kidAssists[1] = 2;
    r.inGoal = true;
    r.goalieSaves = 12;
    r.goalieAgainst = 1;
    Stats_Add(&s, &r);
    r = RecMatch(VENUE_POND, 0, 2);
    snprintf(r.kidName[1], sizeof(r.kidName[1]), "Flurry");
    Stats_Add(&s, &r);
    CHECK(Stats_Save(&s) && Stats_Load(&s2) && memcmp(&s, &s2, sizeof(s)) == 0, "records files: the crew's numbers come back the same");
    char text[2048];
    char longLine[600];
    memset(longLine, 'A', sizeof(longLine) - 2);
    longLine[sizeof(longLine) - 2] = '\n';
    longLine[sizeof(longLine) - 1] = '\0';
    memcpy(longLine, "kid=", 4);
    snprintf(text, sizeof(text),
             "games=-4\nwins=999\ngoals=12x\nkid=,1,1,1\nkid=Zippy,5,9,3,2,10,1,0,1,7,7,2026-10-22,3\nkid=Zippy,1,1,1,1,1,1,1,1,1,1,2026-01-01,1\n"
             "kid=Sa|m,abc,-3,4\nkid=Tank\n%sgoalieshutouts=50\ngoaliegames=2\nkid=Pip,1,1,1,1,1,1,1,1,1,40000,20xx-10-22,9\nnonsense\n",
             longLine);
    RecWrite(&t, "stats.txt", text);
    CHECK(Stats_Load(&s2), "records files: a damaged stats.txt still loads");
    const KidStats *z = Stats_Kid(&s2, "Zippy"), *sam = Stats_Kid(&s2, "Sam"), *tank = Stats_Kid(&s2, "Tank"), *pip = Stats_Kid(&s2, "Pip");
    CHECK(s2.count == 4 && s2.games == 0 && s2.wins == 0 && s2.crewGoals == 0 && s2.goalieGames == 2 && s2.goalieShutouts == 2,
          "records files: totals kept in range, broken kids and repeats skipped");
    CHECK(z && z->games == 5 && z->wins == 5 && z->goals == 3 && z->assists == 2 && z->shots == 10 && z->oneTimers == 1 && z->hits == 1 && z->hatTricks == 5 &&
              z->bestPoints == 7 && !strcmp(z->bestDate, "2026-10-22") && z->bestAgainst == 3,
          "records files: a kid's line read field by field");
    CHECK(sam && sam->games == 0 && sam->wins == 0 && sam->goals == 4 && tank && tank->games == 0 && tank->bestAgainst == -1 && pip && pip->bestPoints == INT16_MAX &&
              !strcmp(pip->bestDate, "20-10-22") && pip->bestAgainst == -1,
          "records files: bad fields become nothing, short lines are filled with nothing");
    text[0] = '\0';
    for (int k = 0; k < STATS_KIDS + 8; k++) {
        char line[40];
        snprintf(line, sizeof(line), "kid=Kid%d,1,0,0\n", k);
        strncat(text, line, sizeof(text) - strlen(text) - 1);
    }
    RecWrite(&t, "stats.txt", text);
    CHECK(Stats_Load(&s2) && s2.count == STATS_KIDS && Stats_Kid(&s2, "Kid31") && !Stats_Kid(&s2, "Kid32"), "records files: no more kids than the list holds");

    /* the scrapbook */
    Scrapbook_Clear(&sb);
    r = RecMatch(VENUE_ARENA, 3, 0);
    r.opponent = 4;
    r.kidGoals[1] = 3;
    Scrapbook_Note(&sb, &r, NULL, 0);
    r = RecDrill(DRILL_FACEOFF, 8);
    r.medal = MEDAL_SILVER;
    Scrapbook_Note(&sb, &r, NULL, 0);
    CHECK(Scrapbook_Save(&sb) && Scrapbook_Load(&sb2) && memcmp(&sb, &sb2, sizeof(sb)) == 0 && Scrapbook_Count(&sb2) == 6, "records files: the scrapbook comes back the same");
    RecWrite(&t, "scrapbook.txt",
             "goal=2026-10-22|Zippy|against the Snowplows at the pond\nwin=garbage\nmedal=|||||\nbogus=1|2|3\nhattrick=2026-10-22|Na,me=|what?\ngold\n");
    CHECK(Scrapbook_Load(&sb2) && Scrapbook_Count(&sb2) == 4 && sb2.e[FIRST_GOAL].have && !strcmp(sb2.e[FIRST_GOAL].who, "Zippy") &&
              !strcmp(sb2.e[FIRST_GOAL].what, "against the Snowplows at the pond") && sb2.e[FIRST_WIN].have && !sb2.e[FIRST_WIN].date[0] &&
              sb2.e[FIRST_MEDAL].have && !sb2.e[FIRST_MEDAL].what[0] && !strcmp(sb2.e[FIRST_HAT_TRICK].who, "Name") &&
              !strcmp(sb2.e[FIRST_HAT_TRICK].what, "what?") && !sb2.e[FIRST_GOLD].have,
          "records files: a damaged scrapbook keeps what it can");

    /* the notice board */
    Board_Clear(&nb);
    BoardNews news;
    r = RecMatch(VENUE_RINK, 5, 0);
    r.opponent = 2;
    r.inGoal = true;
    r.goalieSaves = 6;
    Board_Check(&nb, &r, &news);
    r = RecDrill(DRILL_SLALOM, 5);
    r.medal = MEDAL_GOLD;
    snprintf(r.date, sizeof(r.date), "2026-10-23");
    Board_Check(&nb, &r, &news);
    r = RecMatch(VENUE_ARENA, 2, 1);
    r.kind = REPORT_JOURNEY;
    r.journeyChampion = true;
    Board_Check(&nb, &r, &news);
    CHECK(Board_Save(&nb) && Board_Load(&nb2) && memcmp(&nb, &nb2, sizeof(nb)) == 0 && Board_DoneCount(&nb2) == Board_DoneCount(&nb) && nb2.milestones == 1,
          "records files: the notice board comes back the same");
    RecWrite(&t, "board.txt",
             "note0=2026-10-22\nnote31=2026-10-22\nnote-1=x\nnoteabc=1\nnote05=2026-10-22\nnote7=20xx-1y-22\nnote30=\nsaves=-5\ngoals=abc\n"
             "beaten=255\ngolds=1\nmilestones=255\n");
    CHECK(Board_Load(&nb2) && Board_DoneCount(&nb2) == 2 && nb2.done[6] && !strcmp(nb2.doneDate[6], "20-1-22") && nb2.done[29] && !nb2.doneDate[29][0],
          "records files: only real notes are read as done");
    CHECK(nb2.saves == 0 && nb2.crewGoals == 0 && nb2.beaten == 0x1F && nb2.golds == 0 && nb2.milestones == 0x0F, "records files: counts and bits kept in range");
    RecWrite(&t, "board.txt", "beaten=-1\nsaves=999999999999\ngolds=62\n");
    CHECK(Board_Load(&nb2) && nb2.beaten == 0 && nb2.saves == 100000000 && nb2.golds == 0x3E, "records files: negatives are nothing, huge counts capped");

    RecTempEnd(&t);
}

/* A report filled in by hand can leave its fields without an end: they're
 * cut short, never read past (the sanitizers would catch it). */
static void test_records_unterminated(void) {
    GameReport r = RecMatch(VENUE_POND, 4, 0);
    r.opponent = 1;
    r.kidGoals[0] = 3;
    r.inGoal = true;
    r.goalieSaves = 2;
    memset(r.date, '9', sizeof(r.date));
    memset(r.kidName[0], 'Z', sizeof(r.kidName[0]));
    memset(r.goalieName, 'G', sizeof(r.goalieName));
    static CrewStats s;
    static Scrapbook b;
    static NoticeBoard nb;
    Stats_Clear(&s);
    Scrapbook_Clear(&b);
    Board_Clear(&nb);
    Stats_Add(&s, &r);
    Scrapbook_Note(&b, &r, NULL, 0);
    BoardNews news;
    Board_Check(&nb, &r, &news);
    CHECK(s.count == TEAM_SIZE && strlen(s.kid[0].name) == STATS_NAME_LEN - 1 && strlen(s.kid[0].bestDate) == STATS_DATE_LEN - 1 &&
              strlen(b.e[FIRST_GOAL].who) == STATS_NAME_LEN - 1 && strlen(b.e[FIRST_SAVE].who) == STATS_NAME_LEN - 1 &&
              strlen(b.e[FIRST_WIN].date) == STATS_DATE_LEN - 1 && strlen(nb.doneDate[1]) == STATS_DATE_LEN - 1,
          "records: fields filled to the brim are cut short, never read past");
}

/* The scrapbook names the kid who did it first, not the first in the line-up. */
static void test_records_first_credit(void) {
    static Game g;
    const char *names[TEAM_SIZE] = {"Zippy", "Sam", "Tank"};
    RecFinished(&g, VENUE_POND, 2, 1);
    g.sk[0].goals = 1;
    g.sk[2].goals = 1;
    g.credit.firstGoal[0] = 2; /* Tank scored first, Zippy later */
    g.credit.goals[0] = 1;     /* and the player scored one of them */
    GameReport r;
    Report_FromGame(&r, &g, REPORT_QUICK, names, "Mo", "2026-10-22");
    static Scrapbook b;
    Scrapbook_Clear(&b);
    int fresh[FIRST_COUNT];
    Scrapbook_Note(&b, &r, fresh, FIRST_COUNT);
    CHECK(b.e[FIRST_GOAL].have && !strcmp(b.e[FIRST_GOAL].who, "Tank") && r.youGoals == 1 && r.firstGoal == 2,
          "scrapbook: the first goal is the kid who scored first; the player's own goals are counted apart");
}

static void test_records(void) {
    test_records_gear();
    test_records_profile();
    test_records_wear();
    test_records_crew_look();
    test_records_report();
    test_records_stats();
    test_records_kid_list();
    test_records_scrapbook();
    test_records_first_credit();
    test_records_notes();
    test_records_milestones();
    test_records_files();
    test_records_unterminated();
    Team_SetCrew(NULL); /* the other tests expect the plain Rink Rats */
}
