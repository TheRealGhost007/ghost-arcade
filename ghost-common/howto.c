#define _POSIX_C_SOURCE 200809L
#include "safefile.h"
#include "howto.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const HowTo kHowTos[] = {
    {"blockfall", "Blockfall",
     "Stack the falling pieces so complete rows vanish. Pick a mode and a board size before you start; Power mode adds bombs, lasers and more.",
     {{"Left / Right", "Slide the piece"}, {"Up", "Rotate"}, {"Z", "Rotate left"}, {"Down", "Soft drop"}, {"Space", "Hard drop"}, {"C", "Hold a piece"}, {"P / Esc", "Pause menu"}, {"R", "Restart (asks first)"}, {NULL, NULL}},
     "Clear several rows at once, and chain them, for far more points than one at a time. A T turned into a tight spot is a T-spin, an empty well a perfect clear. Settings changes every key."},
    {"brickburst", "Brickburst",
     "Bounce the ball off your paddle to break every brick. Let the ball fall past you and you lose a ball.",
     {{"Arrows / A D / mouse", "Move the paddle"}, {"Space", "Launch the ball"}, {"P", "Pause"}, {"Esc", "Back to the menu"}, {NULL, NULL}},
     "Falling capsules are good: catch them for lasers, sticky paddle or a shield. Where the ball hits the paddle sets its angle."},
    {"skyraid", "Skyraid",
     "Shoot the marching formation before it reaches the ground. Shelter behind the bunkers, and hit the mystery ship for a big bonus.",
     {{"Arrows / A D", "Move"}, {"Space", "Fire"}, {"P", "Pause"}, {"Esc", "Back to the menu"}, {NULL, NULL}},
     "Only one shot flies at a time, so make it count. Catch the falling capsules: Rapid, Twin, Shield and Nova."},
    {"rockdrift", "Rockdrift",
     "Fly your ship through the asteroid field and shoot the rocks apart. Big ones break into smaller ones, and the saucers shoot back.",
     {{"Left / Right", "Turn"}, {"Up", "Thrust"}, {"Space", "Fire"}, {"Shift", "Hyperspace (risky)"}, {"P", "Pause"}, {"Esc", "Back to the menu"}, {NULL, NULL}},
     "You keep drifting in the direction you last thrust. Turn around and thrust the other way to brake."},
    {"crawlshot", "Crawlshot",
     "A caterpillar winds down through the toadstools. Shoot it: each hit splits it in two. Clear every segment to finish the wave.",
     {{"WASD", "Move (bottom of the field)"}, {"Space", "Fire"}, {"P", "Pause"}, {"R", "Restart"}, {"Esc", "Back to the menu"}, {NULL, NULL}},
     "Spiders, fleas and scorpions drop spores when shot: Pierce, Blast and Freeze."},
    {"moondrop", "Moondrop",
     "Land gently on a flat pad. Come down slowly, level and over the pad, or the ship is lost. Fuel is limited.",
     {{"Left / Right", "Rotate"}, {"Up / Space", "Thrust"}, {"P", "Pause"}, {"R", "Restart"}, {"Esc", "Back to the menu"}, {NULL, NULL}},
     "Smaller pads pay more. From level 3 the wind pushes you sideways; fuel pods in the sky refill you."},
    {"chipforge", "Chipforge",
     "Write a chiptune on the tracker, import a recording or let Chipforge write one from a mood, then give it to a game. Every game plays its assigned song instead of its built-in theme.",
     {{"Z..M / Q..P", "Enter notes (F4 keeps them in key)"}, {"F10", "Play along"}, {"Space", "Play / stop"}, {"Shift+Space", "Loop this pattern"}, {"Ctrl+S", "Save"}, {"Ctrl+G", "Give it to a game"}, {"Ctrl+F", "Fill this track"}, {"Ctrl+Z", "Undo"}, {NULL, NULL}},
     "Games bring the lead and drums in as the action heats up, so keep the bass and arp tracks able to stand alone."},
    {"pondkings", "Pond Kings",
     "Pond hockey, five a side: outscore the other team. Take your crew from the pond to the arena in the Journey, play a winter season or King of the pond, practise skills drills, or play friends on the couch or online.",
     {{"WASD or arrows", "Skate (or a pad's stick)"}, {"Space, Z or pad X", "Shoot (hold on a rink for a slapshot)"}, {"Shift, X or pad A", "Pass"}, {"E, C or pad B", "Check"}, {"A on a free pad", "Join the game"}, {"Esc / Start", "Pause"}, {NULL, NULL}},
     "Pass, then shoot as the puck arrives: a one-timer is the hardest shot there is. Go for the faceoff puck the moment it drops, not before."},
};

int HowTo_Count(void) { return (int)(sizeof(kHowTos) / sizeof(kHowTos[0])); }
const HowTo *HowTo_At(int i) { return (i >= 0 && i < HowTo_Count()) ? &kHowTos[i] : NULL; }

const HowTo *HowTo_ForSlug(const char *slug) {
    for (int i = 0; i < HowTo_Count(); i++) if (slug && strcmp(kHowTos[i].slug, slug) == 0) return &kHowTos[i];
    return NULL;
}

static bool FlagPath(const char *slug, char *out, size_t size, bool makeDirs) {
    if (!slug || !slug[0] || strchr(slug, '/')) return false;
    const char *xdg = getenv("XDG_DATA_HOME");
    char base[512];
    if (xdg && xdg[0]) snprintf(base, sizeof(base), "%s", xdg);
    else {
        const char *home = getenv("HOME");
        if (!home || !home[0]) return false;
        snprintf(base, sizeof(base), "%s/.local/share", home);
    }
    char dir[700];
    snprintf(dir, sizeof(dir), "%s/%s", base, slug);
    if (makeDirs) { mkdir(base, 0755); if (mkdir(dir, 0755) != 0 && errno != EEXIST) return false; }
    snprintf(out, size, "%s/howto_seen", dir);
    return true;
}

bool HowTo_Seen(const char *slug) {
    char path[800];
    if (!FlagPath(slug, path, sizeof(path), false)) return true; /* can't remember: don't nag */
    FILE *f = fopen(path, "r");
    if (!f) return false;
    fclose(f);
    return true;
}

void HowTo_MarkSeen(const char *slug) {
    char path[800];
    if (!FlagPath(slug, path, sizeof(path), true)) return;
    FILE *f = SafeFile_Open(path);
    if (f) { fputs("1\n", f); SafeFile_Close(f); }
}
