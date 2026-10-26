#ifndef GEAR_H
#define GEAR_H

#include <stdbool.h>
#include <stdint.h>

/* Gear for your crew's kids: toques, scarves and sticks for each kid, and a
 * jersey the whole crew wears. Looks only: nothing here changes how anyone
 * plays, so online games stay fair. You start with the plain things and earn
 * the rest (the notice board, medals, the Journey, the season, the ladder).
 * The renderer draws each item by its id; this file has the names and how
 * each one is earned. No raylib. */

typedef enum { GEAR_TOQUE, GEAR_SCARF, GEAR_STICK, GEAR_JERSEY, GEAR_SLOTS } GearSlot;

/* The catalogue, in order. Ids are saved in crew.txt: append, never reorder. */
enum {
    /* toques */
    GEAR_TOQUE_CLASSIC,   /* starter: the team's toque colour, a trim band, a little pompom */
    GEAR_TOQUE_STRIPED,   /* stripes of toque and trim colour */
    GEAR_TOQUE_BOBBLE,    /* a big pompom */
    GEAR_TOQUE_EARFLAP,   /* flaps over the ears, with ties */
    GEAR_TOQUE_LONG,      /* a long floppy tail with a pompom on the end */
    GEAR_TOQUE_TWOTONE,   /* half toque colour, half trim */
    GEAR_TOQUE_SNOWFLAKE, /* dark, with white snowflake dots and a white pompom */
    GEAR_TOQUE_BEANIE,    /* no pompom, a thick rolled brim */
    GEAR_TOQUE_HEADBAND,  /* no hat: a band over the ears, hair showing */
    GEAR_TOQUE_BEAR,      /* brown, with two round bear ears */
    GEAR_TOQUE_CROWN,     /* gold, with crown points: the Journey's champions */
    GEAR_TOQUE_VIKING,    /* two little horns: ten wins in a row on the pond */
    /* scarves */
    GEAR_SCARF_CLASSIC,   /* starter: the trim colour */
    GEAR_SCARF_NONE,      /* starter: no scarf */
    GEAR_SCARF_STRIPED,
    GEAR_SCARF_LONG,      /* trails twice as far */
    GEAR_SCARF_CHECKED,   /* red and black check */
    GEAR_SCARF_RAINBOW,
    GEAR_SCARF_FRINGE,    /* tassels on the end */
    GEAR_SCARF_DOTS,
    GEAR_SCARF_GOLD,
    /* sticks */
    GEAR_STICK_WOOD,      /* starter: a wooden stick, black tape on the blade */
    GEAR_STICK_BLACK,     /* black tape on the blade and a black knob */
    GEAR_STICK_WHITE,     /* white tape */
    GEAR_STICK_CANDY,     /* red and white like a candy cane */
    GEAR_STICK_GRAPHITE,  /* a black shaft, white tape */
    GEAR_STICK_GREEN,     /* green tape and knob */
    GEAR_STICK_GOLD,
    GEAR_STICK_GLOW,      /* a pale blue shaft with a soft glow */
    /* jerseys: the whole crew */
    GEAR_JERSEY_PLAIN,    /* starter: the jersey colour with a trim band across the chest */
    GEAR_JERSEY_HOOPS,    /* trim stripes all the way round */
    GEAR_JERSEY_SASH,     /* a trim sash corner to corner */
    GEAR_JERSEY_YOKE,     /* trim shoulders */
    GEAR_JERSEY_PINSTRIPE,
    GEAR_JERSEY_LACES,    /* an old-time laced collar */
    GEAR_JERSEY_STAR,     /* a big trim star on the front */
    GEAR_JERSEY_HALVES,   /* half jersey colour, half trim */
    GEAR_JERSEY_CHEVRON,  /* a trim V across the chest */
    GEAR_JERSEY_CHAMPS,   /* gold collar and a gold star: the Winter season's champions */
    GEAR_COUNT
};

typedef struct {
    uint8_t slot;          /* GearSlot */
    const char *name;      /* "Striped toque" */
    const char *how;       /* how it's earned, for the locker room: "Notice board: Score a goal on the pond"; "" for starter gear */
    bool starter;          /* everyone has it from the start */
} GearItem;

const GearItem *Gear_Item(int id);                  /* NULL when out of range */
int Gear_InSlot(int slot, int out[], int max);      /* a slot's items in catalogue order; returns how many */
int Gear_Starter(int slot);                         /* what a slot starts with (scarves: the classic one) */
const char *Gear_SlotName(int slot);                /* "Toque", "Scarf", "Stick", "Jersey" */

#endif
