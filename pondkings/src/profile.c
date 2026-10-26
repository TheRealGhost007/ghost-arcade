#define _POSIX_C_SOURCE 200809L
#include "profile.h"
#include "safefile.h"
#include "teams.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

_Static_assert(GEAR_COUNT <= GEAR_BYTES * 8, "owned gear needs a bit for every item");

static const CrewColour kColours[CREW_COLOURS] = {
    {"Red", 196, 44, 52},       {"Cream", 244, 240, 232},     {"Dark red", 170, 30, 40}, {"Navy", 30, 44, 88},
    {"Royal blue", 46, 98, 212}, {"Sky blue", 120, 190, 240}, {"Forest green", 40, 120, 70}, {"Gold", 240, 190, 40},
    {"Orange", 238, 128, 40},   {"Purple", 120, 70, 180},     {"Black", 34, 34, 40},     {"White", 250, 250, 252},
    {"Maroon", 120, 30, 50},    {"Teal", 40, 160, 160},       {"Pink", 240, 120, 170},   {"Grey", 130, 136, 150},
};

/* The Rink Rats as they come: the same names and colours as teams.c's, so
 * a crew nobody has touched looks exactly like the built-in one. */
static const char *const kCrewName = "Rink Rats";
static const char *const kKidName[TEAM_SIZE] = {"Zippy", "Sam", "Tank", "Scoot", "Boomer"};
static const uint8_t kKidNumber[TEAM_SIZE] = {7, 12, 44, 9, 55};
static const char *const kGoalieName = "Mo";
enum { GOALIE_NUMBER = 31, COLOUR_RED = 0, COLOUR_CREAM = 1, COLOUR_DARK_RED = 2 };

const CrewColour *Profile_Colour(int i) {
    int k = i % CREW_COLOURS;
    if (k < 0) k += CREW_COLOURS;
    return &kColours[k];
}

/* Printable ASCII without the save files' separators, spaces trimmed at both
 * ends, at most size-1 characters, reading at most inMax bytes of in.
 * Returns the length: 0 when nothing was left. */
static size_t Clean(const char *in, size_t inMax, char *out, size_t size) {
    if (!out || size == 0) return 0;
    size_t n = 0;
    for (size_t i = 0; in && i < inMax && in[i] && n + 1 < size; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c < 32 || c > 126 || c == ',' || c == '|' || c == '=' || c == ';') continue;
        if (c == ' ' && n == 0) continue;
        out[n++] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = '\0';
    return n;
}

void Profile_CleanName(const char *in, char *out, size_t size) {
    if (Clean(in, SIZE_MAX, out, size) == 0 && size > 1) snprintf(out, size, "?");
}

/* A name from a field that may not even end in '\0': cleaned, or the fallback. */
static void NameOr(const char *in, size_t inMax, char *out, size_t size, const char *fallback) {
    if (Clean(in, inMax, out, size) == 0) snprintf(out, size, "%s", fallback);
}

static void SetBit(uint8_t owned[GEAR_BYTES], int item) { owned[item / 8] = (uint8_t)(owned[item / 8] | 1u << (item % 8)); }

void Profile_Default(Profile *p) {
    memset(p, 0, sizeof(*p));
    snprintf(p->crew, sizeof(p->crew), "%s", kCrewName);
    for (int k = 0; k < TEAM_SIZE; k++) {
        snprintf(p->kid[k], sizeof(p->kid[k]), "%s", kKidName[k]);
        p->number[k] = kKidNumber[k];
        p->toqueStyle[k] = GEAR_TOQUE_CLASSIC;
        p->scarf[k] = GEAR_SCARF_CLASSIC;
        p->stick[k] = GEAR_STICK_WOOD;
    }
    snprintf(p->goalie, sizeof(p->goalie), "%s", kGoalieName);
    p->goalieNumber = GOALIE_NUMBER;
    p->jersey = COLOUR_RED;
    p->trim = COLOUR_CREAM;
    p->toque = COLOUR_DARK_RED;
    p->jerseyStyle = GEAR_JERSEY_PLAIN;
    for (int i = 0; i < GEAR_COUNT; i++) if (Gear_Item(i)->starter) SetBit(p->owned, i);
}

bool Profile_Owns(const Profile *p, int item) {
    const GearItem *it = Gear_Item(item);
    if (!p || !it) return false;
    return it->starter || ((p->owned[item / 8] >> (item % 8)) & 1u);
}

bool Profile_Give(Profile *p, int item) {
    if (!p || !Gear_Item(item)) return false;
    bool had = Profile_Owns(p, item);
    SetBit(p->owned, item);
    return !had;
}

bool Profile_Wear(Profile *p, int kid, int item) {
    const GearItem *it = Gear_Item(item);
    if (!p || !it || !Profile_Owns(p, item)) return false;
    if (it->slot == GEAR_JERSEY) {
        p->jerseyStyle = (uint8_t)item;
        return true;
    }
    if (kid < 0 || kid >= TEAM_SIZE) return false;
    if (it->slot == GEAR_TOQUE) p->toqueStyle[kid] = (uint8_t)item;
    else if (it->slot == GEAR_SCARF) p->scarf[kid] = (uint8_t)item;
    else if (it->slot == GEAR_STICK) p->stick[kid] = (uint8_t)item;
    else return false;
    return true;
}

