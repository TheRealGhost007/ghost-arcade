#ifndef PROFILE_H
#define PROFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "game.h"
#include "gear.h"

/* Your crew as you've made it in the locker room: the crew's name and
 * colours, each kid's name, number and gear, the goalie's name and number,
 * and the gear earned so far. The kids are the crew's five places in roster
 * order (Game_RosterBuild: quick, balanced, big, quick, big): whoever plays
 * a place wears its gear, so a kid signed in the Journey puts on the gear of
 * the kid they replaced.
 * Saved to $XDG_DATA_HOME/pondkings/crew.txt. No raylib. */

#define PROFILE_NAME_LEN 12     /* a kid's or the goalie's name, with its '\0' */
#define PROFILE_CREW_LEN 16     /* the crew's name, with its '\0' */
#define CREW_COLOURS 16
#define GEAR_BYTES 8            /* owned gear, one bit per item */

typedef struct {
    const char *name;           /* "Red" */
    uint8_t r, g, b;
} CrewColour;

typedef struct {
    char crew[PROFILE_CREW_LEN];           /* "Rink Rats" */
    char kid[TEAM_SIZE][PROFILE_NAME_LEN]; /* "Zippy", "Sam", "Tank", "Scoot", "Boomer" */
    uint8_t number[TEAM_SIZE];             /* 0..99 */
    char goalie[PROFILE_NAME_LEN];         /* "Mo" */
    uint8_t goalieNumber;                  /* 0..99 */
    uint8_t jersey, trim, toque;           /* CrewColour indexes */
    uint8_t jerseyStyle;                   /* a GEAR_JERSEY item: the whole crew */
    uint8_t toqueStyle[TEAM_SIZE];         /* GEAR_TOQUE items */
    uint8_t scarf[TEAM_SIZE];              /* GEAR_SCARF items */
    uint8_t stick[TEAM_SIZE];              /* GEAR_STICK items */
    uint8_t owned[GEAR_BYTES];             /* bit i: gear item i is yours */
} Profile;

const CrewColour *Profile_Colour(int i);   /* wraps round */
/* The Rink Rats as they come: red, cream and dark red; Zippy 7, Sam 12,
 * Tank 44, Scoot 9, Boomer 55; Mo 31 in goal; the starter gear, owned and worn. */
void Profile_Default(Profile *p);
bool Profile_Load(Profile *p);             /* false, with the defaults, when there's no file */
bool Profile_Save(const Profile *p);
bool Profile_Owns(const Profile *p, int item);
bool Profile_Give(Profile *p, int item);   /* true if it's new */
/* Put an item on: gear you own, in its slot (kid is ignored for jerseys). False if not. */
bool Profile_Wear(Profile *p, int kid, int item);
int Profile_Wearing(const Profile *p, int kid, int slot); /* the item a kid has on in a slot */
/* Puts this crew on the Rink Rats everywhere (teams.c): the name, colours,
 * kids' and goalie's names. NULL: the plain Rink Rats (online games, where
 * the other computer can't see your locker room). */
void Profile_Apply(const Profile *p);
/* For names typed in the locker room: printable ASCII, no , | = or ;, at most size-1 long, never empty. */
void Profile_CleanName(const char *in, char *out, size_t size);

#endif
