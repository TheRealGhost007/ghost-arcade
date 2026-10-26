#ifndef TEAMS_H
#define TEAMS_H

#include <stdint.h>
#include "game.h" /* TEAM_SIZE */

/* Who plays: your crew, the Rink Rats, and the town's other teams. Names,
 * colours, each kid's build and signature move, and the goalie who plays
 * for them on the rinks. No raylib, so the menus, the renderer, the
 * Journey and the settings file all agree. Rosters run in roster order
 * (Game_RosterBuild): quick, balanced, big, quick, big. */

typedef struct {
    uint8_t r, g, b;
} TeamRGB;

typedef struct {
    const char *name;
    TeamRGB jersey, trim, toque;
    const char *kids[TEAM_SIZE];
    uint8_t traits[TEAM_SIZE];  /* Trait (game.h) */
    const char *goalie;
    uint8_t goalieStyle; /* GoalieStyle (game.h) */
} TeamStyle;

#define RIVAL_COUNT 5

const TeamStyle *Team_Crew(void);
const char *Team_DefaultCrewName(void);  /* "Rink Rats": the crew's name till the locker room changes it */
const TeamStyle *Team_Rival(int index); /* wraps round */
/* The style for side 0 (the crew) or side 1 (the chosen rivals). When the
 * rivals' jersey is too close to the crew's colour, side 1 comes out in its
 * away jersey (jersey and trim swapped), so the two teams never look alike. */
const TeamStyle *Team_ForSide(int side, int rivalIndex);
/* Your crew as made in the locker room (profile.c's Profile_Apply calls
 * this): the name, colours and names are copied. NULL: the Rink Rats as
 * they come. */
void Team_SetCrew(const TeamStyle *look);

#endif