int Profile_Wearing(const Profile *p, int kid, int slot) {
    if (slot < 0 || slot >= GEAR_SLOTS) return -1;
    if (!p || (slot != GEAR_JERSEY && (kid < 0 || kid >= TEAM_SIZE))) return Gear_Starter(slot);
    int item = slot == GEAR_JERSEY ? p->jerseyStyle : slot == GEAR_TOQUE ? p->toqueStyle[kid] : slot == GEAR_SCARF ? p->scarf[kid] : p->stick[kid];
    const GearItem *it = Gear_Item(item);
    return it && it->slot == slot ? item : Gear_Starter(slot); /* a struct filled in by hand still draws */
}

void Profile_Apply(const Profile *p) {
    if (!p) {
        Team_SetCrew(NULL);
        return;
    }
    char crew[PROFILE_CREW_LEN], kids[TEAM_SIZE][PROFILE_NAME_LEN], goalie[PROFILE_NAME_LEN];
    NameOr(p->crew, sizeof(p->crew), crew, sizeof(crew), kCrewName);
    for (int k = 0; k < TEAM_SIZE; k++) NameOr(p->kid[k], sizeof(p->kid[k]), kids[k], sizeof(kids[k]), kKidName[k]);
    NameOr(p->goalie, sizeof(p->goalie), goalie, sizeof(goalie), kGoalieName);
    const CrewColour *j = Profile_Colour(p->jersey), *t = Profile_Colour(p->trim), *q = Profile_Colour(p->toque);
    TeamStyle look;
    memset(&look, 0, sizeof(look));
    look.name = crew;
    look.jersey = (TeamRGB){j->r, j->g, j->b};
    look.trim = (TeamRGB){t->r, t->g, t->b};
    look.toque = (TeamRGB){q->r, q->g, q->b};
    for (int k = 0; k < TEAM_SIZE; k++) {
        look.kids[k] = kids[k];
        look.traits[k] = TRAIT_NONE; /* looks only: the locker room never changes how anyone plays */
    }
    look.goalie = goalie;
    look.goalieStyle = GOALIE_BUTTERFLY;
    Team_SetCrew(&look); /* it copies the names */
}

/* ------------------------------------------------------------ the file */

static bool DataPath(const char *file, char *out, size_t size, bool make) {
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
    int n = snprintf(out, size, "%s/%s", dir, file);
    return n > 0 && (size_t)n < size;
}

/* One line, without its line break; a line too long for buf is skipped whole. */
static bool ReadLine(FILE *f, char *buf, int size) {
    for (;;) {
        /* found by looking for the line break itself, not by strlen: a stray
         * NUL byte in a damaged file would make a whole line look too long,
         * and skipping its "rest" would eat the next line */
        memset(buf, ' ', (size_t)size);
        if (!fgets(buf, size, f)) return false;
        if (memchr(buf, '\n', (size_t)size - 1) || feof(f)) {
            buf[strcspn(buf, "\r\n")] = '\0';
            return true;
        }
        int c;
        while ((c = fgetc(f)) != EOF && c != '\n') {}
    }
}

/* A whole number and nothing else: false (and *out untouched) otherwise. */
static bool ParseLong(const char *v, long *out) {
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v) return false;
    while (*end == ' ' || *end == '\t') end++;
    if (*end) return false;
    *out = n;
    return true;
}

static int Clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }
static uint8_t WrapColour(long v) { return (uint8_t)(((v % CREW_COLOURS) + CREW_COLOURS) % CREW_COLOURS); }

/* "kid2" and the like: the key's stem and a place 0..TEAM_SIZE-1. */
static bool KeyPlace(const char *key, const char *stem, int *place) {
    size_t n = strlen(stem);
    if (strncmp(key, stem, n) != 0 || key[n] < '0' || key[n] >= '0' + TEAM_SIZE || key[n + 1]) return false;
    *place = key[n] - '0';
    return true;
}

static int Hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

