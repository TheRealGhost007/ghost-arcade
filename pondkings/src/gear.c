#include "gear.h"
#include <stddef.h>

/* Every item but the starters is earned exactly one way: a note on the
 * notice board (board.c; the text after "Notice board: " is the note's,
 * word for word) or one of the four big wins board.c pays out. */
#define NOTE(text) "Notice board: " text

static const GearItem kItems[GEAR_COUNT] = {
    /* toques */
    [GEAR_TOQUE_CLASSIC] = {GEAR_TOQUE, "Classic toque", "", true},
    [GEAR_TOQUE_STRIPED] = {GEAR_TOQUE, "Striped toque", NOTE("Score a goal on the pond"), false},
    [GEAR_TOQUE_BOBBLE] = {GEAR_TOQUE, "Bobble toque", NOTE("Make 10 saves in goal"), false},
    [GEAR_TOQUE_EARFLAP] = {GEAR_TOQUE, "Earflap hat", NOTE("Win without letting one in"), false},
    [GEAR_TOQUE_LONG] = {GEAR_TOQUE, "Long toque", NOTE("Bury 5 pucks in snowbanks in a game"), false},
    [GEAR_TOQUE_TWOTONE] = {GEAR_TOQUE, "Two-tone toque", NOTE("Score a hat trick"), false},
    [GEAR_TOQUE_SNOWFLAKE] = {GEAR_TOQUE, "Snowflake toque", NOTE("Score from your own half"), false},
    [GEAR_TOQUE_BEANIE] = {GEAR_TOQUE, "Beanie", NOTE("Finish the Boot slalom"), false},
    [GEAR_TOQUE_HEADBAND] = {GEAR_TOQUE, "Headband", NOTE("Play a Daily pond"), false},
    [GEAR_TOQUE_BEAR] = {GEAR_TOQUE, "Bear-ears hat", NOTE("Win 3 in a row: King of the pond"), false},
    [GEAR_TOQUE_CROWN] = {GEAR_TOQUE, "Crown toque", "Win the Journey", false},
    [GEAR_TOQUE_VIKING] = {GEAR_TOQUE, "Viking toque", "Win 10 in a row in King of the pond", false},
    /* scarves */
    [GEAR_SCARF_CLASSIC] = {GEAR_SCARF, "Classic scarf", "", true},
    [GEAR_SCARF_NONE] = {GEAR_SCARF, "No scarf", "", true},
    [GEAR_SCARF_STRIPED] = {GEAR_SCARF, "Striped scarf", NOTE("Score a one-timer goal"), false},
    [GEAR_SCARF_LONG] = {GEAR_SCARF, "Long scarf", NOTE("Win by three or more"), false},
    [GEAR_SCARF_CHECKED] = {GEAR_SCARF, "Checked scarf", NOTE("Win 5 faceoffs in one game"), false},
    [GEAR_SCARF_RAINBOW] = {GEAR_SCARF, "Rainbow scarf", NOTE("Win a gold medal in a drill"), false},
    [GEAR_SCARF_FRINGE] = {GEAR_SCARF, "Tassel scarf", NOTE("Keep the puck 20 s in Keep-away"), false},
    [GEAR_SCARF_DOTS] = {GEAR_SCARF, "Polka-dot scarf", NOTE("Win in sudden death"), false},
    [GEAR_SCARF_GOLD] = {GEAR_SCARF, "Gold scarf", NOTE("Score 100 goals with your crew"), false},
    /* sticks */
    [GEAR_STICK_WOOD] = {GEAR_STICK, "Wooden stick", "", true},
    [GEAR_STICK_BLACK] = {GEAR_STICK, "Black-tape stick", NOTE("Win a game"), false},
    [GEAR_STICK_WHITE] = {GEAR_STICK, "White-tape stick", NOTE("Knock down 5 cans in Tin cans"), false},
    [GEAR_STICK_CANDY] = {GEAR_STICK, "Candy cane stick", NOTE("Score 3 in a row in the Shootout"), false},
    [GEAR_STICK_GRAPHITE] = {GEAR_STICK, "Graphite stick", NOTE("Score a slapshot goal"), false},
    [GEAR_STICK_GREEN] = {GEAR_STICK, "Green-tape stick", NOTE("Stop 10 shooters in one In goal"), false},
    [GEAR_STICK_GOLD] = {GEAR_STICK, "Gold stick", NOTE("Beat all five town teams"), false},
    [GEAR_STICK_GLOW] = {GEAR_STICK, "Glow stick", "Gold in all five drills", false},
    /* jerseys */
    [GEAR_JERSEY_PLAIN] = {GEAR_JERSEY, "Plain jersey", "", true},
    [GEAR_JERSEY_HOOPS] = {GEAR_JERSEY, "Hoops jersey", NOTE("Win a game at the town rink"), false},
    [GEAR_JERSEY_SASH] = {GEAR_JERSEY, "Sash jersey", NOTE("Score 5 one-timers in the drill"), false},
    [GEAR_JERSEY_YOKE] = {GEAR_JERSEY, "Yoke jersey", NOTE("Land a body check"), false},
    [GEAR_JERSEY_PINSTRIPE] = {GEAR_JERSEY, "Pinstripe jersey", NOTE("Beat a Hard team"), false},
    [GEAR_JERSEY_LACES] = {GEAR_JERSEY, "Laced jersey", NOTE("Win 7 in the Faceoffs drill"), false},
    [GEAR_JERSEY_STAR] = {GEAR_JERSEY, "Star jersey", NOTE("Win a game in the arena"), false},
    [GEAR_JERSEY_HALVES] = {GEAR_JERSEY, "Halves jersey", NOTE("Make the Winter season playoffs"), false},
    [GEAR_JERSEY_CHEVRON] = {GEAR_JERSEY, "Chevron jersey", NOTE("Come back from 2 down to win"), false},
    [GEAR_JERSEY_CHAMPS] = {GEAR_JERSEY, "Champions' jersey", "Win the Winter season", false},
};

const GearItem *Gear_Item(int id) { return id >= 0 && id < GEAR_COUNT ? &kItems[id] : NULL; }

int Gear_InSlot(int slot, int out[], int max) {
    int n = 0;
    for (int i = 0; i < GEAR_COUNT; i++) {
        if (kItems[i].slot != slot) continue;
        if (out) {
            if (n >= max) break;
            out[n] = i;
        }
        n++;
    }
    return n; /* with no out[], how many the slot has */
}

int Gear_Starter(int slot) {
    switch (slot) {
        case GEAR_TOQUE: return GEAR_TOQUE_CLASSIC;
        case GEAR_SCARF: return GEAR_SCARF_CLASSIC;
        case GEAR_STICK: return GEAR_STICK_WOOD;
        case GEAR_JERSEY: return GEAR_JERSEY_PLAIN;
        default: return -1;
    }
}

const char *Gear_SlotName(int slot) {
    static const char *const kNames[GEAR_SLOTS] = {"Toque", "Scarf", "Stick", "Jersey"};
    return slot >= 0 && slot < GEAR_SLOTS ? kNames[slot] : "";
}
