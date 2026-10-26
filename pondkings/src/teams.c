#include "teams.h"
#include "game.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static const TeamStyle kCrew = {
    "Rink Rats", {196, 44, 52}, {244, 240, 232}, {170, 30, 40}, {"Zippy", "Sam", "Tank", "Scoot", "Boomer"},
    {TRAIT_NONE, TRAIT_NONE, TRAIT_NONE, TRAIT_NONE, TRAIT_NONE}, "Mo", GOALIE_BUTTERFLY,
};

/* Each town team's five kids keep its own feel through their signature
 * moves: the Snowplows hold the line (two walls), the Icicles shoot (two
 * snipers, two cannons), the Mitten Gang has a bit of everything, the
 * Frostbites are slick and bitey (two danglers and a pest), the Toque
 * Squad passes (two playmakers). */
static const TeamStyle kRivals[RIVAL_COUNT] = {
    {"Snowplows", {236, 186, 40}, {36, 32, 40}, {40, 38, 46}, {"Dash", "Kit", "Moose", "Salty", "Dozer"},
     {TRAIT_DANGLER, TRAIT_PLAYMAKER, TRAIT_WALL, TRAIT_PEST, TRAIT_WALL}, "Plow", GOALIE_SCRAMBLER},
    {"Icicles", {150, 208, 240}, {250, 252, 255}, {96, 160, 214}, {"Flurry", "Rory", "Boulder", "Sleet", "Hail"},
     {TRAIT_SNIPER, TRAIT_PLAYMAKER, TRAIT_CANNON, TRAIT_SNIPER, TRAIT_CANNON}, "Frost", GOALIE_BUTTERFLY},
    {"Mitten Gang", {58, 146, 84}, {238, 228, 196}, {200, 60, 50}, {"Pip", "Jo", "Hank", "Dot", "Gus"},
     {TRAIT_PEST, TRAIT_SNIPER, TRAIT_WALL, TRAIT_PLAYMAKER, TRAIT_NONE}, "Knit", GOALIE_POKER},
    {"Frostbites", {128, 78, 188}, {80, 214, 200}, {60, 40, 110}, {"Nix", "Bea", "Grizz", "Shiver", "Fang"},
     {TRAIT_DANGLER, TRAIT_SNIPER, TRAIT_CANNON, TRAIT_DANGLER, TRAIT_PEST}, "Chill", GOALIE_BUTTERFLY},
    {"Toque Squad", {238, 128, 40}, {30, 44, 88}, {30, 44, 88}, {"Skip", "Lou", "Duke", "Ollie", "Biff"},
     {TRAIT_PEST, TRAIT_PLAYMAKER, TRAIT_CANNON, TRAIT_PLAYMAKER, TRAIT_WALL}, "Bobble", GOALIE_SCRAMBLER},
};

/* The crew as the locker room made it. Its names are copies: the caller's
 * strings may change, or go away, after Team_SetCrew. */
static TeamStyle sCrew;
static char sCrewName[24], sKidName[TEAM_SIZE][16], sGoalieName[16];
static bool sCrewSet;

const TeamStyle *Team_Crew(void) { return sCrewSet ? &sCrew : &kCrew; }
const char *Team_DefaultCrewName(void) { return kCrew.name; }

void Team_SetCrew(const TeamStyle *look) {
    if (!look) {
        sCrewSet = false;
        return;
    }
    /* into locals first: look may be Team_Crew() itself, or point at its names */
    char name[sizeof(sCrewName)], kids[TEAM_SIZE][sizeof(sKidName[0])], goalie[sizeof(sGoalieName)];
    snprintf(name, sizeof(name), "%s", look->name && look->name[0] ? look->name : kCrew.name);
    for (int k = 0; k < TEAM_SIZE; k++) snprintf(kids[k], sizeof(kids[k]), "%s", look->kids[k] && look->kids[k][0] ? look->kids[k] : kCrew.kids[k]);
    snprintf(goalie, sizeof(goalie), "%s", look->goalie && look->goalie[0] ? look->goalie : kCrew.goalie);
    TeamStyle t = *look;
    memcpy(sCrewName, name, sizeof(name));
    memcpy(sKidName, kids, sizeof(kids));
    memcpy(sGoalieName, goalie, sizeof(goalie));
    t.name = sCrewName;
    for (int k = 0; k < TEAM_SIZE; k++) {
        t.kids[k] = sKidName[k];
        if (t.traits[k] >= TRAIT_COUNT) t.traits[k] = TRAIT_NONE; /* the Journey and the season copy these into games */
    }
    t.goalie = sGoalieName;
    if (t.goalieStyle >= GOALIE_STYLE_COUNT) t.goalieStyle = kCrew.goalieStyle;
    sCrew = t;
    sCrewSet = true;
}

const TeamStyle *Team_Rival(int index) {
    int i = index % RIVAL_COUNT;
    if (i < 0) i += RIVAL_COUNT;
    return &kRivals[i];
}

/* Closer than this (straight-line RGB distance) and two jerseys look alike
 * at a skater's size. The Rink Rats' red and the Toque Squad's orange are
 * about 95 apart, so the crew as it comes never needs an away jersey. */
#define CLASH_DISTANCE 80

static int Distance2(TeamRGB a, TeamRGB b) {
    int dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return dr * dr + dg * dg + db * db;
}

const TeamStyle *Team_ForSide(int side, int rivalIndex) {
    if (side == 0) return Team_Crew();
    int i = rivalIndex % RIVAL_COUNT;
    if (i < 0) i += RIVAL_COUNT;
    const TeamStyle *home = &kRivals[i];
    TeamRGB crew = Team_Crew()->jersey;
    int dHome = Distance2(crew, home->jersey), dAway = Distance2(crew, home->trim);
    /* the away jersey is the trim colour: only worth it when that's further off */
    if (dHome >= CLASH_DISTANCE * CLASH_DISTANCE || dAway <= dHome) return home;
    static TeamStyle away[RIVAL_COUNT];
    away[i] = *home;
    away[i].jersey = home->trim;
    away[i].trim = home->jersey;
    return &away[i];
}