bool Profile_Save(const Profile *p) {
    if (!p) return false;
    char path[700];
    if (!DataPath("crew.txt", path, sizeof(path), true)) return false;
    FILE *f = SafeFile_Open(path);
    if (!f) return false;
    char name[PROFILE_CREW_LEN];
    fprintf(f, "# Pond Kings: your crew, as the locker room has it\nversion=1\n");
    NameOr(p->crew, sizeof(p->crew), name, sizeof(name), kCrewName);
    fprintf(f, "crew=%s\n", name);
    for (int k = 0; k < TEAM_SIZE; k++) {
        NameOr(p->kid[k], sizeof(p->kid[k]), name, PROFILE_NAME_LEN, kKidName[k]);
        fprintf(f, "kid%d=%s\nnumber%d=%d\n", k, name, k, Clampi(p->number[k], 0, 99));
    }
    NameOr(p->goalie, sizeof(p->goalie), name, PROFILE_NAME_LEN, kGoalieName);
    fprintf(f, "goalie=%s\ngoalienumber=%d\n", name, Clampi(p->goalieNumber, 0, 99));
    fprintf(f, "jersey=%d\ntrim=%d\ntoque=%d\n", WrapColour(p->jersey), WrapColour(p->trim), WrapColour(p->toque));
    fprintf(f, "jerseystyle=%d\n", Profile_Wearing(p, 0, GEAR_JERSEY));
    for (int k = 0; k < TEAM_SIZE; k++)
        fprintf(f, "toquestyle%d=%d\nscarf%d=%d\nstick%d=%d\n", k, Profile_Wearing(p, k, GEAR_TOQUE), k, Profile_Wearing(p, k, GEAR_SCARF), k,
                Profile_Wearing(p, k, GEAR_STICK));
    fprintf(f, "owned=");
    for (int b = 0; b < GEAR_BYTES; b++) fprintf(f, "%02x", p->owned[b]);
    fprintf(f, "\n");
    return SafeFile_Close(f);
}

/* What's worn must be owned and in its own slot; anything else is the starter. */
static uint8_t Worn(const Profile *p, long item, int slot) {
    const GearItem *it = item >= 0 && item < GEAR_COUNT ? Gear_Item((int)item) : NULL;
    return (uint8_t)(it && it->slot == slot && Profile_Owns(p, (int)item) ? item : Gear_Starter(slot));
}

bool Profile_Load(Profile *p) {
    Profile_Default(p); /* a crew.txt from the three-a-side days has no kid3 or kid4: those places keep these */
    char path[700];
    if (!DataPath("crew.txt", path, sizeof(path), false)) return false;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    /* gear is checked once everything (owned included) has been read */
    long jersey = GEAR_JERSEY_PLAIN, toque[TEAM_SIZE], scarf[TEAM_SIZE], stick[TEAM_SIZE];
    for (int k = 0; k < TEAM_SIZE; k++) {
        toque[k] = GEAR_TOQUE_CLASSIC;
        scarf[k] = GEAR_SCARF_CLASSIC;
        stick[k] = GEAR_STICK_WOOD;
    }
    char line[256];
    bool any = false;
    while (ReadLine(f, line, sizeof(line))) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        long n = 0;
        bool num = ParseLong(v, &n);
        int place;
        any = true;
        if (!strcmp(k, "crew")) NameOr(v, SIZE_MAX, p->crew, sizeof(p->crew), kCrewName);
        else if (KeyPlace(k, "kid", &place)) NameOr(v, SIZE_MAX, p->kid[place], sizeof(p->kid[place]), kKidName[place]);
        else if (!strcmp(k, "goalie")) NameOr(v, SIZE_MAX, p->goalie, sizeof(p->goalie), kGoalieName);
        else if (!strcmp(k, "owned")) {
            uint8_t owned[GEAR_BYTES] = {0};
            for (int b = 0; b < GEAR_BYTES; b++) {
                int hi = Hex(v[2 * b]), lo = hi < 0 ? -1 : Hex(v[2 * b + 1]);
                if (hi < 0 || lo < 0) break;
                owned[b] = (uint8_t)(hi << 4 | lo);
            }
            memcpy(p->owned, owned, sizeof(owned));
        } else if (!num) continue; /* the rest are numbers: a bad one keeps its default */
        else if (KeyPlace(k, "number", &place)) p->number[place] = (uint8_t)Clampi(n, 0, 99);
        else if (!strcmp(k, "goalienumber")) p->goalieNumber = (uint8_t)Clampi(n, 0, 99);
        else if (!strcmp(k, "jersey")) p->jersey = WrapColour(n);
        else if (!strcmp(k, "trim")) p->trim = WrapColour(n);
        else if (!strcmp(k, "toque")) p->toque = WrapColour(n);
        else if (!strcmp(k, "jerseystyle")) jersey = n;
        else if (KeyPlace(k, "toquestyle", &place)) toque[place] = n;
        else if (KeyPlace(k, "scarf", &place)) scarf[place] = n;
        else if (KeyPlace(k, "stick", &place)) stick[place] = n;
    }
    fclose(f);
    /* only items that exist, and the starters always */
    for (int i = GEAR_COUNT; i < GEAR_BYTES * 8; i++) p->owned[i / 8] = (uint8_t)(p->owned[i / 8] & ~(1u << (i % 8)));
    for (int i = 0; i < GEAR_COUNT; i++) if (Gear_Item(i)->starter) SetBit(p->owned, i);
    p->jerseyStyle = Worn(p, jersey, GEAR_JERSEY);
    for (int k = 0; k < TEAM_SIZE; k++) {
        p->toqueStyle[k] = Worn(p, toque[k], GEAR_TOQUE);
        p->scarf[k] = Worn(p, scarf[k], GEAR_SCARF);
        p->stick[k] = Worn(p, stick[k], GEAR_STICK);
    }
    return any;
}
