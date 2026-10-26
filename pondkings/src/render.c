#include "render.h"
#include "teams.h"
#include "rlgl.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ the view */

#define POND_CX 480.0f
#define POND_CY 392.0f
#define Y_SQUASH 0.72f /* the three-quarter view: the far bank is higher up the screen */

Vector2 Render_ToScreen(V2 p) { return (Vector2){POND_CX + Fx_ToFloat(p.x), POND_CY + Fx_ToFloat(p.y) * Y_SQUASH}; }

/* The frame is drawn sCanvas times finer than the logical 960 x 640
 * (Render_SetCanvasScale). Drawing calls take logical coordinates and the
 * frame's transform scales them; a scissor rectangle doesn't go through the
 * transform, so it's scaled here. Only for the frame itself, not for the
 * logical-size textures baked inside this file. */
static int sCanvas = 1;
void Render_SetCanvasScale(int factor) { sCanvas = factor < 1 ? 1 : factor; }
static void FrameScissor(int x, int y, int w, int h) { BeginScissorMode(x * sCanvas, y * sCanvas, w * sCanvas, h * sCanvas); }
static Vector2 WorldF(float x, float y) { return (Vector2){POND_CX + x, POND_CY + y * Y_SQUASH}; }

/* ------------------------------------------------------------ palette */

static const Color kNight = {10, 14, 38, 255};
static const Color kSkyLow = {34, 42, 92, 255};
static const Color kSnow = {226, 234, 248, 255};
static const Color kSnowShade = {170, 186, 220, 255};
static const Color kIce = {178, 214, 238, 255};
static const Color kIceDeep = {140, 186, 222, 255};
static const Color kInk = {16, 18, 34, 255};
static const Color kGold = {250, 206, 84, 255};
static const Color kWarm = {255, 196, 110, 255};
/* indoors */
static const Color kRinkIce = {228, 237, 246, 255};
static const Color kArenaIce = {241, 246, 252, 255};
static const Color kLineRed = {212, 46, 56, 255};
static const Color kLineBlue = {46, 98, 212, 255};
static const Color kCrease = {124, 182, 244, 255};
static const Color kBoard = {244, 243, 236, 255};
static const Color kKick = {242, 198, 46, 255};
static const Color kPaper = {250, 240, 220, 255};
static const Color kAmber = {255, 182, 64, 255};

static const Color kPlayers[MAX_PLAYERS] = {{238, 72, 72, 255}, {72, 150, 250, 255}, {84, 214, 120, 255}, {250, 210, 60, 255}};

Color Render_PlayerColor(int slot) { return kPlayers[(slot >= 0 && slot < MAX_PLAYERS) ? slot : 0]; }
static Color RGB(TeamRGB c) { return (Color){c.r, c.g, c.b, 255}; }
Color Render_TeamColor(int side, int rivals) { return RGB(Team_ForSide(side, rivals)->jersey); }

/* A team's colour for light and lettering against the night (the GOAL!
 * banner, the arena's ribbon and spotlights): its jersey, unless that's too
 * dark to read (a black or navy crew, an away kit), then its trim, or the
 * jersey lightened. */
static float Lightness(Color c) { /* about how bright it looks (a gamma of 2): maroon is dark, red isn't */
    float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
    return 0.2126f * r * r + 0.7152f * g * g + 0.0722f * b * b;
}
static Color TeamGlow(int side, int rivals) {
    const TeamStyle *t = Team_ForSide(side, rivals);
    Color j = RGB(t->jersey), tr = RGB(t->trim);
    if (Lightness(j) >= 0.10f) return j;
    if (Lightness(tr) >= 0.25f) return tr;
    return (Color){(unsigned char)(j.r + (255 - j.r) * 0.55f), (unsigned char)(j.g + (255 - j.g) * 0.55f), (unsigned char)(j.b + (255 - j.b) * 0.55f), 255};
}
Color Render_TeamGlow(int side, int rivals) { return TeamGlow(side, rivals); }

/* ------------------------------------------------------------ small helpers */

static float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static float Smooth(float e0, float e1, float v) {
    float t = Clamp01((v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
static Color Shade(Color c, float k) {
    return (Color){(unsigned char)fminf(c.r * k, 255.0f), (unsigned char)fminf(c.g * k, 255.0f), (unsigned char)fminf(c.b * k, 255.0f), c.a};
}
static Color Alpha(Color c, float a) {
    c.a = (unsigned char)(Clamp01(a) * 255.0f);
    return c;
}
/* DrawTriangle wants its corners anticlockwise on screen and culls the other
 * way round; these take them either way. */
static void Tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
    float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross < 0.0f) DrawTriangle(a, b, c, col);
    else if (cross > 0.0f) DrawTriangle(a, c, b, col);
}
static void Quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color col) {
    Tri(a, b, c, col);
    Tri(a, c, d, col);
}

/* ------------------------------------------------------------ text */

void Render_Text(const char *text, int x, int y, int size, Color c) {
    DrawText(text, x + size / 10, y + size / 10, size, (Color){0, 0, 0, (unsigned char)(c.a * 0.55f)});
    DrawText(text, x, y, size, c);
}
int Render_TextWidth(const char *text, int size) { return MeasureText(text, size); }
void Render_TextCentred(const char *text, int cx, int y, int size, Color c) { Render_Text(text, cx - MeasureText(text, size) / 2, y, size, c); }

/* A dark band behind a line of text, so it reads over the busy skyline. */
static void Backing(int cx, int y, int w, int h) {
    DrawRectangle(cx - w / 2, y, w, h, (Color){8, 12, 34, 150});
}

/* Big banner text with a heavy outline. */
static void BannerText(const char *text, int cx, int y, int size, Color c) {
    int w = MeasureText(text, size), x = cx - w / 2, o = size / 15 + 2;
    for (int dx = -o; dx <= o; dx += o)
        for (int dy = -o; dy <= o; dy += o) DrawText(text, x + dx, y + dy, size, kInk);
    DrawText(text, x, y, size, c);
}

/* ------------------------------------------------------------ render-only randomness */

static uint32_t sSeed = 0x2468ace1u;
static float Rand01(void) { sSeed = sSeed * 1664525u + 1013904223u; return (float)(sSeed >> 8) / 16777216.0f; }
static float RandRange(float a, float b) { return a + (b - a) * Rand01(); }

/* The indoor scenery has a stream of its own, so the pond's scenery (made
 * first, in the same order as always) and its effects never change. */
static uint32_t sVenueSeed = 0x51ed2701u;
static float VRand(void) { sVenueSeed = sVenueSeed * 1664525u + 1013904223u; return (float)(sVenueSeed >> 8) / 16777216.0f; }
static float VRange(float a, float b) { return a + (b - a) * VRand(); }
static int VPick(int n) {
    int k = (int)(VRand() * (float)n);
    return k < n ? k : n - 1;
}
/* Sparkle worked out at draw time: the same input gives the same answer and
 * spends nothing from either stream. */
static uint32_t Hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* ------------------------------------------------------------ scenery, made once */

#define STAR_N 80
#define HOUSE_N 9
#define TREE_N 26
#define SPECK_N 320
#define FLAKE_N 180
#define BULB_N 18

typedef struct { float x, y, phase; } Star;
typedef struct { float x, w, h, roof; int windows; bool lit[6]; bool chimney; } House;
typedef struct { float x, y, h; } Tree;
typedef struct { float x, y, vy, phase, size; } Flake;

static Star sStars[STAR_N];
static House sHouses[HOUSE_N];
static Tree sTrees[TREE_N];
static Vector2 sSpecks[SPECK_N];
static Flake sFlakes[FLAKE_N];
/* The clock the animations run on, in seconds: a double, so after hours of
 * play the waves and flickers don't slow down or freeze (each one takes its
 * sine or remainder in double before narrowing to a float). */
static double sTime = 0.0;
/* The menus are a still picture of the pond: while sStill is set the
 * backdrop's clock stands at one moment, so nothing twinkles or waves. */
static bool sStill = false;
static double Now(void) { return sStill ? 11.0 : sTime; }

/* ------------------------------------------------------------ the shape of the ice */

/* Every venue's ice is a rounded rectangle (g->ice); its outlines are worked
 * out once per shape and kept. */
#define CORNER_STEPS 12
#define OUTLINE_N (4 * (CORNER_STEPS + 1))

typedef struct {
    float hl, hw, r;
    int n;                   /* points; 0 until made */
    Vector2 ice[OUTLINE_N];  /* the edge of the ice */
    Vector2 bank[OUTLINE_N]; /* the pond's snowbank: its top */
    Vector2 lip[OUTLINE_N];  /* and its shadowed lip */
    Vector2 rail[OUTLINE_N]; /* the rinks' boards: their outer edge */
    Vector2 nrm[OUTLINE_N];  /* outward, in world terms */
} Shape;

/* the rounded rectangle, grown by `grow` world units, as screen points
 * going round anticlockwise on screen (what DrawTriangleFan wants) */
static int Outline(Vector2 *out, Vector2 *nrm, float hl, float hw, float r0, float grow) {
    float r = r0 + grow;
    float cx = hl - r0, cy = hw - r0;
    const float corners[4][3] = {{cx, -cy, 0.0f}, {-cx, -cy, -90.0f}, {-cx, cy, -180.0f}, {cx, cy, -270.0f}};
    int n = 0;
    for (int c = 0; c < 4; c++) {
        for (int k = 0; k <= CORNER_STEPS; k++) {
            float a = (corners[c][2] - 90.0f * (float)k / 12.0f) * DEG2RAD;
            if (nrm) nrm[n] = (Vector2){cosf(a), sinf(a)};
            out[n++] = WorldF(corners[c][0] + cosf(a) * r, corners[c][1] + sinf(a) * r);
        }
    }
    return n;
}

static Shape sShapes[3];
static int sShapeNext = 0;

static const Shape *ShapeOf(const Ice *ice) {
    float hl = Fx_ToFloat(ice->hl), hw = Fx_ToFloat(ice->hw), r = Fx_ToFloat(ice->r);
    for (int i = 0; i < 3; i++) {
        const Shape *s = &sShapes[i];
        if (s->n > 0 && s->hl == hl && s->hw == hw && s->r == r) return s;
    }
    Shape *s = &sShapes[sShapeNext];
    sShapeNext = (sShapeNext + 1) % 3;
    s->hl = hl;
    s->hw = hw;
    s->r = r;
    s->n = Outline(s->ice, s->nrm, hl, hw, r, 0.0f);
    Outline(s->bank, NULL, hl, hw, r, 30.0f);
    Outline(s->lip, NULL, hl, hw, r, 9.0f);
    Outline(s->rail, NULL, hl, hw, r, 8.0f);
    return s;
}

static Ice IceOf(int venue) {
    Ice ice;
    Game_IceFor(venue, TWIST_NONE, &ice);
    return ice;
}

/* How far the ice reaches across (world y) at a given x... */
static float HalfWidthAt(const Shape *s, float x) {
    float d = fabsf(x) - (s->hl - s->r);
    if (d <= 0.0f) return s->hw;
    if (d >= s->r) return 0.0f;
    return (s->hw - s->r) + sqrtf(s->r * s->r - d * d);
}
/* ...and along (world x) at a given y. */
static float HalfLengthAt(const Shape *s, float y) {
    float d = fabsf(y) - (s->hw - s->r);
    if (d <= 0.0f) return s->hl;
    if (d >= s->r) return 0.0f;
    return (s->hl - s->r) + sqrtf(s->r * s->r - d * d);
}

static void FillOutline(const Vector2 *pts, int n, Color c) {
    Vector2 fan[OUTLINE_N + 2];
    fan[0] = WorldF(0, 0);
    for (int i = 0; i < n; i++) fan[i + 1] = pts[i];
    fan[n + 1] = pts[0];
    DrawTriangleFan(fan, n + 2, c);
}

/* ------------------------------------------------------------ state kept between frames */

static RenderTexture2D sMarks;
static bool sMarksReady = false, sClearMarks = true;
static Texture2D sScan; /* the replay's scanlines: one dark row in three */
static bool sScanReady = false;
static RenderTexture2D sBowl; /* the arena's stands as they stand still, drawn once */
static bool sBowlReady = false;
static TeamRGB sBowlCrew[3];  /* the crew whose banner is in it: colours and letter (the locker room can change them) */
static char sBowlLetter;
static void BowlStill(void);

typedef struct { Vector2 a, b; float w; Color c; } Mark;
#define MARK_MAX 128
static Mark sPending[MARK_MAX];
static int sPendingN = 0;
static Vector2 sLastFeet[SKATERS];
static bool sHaveLast[SKATERS];
static float sStride[SKATERS];
#define TRAIL_SHORT 6
#define TRAIL_LONG 14 /* a slapshot's */
static Vector2 sPuckTrail[TRAIL_LONG];
static int sTrailN = 0, sTrailMax = TRAIL_SHORT;
static float sBreakSnow = 0.0f;
static int sLastPhase = -1;
/* indoors */
static float sHype = 0.0f;  /* 1 just after a goal on a rink, fading: the crowd and the lights go wild */
static int sHypeTeam = 0;
static Vector2 sRattleAt;   /* where the puck last rattled the boards */
static float sRattleT = 0.0f;
static float sFresh = 0.0f; /* the gloss of new ice after a resurfacing, fading */
static bool sSoSaved = false; /* this shootout try: the goalie got something on it */
/* in goal: this shot went in, or was poked off the shooter's stick */
static bool sSoGoal = false, sSoPoked = false;
/* the drills */
static float sBootFlash = 0.0f; /* the slalom's "+2.0", just after a boot went over */
static float sGoFlash = 0.0f;   /* "GO!" staying up a moment after Ready */
static float sOverT = 0.0f;     /* seconds since it ended (the rules stop counting at PH_OVER) */
static int sLastRack = -1;      /* the cans' rack last seen: a new one shines as it goes up */
static int sLastWin = -1;       /* the faceoff drill: ticks after the drop of the last one won (the rules reset theirs) */
#define POP_MAX 6
typedef struct { char text[40]; Vector2 at; float life, max; Color c; int size; } Pop;
static Pop sPops[POP_MAX];      /* a drill's pop-ups ("+125", "Gate 3") */

/* ------------------------------------------------------------ indoor scenery, made once */

/* The arena's crowd: rows round the bowl worked out from the arena's ice,
 * shirts merged into runs of one colour, heads drawn one by one so they can
 * bob. */
#define CROWD_ROWS 11
#define FAN_MAX 1700
#define SHIRT_MAX FAN_MAX
enum { FAN_BOB = 1, FAN_ARMS = 2 };
typedef struct { float x, y, phase; uint8_t size, flags; Color head, shirt; } Fan;
typedef struct { float x, y, w, h; Color c; } Shirt;
static Fan sFans[FAN_MAX];
static int sFanN = 0;
static Shirt sShirts[SHIRT_MAX];
static int sShirtN = 0;
static float sRowY[CROWD_ROWS], sRowH[CROWD_ROWS]; /* each row of the far stands: its foot, its height */

/* The town rink's parents on the bleachers. */
#define PARENT_MAX 18
typedef struct { float x, phase; int row; uint8_t hat, waves, cup; Color coat, scarf, cap, skin; } Parent;
static Parent sParents[PARENT_MAX];
static int sParentN = 0;
static const float kBenchY[3] = {216.0f, 196.0f, 176.0f};

/* The WIND twist's drifting snow. */
#define STREAK_N 28
typedef struct { float x, y, len, speed; } Streak;
static Streak sStreaks[STREAK_N];

#define NCOLORS(a) ((int)(sizeof(a) / sizeof((a)[0])))
static const Color kFanShirts[] = {
    {196, 44, 52, 255},   {196, 44, 52, 255},  {196, 44, 52, 255},   {244, 240, 232, 255}, {30, 40, 84, 255},  {110, 112, 124, 255},
    {28, 28, 34, 255},    {236, 186, 40, 255}, {58, 146, 84, 255},   {150, 208, 240, 255}, {238, 128, 40, 255}, {128, 78, 188, 255},
};
static const Color kSkins[] = {{244, 204, 170, 255}, {226, 178, 140, 255}, {198, 144, 104, 255}, {150, 100, 70, 255}, {110, 72, 50, 255}};
static const Color kHats[] = {{214, 50, 56, 255}, {40, 96, 200, 255}, {240, 200, 60, 255}, {60, 150, 90, 255}, {236, 236, 240, 255}, {120, 70, 170, 255}};
static const Color kHair[] = {{40, 30, 26, 255}, {90, 60, 36, 255}, {200, 160, 90, 255}, {150, 70, 40, 255}};

static void MakeCrowd(void) {
    Ice ice = IceOf(VENUE_ARENA);
    float hl = Fx_ToFloat(ice.hl), hw = Fx_ToFloat(ice.hw), r = Fx_ToFloat(ice.r);
    float farEdge = WorldF(0, -hw).y;
    float y = 210.0f;
    sFanN = sShirtN = 0;
    for (int k = 0; k < CROWD_ROWS; k++) {
        float step = 14.0f - 0.45f * (float)k; /* the rows close up toward the back */
        float grow = 22.0f + 10.0f * (float)k;
        float lift = farEdge - grow * Y_SQUASH - y;
        float light = 0.95f - 0.05f * (float)k; /* and sit further in the dark */
        float spacing = 11.0f - 0.25f * (float)k;
        int size = k < 3 ? 5 : (k < 7 ? 4 : 3);
        float shirtW = (float)size + 3.0f, shirtH = (float)size + 2.0f;
        sRowY[k] = y;
        sRowH[k] = step;
        Vector2 pts[OUTLINE_N], nrm[OUTLINE_N];
        int n = Outline(pts, nrm, hl, hw, r, grow);
        float carry = spacing * 0.5f;
        int blockLeft = 0, last = -1;
        Color shirt = kFanShirts[0];
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            Vector2 a = {pts[i].x, pts[i].y - lift}, b = {pts[j].x, pts[j].y - lift};
            float ny = 0.5f * (nrm[i].y + nrm[j].y);
            float len = hypotf(b.x - a.x, b.y - a.y);
            float d = carry;
            for (; d < len; d += spacing) {
                float t = d / len;
                float x = a.x + (b.x - a.x) * t, yb = a.y + (b.y - a.y) * t;
                if (ny > 0.5f || x < -4.0f || x > SCREEN_W + 4.0f) { last = -1; continue; } /* not the near side */
                if (x > 238.0f && x < 722.0f && yb < 92.0f) { last = -1; continue; }        /* behind the big screen */
                if (ny < -0.98f && fmodf(x + 30.0f, 180.0f) < 8.0f) { last = -1; continue; } /* stairs */
                if (VRand() < 0.04f) { last = -1; continue; }                                  /* an empty seat */
                if (blockLeft <= 0) {
                    shirt = kFanShirts[VPick(NCOLORS(kFanShirts))];
                    blockLeft = 2 + VPick(5);
                }
                blockLeft--;
                if (sFanN >= FAN_MAX) break;
                Fan *f = &sFans[sFanN++];
                float h = VRand();
                Color head = h < 0.62f ? kSkins[VPick(NCOLORS(kSkins))] : (h < 0.85f ? kHats[VPick(NCOLORS(kHats))] : kHair[VPick(NCOLORS(kHair))]);
                f->x = x;
                f->y = yb - shirtH - (float)size + 1.0f;
                f->size = (uint8_t)size;
                f->head = Shade(head, light);
                f->shirt = Shade(shirt, light);
                f->phase = VRange(0.0f, 6.2832f);
                f->flags = (uint8_t)((VRand() < 0.35f ? FAN_BOB : 0) | (VRand() < 0.3f ? FAN_ARMS : 0));
                /* neighbours along a row in the same colour share one run of shirt */
                Shirt *prev = last >= 0 ? &sShirts[last] : NULL;
                float sx = x - shirtW * 0.5f, sy = yb - shirtH;
                if (prev && fabsf(prev->y - sy) < 1.5f && prev->c.r == f->shirt.r && prev->c.g == f->shirt.g && prev->c.b == f->shirt.b &&
                    sx < prev->x + prev->w + 3.0f && sx + shirtW > prev->x - 3.0f) {
                    float x0 = fminf(prev->x, sx), x1 = fmaxf(prev->x + prev->w, sx + shirtW);
                    prev->x = x0;
                    prev->w = x1 - x0;
                } else if (sShirtN < SHIRT_MAX) {
                    sShirts[sShirtN] = (Shirt){sx, sy, shirtW, shirtH, f->shirt};
                    last = sShirtN++;
                }
            }
            carry = d - len;
        }
        y -= step;
    }
}

static void MakeParents(void) {
    static const Color kCoats[] = {{70, 110, 170, 255}, {170, 60, 50, 255}, {60, 120, 80, 255}, {200, 150, 60, 255},
                                   {90, 70, 130, 255},  {60, 64, 76, 255},  {150, 90, 60, 255}};
    sParentN = 0;
    for (int row = 0; row < 3; row++) {
        int count = 4 + VPick(3);
        float slot = 740.0f / (float)count;
        for (int k = 0; k < count && sParentN < PARENT_MAX; k++) {
            Parent *p = &sParents[sParentN++];
            p->x = 118.0f + slot * ((float)k + VRange(0.2f, 0.8f));
            p->row = row;
            p->phase = VRange(0.0f, 6.2832f);
            p->hat = (uint8_t)VPick(3); /* a toque, a cap, or none */
            p->waves = VRand() < 0.35f;
            p->cup = !p->waves && VRand() < 0.4f;
            p->coat = kCoats[VPick(NCOLORS(kCoats))];
            p->scarf = kHats[VPick(NCOLORS(kHats))];
            p->cap = VRand() < 0.6f ? kHats[VPick(NCOLORS(kHats))] : kHair[VPick(NCOLORS(kHair))];
            p->skin = kSkins[VPick(NCOLORS(kSkins))];
        }
    }
}

static void BowlCrewSeen(void) {
    const TeamStyle *c = Team_Crew();
    sBowlCrew[0] = c->jersey;
    sBowlCrew[1] = c->trim;
    sBowlCrew[2] = c->toque;
    sBowlLetter = c->name ? c->name[0] : 0;
}

void Render_Init(void) {
    sSeed = 0x13572468u;
    for (int i = 0; i < STAR_N; i++) sStars[i] = (Star){RandRange(0, SCREEN_W), RandRange(4, 200), RandRange(0, 6.28f)};
    float x = -20.0f;
    for (int i = 0; i < HOUSE_N; i++) {
        House *h = &sHouses[i];
        h->w = RandRange(48, 86);
        h->h = RandRange(26, 46);
        h->roof = RandRange(14, 26);
        h->x = x + RandRange(30, 70);
        x = h->x + h->w;
        if (x > 400 && x < 560) x += 140; /* leave the middle of the skyline to the trees */
        h->windows = 1 + (int)RandRange(1, 4);
        for (int k = 0; k < 6; k++) h->lit[k] = Rand01() < 0.7f;
        h->chimney = Rand01() < 0.6f;
    }
    for (int i = 0; i < TREE_N; i++) sTrees[i] = (Tree){RandRange(-10, SCREEN_W + 10), RandRange(212, 230), RandRange(34, 70)};
    for (int i = 0; i < SPECK_N; i++) {
        float a = RandRange(-400, 400), b = RandRange(-195, 195);
        sSpecks[i] = WorldF(a, b);
    }
    for (int i = 0; i < FLAKE_N; i++) sFlakes[i] = (Flake){RandRange(0, SCREEN_W), RandRange(0, SCREEN_H), RandRange(18, 48), RandRange(0, 6.28f), RandRange(1, 2.6f)};
    sMarks = LoadRenderTexture(SCREEN_W, SCREEN_H);
    sMarksReady = sMarks.id != 0;
    sClearMarks = true;
    /* indoors */
    sVenueSeed = 0x51ed2701u;
    MakeCrowd();
    MakeParents();
    for (int i = 0; i < STREAK_N; i++) sStreaks[i] = (Streak){VRange(0, SCREEN_W), VRange(200, 600), VRange(14, 36), VRange(220, 380)};
    Image scan = GenImageColor(1, 3, (Color){0, 0, 0, 0});
    ImageDrawPixel(&scan, 0, 0, (Color){0, 0, 0, 84});
    sScan = LoadTextureFromImage(scan);
    UnloadImage(scan);
    sScanReady = sScan.id != 0;
    if (sScanReady) SetTextureWrap(sScan, TEXTURE_WRAP_REPEAT);
    sBowl = LoadRenderTexture(SCREEN_W, SCREEN_H);
    sBowlReady = sBowl.id != 0;
    if (sBowlReady) {
        BeginTextureMode(sBowl);
        ClearBackground((Color){14, 16, 30, 255});
        BowlStill();
        EndTextureMode();
        BowlCrewSeen();
    }
}

/* Has the crew changed colours or name since its banner went up in the bowl? */
static bool BowlStale(void) {
    const TeamStyle *c = Team_Crew();
    TeamRGB now[3] = {c->jersey, c->trim, c->toque};
    for (int k = 0; k < 3; k++)
        if (now[k].r != sBowlCrew[k].r || now[k].g != sBowlCrew[k].g || now[k].b != sBowlCrew[k].b) return true;
    return (c->name ? c->name[0] : 0) != sBowlLetter;
}

void Render_Shutdown(void) {
    if (sMarksReady) UnloadRenderTexture(sMarks);
    sMarksReady = false;
    if (sScanReady) UnloadTexture(sScan);
    sScanReady = false;
    if (sBowlReady) UnloadRenderTexture(sBowl);
    sBowlReady = false;
}

/* ------------------------------------------------------------ effects */

typedef enum { PK_SNOW, PK_BREATH, PK_STAR, PK_CONFETTI, PK_SMOKE, PK_FLASH, PK_CRACK } PartKind;
typedef struct { Vector2 p, v; float life, max, size; Color c; uint8_t kind; } Part;
#define PART_MAX 700
static Part sParts[PART_MAX];

static void Spawn(PartKind kind, Vector2 p, Vector2 v, float life, float size, Color c) {
    for (int i = 0; i < PART_MAX; i++) {
        if (sParts[i].life > 0.0f) continue;
        sParts[i] = (Part){p, v, life, life, size, c, (uint8_t)kind};
        return;
    }
}

static void Burst(Vector2 at, int n, float speed, Color c, PartKind kind, float life) {
    for (int i = 0; i < n; i++) {
        float a = RandRange(0, 6.2832f), s = RandRange(speed * 0.3f, speed);
        Spawn(kind, at, (Vector2){cosf(a) * s, sinf(a) * s * 0.6f - RandRange(10, 40)}, RandRange(life * 0.6f, life), RandRange(1.0f, 2.4f), c);
    }
}

void Render_NewGame(void) {
    memset(sParts, 0, sizeof(sParts));
    memset(sHaveLast, 0, sizeof(sHaveLast));
    sPendingN = 0;
    sTrailN = 0;
    sTrailMax = TRAIL_SHORT;
    sClearMarks = true;
    sLastPhase = -1;
    sHype = 0.0f;
    sRattleT = 0.0f;
    sFresh = 0.0f;
    sSoSaved = false;
    sSoGoal = sSoPoked = false;
    sBootFlash = sGoFlash = sOverT = 0.0f;
    sLastRack = sLastWin = -1;
    memset(sPops, 0, sizeof(sPops));
}

/* A drill's pop-up at a spot on screen. One that would land on another
 * just made there goes above it (below, it would sit on the player's tag). */
static void SpawnPop(const char *text, Vector2 at, Color c) {
    int slot = 0;
    for (int i = 0; i < POP_MAX; i++) {
        const Pop *p = &sPops[i];
        if (p->life > 0.0f && p->max - p->life < 0.3f && fabsf(p->at.x - at.x) < 60.0f && fabsf(p->at.y - at.y) < 22.0f) at.y = p->at.y - 24.0f;
    }
    for (int i = 0; i < POP_MAX; i++) {
        if (sPops[i].life <= 0.0f) { slot = i; break; }
        if (sPops[i].life < sPops[slot].life) slot = i;
    }
    Pop *p = &sPops[slot];
    snprintf(p->text, sizeof(p->text), "%s", text);
    p->at = at;
    p->life = p->max = 1.3f;
    p->c = c;
    p->size = 20;
}

static Vector2 HeadOf(Vector2 feet) { return (Vector2){feet.x, feet.y - 37.0f}; }

/* The wind's way on screen, as a unit vector. */
static Vector2 WindDir(const Game *g) {
    if (!g || V2_IsZero(g->wind)) return (Vector2){1.0f, 0.0f};
    float x = Fx_ToFloat(g->wind.x), y = Fx_ToFloat(g->wind.y) * Y_SQUASH, l = sqrtf(x * x + y * y);
    return l > 0.0f ? (Vector2){x / l, y / l} : (Vector2){1.0f, 0.0f};
}

/* ------------------------------------------------------------ the resurfacing run */

/* On the rinks the break brings out a machine: in along the far third of
 * the ice, round behind the right-hand net and back along the near third,
 * at a crawl. Where it is follows from the break's phaseTicks alone. */
#define MACH_SPEED 5.5f /* world units a tick */

/* where it is; d: which way it faces on screen (+1 right), squeezed toward 0
 * in the turn; hx, hy: its heading on the ice */
typedef struct { float x, y, d, hx, hy; } MachPose;

/* how far behind the machine its wet cloth drags */
static float MachBack(int venue) { return venue == VENUE_ARENA ? 70.0f : 91.0f; }

static void MachPath(const Shape *s, float *R, float *x0, float *xt) {
    *R = s->hw * 2.0f / 3.0f;
    *x0 = -(s->hl + 60.0f);
    *xt = s->hl - *R - 34.0f;
}

static MachPose MachineAt(const Shape *s, int ticks) {
    float R, x0, xt;
    MachPath(s, &R, &x0, &xt);
    float dist = (float)ticks * MACH_SPEED, la = xt - x0, lb = PI * R;
    if (dist < la) return (MachPose){x0 + dist, -R, 1.0f, 1.0f, 0.0f};
    if (dist < la + lb) {
        float a = -PI / 2.0f + (dist - la) / R;
        float d = -sinf(a), hx = d, hy = cosf(a);
        if (fabsf(d) < 0.42f) d = d < 0.0f ? -0.42f : 0.42f;
        return (MachPose){xt + R * cosf(a), R * sinf(a), d, hx, hy};
    }
    return (MachPose){xt - (dist - la - lb), R, -1.0f, -1.0f, 0.0f};
}

static Rectangle ScreenRect(float wx0, float wy0, float wx1, float wy1) {
    Vector2 a = WorldF(fminf(wx0, wx1), fminf(wy0, wy1)), b = WorldF(fmaxf(wx0, wx1), fmaxf(wy0, wy1));
    float x0 = fmaxf(a.x, 0.0f), y0 = fmaxf(a.y, 0.0f), x1 = fminf(b.x, (float)SCREEN_W), y1 = fminf(b.y, (float)SCREEN_H);
    return (Rectangle){x0, y0, fmaxf(x1 - x0, 0.0f), fmaxf(y1 - y0, 0.0f)};
}

/* The ice the run has covered so far (up to its cloth), as up to three
 * screen rectangles. Their outer sides lie off the ice. */
static int FreshRects(const Shape *s, int ticks, float back, Rectangle out[3]) {
    float R, x0, xt;
    MachPath(s, &R, &x0, &xt);
    float dist = (float)ticks * MACH_SPEED, la = xt - x0, lb = PI * R;
    MachPose m = MachineAt(s, ticks);
    int n = 0;
    out[n++] = ScreenRect(x0, -s->hw - 20.0f, dist < la ? fmaxf(m.x - back, x0) : xt, -R * 0.5f);
    if (dist > la) out[n++] = ScreenRect(xt, -s->hw - 20.0f, s->hl + 20.0f, dist < la + lb ? m.y : s->hw + 20.0f);
    if (dist > la + lb) out[n++] = ScreenRect(fminf(m.x + back, xt), R * 0.5f, xt, s->hw + 20.0f);
    return n;
}

/* The rinks' own effects: the crack of a shot, the boards, a save, the crowd. */
static void RinkEvents(const Game *g, Vector2 pk) {
    uint32_t ev = g->events;
    if (ev & EV_SHOT) {
        Vector2 at = pk;
        for (int i = 0; i < SKATERS; i++)
            if (g->sk[i].flags & SKF_SHOT) at = Render_ToScreen(Game_StickPoint(&g->sk[i]));
        bool slap = (ev & (EV_SLAPSHOT | EV_ONE_TIMER)) != 0; /* on a rink a one-timer is a slapshot off the pass */
        Spawn(PK_FLASH, at, (Vector2){0, 0}, slap ? 0.26f : 0.14f, slap ? 9.0f : 4.0f, (Color){255, 255, 255, 230});
        if (slap) Spawn(PK_CRACK, at, (Vector2){0, 0}, 0.32f, 18.0f, (Color){255, 248, 214, 255});
        Burst(at, slap ? 12 : 4, slap ? 130.0f : 70.0f, kSnow, PK_SNOW, slap ? 0.5f : 0.3f);
    }
    if (ev & EV_BOARDS) {
        Spawn(PK_FLASH, pk, (Vector2){0, 0}, 0.2f, 6.0f, (Color){255, 255, 255, 220});
        for (int k = 0; k < 4; k++) Spawn(PK_SNOW, pk, (Vector2){RandRange(-60, 60), RandRange(-80, -20)}, 0.3f, 1.4f, (Color){255, 255, 255, 230});
        sRattleAt = pk;
        sRattleT = 0.3f;
    }
    if (ev & EV_SAVE) {
        int t = 0;
        if (g->gk[1].present && (!g->gk[0].present || V2_Len2(V2_Sub(g->gk[1].pos, g->puck.pos)) < V2_Len2(V2_Sub(g->gk[0].pos, g->puck.pos)))) t = 1;
        Vector2 at = Render_ToScreen(g->gk[t].pos);
        float out = t == 0 ? 1.0f : -1.0f;
        for (int k = 0; k < 16; k++) {
            Color c = k % 3 ? kSnow : (Color){190, 220, 250, 255};
            Spawn(PK_SNOW, (Vector2){at.x + RandRange(-9, 9), at.y - RandRange(0, 6)}, (Vector2){out * RandRange(20, 150), RandRange(-120, -20)},
                  RandRange(0.35f, 0.7f), RandRange(1.2f, 2.6f), c);
        }
        if (g->setup.mode == MODE_SHOOTOUT) sSoSaved = true;
    }
    if (ev & EV_GOAL) {
        sHype = 1.0f;
        sHypeTeam = g->lastGoalTeam >= 0 ? g->lastGoalTeam : 0;
    }
    if (g->phase == PH_SO_READY) sSoSaved = false;
}

static void DrillEvents(const Game *g);
static bool Keeper(const Game *g);

static void KeeperEvents(const Game *g) {
    if (g->phase == PH_SO_READY) sSoGoal = sSoPoked = false;
    if (g->events & EV_GOAL) sSoGoal = true;
    if (g->events & EV_POKE) sSoPoked = true;
}

/* What a tick's events and skater flags set off. Online, a tick stepped
 * again after a correction comes here too, with only what's new in it
 * (Render_OnLateEvents). */
static void TickEffects(const Game *g) {
    bool pond = g->setup.venue == VENUE_POND;
    for (int i = 0; i < SKATERS; i++) {
        const Skater *s = &g->sk[i];
        if (s->benched) continue;
        Vector2 f = Render_ToScreen(s->pos);
        if (s->flags & SKF_STOPPED) {
            for (int k = 0; k < 3; k++)
                Spawn(PK_SNOW, (Vector2){f.x + RandRange(-5, 5), f.y}, (Vector2){RandRange(-70, 70), RandRange(-70, -20)}, RandRange(0.25f, 0.5f), RandRange(1.2f, 2.4f), kSnow);
        }
        if (s->flags & SKF_HIT) {
            Burst(HeadOf(f), 10, 90, kSnow, PK_SNOW, 0.6f);
            for (int k = 0; k < 4; k++) Spawn(PK_STAR, HeadOf(f), (Vector2){RandRange(-40, 40), RandRange(-60, -20)}, 0.7f, 2.0f, kGold);
        }
    }
    Vector2 pk = Render_ToScreen(g->puck.pos);
    if ((g->events & EV_SLAPSHOT) || (!pond && (g->events & EV_ONE_TIMER))) sTrailMax = TRAIL_LONG;
    uint32_t ev = g->events;
    if (ev & (EV_BANK | EV_DIG_OUT)) Burst(pk, ev & EV_BANK ? 16 : 8, 110, kSnow, PK_SNOW, 0.7f);
    if (ev & EV_BANK_SOFT) Burst(pk, 4, 50, kSnow, PK_SNOW, 0.4f);
    if (ev & EV_GOAL) {
        Burst(pk, 30, 160, kSnow, PK_SNOW, 0.9f);
        Color tc = g->lastGoalTeam >= 0 ? (Color){255, 255, 255, 255} : kGold;
        int confetti = Keeper(g) ? 0 : 40; /* in goal, a goal is one against you: no confetti */
        for (int k = 0; k < confetti; k++) {
            Color c = k % 3 == 0 ? kGold : k % 3 == 1 ? tc : (Color){255, 120, 120, 255};
            Spawn(PK_CONFETTI, (Vector2){pk.x + RandRange(-20, 20), pk.y - 30}, (Vector2){RandRange(-120, 120), RandRange(-220, -80)}, RandRange(1.0f, 1.8f), RandRange(1.5f, 3.0f), c);
        }
    }
    if (!pond) RinkEvents(g, pk);
    if (g->setup.mode == MODE_DRILL) DrillEvents(g);
    if (Keeper(g)) KeeperEvents(g);
    if (ev & EV_BREAK_DONE) {
        sClearMarks = true;
        if (!pond) sFresh = 1.0f;
    }
}

void Render_OnStep(const Game *g) {
    bool pond = g->setup.venue == VENUE_POND;
    for (int i = 0; i < SKATERS; i++) {
        const Skater *s = &g->sk[i];
        if (s->benched) { sHaveLast[i] = false; continue; }
        Vector2 f = Render_ToScreen(s->pos);
        float speed = Fx_ToFloat(V2_Len(s->vel));
        if (sHaveLast[i] && speed > 0.6f && sPendingN < MARK_MAX) {
            Color c;
            if (pond) c = (s->flags & SKF_STOPPED) ? (Color){255, 255, 255, 70} : (Color){236, 244, 252, 34};
            else c = (s->flags & SKF_STOPPED) ? (Color){168, 190, 222, 96} : (Color){150, 172, 206, 44}; /* scratches on white ice */
            sPending[sPendingN++] = (Mark){sLastFeet[i], f, (s->flags & SKF_STOPPED) ? 3.0f : 1.4f, c};
        }
        sLastFeet[i] = f;
        sHaveLast[i] = true;
        sStride[i] += speed * 0.22f;
        if ((g->tick + (uint32_t)i * 13u) % 80u == 0u)
            Spawn(PK_BREATH, (Vector2){f.x + Fx_ToFloat(s->face.x) * 6.0f, f.y - 33.0f}, (Vector2){Fx_ToFloat(s->face.x) * 8.0f + RandRange(-3, 3), -10.0f}, 1.2f, 2.2f, (Color){255, 255, 255, 150});
    }
    Vector2 pk = Render_ToScreen(g->puck.pos);
    if (V2_Len2(g->puck.vel) > (int64_t)FX_INT(5) * FX_INT(5) && g->puck.carrier < 0) {
        if (sTrailN < sTrailMax) sTrailN++;
        for (int k = sTrailN - 1; k > 0; k--) sPuckTrail[k] = sPuckTrail[k - 1];
        sPuckTrail[0] = pk;
    } else if (sTrailN > 0) {
        sTrailN--;
    }
    if (sTrailN == 0) sTrailMax = TRAIL_SHORT;
    TickEffects(g);
    if (g->phase == PH_BREAK && sLastPhase != PH_BREAK) sBreakSnow = Fx_ToFloat(g->snow);
    sLastPhase = g->phase;
}

void Render_OnLateEvents(const Game *g) { TickEffects(g); }

void Render_Prepare(const Game *g, float dt) {
    sTime += dt;
    if (sBowlReady && BowlStale()) {
        /* outside any frame (as the skate marks are), so the bowl can be drawn into again */
        BeginTextureMode(sBowl);
        ClearBackground((Color){14, 16, 30, 255});
        BowlStill();
        EndTextureMode();
        BowlCrewSeen();
    }
    for (int i = 0; i < PART_MAX; i++) {
        Part *p = &sParts[i];
        if (p->life <= 0.0f) continue;
        p->life -= dt;
        p->p.x += p->v.x * dt;
        p->p.y += p->v.y * dt;
        if (p->kind == PK_SNOW || p->kind == PK_CONFETTI || p->kind == PK_STAR) p->v.y += 260.0f * dt;
        if (p->kind == PK_CONFETTI) p->v.x *= 1.0f - 1.5f * dt;
        if (p->kind == PK_BREATH || p->kind == PK_SMOKE) p->size += dt * 3.0f;
    }
    /* chimney smoke, out on the pond */
    if (!g || g->setup.venue == VENUE_POND) {
        for (int i = 0; i < HOUSE_N; i++) {
            House *h = &sHouses[i];
            if (!h->chimney || Rand01() > dt * 2.5f) continue;
            Spawn(PK_SMOKE, (Vector2){h->x + h->w * 0.75f, 228.0f - h->h - h->roof + 4}, (Vector2){RandRange(4, 10), -12.0f}, 3.0f, 3.0f, (Color){120, 130, 170, 90});
        }
    }
    float heavy = g ? Fx_ToFloat(g->snow) : 0.3f;
    bool windy = g && !V2_IsZero(g->wind), blizzard = g && g->setup.twist == TWIST_BLIZZARD;
    Vector2 wd = WindDir(g);
    for (int i = 0; i < FLAKE_N; i++) {
        Flake *f = &sFlakes[i];
        f->y += f->vy * dt * (0.8f + heavy);
        if (blizzard) f->y += f->vy * dt * 0.6f * (0.8f + heavy);
        f->x += (float)sin(sTime * 0.9f + f->phase) * 12.0f * dt;
        if (windy) {
            f->x += wd.x * 60.0f * dt;
            if (f->x < -4.0f) f->x += SCREEN_W + 8.0f;
            else if (f->x > SCREEN_W + 4.0f) f->x -= SCREEN_W + 8.0f;
        }
        if (f->y > SCREEN_H + 4) { f->y = -4; f->x = RandRange(0, SCREEN_W); }
    }
    if (sHype > 0.0f) sHype = fmaxf(0.0f, sHype - dt / 7.0f);
    for (int i = 0; i < POP_MAX; i++)
        if (sPops[i].life > 0.0f) sPops[i].life -= dt;
    if (sBootFlash > 0.0f) sBootFlash = fmaxf(0.0f, sBootFlash - dt);
    if (sGoFlash > 0.0f) sGoFlash = fmaxf(0.0f, sGoFlash - dt);
    sOverT = g && g->phase == PH_OVER ? sOverT + dt : 0.0f;
    if (sRattleT > 0.0f) sRattleT -= dt;
    if (sFresh > 0.0f) sFresh = fmaxf(0.0f, sFresh - dt / 3.0f);
    if (windy) {
        for (int i = 0; i < STREAK_N; i++) {
            Streak *s = &sStreaks[i];
            s->x += wd.x * s->speed * dt;
            s->y += wd.y * s->speed * dt;
            if (s->x < -40.0f) s->x += SCREEN_W + 80.0f;
            else if (s->x > SCREEN_W + 40.0f) s->x -= SCREEN_W + 80.0f;
            if (s->y < 200.0f) s->y += 400.0f;
            else if (s->y > 600.0f) s->y -= 400.0f;
        }
    }
    if (!sMarksReady) return;
    if (sClearMarks) {
        BeginTextureMode(sMarks);
        ClearBackground((Color){0, 0, 0, 0});
        EndTextureMode();
        sClearMarks = false;
        sPendingN = 0;
    }
    if (sPendingN > 0) {
        /* blended into a clear texture the usual way, a mark's colour would be
         * stored times its alpha and the alpha squared: too dark when drawn. So
         * the colour goes in premultiplied, the alpha as plain coverage, and the
         * texture is drawn premultiplied (MarksOnIce). */
        BeginTextureMode(sMarks);
        rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE);
        for (int i = 0; i < sPendingN; i++) DrawLineEx(sPending[i].a, sPending[i].b, sPending[i].w, sPending[i].c);
        EndBlendMode();
        EndTextureMode();
        sPendingN = 0;
    }
    /* the resurfacing leaves no skate marks where it has been */
    if (g && g->ice.boards && g->phase == PH_BREAK) {
        const Shape *s = ShapeOf(&g->ice);
        Rectangle r[3];
        int n = FreshRects(s, g->phaseTicks, MachBack(g->setup.venue), r);
        BeginTextureMode(sMarks);
        for (int i = 0; i < n; i++) {
            if (r[i].width < 1.0f || r[i].height < 1.0f) continue;
            BeginScissorMode((int)r[i].x, (int)r[i].y, (int)r[i].width + 1, (int)r[i].height + 1);
            ClearBackground((Color){0, 0, 0, 0});
            EndScissorMode();
        }
        EndTextureMode();
    }
}

static void DrawParts(bool behindPond) {
    for (int i = 0; i < PART_MAX; i++) {
        Part *p = &sParts[i];
        if (p->life <= 0.0f) continue;
        if ((p->kind == PK_SMOKE) != behindPond) continue;
        float k = p->life / p->max;
        Color c = p->c;
        c.a = (unsigned char)(c.a * (k < 0.5f ? k * 2.0f : 1.0f));
        if (p->kind == PK_STAR) DrawPoly(p->p, 4, p->size + 1, (float)fmod(sTime * 200.0, 360.0), c);
        else if (p->kind == PK_CONFETTI) DrawRectangleV(p->p, (Vector2){p->size * 1.6f, p->size}, c);
        else if (p->kind == PK_FLASH) {
            c.a = (unsigned char)(p->c.a * k);
            DrawCircleV(p->p, p->size * (1.0f + (1.0f - k) * 1.6f), c);
        } else if (p->kind == PK_CRACK) {
            float r0 = p->size * (0.3f + (1.0f - k) * 0.5f), r1 = p->size * (0.75f + (1.0f - k) * 0.6f);
            for (int s = 0; s < 8; s++) {
                float a = (float)s * 0.785f + 0.2f;
                DrawLineEx((Vector2){p->p.x + cosf(a) * r0, p->p.y + sinf(a) * r0 * Y_SQUASH}, (Vector2){p->p.x + cosf(a) * r1, p->p.y + sinf(a) * r1 * Y_SQUASH}, 2.0f, c);
            }
        } else DrawCircleV(p->p, p->size, c);
    }
}

/* ------------------------------------------------------------ the pond: backdrop */

static void Sky(void) {
    DrawRectangleGradientV(0, 0, SCREEN_W, 240, kNight, kSkyLow);
    for (int i = 0; i < STAR_N; i++) {
        float tw = 0.55f + 0.45f * (float)sin(Now() * 1.7f + sStars[i].phase);
        DrawRectangle((int)sStars[i].x, (int)sStars[i].y, 2, 2, (Color){230, 236, 255, (unsigned char)(200 * tw)});
    }
    /* northern lights: two slow curtains (slow enough for reduced flashing) */
    {
        for (int band = 0; band < 2; band++) {
            Color c = band == 0 ? (Color){80, 240, 170, 46} : (Color){150, 110, 240, 34};
            for (int x = 0; x < SCREEN_W; x += 4) {
                float fx = (float)x;
                float top = 30.0f + band * 26.0f + 26.0f * (float)sin(fx * 0.007 + Now() * 0.25 + band) + 12.0f * (float)sin(fx * 0.019 - Now() * 0.4);
                float h = 70.0f + 30.0f * (float)sin(fx * 0.011 + Now() * 0.33 + band * 2.0);
                DrawRectangleGradientV(x, (int)top, 4, (int)h, c, (Color){c.r, c.g, c.b, 0});
            }
        }
    }
}

static void Town(void) {
    /* far hills */
    for (int x = 0; x < SCREEN_W; x += 8) {
        float y = 196.0f + 10.0f * sinf((float)x * 0.012f) + 6.0f * sinf((float)x * 0.031f + 1.0f);
        DrawRectangle(x, (int)y, 8, 240 - (int)y, (Color){28, 34, 70, 255});
    }
    for (int i = 0; i < HOUSE_N; i++) {
        House *h = &sHouses[i];
        float base = 232.0f;
        Color wall = {22, 26, 54, 255};
        DrawRectangle((int)h->x, (int)(base - h->h), (int)h->w, (int)h->h, wall);
        DrawTriangle((Vector2){h->x - 4, base - h->h}, (Vector2){h->x + h->w + 4, base - h->h}, (Vector2){h->x + h->w / 2, base - h->h - h->roof}, (Color){18, 20, 44, 255});
        /* snow on the roof */
        DrawTriangle((Vector2){h->x + h->w * 0.18f, base - h->h - h->roof * 0.64f}, (Vector2){h->x + h->w * 0.82f, base - h->h - h->roof * 0.64f},
                     (Vector2){h->x + h->w / 2, base - h->h - h->roof}, (Color){200, 210, 236, 255});
        if (h->chimney) DrawRectangle((int)(h->x + h->w * 0.7f), (int)(base - h->h - h->roof + 2), 6, (int)(h->roof * 0.6f), wall);
        for (int k = 0; k < h->windows; k++) {
            float wx = h->x + 8 + k * (h->w - 16) / (float)(h->windows > 1 ? h->windows - 1 : 1) - (h->windows == 1 ? -h->w / 2 + 14 : 0);
            Color win = h->lit[k] ? kWarm : (Color){40, 46, 80, 255};
            if (h->lit[k] && (float)sin(Now() * 0.3f + h->x + k) > 0.97f) win = (Color){255, 150, 90, 255};
            DrawRectangle((int)wx, (int)(base - h->h + 8), 7, 8, win);
            if (h->lit[k]) DrawRectangle((int)wx - 2, (int)(base - h->h + 6), 11, 12, (Color){255, 200, 120, 26});
        }
    }
    for (int i = 0; i < TREE_N; i++) {
        Tree *t = &sTrees[i];
        Color c = {14, 34, 40, 255};
        for (int k = 0; k < 3; k++) {
            float w = t->h * (0.42f - 0.1f * k), top = t->y - t->h + k * t->h * 0.22f;
            DrawTriangle((Vector2){t->x - w, top + t->h * 0.5f}, (Vector2){t->x + w, top + t->h * 0.5f}, (Vector2){t->x, top}, c);
            DrawTriangle((Vector2){t->x - w * 0.5f, top + t->h * 0.2f}, (Vector2){t->x + w * 0.5f, top + t->h * 0.2f}, (Vector2){t->x, top}, (Color){210, 222, 244, 255});
        }
    }
}

/* The snowfield, and the bank piled round the pond: bright on top, with a
 * shadowed lip where it drops to the ice (deeper on the far side, which
 * faces us). */
static void Snowfield(const Shape *s) {
    DrawRectangleGradientV(0, 226, SCREEN_W, SCREEN_H - 226, (Color){190, 202, 234, 255}, kSnow);
    FillOutline(s->bank, s->n, (Color){244, 248, 255, 255});
    for (int i = 0; i < s->n; i++) {
        Vector2 a = s->bank[i], b = s->bank[(i + 1) % s->n];
        DrawLineEx(a, b, 3, (Color){206, 218, 242, 255});
    }
    FillOutline(s->lip, s->n, kSnowShade);
    for (int i = 0; i < s->n; i++) {
        /* little drifts along the top of the bank */
        Vector2 p = s->bank[i], q = s->lip[i];
        Vector2 m = {(p.x * 2 + q.x) / 3, (p.y * 2 + q.y) / 3};
        DrawCircleV(m, 5.0f + (float)((i * 7) % 4), (Color){252, 253, 255, 255});
    }
}

/* the string of bulbs along the far bank */
static const Color kBulbs[4] = {{255, 90, 90, 255}, {255, 210, 90, 255}, {120, 230, 140, 255}, {110, 170, 255, 255}};
static void StringLights(void) {
    Vector2 a = WorldF(-330, -238), b = WorldF(330, -238);
    DrawLineEx((Vector2){a.x, a.y - 40}, a, 2, (Color){60, 50, 40, 255});
    DrawLineEx((Vector2){b.x, b.y - 40}, b, 2, (Color){60, 50, 40, 255});
    Vector2 prev = {a.x, a.y - 40};
    for (int i = 0; i <= BULB_N; i++) {
        float t = (float)i / BULB_N;
        Vector2 p = {a.x + (b.x - a.x) * t, a.y - 40 + sinf(t * PI) * 16.0f};
        DrawLineEx(prev, p, 1, (Color){40, 34, 30, 255});
        prev = p;
        if (i == 0 || i == BULB_N) continue;
        Color c = kBulbs[i % 4];
        float glow = 0.6f + 0.4f * (float)sin(Now() * 2.0f + i * 1.3f);
        DrawCircleV((Vector2){p.x, p.y + 4}, 7, (Color){c.r, c.g, c.b, (unsigned char)(40 * glow)});
        DrawCircleV((Vector2){p.x, p.y + 4}, 2.4f, c);
    }
}

/* The skate marks baked so far (premultiplied: see Render_Prepare). */
static void MarksOnIce(void) {
    if (!sMarksReady) return;
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
    DrawTextureRec(sMarks.texture, (Rectangle){0, 0, (float)SCREEN_W, -(float)SCREEN_H}, (Vector2){0, 0}, WHITE);
    EndBlendMode();
}

static void PondIce(const Game *g, const Shape *s) {
    FillOutline(s->ice, s->n, kIce);
    /* a darker, older-ice band near the edges and a few cracks */
    for (int i = 0; i < s->n; i++) DrawLineEx(s->ice[i], s->ice[(i + 1) % s->n], 3, kIceDeep);
    Color crack = {150, 190, 220, 160};
    DrawLineEx(WorldF(-120, -60), WorldF(-60, -40), 1, crack);
    DrawLineEx(WorldF(-60, -40), WorldF(-30, -70), 1, crack);
    DrawLineEx(WorldF(140, 80), WorldF(210, 60), 1, crack);
    DrawLineEx(WorldF(210, 60), WorldF(250, 95), 1, crack);
    if (g) MarksOnIce();
    float snow = g ? Fx_ToFloat(g->snow) : 0.0f;
    if (g && g->phase == PH_BREAK) snow = sBreakSnow;
    if (snow > 0.01f) {
        float clearedTo = -1e9f;
        if (g && g->phase == PH_BREAK) clearedTo = WorldF(-440.0f + 880.0f * (float)g->phaseTicks / 220.0f, 0).x;
        if (clearedTo < SCREEN_W) {
            FrameScissor((int)fmaxf(0.0f, clearedTo), 0, SCREEN_W, SCREEN_H);
            Color dust = {248, 250, 255, (unsigned char)(snow * 120.0f)};
            FillOutline(s->ice, s->n, dust);
            int n = (int)(snow * SPECK_N);
            for (int i = 0; i < n; i++) DrawRectangleV(sSpecks[i], (Vector2){2, 2}, (Color){255, 255, 255, 200});
            EndScissorMode();
        }
    }
}

/* The falling snow over the pond, more of it the more there's lying. */
static void Snowfall(float heavy) {
    for (int i = 0; i < FLAKE_N; i++) {
        if (i > (int)(FLAKE_N * (0.45f + 0.55f * heavy))) break;
        DrawRectangleV((Vector2){sFlakes[i].x, sFlakes[i].y}, (Vector2){sFlakes[i].size, sFlakes[i].size}, (Color){255, 255, 255, 210});
    }
}

void Render_Backdrop(bool withPond) {
    Ice ice = IceOf(VENUE_POND);
    const Shape *s = ShapeOf(&ice);
    Sky();
    DrawParts(true);
    Town();
    Snowfield(s);
    StringLights();
    if (withPond) PondIce(NULL, s);
    Snowfall(0.3f); /* as much as Render_Prepare moves with no game */
}


/* ------------------------------------------------------------ the town rink */

static const float kLampX[4] = {150.0f, 370.0f, 590.0f, 810.0f};
#define LAMP_Y 100.0f

static void LampShades(void) {
    Color enamel = {44, 86, 64, 255};
    for (int i = 0; i < 4; i++) {
        float x = kLampX[i];
        DrawLineEx((Vector2){x, 53}, (Vector2){x, LAMP_Y - 9}, 1, (Color){30, 22, 18, 255});
        Quad((Vector2){x - 5, LAMP_Y - 10}, (Vector2){x + 5, LAMP_Y - 10}, (Vector2){x + 14, LAMP_Y}, (Vector2){x - 14, LAMP_Y}, enamel);
        DrawRectangle((int)x - 14, (int)LAMP_Y, 28, 2, (Color){30, 62, 46, 255});
        DrawCircle((int)x, (int)LAMP_Y + 3, 16, (Color){255, 220, 150, 36});
        DrawCircle((int)x, (int)LAMP_Y + 2, 4, (Color){255, 238, 190, 255});
    }
}

/* the warm light the lamps throw down on the ice (none of it spills past the ends) */
static void LampLight(const Shape *s) {
    int x0 = (int)WorldF(-s->hl, 0).x;
    FrameScissor(x0, 0, (int)(2.0f * s->hl), SCREEN_H);
    for (int i = 0; i < 4; i++) {
        float x = kLampX[i];
        Quad((Vector2){x - 12, LAMP_Y + 2}, (Vector2){x + 12, LAMP_Y + 2}, (Vector2){x + 100, 384}, (Vector2){x - 100, 384}, (Color){255, 214, 140, 13});
        DrawEllipse((int)x, 386, 112, 50, (Color){255, 222, 160, 18});
    }
    EndScissorMode();
}

/* A parent on the bleachers, smooth like the kids (the shapes are defined with them, further down). */
static void ParentShapes(const Parent *p, float x, float y, float cheer);
static void ParentSprite(const Parent *p, float yb, float cheer) { ParentShapes(p, p->x, yb, cheer); }

/* three rows of wooden benches behind the far boards, and the parents on them */
static void Bleachers(void) {
    for (int row = 2; row >= 0; row--) {
        float yb = kBenchY[row];
        DrawRectangle(96, (int)yb, 768, 22, row == 1 ? (Color){92, 62, 40, 255} : (Color){102, 70, 44, 255});
        DrawRectangle(96, (int)yb - 3, 768, 4, (Color){178, 126, 78, 255});
        DrawRectangle(96, (int)yb + 1, 768, 1, (Color){70, 46, 30, 255});
        for (int i = 0; i < sParentN; i++)
            if (sParents[i].row == row) ParentSprite(&sParents[i], yb - 2.0f, sHype);
    }
    DrawRectangle(90, 150, 7, 92, (Color){84, 56, 36, 255});
    DrawRectangle(863, 150, 7, 92, (Color){84, 56, 36, 255});
}

/* An old wooden barn of a rink: plank walls, a timber roof, a few lamps. */
static void RinkHall(void) {
    /* the far wall */
    DrawRectangleGradientV(0, 0, SCREEN_W, 250, (Color){62, 40, 28, 255}, (Color){128, 86, 54, 255});
    for (int x = 10; x < SCREEN_W; x += 26) DrawRectangle(x, 54, 2, 190, (Color){84, 56, 36, 130});
    /* the roof: rafters running back to the far wall, a tie beam across */
    DrawRectangleGradientV(0, 0, SCREEN_W, 46, (Color){24, 16, 14, 255}, (Color){50, 34, 24, 255});
    for (int k = 0; k < 4; k++) DrawRectangle(0, 5 + k * 10, SCREEN_W, 2, (Color){64, 44, 30, 255});
    for (int x = -60; x <= SCREEN_W + 60; x += 120) {
        float lean = ((float)x - 480.0f) * 0.08f;
        DrawLineEx((Vector2){(float)x, 0}, (Vector2){(float)x + lean, 46}, 5, (Color){72, 48, 32, 255});
    }
    DrawRectangle(0, 44, SCREEN_W, 9, (Color){88, 60, 38, 255});
    DrawRectangle(0, 44, SCREEN_W, 2, (Color){132, 94, 62, 255});
    DrawRectangle(0, 53, SCREEN_W, 2, (Color){38, 26, 18, 255});
    /* windows onto the snowy night */
    for (int w = 0; w < 2; w++) {
        int wx = w == 0 ? 22 : 898, wy = 98;
        DrawRectangle(wx - 4, wy - 4, 48, 42, (Color){72, 48, 30, 255});
        DrawRectangleGradientV(wx, wy, 40, 34, kNight, kSkyLow);
        for (int k = 0; k < 6; k++) {
            float fy = (float)fmod(sTime * (12.0f + (float)k * 3.0f) + (float)k * 9.0f, 33.0f);
            DrawRectangle(wx + 3 + (k * 7) % 35, wy + (int)fy, 2, 2, (Color){230, 236, 255, 220});
        }
        DrawRectangle(wx + 19, wy, 2, 34, (Color){72, 48, 30, 255});
        DrawRectangle(wx, wy + 16, 40, 2, (Color){72, 48, 30, 255});
        DrawRectangle(wx - 4, wy + 34, 48, 3, (Color){236, 240, 250, 255}); /* snow on the sill */
    }
    /* the posts, and painted signs either side of the middle (where the banners go) */
    DrawRectangle(76, 55, 10, 190, (Color){96, 64, 40, 255});
    DrawRectangle(874, 55, 10, 190, (Color){96, 64, 40, 255});
    DrawRectangle(186, 102, 150, 28, (Color){40, 72, 54, 255});
    DrawRectangleLines(186, 102, 150, 28, (Color){214, 190, 140, 255});
    Render_TextCentred("TOWN RINK", 261, 106, 20, (Color){238, 226, 196, 255});
    DrawRectangle(634, 103, 132, 26, (Color){238, 230, 212, 255});
    DrawRectangleLines(634, 103, 132, 26, (Color){150, 62, 50, 255});
    Render_TextCentred("HOT COCOA", 700, 106, 20, (Color){178, 52, 44, 255});
    /* pennants for every team in town */
    for (int k = 0; k < 24; k++) {
        float t0 = (float)k / 24.0f, t1 = (float)(k + 1) / 24.0f;
        float x0 = 96.0f + 768.0f * t0, x1 = 96.0f + 768.0f * t1;
        float y0 = 72.0f + sinf(t0 * PI) * 12.0f, y1 = 72.0f + sinf(t1 * PI) * 12.0f;
        DrawLineEx((Vector2){x0, y0}, (Vector2){x1, y1}, 1, (Color){48, 32, 22, 255});
        Color c = k % 6 == 0 ? RGB(Team_Crew()->jersey) : RGB(Team_Rival(k % 6 - 1)->jersey);
        Tri((Vector2){x0 + 3, y0 + 1}, (Vector2){x1 - 3, y1 + 1}, (Vector2){(x0 + x1) / 2, (y0 + y1) / 2 + 12}, c);
    }
    LampShades();
    /* the floor round the ice */
    DrawRectangle(0, 238, SCREEN_W, SCREEN_H - 238, (Color){46, 44, 50, 255});
    DrawRectangle(0, 560, SCREEN_W, 3, (Color){150, 40, 40, 255});
    Bleachers();
}

/* ------------------------------------------------------------ the arena */

/* the crowd's heads, which bob (their shirts are part of the stands, BowlStill) */
static void CrowdHeads(void) {
    bool wild = sHype > 0.05f;
    float rate = 3.0f + 10.0f * sHype, amp = 1.2f + 1.6f * sHype; /* livelier, but heads stay on their shoulders */
    for (int i = 0; i < sFanN; i++) {
        const Fan *f = &sFans[i];
        float dy = 0.0f;
        if (wild || (f->flags & FAN_BOB)) dy = -fabsf((float)sin(sTime * rate + f->phase)) * (wild ? amp : 1.2f);
        int x = (int)(f->x - (float)f->size * 0.5f), y = (int)(f->y + dy);
        if (sHype > 0.3f && (f->flags & FAN_ARMS)) DrawRectangle((i & 1) ? x + f->size : x - 1, y - 4, 1, 5, f->shirt);
        float r = (float)f->size * 0.55f;
        DrawCircleV((Vector2){f->x, f->y + dy + r}, r, f->head);
    }
    /* cameras flashing */
    int flashes = wild ? (int)(18.0f * sHype) + 2 : 1;
    uint32_t tick = (uint32_t)(sTime * 12.0f);
    for (int k = 0; k < flashes && sFanN > 0; k++) {
        uint32_t h = Hash(tick * 131u + (uint32_t)k * 7919u);
        if (!wild && (h & 7u) != 0u) continue;
        const Fan *f = &sFans[h % (uint32_t)sFanN];
        DrawRectangle((int)f->x - 1, (int)f->y - 1, 3, 3, (Color){255, 255, 255, 230});
        DrawRectangle((int)f->x - 3, (int)f->y, 7, 1, (Color){255, 255, 255, 140});
    }
}

/* an LED ribbon round the top of the stands */
static void Ribbon(float y, int rivals) {
    DrawRectangle(0, (int)y, SCREEN_W, 8, (Color){8, 10, 18, 255});
    Color a = TeamGlow(sHype > 0.05f ? sHypeTeam : 0, rivals), b = {240, 244, 255, 255}, off = {28, 36, 72, 255};
    for (int x = 2; x < SCREEN_W; x += 12) {
        float w = (float)sin((double)x * 0.035 - sTime * (2.0 + 6.0 * sHype));
        DrawRectangle(x, (int)y + 2, 10, 4, w > 0.2f ? a : (w < -0.6f ? b : off));
    }
}

static void TeamBanner(float x, float w, const TeamStyle *t) {
    float top = 8.0f, h = 50.0f;
    int cx = (int)(x + w / 2);
    DrawRectangle(cx, 0, 1, (int)top, (Color){60, 64, 84, 255});
    DrawRectangle((int)x, (int)top, (int)w, (int)h, RGB(t->jersey));
    DrawRectangle((int)x, (int)top + 4, (int)w, 3, RGB(t->trim));
    DrawRectangle((int)x, (int)(top + h) - 8, (int)w, 3, RGB(t->trim));
    Tri((Vector2){x, top + h}, (Vector2){x + w, top + h}, (Vector2){x + w / 2, top + h + 12}, RGB(t->jersey));
    DrawRectangle((int)(x + w) - 4, (int)top, 4, (int)h, (Color){0, 0, 0, 46});
    DrawCircle(cx, (int)(top + h / 2), 11, RGB(t->toque));
    char letter[2] = {t->name[0], 0};
    Render_TextCentred(letter, cx + 1, (int)(top + h / 2) - 9, 20, RGB(t->trim));
}

/* Everything in the arena's bowl that never moves: the walls, the tiers and
 * their stairs, the crowd's shirts, the roof with its light rigs and a
 * banner for every team. Drawn once into sBowl (or every frame without it). */
static void BowlStill(void) {
    DrawRectangleGradientV(0, 0, SCREEN_W, 250, (Color){4, 6, 14, 255}, (Color){20, 24, 48, 255});
    DrawRectangle(0, 250, SCREEN_W, SCREEN_H - 250, (Color){14, 16, 30, 255});
    for (int k = 0; k < CROWD_ROWS; k++)
        DrawRectangle(0, (int)(sRowY[k] - sRowH[k]), SCREEN_W, (int)sRowH[k] + 1, k % 2 ? (Color){24, 26, 50, 255} : (Color){30, 33, 60, 255});
    float top = sRowY[CROWD_ROWS - 1] - sRowH[CROWD_ROWS - 1];
    for (int x = 150; x < SCREEN_W; x += 180) {
        DrawRectangle(x, (int)top, 8, (int)(sRowY[0] - top), (Color){44, 48, 76, 255});
        for (int k = 0; k < CROWD_ROWS; k++) DrawRectangle(x, (int)sRowY[k] - 1, 8, 1, (Color){74, 80, 116, 255});
    }
    for (int i = 0; i < sShirtN; i++) {
        const Shirt *s = &sShirts[i];
        DrawRectangle((int)s->x, (int)s->y, (int)(s->w + 0.5f), (int)s->h, s->c);
    }
    DrawRectangle(0, 2, SCREEN_W, 2, (Color){34, 38, 56, 255});
    static const float kRigX[4] = {214.0f, 746.0f, 10.0f, 950.0f};
    static const float kRigY[4] = {2.0f, 2.0f, 62.0f, 62.0f};
    for (int i = 0; i < 4; i++) DrawRectangle((int)kRigX[i] - 7, (int)kRigY[i] - 2, 14, 8, (Color){40, 44, 60, 255});
    TeamBanner(26.0f, 44.0f, Team_Crew());
    for (int k = 0; k < RIVAL_COUNT; k++) {
        float x = k < 2 ? 86.0f + 60.0f * (float)k : 770.0f + 60.0f * (float)(k - 2);
        TeamBanner(x, 44.0f, Team_Rival(k));
    }
}

/* The big time: a dark bowl packed to the rafters. */
static void ArenaBowl(int rivals) {
    if (sBowlReady) DrawTextureRec(sBowl.texture, (Rectangle){0, 0, (float)SCREEN_W, -(float)SCREEN_H}, (Vector2){0, 0}, WHITE);
    else BowlStill();
    CrowdHeads();
    Ribbon(sRowY[CROWD_ROWS - 1] - sRowH[CROWD_ROWS - 1] - 9.0f, rivals);
}

/* spotlights sweeping the stands, and the ice after a goal */
static void Spotlights(int rivals) {
    static const Vector2 kSrc[4] = {{214.0f, 6.0f}, {746.0f, 6.0f}, {10.0f, 66.0f}, {950.0f, 66.0f}};
    bool wild = sHype > 0.05f;
    BeginBlendMode(BLEND_ADDITIVE);
    for (int i = 0; i < 4; i++) {
        if (!wild && i >= 2) continue;
        float speed = wild ? 1.4f + 1.2f * sHype : 0.3f;
        double ph = sTime * speed + (double)i * 1.9;
        float tx = 480.0f + (wild ? 360.0f : 400.0f) * (float)sin(ph);
        float ty = wild ? 392.0f + 100.0f * (float)sin(ph * 1.37 + (double)i) : 166.0f + 24.0f * (float)sin(ph * 0.71 + (double)i);
        Color c = wild ? ((i & 1) ? (Color){255, 255, 255, 255} : TeamGlow(sHypeTeam, rivals)) : (Color){255, 244, 222, 255};
        float rw = wild ? 46.0f : 36.0f;
        int a = wild ? (int)(40.0f * sHype) + 16 : 20;
        Tri(kSrc[i], (Vector2){tx - rw, ty}, (Vector2){tx + rw, ty}, (Color){c.r, c.g, c.b, (unsigned char)a});
        DrawEllipse((int)tx, (int)ty, rw, rw * 0.42f, (Color){c.r, c.g, c.b, (unsigned char)(a + 14)});
        DrawCircle((int)kSrc[i].x, (int)kSrc[i].y, 5, (Color){255, 250, 230, 200});
    }
    EndBlendMode();
}

/* the near stands: the backs of heads at the foot of the screen */
static void NearCrowd(void) {
    DrawRectangleGradientV(0, 562, SCREEN_W, 78, (Color){14, 16, 30, 255}, (Color){6, 7, 14, 255});
    bool wild = sHype > 0.05f;
    for (int row = 0; row < 2; row++) {
        float y = row == 0 ? 608.0f : 628.0f;
        Color c = row == 0 ? (Color){24, 26, 44, 255} : (Color){12, 13, 24, 255};
        for (int k = 0; k < 46; k++) {
            float x = (float)k * 22.0f + (row ? 11.0f : 0.0f) + (float)(Hash((uint32_t)(k * 3 + row)) % 7u);
            float bob = wild ? -fabsf((float)sin(sTime * 9.0f + (float)k * 1.3f + (float)row)) * 4.0f * sHype : 0.0f;
            DrawRectangle((int)x - 9, (int)(y + bob) + 6, 18, 16, c);
            DrawRectangle((int)x - 5, (int)(y + bob) - 5, 10, 12, c);
        }
    }
}

/* ------------------------------------------------------------ the rinks' ice */

static void Crease(float gx, float inward, float R, bool bright) {
    Vector2 c = WorldF(gx, 0.0f), prev = WorldF(gx, -R);
    Color fill = Alpha(kCrease, bright ? 0.5f : 0.32f), line = Alpha(kLineRed, bright ? 0.8f : 0.45f);
    for (int k = 1; k <= 16; k++) {
        float a = -PI / 2.0f + PI * (float)k / 16.0f;
        Vector2 p = WorldF(gx + inward * cosf(a) * R, sinf(a) * R);
        Tri(c, prev, p, fill);
        DrawLineEx(prev, p, 2.0f, line);
        prev = p;
    }
}

static void Ring(Vector2 c, float r, Color col) {
    DrawEllipseLines((int)c.x, (int)c.y, r, r * Y_SQUASH, col);
    DrawEllipseLines((int)c.x, (int)c.y, r - 1.0f, r * Y_SQUASH - 1.0f, col);
}

static void Dot(float x, float y, Color c) {
    Vector2 p = WorldF(x, y);
    DrawEllipse((int)p.x, (int)p.y, 5.0f, 3.6f, c);
}

/* Hockey markings under the ice: faint at the town rink, bright in the arena. */
static void Markings(const Ice *ice, const Shape *s, bool bright) {
    float a = bright ? 1.0f : 0.55f;
    float goalX = Fx_ToFloat(ice->goalX), NW = Fx_ToFloat(ice->netHalfW);
    Color red = Alpha(kLineRed, 0.85f * a), blue = Alpha(kLineBlue, 0.85f * a), thin = Alpha(kLineRed, 0.7f * a);
    float hw = s->hw - 1.0f, blueX = goalX * 0.36f, zoneX = goalX - 88.0f, dotY = s->hw * 0.45f;
    for (int side = -1; side <= 1; side += 2) {
        float sd = (float)side, gx = goalX * sd, w = HalfWidthAt(s, gx) - 1.0f;
        DrawLineEx(WorldF(gx, -w), WorldF(gx, w), 2.0f, thin);                      /* goal line */
        DrawLineEx(WorldF(blueX * sd, -hw), WorldF(blueX * sd, hw), 5.0f, blue);    /* blue line */
        Crease(gx, -sd, NW + 14.0f, bright);
        for (int t = -1; t <= 1; t += 2) {
            Ring(WorldF(zoneX * sd, dotY * (float)t), 46.0f, Alpha(kLineRed, 0.55f * a));
            Dot(zoneX * sd, dotY * (float)t, red);
            Dot((blueX - 24.0f) * sd, dotY * (float)t, red);
        }
    }
    DrawLineEx(WorldF(0, -hw), WorldF(0, hw), 6.0f, red); /* the centre line */
    Ring(WorldF(0, 0), 58.0f, blue);
    Dot(0.0f, 0.0f, blue);
}

/* Wet, glossy new ice inside a screen rectangle. */
static void FreshSheen(const Shape *s, Rectangle r, float k) {
    if (r.width < 1.0f || r.height < 1.0f || k <= 0.0f) return;
    FrameScissor((int)r.x, (int)r.y, (int)r.width + 1, (int)r.height + 1);
    FillOutline(s->ice, s->n, (Color){150, 190, 236, (unsigned char)(38.0f * k)});
    for (int i = 0; i < 16; i++) {
        float y = r.y + 5.0f + (r.height - 10.0f) * ((float)i + 0.5f) / 16.0f;
        float ext = HalfLengthAt(s, (y - POND_CY) / Y_SQUASH) - 10.0f;
        if (ext <= 0.0f) continue;
        float x0 = fmaxf(r.x + fmodf((float)i * 137.0f + 30.0f, fmaxf(r.width, 1.0f)), POND_CX - ext);
        float x1 = fminf(x0 + 30.0f + (float)((i * 53) % 90), POND_CX + ext);
        if (x1 > x0) DrawRectangle((int)x0, (int)y, (int)(x1 - x0), 1, (Color){255, 255, 255, (unsigned char)((i % 3 ? 120.0f : 190.0f) * k)});
    }
    EndScissorMode();
}

/* Behind the machine, across its whole lane and lying on the ice: a spray
 * pipe dripping water onto a wet towel, which leaves the new ice. */
static void Mat(const Game *g, const Shape *s) {
    MachPose m = MachineAt(s, g->phaseTicks);
    float back = MachBack(g->setup.venue), half = s->hw / 3.0f - 4.0f, thick = 6.0f;
    float px = -m.hy, py = m.hx, cx = m.x - m.hx * back, cy = m.y - m.hy * back;
    Vector2 a = WorldF(cx - m.hx * thick + px * half, cy - m.hy * thick + py * half);
    Vector2 b = WorldF(cx + m.hx * thick + px * half, cy + m.hy * thick + py * half);
    Vector2 c = WorldF(cx + m.hx * thick - px * half, cy + m.hy * thick - py * half);
    Vector2 d = WorldF(cx - m.hx * thick - px * half, cy - m.hy * thick - py * half);
    FrameScissor((int)WorldF(-s->hl, 0).x, 0, (int)(2.0f * s->hl), SCREEN_H);
    Quad(a, b, c, d, (Color){176, 204, 236, 150});          /* the towel */
    DrawLineEx(a, d, 2.0f, (Color){255, 255, 255, 220});      /* water left behind it */
    DrawLineEx(b, c, 2.0f, (Color){108, 116, 134, 255});      /* the spray pipe */
    for (int k = 0; k < 7; k++) {
        float t = ((float)k + 0.5f) / 7.0f, wob = (float)fmod(sTime * 5.0f + (float)k * 0.37f, 1.0f);
        Vector2 p = {b.x + (c.x - b.x) * t, b.y + (c.y - b.y) * t};
        DrawRectangle((int)(p.x - m.d * 3.0f * wob), (int)p.y + 1, 2, 2, (Color){150, 200, 255, (unsigned char)(220.0f * (1.0f - wob))});
    }
    EndScissorMode();
}

static void RinkIce(const Game *g, const Ice *ice, const Shape *s, int venue) {
    bool arena = venue == VENUE_ARENA;
    FillOutline(s->ice, s->n, arena ? kArenaIce : kRinkIce);
    Color edge = arena ? (Color){216, 226, 240, 255} : (Color){204, 216, 230, 255};
    for (int i = 0; i < s->n; i++) DrawLineEx(s->ice[i], s->ice[(i + 1) % s->n], 4, edge);
    Markings(ice, s, arena);
    if (!g) return;
    if (g) MarksOnIce();
    if (g->phase == PH_BREAK) {
        Rectangle r[3];
        int n = FreshRects(s, g->phaseTicks, MachBack(venue), r);
        for (int i = 0; i < n; i++) FreshSheen(s, r[i], 1.0f);
        Mat(g, s);
    } else if (sFresh > 0.0f) {
        FreshSheen(s, (Rectangle){0, 0, (float)SCREEN_W, (float)SCREEN_H}, sFresh);
    }
}

/* GLASS_ICE: clear, slick ice with the lights shining in it. */
static void GlassSheen(const Shape *s, int venue) {
    bool pond = venue == VENUE_POND;
    FillOutline(s->ice, s->n, pond ? (Color){80, 140, 220, 46} : (Color){130, 180, 240, 50});
    float inner = s->hl - s->r - 96.0f;
    for (int k = 0; k < 4; k++) {
        float cx = -inner + 2.0f * inner * ((float)k + 0.5f) / 4.0f + 24.0f * (float)sin(sTime * 0.25f + (float)k);
        static const float kWide[4] = {14.0f, 34.0f, 20.0f, 40.0f};
        float w = kWide[k], top = -(s->hw - 34.0f), bottom = s->hw - 34.0f;
        float glow = (k % 2 ? 0.08f : 0.12f) + 0.04f * (float)sin(sTime * 0.9f + (float)k * 1.7f);
        Quad(WorldF(cx - w + 60.0f, top), WorldF(cx + w + 60.0f, top), WorldF(cx + w - 60.0f, bottom), WorldF(cx - w - 60.0f, bottom), Alpha(WHITE, glow));
    }
    /* the lights above, mirrored in it */
    float farY = WorldF(0, -s->hw).y + 4.0f;
    if (pond) {
        Vector2 a = WorldF(-330, -238), b = WorldF(330, -238);
        for (int i = 1; i < BULB_N; i++) {
            float x = a.x + (b.x - a.x) * (float)i / BULB_N;
            DrawRectangleGradientV((int)x - 1, (int)farY, 3, 46, Alpha(kBulbs[i % 4], 0.5f), Alpha(kBulbs[i % 4], 0.0f));
        }
    } else {
        for (int i = 0; i < 4; i++) DrawRectangleGradientV((int)kLampX[i] - 6, (int)farY, 12, 90, (Color){255, 230, 170, 90}, (Color){255, 230, 170, 0});
    }
    /* glints */
    for (int i = 0; i < 14; i++) {
        uint32_t h = Hash((uint32_t)i * 2654435761u);
        float x = -inner - 60.0f + (float)(h % 1000u) / 1000.0f * (2.0f * inner + 120.0f);
        float y = -(s->hw - 40.0f) + (float)((h >> 10) % 1000u) / 1000.0f * (2.0f * s->hw - 80.0f);
        float tw = (float)sin(sTime * 2.3f + (float)i * 2.1f);
        if (tw < 0.3f) continue;
        Vector2 p = WorldF(x, y);
        DrawRectangle((int)p.x - 3, (int)p.y, 7, 1, Alpha(WHITE, tw));
        DrawRectangle((int)p.x, (int)p.y - 2, 1, 5, Alpha(WHITE, tw));
    }
}

/* ------------------------------------------------------------ the boards */

/* 1 where the boards' inner face shows (the far side), 0 on the near side. */
static float Rise(Vector2 n) { return Smooth(-0.55f, 0.55f, -n.y); }

/* The rinks' boards follow the ice all the way round. On the far side: a
 * white wall with a yellow kick plate at its foot, the rail on top and glass
 * above. On the near side the rail sits at the ice's edge with the boards'
 * outer face below it, so they never hide the play. */
static void Boards(const Shape *s, int venue) {
    bool arena = venue == VENUE_ARENA;
    const float H = 15.0f, G = arena ? 34.0f : 26.0f, OUT = 14.0f;
    int n = s->n;
    float f[OUTLINE_N];
    Vector2 top[OUTLINE_N], rim[OUTLINE_N];
    for (int i = 0; i < n; i++) {
        f[i] = Rise(s->nrm[i]);
        float lift = H * f[i];
        if (sRattleT > 0.0f) {
            float dx = s->ice[i].x - sRattleAt.x, dy = s->ice[i].y - sRattleAt.y;
            if (dx * dx + dy * dy < 80.0f * 80.0f) lift += (float)sin(sTime * 90.0f + (float)i) * 1.5f * (sRattleT / 0.3f);
        }
        top[i] = (Vector2){s->ice[i].x, s->ice[i].y - lift};
        rim[i] = (Vector2){s->rail[i].x, s->rail[i].y - lift};
    }
    Color glass = arena ? (Color){196, 222, 246, 44} : (Color){214, 232, 246, 38};
    Color rail = arena ? (Color){30, 36, 70, 255} : (Color){150, 104, 62, 255};
    /* glass over the far boards, and the posts that hold it */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        if (f[i] < 0.02f && f[j] < 0.02f) continue;
        Vector2 a = rim[i], b = rim[j], at = {a.x, a.y - G * f[i]}, bt = {b.x, b.y - G * f[j]};
        Quad(a, b, bt, at, glass);
        DrawLineEx(at, bt, 2.0f, (Color){255, 255, 255, (unsigned char)(80.0f * fminf(f[i], f[j]))});
    }
    float farRim = WorldF(0, -s->hw - 8.0f).y - H;
    for (float x = -(s->hl - s->r); x <= s->hl - s->r + 1.0f; x += 70.0f) {
        Vector2 p = WorldF(x, 0);
        DrawRectangle((int)p.x - 1, (int)(farRim - G), 2, (int)G, (Color){240, 248, 255, 70});
    }
    /* the inner face, with the kick plate at its foot */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        if (f[i] < 0.02f && f[j] < 0.02f) continue;
        Quad(s->ice[i], s->ice[j], top[j], top[i], kBoard);
        Vector2 ki = {s->ice[i].x, s->ice[i].y - 3.0f * f[i]}, kj = {s->ice[j].x, s->ice[j].y - 3.0f * f[j]};
        Quad(s->ice[i], s->ice[j], kj, ki, kKick);
    }
    if (arena) {
        /* adverts along the far boards */
        static const Color kAds[5] = {{40, 96, 210, 255}, {214, 46, 56, 255}, {30, 30, 40, 255}, {60, 150, 90, 255}, {240, 140, 40, 255}};
        float yt = WorldF(0, -s->hw).y - H;
        int k = 0;
        for (float x = -(s->hl - s->r) + 6.0f; x + 80.0f <= s->hl - s->r - 6.0f; x += 92.0f, k++) {
            Vector2 p = WorldF(x, 0);
            DrawRectangle((int)p.x, (int)yt + 2, 80, (int)H - 6, kAds[k % 5]);
            DrawRectangle((int)p.x + 8, (int)yt + 5, 34 + (k * 13) % 30, 3, (Color){255, 255, 255, 220});
        }
    }
    /* the rail along the top */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        Quad(top[i], top[j], rim[j], rim[i], rail);
    }
    /* the near side's outer face */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float hi = OUT * (1.0f - f[i]), hj = OUT * (1.0f - f[j]);
        if (hi < 0.5f && hj < 0.5f) continue;
        Vector2 bi = {rim[i].x, rim[i].y + hi}, bj = {rim[j].x, rim[j].y + hj};
        Quad(rim[i], rim[j], bj, bi, kBoard);
        DrawLineEx(bi, bj, 2.0f, (Color){190, 190, 186, 255});
    }
    if (arena) {
        static const Color kAds[4] = {{214, 46, 56, 255}, {40, 96, 210, 255}, {240, 140, 40, 255}, {30, 30, 40, 255}};
        float yt = WorldF(0, s->hw + 8.0f).y + 3.0f;
        int k = 0;
        for (float x = -(s->hl - s->r) + 10.0f; x + 84.0f <= s->hl - s->r - 10.0f; x += 98.0f, k++) {
            Vector2 p = WorldF(x, 0);
            DrawRectangle((int)p.x, (int)yt, 84, (int)OUT - 6, kAds[k % 4]);
            DrawRectangle((int)p.x + 10, (int)yt + 3, 30 + (k * 17) % 34, 3, (Color){255, 255, 255, 220});
        }
    }
}

/* ------------------------------------------------------------ nets */

static void Net(int side, const Ice *ice, bool rink) {
    float out = side == 0 ? -1.0f : 1.0f;
    float goalX = Fx_ToFloat(ice->goalX), NW = Fx_ToFloat(ice->netHalfW), ND = Fx_ToFloat(ice->netDepth);
    float gx = goalX * out, back = (goalX + ND) * out;
    Vector2 fl = WorldF(gx, -NW), fr = WorldF(gx, NW), bl = WorldF(back, -NW), br = WorldF(back, NW);
    float h = rink ? 20.0f : 16.0f, hb = rink ? 11.0f : 9.0f;
    Color mesh = {255, 255, 255, 120}, frame = {214, 40, 40, 255};
    /* mesh: back and sides, under the frame */
    Vector2 tbl = {bl.x, bl.y - hb}, tbr = {br.x, br.y - hb}, tfl = {fl.x, fl.y - h}, tfr = {fr.x, fr.y - h};
    if (rink) {
        Tri(tfl, bl, tbl, mesh);
        Tri(tfl, fl, bl, mesh);
        Tri(tfr, tbr, br, mesh);
        Tri(tfr, br, fr, mesh);
    } else { /* both nets alike: every panel drawn whichever way round it faces */
        Tri(tfl, bl, tbl, mesh);
        Tri(tfl, fl, bl, mesh);
        Tri(tfr, tbr, br, mesh);
        Tri(tfr, br, fr, mesh);
        Tri(tbl, br, tbr, mesh);
        Tri(tbl, bl, br, mesh);
    }
    for (int k = 1; k < 5; k++) {
        float t = k / 5.0f;
        DrawLineEx((Vector2){bl.x + (br.x - bl.x) * t, bl.y + (br.y - bl.y) * t}, (Vector2){tbl.x + (tbr.x - tbl.x) * t, tbl.y + (tbr.y - tbl.y) * t}, 1, (Color){255, 255, 255, 110});
    }
    DrawEllipse((int)((fl.x + bl.x) / 2), (int)((fl.y + fr.y) / 2) + 2, 16.0f * ND / 22.0f, 26.0f * NW / 30.0f, (Color){40, 60, 110, 40});
    DrawLineEx(fl, tfl, 4, frame);
    DrawLineEx(fr, tfr, 4, frame);
    DrawLineEx(tfl, tfr, 4, frame);
    DrawLineEx(tfl, tbl, 2, frame);
    DrawLineEx(tfr, tbr, 2, frame);
    DrawLineEx(tbl, tbr, 2, frame);
    DrawLineEx(bl, br, 2, frame);
    DrawLineEx(fl, bl, 2, frame);
    DrawLineEx(fr, br, 2, frame);
}

/* ------------------------------------------------------------ gear */

/* What a skater wears: the team's colours and, for the crew, the gear from
 * the locker room. Everyone else wears the starter items. */
typedef struct {
    Color jersey, trim, toque, hair;
    uint8_t toqueStyle, scarf, stick, jerseyStyle;
    int number;         /* 0..99 on the back; -1 for none */
} Look;

static int GearSlotOf(int id) {
    if (id >= GEAR_TOQUE_CLASSIC && id <= GEAR_TOQUE_VIKING) return GEAR_TOQUE;
    if (id >= GEAR_SCARF_CLASSIC && id <= GEAR_SCARF_GOLD) return GEAR_SCARF;
    if (id >= GEAR_STICK_WOOD && id <= GEAR_STICK_GLOW) return GEAR_STICK;
    if (id >= GEAR_JERSEY_PLAIN && id <= GEAR_JERSEY_CHAMPS) return GEAR_JERSEY;
    return -1;
}

/* an item if it belongs in the slot, else the slot's starter (a damaged save never draws nonsense) */
static uint8_t Fit(int id, int slot, int starter) { return (uint8_t)(GearSlotOf(id) == slot ? id : starter); }

static Look PlainLook(const TeamStyle *t, int kid) {
    Look k = {RGB(t->jersey), RGB(t->trim), RGB(t->toque), kHair[kid % NCOLORS(kHair)],
              GEAR_TOQUE_CLASSIC, GEAR_SCARF_CLASSIC, GEAR_STICK_WOOD, GEAR_JERSEY_PLAIN, -1};
    return k;
}

/* The crew's gear for one of its places (the colours come from elsewhere). */
static void WearCrew(Look *k, const Profile *p, int kid) {
    k->toqueStyle = Fit(p->toqueStyle[kid], GEAR_TOQUE, GEAR_TOQUE_CLASSIC);
    k->scarf = Fit(p->scarf[kid], GEAR_SCARF, GEAR_SCARF_CLASSIC);
    k->stick = Fit(p->stick[kid], GEAR_STICK, GEAR_STICK_WOOD);
    k->jerseyStyle = Fit(p->jerseyStyle, GEAR_JERSEY, GEAR_JERSEY_PLAIN);
    k->number = p->number[kid] % 100;
}

/* ------------------------------------------------------------ the people's shapes */

/* The people are smooth shapes, not blocks: the frame is drawn finer than
 * the logical 960 x 640, so half pixels show. Every part has a thin dark
 * outline, which keeps them readable on white ice. Sizes are logical
 * pixels, as everywhere. */
static const Color kLine = {28, 30, 52, 255};
#define LW 0.65f /* the outline's width */

static const Color kSkin = {244, 204, 170, 255};
static const Color kPants = {40, 44, 72, 255};
static const Color kSkate = {36, 38, 52, 255};
static const Color kSteel = {206, 214, 228, 255};
static const Color kGearGold = {240, 194, 56, 255};
static const Color kLeather = {150, 100, 56, 255};

static void RoundRect(Rectangle r, float radius, Color c) {
    float m = fminf(r.width, r.height);
    if (m <= 0.0f) return;
    DrawRectangleRounded(r, fminf(1.0f, 2.0f * radius / m), 8, c);
}

/* A rounded box with its outline. */
static void Box(Rectangle r, float radius, Color fill) {
    RoundRect((Rectangle){r.x - LW, r.y - LW, r.width + 2.0f * LW, r.height + 2.0f * LW}, radius + LW, kLine);
    RoundRect(r, radius, fill);
}

static void Disc(Vector2 c, float r, Color fill) {
    DrawCircleV(c, r + LW, kLine);
    DrawCircleV(c, r, fill);
}

/* A thick line with round ends; Limb is the same with its outline. */
static void Stroke(Vector2 a, Vector2 b, float w, Color c) {
    DrawLineEx(a, b, w, c);
    DrawCircleV(a, w * 0.5f, c);
    DrawCircleV(b, w * 0.5f, c);
}

static void Limb(Vector2 a, Vector2 b, float w, Color fill) {
    Stroke(a, b, w + 2.0f * LW, kLine);
    Stroke(a, b, w, fill);
}

static Vector2 Lerp2(Vector2 a, Vector2 b, float t) { return (Vector2){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }

/* The wedge of an ellipse from a0 to a1 degrees (0 is right, 90 down the screen). */
static void Wedge(Vector2 c, float rx, float ry, float a0, float a1, Color col) {
    const int n = 18;
    Vector2 prev = {c.x + rx * cosf(a0 * DEG2RAD), c.y + ry * sinf(a0 * DEG2RAD)};
    for (int k = 1; k <= n; k++) {
        float a = (a0 + (a1 - a0) * (float)k / (float)n) * DEG2RAD;
        Vector2 p = {c.x + rx * cosf(a), c.y + ry * sinf(a)};
        Tri(c, prev, p, col);
        prev = p;
    }
}

/* A toque's dome: the top half of an ellipse standing on c, outlined. */
static void Dome(Vector2 c, float rx, float ry, Color fill) {
    Wedge(c, rx + LW, ry + LW, 180.0f, 360.0f, kLine);
    Wedge(c, rx, ry, 180.0f, 360.0f, fill);
}

/* A level band of such a dome between heights y0 (higher up) and y1. */
static void DomeBand(Vector2 c, float rx, float ry, float y0, float y1, Color col) {
    for (float y = y0; y < y1 - 0.01f; y += 0.5f) {
        float yb = fminf(y + 0.5f, y1), ta = (c.y - y) / ry, tb = (c.y - yb) / ry;
        float ha = ta >= 1.0f ? 0.0f : rx * sqrtf(1.0f - ta * ta), hb = tb >= 1.0f ? 0.0f : rx * sqrtf(1.0f - tb * tb);
        Quad((Vector2){c.x - ha, y}, (Vector2){c.x + ha, y}, (Vector2){c.x + hb, yb}, (Vector2){c.x - hb, yb}, col);
    }
}

/* A five-pointed star of radius r, point up. */
static void Star5(Vector2 c, float r, Color col) {
    Vector2 p[10];
    for (int k = 0; k < 10; k++) {
        float a = (-90.0f + 36.0f * (float)k) * DEG2RAD, rr = k % 2 ? r * 0.42f : r;
        p[k] = (Vector2){c.x + cosf(a) * rr, c.y + sinf(a) * rr};
    }
    for (int k = 0; k < 10; k++) Tri(c, p[k], p[(k + 1) % 10], col);
}

/* A parent on the bleachers: a round head, a coat with a scarf, a toque, a
 * cap or just hair, and now and then a wave or a cup of cocoa. */
static void ParentShapes(const Parent *p, float x, float y, float cheer) {
    if (p->waves || cheer > 0.15f) {
        float sw = (float)sin(sTime * (cheer > 0.15f ? 11.0f : 5.0f) + p->phase) * 3.0f;
        Vector2 sh = {x + 4.6f, y - 10.6f}, hand = {x + 7.6f + sw, y - 24.0f};
        Limb(sh, hand, 2.2f, p->coat);
        Disc(hand, 1.5f, p->skin);
    }
    Box((Rectangle){x - 6.0f, y - 12.8f, 12.0f, 12.8f}, 3.0f, p->coat);
    RoundRect((Rectangle){x - 4.8f, y - 13.4f, 9.6f, 2.2f}, 1.0f, p->scarf);
    Vector2 h = {x, y - 17.4f};
    Disc(h, 4.2f, p->skin);
    DrawEllipseV((Vector2){h.x - 1.5f, h.y + 0.4f}, 0.55f, 0.8f, kInk);
    DrawEllipseV((Vector2){h.x + 1.5f, h.y + 0.4f}, 0.55f, 0.8f, kInk);
    if (p->hat == 0) {
        Dome((Vector2){h.x, h.y - 1.2f}, 4.6f, 4.0f, p->cap);
        RoundRect((Rectangle){h.x - 4.6f, h.y - 2.0f, 9.2f, 1.6f}, 0.8f, Shade(p->cap, 0.8f));
        Disc((Vector2){h.x, h.y - 5.8f}, 1.3f, p->scarf);
    } else if (p->hat == 1) {
        Dome((Vector2){h.x, h.y - 1.0f}, 4.5f, 3.6f, p->cap);
        Box((Rectangle){h.x + 1.0f, h.y - 1.8f, 4.8f, 1.4f}, 0.7f, p->cap); /* the peak */
    } else {
        Dome((Vector2){h.x, h.y - 1.0f}, 4.3f, 3.2f, p->cap); /* hair */
    }
    if (!(p->waves || cheer > 0.15f) && p->cup) {
        Box((Rectangle){x - 1.8f, y - 9.4f, 3.6f, 4.4f}, 0.8f, (Color){240, 240, 236, 255});
        DrawRectangleRec((Rectangle){x - 1.4f, y - 9.0f, 2.8f, 0.8f}, (Color){120, 70, 40, 255});
    }
}

/* ------------------------------------------------------------ jerseys */

/* A jersey's shape (and a goalie's sweater): square at the hem, round at
 * the shoulders. Its patterns are painted in rows half a pixel deep, each
 * clipped to the shape, so a stripe follows the rounded shoulders. */
typedef struct {
    float cx, top, bot, hw, rs; /* the middle, the shoulders' and the hem's heights, half the width, the shoulders' radius */
} Torso;

static float TorsoHalf(const Torso *t, float y) {
    if (y < t->top || y > t->bot) return 0.0f;
    float d = t->top + t->rs - y;
    if (d <= 0.0f) return t->hw;
    return t->hw - t->rs + sqrtf(fmaxf(0.0f, t->rs * t->rs - d * d));
}

/* The part of the rectangle x0..x1 by y0..y1 that's on the jersey. */
static void TorsoPaint(const Torso *t, float x0, float x1, float y0, float y1, Color c) {
    y0 = fmaxf(y0, t->top);
    y1 = fminf(y1, t->bot);
    for (float y = y0; y < y1 - 0.01f; y += 0.5f) {
        float h = fminf(y1, y + 0.5f) - y, s = TorsoHalf(t, y + h * 0.5f);
        float a = fmaxf(x0, t->cx - s), b = fminf(x1, t->cx + s);
        if (b > a) DrawRectangleRec((Rectangle){a, y, b - a, h}, c);
    }
}

static void TorsoShape(const Torso *t, Color fill) {
    float w = 2.0f * t->hw, h = t->bot - t->top;
    RoundRect((Rectangle){t->cx - t->hw - LW, t->top - LW, w + 2.0f * LW, h + 2.0f * LW}, t->rs + LW, kLine);
    DrawRectangleRec((Rectangle){t->cx - t->hw - LW, t->top + t->rs, w + 2.0f * LW, h - t->rs + LW}, kLine);
    RoundRect((Rectangle){t->cx - t->hw, t->top, w, h}, t->rs, fill);
    DrawRectangleRec((Rectangle){t->cx - t->hw, t->top + t->rs, w, h - t->rs}, fill);
}

/* A band of the jersey across its whole width, from f0 to f1 of its height. */
static void TorsoRow(const Torso *t, float f0, float f1, Color c) {
    float h = t->bot - t->top;
    TorsoPaint(t, t->cx - t->hw, t->cx + t->hw, t->top + h * f0, t->top + h * f1, c);
}

/* the jersey styles with something on the chest already (a star, a laced
 * collar), where a number can't go */
static bool Crested(int style) { return style == GEAR_JERSEY_STAR || style == GEAR_JERSEY_CHAMPS || style == GEAR_JERSEY_LACES; }

/* how far down the jersey a number's top goes, clear of the style's own trim */
static float NumberRow(int style) {
    switch (style) {
        case GEAR_JERSEY_YOKE: return 0.36f;
        case GEAR_JERSEY_CHEVRON: return 0.48f;
        case GEAR_JERSEY_CHAMPS: return 0.20f;
        default: return 0.08f;
    }
}

/* A jersey in its style, outline and all. back: we're looking at its back
 * (no crest; the sash and the halves the other way round). */
static void JerseyDraw(const Torso *t, const Look *k, bool back) {
    Color j = k->jersey, tr = k->trim;
    float h = t->bot - t->top, w = 2.0f * t->hw, x0 = t->cx - t->hw, x1 = t->cx + t->hw;
    TorsoShape(t, j);
    switch (k->jerseyStyle) {
        case GEAR_JERSEY_HOOPS:
            TorsoRow(t, 0.10f, 0.24f, tr);
            TorsoRow(t, 0.50f, 0.64f, tr);
            TorsoRow(t, 0.84f, 0.97f, tr);
            break;
        case GEAR_JERSEY_SASH: {
            float sw = w * 0.27f;
            for (float y = t->top; y < t->bot; y += 0.5f) {
                float c = (y - t->top) / h * (w - sw), a = back ? x1 - c - sw : x0 + c;
                TorsoPaint(t, a, a + sw, y, y + 0.5f, tr);
            }
            break;
        }
        case GEAR_JERSEY_YOKE:
            TorsoRow(t, 0.0f, 0.24f, tr);
            TorsoPaint(t, x0 + w * 0.16f, x1 - w * 0.16f, t->top + h * 0.24f, t->top + h * 0.31f, tr);
            break;
        case GEAR_JERSEY_PINSTRIPE:
            for (int k5 = 0; k5 < 5; k5++) {
                float x = x0 + w * ((float)k5 + 0.5f) / 5.0f;
                TorsoPaint(t, x - 0.35f, x + 0.35f, t->top, t->bot, Alpha(tr, 0.85f));
            }
            break;
        case GEAR_JERSEY_LACES:
            TorsoRow(t, 0.50f, 0.64f, tr);
            TorsoRow(t, 0.0f, 0.08f, tr);
            if (!back) {
                /* an old-time laced collar: the opening, and the laces across it */
                Vector2 a = {t->cx - 2.4f, t->top + 0.2f}, b = {t->cx + 2.4f, t->top + 0.2f}, v = {t->cx, t->top + h * 0.36f};
                Tri(a, b, v, Shade(j, 0.5f));
                for (int l = 1; l <= 2; l++) {
                    float yy = t->top + h * 0.12f * (float)l, half = 2.4f * (1.0f - (yy - t->top) / (h * 0.36f));
                    Stroke((Vector2){t->cx - half - 0.6f, yy}, (Vector2){t->cx + half + 0.6f, yy}, 0.5f, (Color){240, 234, 216, 255});
                }
            }
            break;
        case GEAR_JERSEY_STAR:
            if (!back) Star5((Vector2){t->cx, t->top + h * 0.44f}, fminf(w, h) * 0.30f, tr);
            break;
        case GEAR_JERSEY_HALVES:
            TorsoPaint(t, x0, t->cx, t->top, t->bot, back ? tr : j);
            TorsoPaint(t, t->cx, x1, t->top, t->bot, back ? j : tr);
            break;
        case GEAR_JERSEY_CHEVRON: {
            /* a V from the shoulders to the middle of the chest */
            float ya = t->top + h * 0.06f, yb = t->top + h * 0.40f, th = h * 0.14f;
            for (float y = t->top; y < t->bot; y += 0.5f) {
                float yc = y + 0.25f, u0 = (yc - ya - th) / (yb - ya), u1 = (yc - ya) / (yb - ya);
                if (u1 < 0.0f || u0 > 1.0f) continue;
                float aL = x0 + (t->cx - x0) * fmaxf(0.0f, u0), bL = x0 + (t->cx - x0) * fminf(1.0f, u1);
                if (u1 > 1.0f) bL = t->cx;
                TorsoPaint(t, aL, bL, y, y + 0.5f, tr);
                TorsoPaint(t, 2.0f * t->cx - bL, 2.0f * t->cx - aL, y, y + 0.5f, tr);
            }
            break;
        }
        case GEAR_JERSEY_CHAMPS:
            TorsoRow(t, 0.0f, 0.15f, kGearGold);
            TorsoRow(t, 0.10f, 0.15f, (Color){196, 140, 30, 255});
            if (!back) Star5((Vector2){t->cx, t->top + h * 0.50f}, fminf(w, h) * 0.30f, kGearGold);
            break;
        default: /* GEAR_JERSEY_PLAIN: a trim band across the chest */
            TorsoRow(t, 0.50f, 0.64f, tr);
            break;
    }
    /* light from the left: the right side in shade */
    TorsoPaint(t, x1 - w * 0.22f, x1, t->top, t->bot, (Color){0, 0, 20, 46});
}

/* ------------------------------------------------------------ numbers */

/* Digits as strokes on a 2 x 4 grid, like a jersey's sewn-on numbers:
 * runs of points, -1 ends a run, -2 the digit. */
static const int8_t kDigitRuns[10][20] = {
    {0, 0, 2, 0, 2, 4, 0, 4, 0, 0, -2},
    {0, 1, 1, 0, 1, 4, -2},
    {0, 0, 2, 0, 2, 2, 0, 2, 0, 4, 2, 4, -2},
    {0, 0, 2, 0, 2, 4, 0, 4, -1, 0, 2, 2, 2, -2},
    {0, 0, 0, 2, 2, 2, -1, 2, 0, 2, 4, -2},
    {2, 0, 0, 0, 0, 2, 2, 2, 2, 4, 0, 4, -2},
    {2, 0, 0, 0, 0, 4, 2, 4, 2, 2, 0, 2, -2},
    {0, 0, 2, 0, 1, 4, -2},
    {0, 0, 2, 0, 2, 4, 0, 4, 0, 0, -1, 0, 2, 2, 2, -2},
    {2, 2, 0, 2, 0, 0, 2, 0, 2, 4, 0, 4, -2},
};

/* One digit, its top left at (x, y), u wide a grid step and v deep. */
static void StrokeDigit(int d, float x, float y, float u, float v, float w, Color c) {
    const int8_t *r = kDigitRuns[d % 10];
    Vector2 prev = {0, 0};
    bool have = false;
    for (int i = 0; i < 20 && r[i] != -2; i++) {
        if (r[i] == -1) { have = false; continue; }
        Vector2 p = {x + (float)r[i] * u, y + (float)r[i + 1] * v};
        i++;
        if (have) DrawLineEx(prev, p, w, c);
        DrawCircleV(p, w * 0.5f, c);
        prev = p;
        have = true;
    }
}

/* Digits that read on the jersey: the trim colour, unless it's too close to
 * the jersey's own, then white or ink. */
static Color NumberInk(Color jersey, Color trim) {
    int d = abs(jersey.r - trim.r) + abs(jersey.g - trim.g) + abs(jersey.b - trim.b);
    if (d >= 150) return trim;
    int lum = jersey.r * 3 + jersey.g * 6 + jersey.b;
    return lum > 1500 ? (Color){24, 26, 40, 255} : (Color){250, 250, 252, 255};
}

/* A number on a jersey, its top at f of the jersey's height: a patch of
 * jersey colour first, so stripes don't run through it. */
static void JerseyNumber(const Torso *t, float f, int n, Color patch, Color ink) {
    n = ((n % 100) + 100) % 100;
    float h = t->bot - t->top, dh = fminf(5.0f, h * 0.36f), u = dh * 0.29f, v = dh / 4.0f, sw = dh * 0.22f;
    float dw = 2.0f * u, gap = u * 1.1f, total = n >= 10 ? 2.0f * dw + gap : dw;
    float x = t->cx - total * 0.5f, y = t->top + h * f;
    TorsoPaint(t, x - sw - 0.6f, x + total + sw + 0.6f, y - sw - 0.4f, y + dh + sw + 0.4f, patch);
    if (n >= 10) {
        StrokeDigit(n / 10, x, y, u, v, sw, ink);
        StrokeDigit(n % 10, x + dw + gap, y, u, v, sw, ink);
    } else {
        StrokeDigit(n, x, y, u, v, sw, ink);
    }
}

/* ------------------------------------------------------------ toques */

/* Where a toque sits: on a head centred at h. Its cuff (the band) runs
 * across the forehead, the dome goes up from the cuff's top. */
#define CUFF_UP 4.4f    /* the cuff's top above the head's middle */
#define CUFF_DOWN -1.5f /* and its bottom (above the middle too: the face shows below it) */
#define DOME_RX 7.5f
#define DOME_RY 6.4f

static void Cuff(Vector2 h, float wide, float up, float down, Color c) {
    Box((Rectangle){h.x - wide, h.y - up, 2.0f * wide, up + down}, 1.3f, c);
}

/* A long tail of knit (the long toque) or a horn: round blobs along a
 * gentle curve, thinning from r0 to r1. */
static void Tail(Vector2 a, Vector2 ctrl, Vector2 b, float r0, float r1, Color c, bool outline) {
    const int n = 10;
    for (int pass = outline ? 0 : 1; pass < 2; pass++) {
        for (int k = 0; k <= n; k++) {
            float t = (float)k / (float)n, it = 1.0f - t;
            Vector2 p = {it * it * a.x + 2.0f * it * t * ctrl.x + t * t * b.x, it * it * a.y + 2.0f * it * t * ctrl.y + t * t * b.y};
            float r = r0 + (r1 - r0) * t;
            DrawCircleV(p, pass == 0 ? r + LW : r, pass == 0 ? kLine : c);
        }
    }
}

/* The toque, on a head centred at h. vx: the skater's speed across (a long
 * toque's tail trails behind); wave: its flutter, a phase. */
static void Toque(Vector2 h, const Look *k, float vx, float wave) {
    Color toque = k->toque, trim = k->trim;
    Vector2 base = {h.x, h.y - CUFF_UP + 0.4f};
    Vector2 pom = {h.x, h.y - CUFF_UP - DOME_RY - 0.4f};
    switch (k->toqueStyle) {
        case GEAR_TOQUE_STRIPED:
            Dome(base, DOME_RX, DOME_RY, toque);
            DomeBand(base, DOME_RX, DOME_RY, base.y - DOME_RY * 0.80f, base.y - DOME_RY * 0.58f, trim);
            DomeBand(base, DOME_RX, DOME_RY, base.y - DOME_RY * 0.40f, base.y - DOME_RY * 0.18f, trim);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, trim);
            Disc(pom, 2.4f, toque);
            break;
        case GEAR_TOQUE_BOBBLE:
            Dome(base, DOME_RX, DOME_RY, toque);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, trim);
            Disc((Vector2){pom.x, pom.y - 1.2f}, 3.8f, trim);
            DrawCircleV((Vector2){pom.x - 1.3f, pom.y - 2.4f}, 1.1f, Alpha(WHITE, 0.55f));
            break;
        case GEAR_TOQUE_EARFLAP:
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                float fx = h.x + (float)sgn * 6.8f;
                Limb((Vector2){fx, h.y + 2.0f}, (Vector2){fx + (float)sgn * 0.5f, h.y + 7.4f}, 0.6f, trim); /* the ties */
                Disc((Vector2){fx + (float)sgn * 0.5f, h.y + 7.8f}, 0.9f, trim);
                Box((Rectangle){fx - 1.8f, h.y - 2.6f, 3.6f, 5.8f}, 1.6f, toque);                            /* the flaps */
            }
            Dome(base, DOME_RX, DOME_RY, toque);
            Cuff(h, 7.9f, CUFF_UP, CUFF_DOWN, trim);
            Disc(pom, 2.3f, trim);
            break;
        case GEAR_TOQUE_LONG: {
            /* the tail flops back over the head, away from where it's going */
            float back = vx > 0.2f ? -1.0f : 1.0f, sway = sinf(wave) * 1.2f, run = fminf(fabsf(vx), 3.0f);
            Vector2 a = {h.x + back * 1.0f, base.y - DOME_RY + 1.2f};
            Vector2 c = {h.x + back * (5.0f + run), base.y - DOME_RY - 3.0f + sway * 0.4f};
            Vector2 e = {h.x + back * (9.5f + 1.6f * run), base.y - DOME_RY + 3.6f + sway};
            Tail(a, c, e, 2.8f, 1.5f, toque, true);
            Dome(base, DOME_RX, DOME_RY, toque);
            Tail(a, c, e, 2.8f, 1.5f, toque, false);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, trim);
            Disc((Vector2){e.x, e.y + 0.6f}, 2.1f, trim);
            break;
        }
        case GEAR_TOQUE_TWOTONE:
            Wedge(base, DOME_RX + LW, DOME_RY + LW, 180.0f, 360.0f, kLine);
            Wedge(base, DOME_RX, DOME_RY, 180.0f, 270.0f, toque);
            Wedge(base, DOME_RX, DOME_RY, 270.0f, 360.0f, trim);
            Box((Rectangle){h.x - 7.4f, h.y - CUFF_UP, 7.4f, CUFF_UP + CUFF_DOWN}, 1.0f, trim);
            Box((Rectangle){h.x, h.y - CUFF_UP, 7.4f, CUFF_UP + CUFF_DOWN}, 1.0f, toque);
            Disc(pom, 2.4f, (Color){246, 244, 238, 255});
            break;
        case GEAR_TOQUE_SNOWFLAKE: {
            Color dark = Shade(toque, 0.42f), white = {246, 248, 255, 255};
            Dome(base, DOME_RX, DOME_RY, dark);
            static const float kFlakes[4][2] = {{-3.6f, 0.36f}, {0.2f, 0.62f}, {3.8f, 0.30f}, {-0.6f, 0.18f}};
            for (int f = 0; f < 4; f++) {
                Vector2 c = {h.x + kFlakes[f][0], base.y - DOME_RY * kFlakes[f][1] - 0.6f};
                for (int arm = 0; arm < 3; arm++) {
                    float a = (float)arm * 60.0f * DEG2RAD;
                    DrawLineEx((Vector2){c.x - cosf(a) * 1.2f, c.y - sinf(a) * 1.2f}, (Vector2){c.x + cosf(a) * 1.2f, c.y + sinf(a) * 1.2f}, 0.45f, white);
                }
            }
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, toque);
            Disc(pom, 2.5f, white);
            break;
        }
        case GEAR_TOQUE_BEANIE:
            Dome(base, DOME_RX, DOME_RY - 0.6f, toque);
            Cuff(h, 7.6f, CUFF_UP + 1.2f, CUFF_DOWN + 0.2f, Shade(toque, 0.78f)); /* the thick rolled brim */
            Stroke((Vector2){h.x - 6.6f, h.y - CUFF_UP - 0.6f}, (Vector2){h.x + 6.6f, h.y - CUFF_UP - 0.6f}, 0.6f, Shade(toque, 1.18f));
            break;
        case GEAR_TOQUE_HEADBAND: {
            /* no hat: hair, with a band over the ears */
            Dome((Vector2){h.x, base.y + 0.4f}, DOME_RX - 0.6f, DOME_RY - 1.8f, k->hair);
            for (int tuft = -1; tuft <= 1; tuft++) DrawCircleV((Vector2){h.x + 2.4f * (float)tuft, base.y - DOME_RY + 2.2f}, 1.6f, k->hair);
            Cuff(h, 7.2f, CUFF_UP - 0.2f, CUFF_DOWN, toque);
            Disc((Vector2){h.x - 7.0f, h.y - 2.6f}, 2.0f, trim);
            Disc((Vector2){h.x + 7.0f, h.y - 2.6f}, 2.0f, trim);
            break;
        }
        case GEAR_TOQUE_BEAR: {
            Color fur = {124, 82, 50, 255}, inner = {222, 160, 132, 255};
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                Vector2 ear = {h.x + (float)sgn * 5.0f, base.y - DOME_RY + 1.6f};
                Disc(ear, 2.5f, fur);
                DrawCircleV(ear, 1.2f, inner);
            }
            Dome(base, DOME_RX, DOME_RY, fur);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, Shade(fur, 0.74f));
            break;
        }
        case GEAR_TOQUE_CROWN: {
            Color dark = {176, 120, 28, 255};
            Dome((Vector2){h.x, base.y + 0.4f}, DOME_RX - 0.6f, DOME_RY - 2.0f, k->hair); /* hair under it */
            float top = h.y - CUFF_UP - 1.4f;
            for (int p = -1; p <= 1; p++) {
                float px = h.x + 4.6f * (float)p, tip = top - (p == 0 ? 6.4f : 5.0f);
                Vector2 a = {px - 2.2f, top + 0.6f}, b = {px + 2.2f, top + 0.6f}, c = {px, tip};
                Tri((Vector2){a.x - LW, a.y}, (Vector2){b.x + LW, b.y}, (Vector2){c.x, c.y - LW}, kLine);
                Tri(a, b, c, kGearGold);
                Disc((Vector2){c.x, c.y}, 0.8f, (Color){255, 238, 150, 255});
            }
            Box((Rectangle){h.x - 7.2f, top, 14.4f, CUFF_UP + 1.4f + CUFF_DOWN}, 1.0f, kGearGold);
            Stroke((Vector2){h.x - 6.4f, h.y + CUFF_DOWN - 0.5f}, (Vector2){h.x + 6.4f, h.y + CUFF_DOWN - 0.5f}, 0.5f, dark);
            DrawCircleV((Vector2){h.x, top + 2.1f}, 1.05f, (Color){220, 50, 64, 255}); /* a ruby */
            DrawCircleV((Vector2){h.x - 4.4f, top + 2.1f}, 0.75f, (Color){70, 130, 230, 255});
            DrawCircleV((Vector2){h.x + 4.4f, top + 2.1f}, 0.75f, (Color){70, 130, 230, 255});
            break;
        }
        case GEAR_TOQUE_VIKING: {
            Color horn = {238, 228, 200, 255};
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                float sg = (float)sgn;
                Tail((Vector2){h.x + sg * 5.6f, base.y - 2.6f}, (Vector2){h.x + sg * 10.4f, base.y - 3.4f}, (Vector2){h.x + sg * 9.6f, base.y - 9.4f}, 1.7f, 0.5f, horn, true);
            }
            Dome(base, DOME_RX, DOME_RY, toque);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, trim);
            break;
        }
        default: /* GEAR_TOQUE_CLASSIC: the team's toque, a cuff in trim, a little pompom */
            Dome(base, DOME_RX, DOME_RY, toque);
            Cuff(h, 7.4f, CUFF_UP, CUFF_DOWN, trim);
            Disc(pom, 2.4f, trim);
            break;
    }
}

/* ------------------------------------------------------------ scarves */

static const Color kRainbow[6] = {{226, 60, 60, 255}, {240, 140, 40, 255}, {240, 206, 60, 255}, {70, 180, 90, 255}, {60, 120, 220, 255}, {140, 80, 200, 255}};
static const Color kCheckRed = {204, 40, 46, 255}, kCheckBlack = {34, 30, 36, 255};

/* a scarf's main colour */
static Color ScarfColour(const Look *k) { return k->scarf == GEAR_SCARF_GOLD ? kGearGold : k->scarf == GEAR_SCARF_CHECKED ? kCheckRed : k->trim; }

/* The scarf's loose end: a ribbon from a (at the neck) along a curve
 * through c to b, tapering, its flutter growing toward the end, in its
 * colours and pattern. */
static void ScarfTail(Vector2 a, Vector2 c, Vector2 b, const Look *k, float wave) {
    if (k->scarf == GEAR_SCARF_NONE) return;
    enum { N = 8 };
    Vector2 pt[N + 1];
    for (int i = 0; i <= N; i++) {
        float t = (float)i / (float)N, it = 1.0f - t;
        pt[i] = (Vector2){it * it * a.x + 2.0f * it * t * c.x + t * t * b.x, it * it * a.y + 2.0f * it * t * c.y + t * t * b.y + sinf(wave + t * 5.0f) * 1.1f * t};
    }
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < N; i++) {
            float w = 2.7f - 0.7f * (float)i / (float)N;
            Color col = ScarfColour(k);
            switch (k->scarf) {
                case GEAR_SCARF_STRIPED: if (i % 2) col = k->toque; break;
                case GEAR_SCARF_CHECKED: if (i % 2) col = kCheckBlack; break;
                case GEAR_SCARF_RAINBOW: col = kRainbow[i * 6 / N]; break;
                default: break;
            }
            if (pass == 0) col = kLine, w += 2.0f * LW;
            DrawLineEx(pt[i], pt[i + 1], w, col);
            DrawCircleV(pt[i + 1], w * 0.5f, col);
            if (i == 0) DrawCircleV(pt[0], w * 0.5f, col);
        }
    }
    if (k->scarf == GEAR_SCARF_DOTS)
        for (int i = 2; i < N; i += 2) DrawCircleV(pt[i], 0.6f, k->jersey);
    if (k->scarf == GEAR_SCARF_GOLD)
        for (int i = 0; i < N; i++) DrawLineEx((Vector2){pt[i].x, pt[i].y - 0.6f}, (Vector2){pt[i + 1].x, pt[i + 1].y - 0.6f}, 0.5f, (Color){255, 236, 150, 255});
    if (k->scarf == GEAR_SCARF_FRINGE) {
        Vector2 e = pt[N], d = {pt[N].x - pt[N - 1].x, pt[N].y - pt[N - 1].y};
        float l = sqrtf(d.x * d.x + d.y * d.y);
        Vector2 u = l > 0.01f ? (Vector2){d.x / l, d.y / l} : (Vector2){0.0f, 1.0f}, q = {-u.y, u.x};
        for (int f = -1; f <= 1; f++) {
            Vector2 r = {e.x + q.x * (float)f * 0.8f, e.y + q.y * (float)f * 0.8f};
            Stroke(r, (Vector2){r.x + u.x * 2.8f + q.x * (float)f * 0.7f, r.y + u.y * 2.8f + q.y * (float)f * 0.7f}, 0.55f, Shade(k->trim, 0.8f));
        }
    }
}

/* The scarf wrapped round a neck, w across, its top at y. */
static void ScarfWrap(float cx, float y, float w, const Look *k) {
    if (k->scarf == GEAR_SCARF_NONE) return;
    const float h = 2.8f;
    float x0 = cx - w * 0.5f;
    Box((Rectangle){x0, y, w, h}, 1.3f, ScarfColour(k));
    int cols = (int)(w / 1.2f);
    float cw = w / (float)cols;
    for (int c = 1; c < cols - 1; c++) {
        float x = x0 + cw * (float)c;
        switch (k->scarf) {
            case GEAR_SCARF_STRIPED:
                if ((c / 2) % 2) DrawRectangleRec((Rectangle){x, y, cw, h}, k->toque);
                break;
            case GEAR_SCARF_CHECKED:
                DrawRectangleRec((Rectangle){x, (c / 2) % 2 ? y : y + h * 0.5f, cw, h * 0.5f}, kCheckBlack);
                break;
            case GEAR_SCARF_RAINBOW:
                DrawRectangleRec((Rectangle){x, y, cw, h}, kRainbow[(c - 1) * 6 / (cols - 2)]);
                break;
            case GEAR_SCARF_DOTS:
                if (c % 3 == 1) DrawCircleV((Vector2){x + cw * 0.5f, y + h * 0.42f}, 0.55f, k->jersey);
                break;
            default: break;
        }
    }
    if (k->scarf == GEAR_SCARF_GOLD) Stroke((Vector2){x0 + 1.2f, y + 0.7f}, (Vector2){x0 + w - 1.2f, y + 0.7f}, 0.5f, (Color){255, 236, 150, 255});
    DrawRectangleRec((Rectangle){x0 + 1.0f, y + h - 0.8f, w - 2.0f, 0.8f}, (Color){0, 0, 20, 60}); /* its underside, in shade */
}

/* ------------------------------------------------------------ sticks */

/* The stick's shaft and its blade's tape. */
static Color StickShaft(int style) {
    switch (style) {
        case GEAR_STICK_CANDY: return (Color){246, 244, 244, 255};
        case GEAR_STICK_GRAPHITE: return (Color){44, 44, 54, 255};
        case GEAR_STICK_GOLD: return kGearGold;
        case GEAR_STICK_GLOW: return (Color){182, 228, 255, 255};
        default: return (Color){186, 136, 78, 255};
    }
}
static Color StickTape(int style) {
    switch (style) {
        case GEAR_STICK_WHITE: case GEAR_STICK_GRAPHITE: return (Color){242, 244, 250, 255};
        case GEAR_STICK_CANDY: return (Color){214, 40, 52, 255};
        case GEAR_STICK_GREEN: return (Color){60, 186, 96, 255};
        case GEAR_STICK_GOLD: return (Color){196, 140, 30, 255};
        case GEAR_STICK_GLOW: return (Color){224, 246, 255, 255};
        default: return kInk;
    }
}

/* A stick from its top end (butt) to the blade on the ice, the blade's toe pointing at toe. */
static void Stick(Vector2 butt, Vector2 blade, Vector2 toe, int style) {
    if (style == GEAR_STICK_GLOW) {
        /* a soft glow round it, breathing slowly (it's only light: nothing in the game sees it) */
        float k = 0.75f + 0.25f * (float)sin(sTime * 2.4f);
        Stroke(butt, blade, 7.0f, (Color){120, 200, 255, (unsigned char)(40.0f * k)});
        Stroke(butt, blade, 4.0f, (Color){150, 216, 255, (unsigned char)(64.0f * k)});
        DrawCircleV(toe, 5.0f, (Color){140, 210, 255, (unsigned char)(56.0f * k)});
    }
    Limb(blade, toe, 2.2f, StickTape(style));
    Limb(butt, blade, 1.35f, StickShaft(style));
    if (style == GEAR_STICK_CANDY) {
        for (int s = 1; s < 8; s += 2) DrawLineEx(Lerp2(butt, blade, (float)s / 8.0f), Lerp2(butt, blade, (float)(s + 1) / 8.0f), 1.35f, (Color){214, 40, 52, 255});
    }
    if (style == GEAR_STICK_BLACK || style == GEAR_STICK_GREEN) Stroke(butt, Lerp2(butt, blade, 0.1f), 2.0f, StickTape(style)); /* the knob of tape at the top */
    Stroke(blade, toe, 2.2f, StickTape(style));
}

/* ------------------------------------------------------------ skaters */

/* In goal (a shootout with a player in the net): the shooters are the
 * town's kids, so skater 0 wears the colours of the team he comes from and
 * the goalie, a player, wears the crew's. */
static bool Keeper(const Game *g) { return g->setup.mode == MODE_SHOOTOUT && Game_KeeperShootout(g); }
static int ShooterKid(const Game *g) { return g->soShooter >= 0 && g->soShooter < RIVAL_COUNT * TEAM_SIZE ? g->soShooter : 0; }
static const TeamStyle *ShooterTeam(const Game *g) { return Team_ForSide(1, ShooterKid(g) / TEAM_SIZE); } /* away kit if it clashes with the crew's */
static const char *ShooterName(const Game *g, const RenderInfo *ri) {
    if (ri && ri->shooterName && ri->shooterName[0]) return ri->shooterName;
    return ShooterTeam(g)->kids[ShooterKid(g) % TEAM_SIZE];
}

const char *Render_SkaterName(const Game *g, int i, int rivals) {
    static char buf[8];
    const Skater *s = &g->sk[i];
    if (s->player >= 0) { snprintf(buf, sizeof(buf), "P%d", s->player + 1); return buf; }
    if (i == 0 && Keeper(g)) return ShooterName(g, NULL);
    return Team_ForSide(s->team, rivals)->kids[i % TEAM_SIZE];
}

const char *Render_SkaterNameIn(const Game *g, int i, const RenderInfo *ri) {
    static char buf[8];
    const Skater *s = &g->sk[i];
    if (s->player >= 0) { snprintf(buf, sizeof(buf), "P%d", s->player + 1); return buf; }
    if (i == 0 && Keeper(g)) return ShooterName(g, ri);
    if (ri) {
        const char *name = s->team == 0 ? ri->crewNames[i % TEAM_SIZE] : ri->rivalNames[i % TEAM_SIZE];
        if (name && name[0]) return name;
    }
    return Team_ForSide(s->team, ri ? ri->rivals : 0)->kids[i % TEAM_SIZE];
}

/* What skater i wears in this game: the crew's five places put on the
 * locker room's gear when ri->crew is set. */
static Look SkaterLook(const Game *g, int i, const RenderInfo *ri) {
    const Skater *s = &g->sk[i];
    if (i == 0 && Keeper(g)) return PlainLook(ShooterTeam(g), ShooterKid(g));
    Look k = PlainLook(Team_ForSide(s->team, ri ? ri->rivals : 0), i);
    if (s->team == 0 && ri && ri->crew) WearCrew(&k, ri->crew, i % TEAM_SIZE);
    return k;
}

/* ------------------------------------------------------------ the kids */

/* How a kid stands this moment: screen positions, with the facing and the
 * speed as the game has them (world terms). */
typedef struct {
    Vector2 f;          /* the feet */
    float fx, fy;       /* where the stick points: a unit vector */
    float vx, vy;       /* how fast it's going: the scarf and a long toque stream behind */
    float stride;       /* -1..1: the legs scissor as it skates */
    float bob;          /* the upper body dips this far (the stride, breathing) */
    float wave;         /* the scarf's flutter: a phase */
    Vector2 blade;      /* the stick's blade on the ice */
    float charge;       /* 0, or how far a slapshot is wound up (0..1) */
    bool shovel;        /* the break: a shovel, not a stick */
    bool noStick;       /* knocked flat: the stick's gone, the arms hang */
    bool chestNumber;   /* the locker room: the number on the front */
    bool blink, dizzy;  /* eyes shut; knocked silly */
} KidPose;

/* The kid's proportions, feet up: about 49 pixels to the top of the toque
 * (the blocky sprite was 36). Only drawing: the game's sizes don't change. */
#define KID_HIP 11.8f
#define KID_HEM 15.8f
#define KID_SHOULDER 30.6f
#define KID_HEAD 37.0f
#define KID_HEAD_R 7.1f

static void KidShadow(Vector2 f) { DrawEllipseV((Vector2){f.x, f.y + 1.2f}, 13.0f, 4.6f, (Color){40, 60, 110, 70}); }

/* The head, its face (or the back of it, all hair) and its eyes. */
static void KidHead(Vector2 h, const Look *k, const KidPose *p, bool back) {
    Disc(h, KID_HEAD_R, k->hair);
    if (back) return;
    DrawCircleV((Vector2){h.x + p->fx * 1.5f, h.y + 0.6f}, KID_HEAD_R - 0.6f, kSkin);
    float ex = h.x + p->fx * 2.2f, ey = h.y + 1.2f;
    for (int e = -1; e <= 1; e += 2) {
        Vector2 eye = {ex + 2.15f * (float)e, ey};
        if (p->dizzy) {
            DrawLineEx((Vector2){eye.x - 0.8f, eye.y - 0.8f}, (Vector2){eye.x + 0.8f, eye.y + 0.8f}, 0.5f, kInk);
            DrawLineEx((Vector2){eye.x - 0.8f, eye.y + 0.8f}, (Vector2){eye.x + 0.8f, eye.y - 0.8f}, 0.5f, kInk);
        } else if (p->blink) {
            DrawLineEx((Vector2){eye.x - 0.8f, eye.y + 0.3f}, (Vector2){eye.x + 0.8f, eye.y + 0.3f}, 0.5f, kInk);
        } else {
            DrawEllipseV(eye, 0.78f, 1.15f, kInk);
            DrawCircleV((Vector2){eye.x + 0.25f, eye.y - 0.45f}, 0.32f, (Color){255, 255, 255, 230});
        }
        DrawEllipseV((Vector2){ex + 3.7f * (float)e, ey + 2.1f}, 1.25f, 0.7f, (Color){238, 132, 122, 120}); /* cold cheeks */
    }
    if (k->scarf == GEAR_SCARF_NONE) DrawLineEx((Vector2){ex - 0.8f, ey + 3.3f}, (Vector2){ex + 0.8f, ey + 3.3f}, 0.45f, (Color){150, 80, 70, 255});
}

/* The stick, the arms holding it and the mitts. */
static void KidArms(const Look *k, const KidPose *p, Vector2 sl, Vector2 sr, float ux, float uy) {
    float side = p->fx >= 0.0f ? 1.0f : -1.0f;
    Color mitt = k->toque;
    if (p->noStick) {
        Limb(sl, (Vector2){ux - 7.9f, uy - 19.0f}, 3.0f, k->jersey);
        Limb(sr, (Vector2){ux + 7.9f, uy - 19.0f}, 3.0f, k->jersey);
        Disc((Vector2){ux - 7.9f, uy - 18.4f}, 1.9f, mitt);
        Disc((Vector2){ux + 7.9f, uy - 18.4f}, 1.9f, mitt);
        return;
    }
    Vector2 top = {ux + side * 0.8f + p->fx * 1.2f, uy - 18.2f}, low;
    if (p->charge > 0.0f) {
        /* winding up a slapshot: the stick swings back and up, the higher the longer it's held */
        float c = p->charge, a0 = atan2f(p->blade.y - top.y, p->blade.x - top.x), a1 = side > 0.0f ? 4.2f : -1.06f;
        if (side < 0.0f && a0 < a1) a0 += 2.0f * PI; /* back round underneath, never over the front */
        float e = 1.0f - (1.0f - c) * (1.0f - c), a = a0 + (a1 - a0) * e, len = 21.0f + 6.5f * c;
        Vector2 grip = {top.x - side * 2.6f * c, top.y - 3.9f * c};
        Vector2 end = {grip.x + cosf(a) * len, grip.y + sinf(a) * len};
        float hx = p->fx * (1.0f - c) - side * 0.7f * c, hy = p->fy * 0.4f * (1.0f - c) + 0.7f * c, hn = sqrtf(hx * hx + hy * hy);
        Vector2 toe = hn > 0.01f ? (Vector2){end.x + hx / hn * 6.0f, end.y + hy / hn * 6.0f} : end;
        Vector2 butt = Lerp2(end, grip, 1.12f);
        Stick(butt, end, toe, k->stick);
        top = grip;
        low = Lerp2(grip, end, 0.22f);
    } else if (p->shovel) {
        Vector2 b = p->blade;
        Limb(Lerp2(b, top, 1.12f), b, 1.5f, (Color){120, 90, 60, 255});
        Box((Rectangle){b.x - 4.2f, b.y - 7.8f, 8.4f, 9.2f}, 1.6f, (Color){96, 106, 126, 255});
        DrawRectangleRec((Rectangle){b.x - 3.0f, b.y - 6.6f, 6.0f, 1.0f}, (Color){150, 160, 180, 255});
        low = Lerp2(top, b, 0.4f);
    } else {
        Vector2 b = p->blade, toe = {b.x + p->fx * 6.0f, b.y + p->fy * 2.4f};
        float dx = top.x - b.x, dy = top.y - b.y, l = sqrtf(dx * dx + dy * dy);
        Vector2 butt = l > 0.01f ? (Vector2){top.x + dx / l * 2.6f, top.y + dy / l * 2.6f} : top;
        Stick(butt, b, toe, k->stick);
        low = Lerp2(top, b, 0.36f);
    }
    /* the near arm bends out to the lower hand, the far one comes down the side and in to the top */
    Color sleeve = Shade(k->jersey, 0.86f);
    Vector2 near = side > 0.0f ? sr : sl, far = side > 0.0f ? sl : sr;
    Vector2 nearElbow = {near.x + side * 2.2f, near.y + 6.4f}, farElbow = {far.x - side * 0.8f, far.y + 7.4f};
    Limb(far, farElbow, 2.5f, sleeve);
    Limb(farElbow, top, 2.3f, sleeve);
    Limb(near, nearElbow, 2.5f, sleeve);
    Limb(nearElbow, low, 2.3f, sleeve);
    Disc(top, 1.95f, mitt);
    Disc(low, 1.95f, mitt);
}

/* A kid on skates in their gear, the feet at p->f. */
static void DrawKid(const Look *k, const KidPose *p) {
    float x = p->f.x, y = p->f.y;
    float lean = fmaxf(-1.5f, fminf(1.5f, p->vx * 0.5f));
    float ux = x + lean, uy = y + p->bob; /* the upper body leans into the stride */
    bool back = p->fy <= -0.6f;           /* skating away up the ice: we see its back */
    Vector2 sl = {ux - 6.6f, uy - KID_SHOULDER + 2.8f}, sr = {ux + 6.6f, uy - KID_SHOULDER + 2.8f};
    Vector2 h = {ux + p->fx * 0.6f, uy - KID_HEAD};
    /* the scarf's loose end streams away from where it's going (toward us, going up the ice) */
    float trail = p->vx > 0.2f ? -1.0f : (p->vx < -0.2f ? 1.0f : -1.0f);
    float drift = k->scarf == GEAR_SCARF_LONG ? 2.0f : 1.0f; /* a long scarf trails twice as far */
    Vector2 knot = {h.x + trail * 4.6f, h.y + 6.8f};
    Vector2 tail = {knot.x + (-p->vx * 3.6f + trail * 2.0f) * drift, knot.y + (-p->vy * 2.4f + 6.5f) * drift};
    Vector2 sag = {(knot.x + tail.x) * 0.5f, fmaxf(knot.y, tail.y) + 2.0f};
    bool tailFront = p->vy < -0.3f;
    /* going away from us, the stick and the arms are out in front, behind the body from here */
    if (back) KidArms(k, p, sl, sr, ux, uy);
    if (!tailFront) ScarfTail(knot, sag, tail, k, p->wave);
    /* legs: socks in the jersey colour with a trim stripe, skates */
    for (int leg = -1; leg <= 1; leg += 2) {
        float lg = (float)leg;
        Vector2 hip = {ux + lg * 2.7f, uy - KID_HIP}, ankle = {x + lg * 2.7f - lg * p->stride * 2.6f, y - 2.6f};
        Limb(hip, ankle, 3.4f, k->jersey);
        Stroke(Lerp2(hip, ankle, 0.30f), Lerp2(hip, ankle, 0.44f), 3.4f, k->trim);
        float toe = p->fx * 0.9f;
        Box((Rectangle){ankle.x - 2.5f + toe, y - 3.8f, 5.4f, 2.9f}, 1.2f, kSkate);
        Limb((Vector2){ankle.x - 2.9f + toe, y - 0.4f}, (Vector2){ankle.x + 3.3f + toe, y - 0.4f}, 0.5f, kSteel);
    }
    Box((Rectangle){ux - 7.0f, uy - KID_HEM - 2.2f, 14.0f, 7.4f}, 2.6f, kPants);
    /* the jersey, with its number on the back (or, in the locker room, the front) */
    Torso t = {ux, uy - KID_SHOULDER, uy - KID_HEM, 7.7f, 3.8f};
    JerseyDraw(&t, k, back);
    if (k->number >= 0 && (back || (p->chestNumber && !Crested(k->jerseyStyle))))
        JerseyNumber(&t, NumberRow(k->jerseyStyle), k->number, k->jersey, NumberInk(k->jersey, k->trim));
    if (tailFront) ScarfTail(knot, sag, tail, k, p->wave);
    KidHead(h, k, p, back);
    ScarfWrap(h.x, h.y + 5.3f, 12.8f, k);
    Toque(h, k, p->vx, p->wave * 0.6f);
    if (!back) KidArms(k, p, sl, sr, ux, uy);
}

/* Knocked flat on the ice, seeing stars. */
static void DrawKidDown(const Look *k, Vector2 f, float t) {
    DrawEllipseV((Vector2){f.x + 4.0f, f.y + 1.0f}, 27.0f, 5.0f, (Color){40, 60, 110, 70});
    KidPose p = {{0.0f, 0.0f}, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, t * 4.0f, {0.0f, 0.0f}, 0.0f, false, true, false, false, true};
    rlPushMatrix();
    rlTranslatef(f.x - 21.0f, f.y - 4.0f, 0.0f);
    rlRotatef(90.0f, 0.0f, 0.0f, 1.0f); /* lying along the ice, the head toward the right */
    DrawKid(k, &p);
    rlPopMatrix();
    Vector2 head = {f.x - 21.0f + KID_HEAD, f.y - 4.0f};
    for (int s = 0; s < 3; s++) {
        float a = t * 6.0f + (float)s * 2.1f;
        Vector2 c = {head.x + cosf(a) * 10.0f, head.y - 10.0f + sinf(a) * 3.0f};
        Star5(c, 2.6f, kGold);
    }
}

static void Skater_(const Game *g, int i, const Look *look, bool shovel, Vector2 feetOverride, bool useOverride) {
    const Skater *s = &g->sk[i];
    Vector2 f = useOverride ? feetOverride : Render_ToScreen(s->pos);
    float vx = Fx_ToFloat(s->vel.x), vy = Fx_ToFloat(s->vel.y), speed = sqrtf(vx * vx + vy * vy);
    KidShadow(f);
    if (s->player >= 0 && !useOverride) {
        Color pc = Render_PlayerColor(s->player);
        DrawEllipseLinesV((Vector2){f.x, f.y + 1.2f}, 18.5f, 7.2f, pc);
        DrawEllipseLinesV((Vector2){f.x, f.y + 1.2f}, 17.5f, 6.4f, pc);
    }
    if (s->stun > 0 && !useOverride) {
        DrawKidDown(look, f, (float)fmod(sTime, 2.0 * PI)); /* its motions turn whole circles in that */
        return;
    }
    float stride = speed > 0.3f ? sinf(sStride[i]) : 0.0f;
    KidPose p = {f, Fx_ToFloat(s->face.x), Fx_ToFloat(s->face.y), vx, vy, stride, -fabsf(stride) * 0.7f, (float)fmod(sTime * 8.0, 10.0 * PI) + (float)i,
                 useOverride ? (Vector2){f.x + 18.0f, f.y + 2.0f} : Render_ToScreen(Game_StickPoint(s)),
                 s->charge > 0 && !useOverride ? fminf(1.0f, (float)s->charge / 40.0f) : 0.0f, shovel, false, false, false, false};
    DrawKid(look, &p);
}

/* ------------------------------------------------------------ goalies */

/* The player playing a team's goalie, or -1 for the computer. */
static int GoaliePlayer(const Game *g, int t) {
    int p = g->gk[t].player;
    return g->gk[t].present && g->setup.goalieBy[t] != 0 && p >= 0 && p < MAX_PLAYERS ? p : -1;
}

/* What a goalie wears (toque: the paint on the mask). The crew's goalie is
 * gk[0], or gk[1] when a player is in goal against the town's shooters; in
 * the locker room's gear it takes the crew's jersey and its own number. */
static Look GoalieLook(const Game *g, int t, const RenderInfo *ri) {
    bool crew = t == 0 || Keeper(g);
    Look k = PlainLook(Team_ForSide(crew ? 0 : t, ri ? ri->rivals : 0), 0);
    if (crew && ri && ri->crew) {
        k.jerseyStyle = Fit(ri->crew->jerseyStyle, GEAR_JERSEY, GEAR_JERSEY_PLAIN);
        k.number = ri->crew->goalieNumber % 100;
    }
    return k;
}

enum { GLOVE_SIDE, GLOVE_ON_PUCK, GLOVE_CATCH };
enum { GPOSE_STAND, GPOSE_FLY, GPOSE_SPRAWL };

typedef struct {
    Vector2 f;          /* the feet */
    float s;            /* +1: it faces right, out from the left net; -1 the other way */
    int pose;           /* GPOSE_*: crouched, the butterfly (knees in, pads flared), sprawled after a save */
    int glove;          /* GLOVE_*: at the side, down on a puck, up with a puck caught in it */
    bool poking;        /* a poke check: the stick shoved out to poke */
    Vector2 poke;
    float reach;        /* how far along the ice its blade lies (a poke checker's is further out) */
} GoaliePose;

/* the goalie's tallest point above its feet, for the tag over it */
static float GoalieTop(int pose) { return pose == GPOSE_STAND ? 53.0f : pose == GPOSE_FLY ? 45.0f : 42.0f; }

static const Color kPad = {244, 244, 240, 255};

/* A leg pad, standing (tall) or flat out on the ice, with stripes in the team's colour. */
static void LegPad(Rectangle r, bool flat, Color stripe) {
    Box(r, 3.0f, kPad);
    for (int k = 0; k < 2; k++) {
        float at = k == 0 ? 0.30f : 0.62f, th = k == 0 ? 1.9f : 1.1f;
        if (flat) DrawRectangleRec((Rectangle){r.x + r.width * at, r.y + 0.7f, th, r.height - 1.4f}, stripe);
        else DrawRectangleRec((Rectangle){r.x + 0.7f, r.y + r.height * at, r.width - 1.4f, th}, stripe);
    }
    DrawRectangleRec(flat ? (Rectangle){r.x + 1.0f, r.y + r.height - 1.3f, r.width - 2.0f, 0.9f} : (Rectangle){r.x + r.width - 1.6f, r.y + 1.2f, 1.0f, r.height - 2.4f},
                     (Color){150, 156, 178, 160}); /* the shaded side */
}

/* The mask: white, the team's paint on top, a cage over the face. */
static void Mask(Vector2 m, float s, Color paint) {
    Disc(m, 7.2f, (Color){236, 238, 242, 255});
    Wedge(m, 7.2f, 7.2f, 192.0f, 348.0f, paint);
    DrawCircleV((Vector2){m.x - 2.4f, m.y - 4.2f}, 1.2f, Alpha(WHITE, 0.6f));
    Rectangle cage = {m.x + s * 1.2f - 3.8f, m.y - 1.5f, 7.6f, 6.9f};
    RoundRect(cage, 2.4f, (Color){48, 52, 68, 255});
    Color bar = {214, 218, 228, 255};
    for (int b = 1; b <= 3; b++) DrawLineEx((Vector2){cage.x + 1.95f * (float)b, cage.y + 0.5f}, (Vector2){cage.x + 1.95f * (float)b, cage.y + cage.height - 0.8f}, 0.5f, bar);
    DrawLineEx((Vector2){cage.x + 0.6f, cage.y + 2.4f}, (Vector2){cage.x + cage.width - 0.6f, cage.y + 2.4f}, 0.5f, bar);
    DrawLineEx((Vector2){cage.x + 0.8f, cage.y + 4.7f}, (Vector2){cage.x + cage.width - 0.8f, cage.y + 4.7f}, 0.5f, bar);
}

static void Blocker(Vector2 c, Color stripe) {
    Box((Rectangle){c.x - 4.0f, c.y - 5.6f, 8.0f, 11.0f}, 2.0f, kPad);
    RoundRect((Rectangle){c.x - 2.8f, c.y - 4.3f, 5.6f, 2.8f}, 1.0f, stripe);
}

static void Glove(Vector2 c, float s, bool puck) {
    Disc(c, 5.4f, kLeather);
    DrawCircleV((Vector2){c.x + s * 0.9f, c.y + 0.4f}, 3.0f, (Color){108, 70, 36, 255});
    DrawCircleV((Vector2){c.x - s * 2.2f, c.y - 2.4f}, 1.2f, (Color){196, 142, 90, 255});
    if (puck) {
        DrawEllipseV((Vector2){c.x + s * 0.9f, c.y + 0.4f}, 3.0f, 1.8f, kInk);
        DrawEllipseV((Vector2){c.x + s * 0.4f, c.y - 0.1f}, 1.3f, 0.6f, (Color){100, 104, 122, 255});
    }
}

/* A goalie, in its pose, feet at p->f. */
static void DrawGoalie(const Look *lk, const GoaliePose *p) {
    float x = p->f.x, y = p->f.y, s = p->s;
    Color stick = {186, 136, 78, 255};
    bool stand = p->pose == GPOSE_STAND, fly = p->pose == GPOSE_FLY;
    /* the pads and the skates */
    if (stand) {
        for (int side = -1; side <= 1; side += 2) {
            float px = x + (float)side * 9.0f;
            Box((Rectangle){px - 3.6f + s * 0.8f, y - 2.5f, 7.2f, 2.5f}, 1.0f, kSkate);
            LegPad((Rectangle){px - 4.5f, y - 18.6f, 9.0f, 17.4f}, false, lk->jersey);
        }
    } else {
        float len = fly ? 18.0f : 21.5f, hgt = fly ? 8.0f : 7.0f;
        LegPad((Rectangle){x - 6.0f - len, y - hgt - 0.6f, len, hgt}, true, lk->jersey);
        LegPad((Rectangle){x + 6.0f, y - hgt - 0.6f, len, hgt}, true, lk->jersey);
    }
    float waist = stand ? y - 17.0f : (fly ? y - 9.0f : y - 6.6f); /* where the pants meet the pads */
    Box((Rectangle){x - 10.6f, waist - 8.0f, 21.2f, 8.4f}, 3.0f, kPants);
    Torso t = {x, waist - 22.0f, waist - 6.8f, 13.2f, 5.0f};
    JerseyDraw(&t, lk, false);
    if (lk->number >= 0 && !Crested(lk->jerseyStyle)) JerseyNumber(&t, NumberRow(lk->jerseyStyle), lk->number, lk->jersey, NumberInk(lk->jersey, lk->trim));
    Mask((Vector2){x + s * 0.8f, t.top - 6.0f}, s, lk->toque);
    /* the stick in the blocker hand: paddle down across the pads, blade along the ice */
    Vector2 shoulderB = {x - s * 11.2f, t.top + 3.4f}, shoulderG = {x + s * 11.2f, t.top + 3.4f};
    Vector2 blocker = stand ? (Vector2){x - s * 16.4f, waist - 13.5f} : (Vector2){x - s * (fly ? 17.6f : 19.8f), waist - 12.0f};
    if (p->poking) {
        /* a poke check: the stick shoved flat along the ice at the puck */
        Vector2 hand = {blocker.x, blocker.y + 3.0f}, tip = p->poke;
        float dx = tip.x - hand.x, dy = tip.y - hand.y, l = sqrtf(dx * dx + dy * dy);
        Vector2 u = l > 0.01f ? (Vector2){dx / l, dy / l} : (Vector2){s, 0.0f};
        Limb(hand, tip, 1.6f, stick);
        Limb(Lerp2(hand, tip, 0.55f), Lerp2(hand, tip, 0.86f), 3.4f, stick);
        Limb(tip, (Vector2){tip.x + u.x * 7.0f, tip.y + u.y * 3.0f}, 2.6f, kInk);
    } else {
        Vector2 heel = {x + s * 1.4f, y - 2.2f};
        Limb((Vector2){blocker.x, blocker.y + 3.0f}, heel, 1.6f, stick);
        Limb(Lerp2((Vector2){blocker.x, blocker.y + 3.0f}, heel, 0.62f), heel, 3.6f, stick);
        Limb(heel, (Vector2){x + s * (1.4f + p->reach), y - 0.9f}, 2.6f, kInk);
    }
    Limb(shoulderB, blocker, 4.2f, lk->jersey);
    Blocker(blocker, lk->jersey);
    /* the glove: at the side, down on a puck, or up with one in it */
    Vector2 glove;
    if (p->glove == GLOVE_ON_PUCK) glove = (Vector2){x + s * 10.5f, y - 3.8f};
    else if (p->glove == GLOVE_CATCH) glove = (Vector2){x + s * 17.6f, t.top - 1.0f};
    else glove = stand ? (Vector2){x + s * 17.2f, waist - 12.2f} : (Vector2){x + s * (fly ? 18.4f : 19.0f), p->pose == GPOSE_SPRAWL ? t.top - 2.0f : waist - 10.2f};
    if (p->glove == GLOVE_ON_PUCK) {
        DrawEllipseV((Vector2){glove.x + s * 4.4f, y + 0.6f}, 4.5f, 2.6f, kInk); /* the puck, tucked under it */
        DrawEllipseV((Vector2){glove.x + s * 3.4f, y}, 2.0f, 1.0f, (Color){90, 94, 110, 255});
    }
    Limb(shoulderG, glove, 4.2f, lk->jersey);
    Glove(glove, s, p->glove == GLOVE_CATCH);
}

/* A goalie in the game: crouched, sprawled after a save, holding on. A
 * player's goalie wears its player's ring, drops to the butterfly while
 * Shoot is held, and pokes its stick out at the puck. */
static void GoalieSprite(const Game *g, int t, const RenderInfo *ri) {
    const Goalie *k = &g->gk[t];
    Look lk = GoalieLook(g, t, ri);
    Vector2 f = Render_ToScreen(k->pos);
    float s = t == 0 ? 1.0f : -1.0f; /* it faces out toward the play */
    int pl = GoaliePlayer(g, t);
    DrawEllipseV((Vector2){f.x, f.y + 1.2f}, 22.0f, 6.5f, (Color){40, 60, 110, 70});
    if (pl >= 0) {
        Color pc = Render_PlayerColor(pl);
        DrawEllipseLinesV((Vector2){f.x, f.y + 1.2f}, 27.0f, 9.6f, pc);
        DrawEllipseLinesV((Vector2){f.x, f.y + 1.2f}, 26.0f, 8.8f, pc);
    }
    GoaliePose p = {f, s, GPOSE_STAND, GLOVE_SIDE, false, {0, 0}, k->style == GOALIE_POKER ? 21.0f : 13.0f};
    if (k->recover > 0) {
        p.pose = GPOSE_SPRAWL;
    } else {
        bool fly = pl >= 0 ? k->down != 0 : k->style == GOALIE_BUTTERFLY;
        p.pose = fly ? GPOSE_FLY : GPOSE_STAND;
        p.glove = k->hold > 0 ? (pl >= 0 ? GLOVE_CATCH : GLOVE_ON_PUCK) : GLOVE_SIDE;
        if (pl >= 0 && k->poke > 0 && p.glove == GLOVE_SIDE) {
            /* out and back over the poke's ten ticks, toward the puck */
            float e = k->poke >= 5 ? (float)(10 - k->poke) / 5.0f : (float)k->poke / 5.0f;
            float px = Fx_ToFloat(g->puck.pos.x) - Fx_ToFloat(k->pos.x), py = Fx_ToFloat(g->puck.pos.y) - Fx_ToFloat(k->pos.y);
            float l = sqrtf(px * px + py * py);
            if (l < 0.01f) { px = s; py = 0.0f; l = 1.0f; }
            float out = (12.0f + 26.0f * Clamp01(e)) / l;
            p.poking = true;
            p.poke = WorldF(Fx_ToFloat(k->pos.x) + px * out, Fx_ToFloat(k->pos.y) + py * out);
        }
    }
    DrawGoalie(&lk, &p);
}

/* ------------------------------------------------------------ the resurfacing machines */

/* Drawn side on, facing m->d (squeezed toward 0 while it turns). */
typedef struct { Vector2 p; float d; } Rig;

static float RX(const Rig *m, float lx) { return m->p.x + lx * m->d; }
static void RRect(const Rig *m, float lx, float ly, float w, float h, Color c) {
    float a = RX(m, lx), b = RX(m, lx + w);
    int x0 = (int)floorf(fminf(a, b) + 0.5f), x1 = (int)floorf(fmaxf(a, b) + 0.5f);
    if (x1 <= x0) x1 = x0 + 1;
    DrawRectangle(x0, (int)(m->p.y + ly), x1 - x0, (int)h, c);
}
static void RWheel(const Rig *m, float lx, float ly, float r, Color tyre, Color hub) {
    float sx = fmaxf(fabsf(m->d), 0.3f);
    int cx = (int)RX(m, lx), cy = (int)(m->p.y + ly);
    DrawEllipse(cx, cy, r * sx, r, tyre);
    DrawEllipse(cx, cy, r * 0.42f * sx, r * 0.42f, hub);
}
static void RLine(const Rig *m, float lx0, float ly0, float lx1, float ly1, float w, Color c) {
    DrawLineEx((Vector2){RX(m, lx0), m->p.y + ly0}, (Vector2){RX(m, lx1), m->p.y + ly1}, w, c);
}

/* The town rink's: an old farm tractor towing a water tank, a wet cloth dragging behind. */
static void Tractor(const Rig *m) {
    Color tyre = {34, 32, 36, 255}, red = {196, 52, 40, 255}, tank = {168, 178, 190, 255}, tankDark = {120, 130, 146, 255}, hub = {236, 196, 64, 255};
    DrawEllipse((int)RX(m, -34), (int)m->p.y + 1, 66.0f * fabsf(m->d) + 14.0f, 6, (Color){40, 60, 110, 60});
    RRect(m, -88, -10, 6, 7, tankDark);                     /* the drip bar (the cloth is on the ice: Mat) */
    RLine(m, -86, -6, -91, 0, 1, (Color){60, 60, 66, 255});
    RWheel(m, -62, -5, 5, tyre, (Color){90, 90, 96, 255});
    RRect(m, -86, -28, 44, 20, tank);                       /* the tank */
    RRect(m, -86, -28, 44, 3, (Color){206, 214, 226, 255});
    RRect(m, -76, -28, 2, 20, tankDark);
    RRect(m, -54, -28, 2, 20, tankDark);
    RRect(m, -68, -32, 9, 4, tankDark);
    RLine(m, -42, -9, -16, -9, 2, (Color){60, 60, 66, 255}); /* the drawbar */
    RWheel(m, -6, -12, 12, tyre, hub);
    RRect(m, -20, -27, 26, 5, red);                          /* the mudguard */
    RRect(m, 0, -25, 30, 13, red);                           /* the bonnet */
    RRect(m, 0, -25, 30, 2, (Color){236, 112, 92, 255});
    RRect(m, 28, -23, 4, 10, (Color){60, 60, 66, 255});      /* the grille */
    RWheel(m, 22, -6, 6, tyre, hub);
    RRect(m, 16, -37, 3, 12, (Color){52, 52, 58, 255});       /* the exhaust */
    float puff = (float)fmod(sTime * 1.6f, 1.0f);
    DrawCircle((int)RX(m, 18), (int)(m->p.y - 40.0f - puff * 12.0f), 2.0f + puff * 3.0f, (Color){200, 200, 210, (unsigned char)(160.0f * (1.0f - puff))});
    /* at the wheel, somebody's dad in a toque */
    RRect(m, -16, -31, 9, 4, (Color){40, 40, 46, 255});
    RRect(m, -15, -43, 10, 13, (Color){70, 96, 150, 255});
    RRect(m, -15, -43, 10, 2, (Color){236, 196, 64, 255});
    RRect(m, -13, -51, 8, 8, (Color){236, 196, 160, 255});
    RRect(m, -14, -55, 10, 5, (Color){200, 58, 50, 255});
    RLine(m, -6, -39, 6, -33, 2, (Color){70, 96, 150, 255});
    RLine(m, 4, -36, 8, -30, 2, (Color){30, 30, 34, 255});
}

/* The arena's: a proper ice resurfacer. */
static void Resurfacer(const Rig *m) {
    Color tyre = {30, 30, 36, 255}, body = {236, 238, 242, 255}, hub = {170, 176, 190, 255};
    DrawEllipse((int)RX(m, -10), (int)m->p.y + 1, 60.0f * fabsf(m->d) + 14.0f, 6, (Color){40, 60, 110, 60});
    RRect(m, -64, -13, 14, 13, (Color){70, 76, 92, 255});      /* the conditioner (its towel is on the ice: Mat) */
    RRect(m, -52, -33, 88, 27, body);
    RRect(m, -52, -21, 88, 5, kLineBlue);
    RRect(m, -52, -15, 88, 1, kLineRed);
    RRect(m, -48, -43, 56, 10, (Color){214, 218, 226, 255});   /* the snow tank */
    RRect(m, -48, -43, 56, 2, (Color){250, 250, 252, 255});
    RRect(m, 14, -47, 22, 14, (Color){44, 48, 60, 255});       /* the cab */
    RRect(m, 18, -53, 10, 12, (Color){30, 40, 84, 255});       /* the driver */
    RRect(m, 20, -60, 7, 7, (Color){236, 196, 160, 255});
    RRect(m, 19, -63, 9, 3, (Color){200, 40, 50, 255});
    RRect(m, 26, -61, 4, 1, (Color){200, 40, 50, 255});
    RLine(m, 36, -33, 31, -54, 2, (Color){70, 74, 92, 255});
    RLine(m, 28, -48, 33, -44, 2, kInk);
    bool on = (float)fmod(sTime * 3.0f, 1.0f) < 0.5f;               /* the beacon */
    RRect(m, -10, -48, 5, 5, on ? (Color){255, 170, 40, 255} : (Color){150, 90, 30, 255});
    if (on) DrawCircle((int)RX(m, -8), (int)m->p.y - 46, 8, (Color){255, 170, 40, 60});
    RWheel(m, -36, -7, 8, tyre, hub);
    RWheel(m, 22, -7, 8, tyre, hub);
}

static void Machine(const Game *g, const Shape *s) {
    MachPose mp = MachineAt(s, g->phaseTicks);
    Rig m = {WorldF(mp.x, mp.y), mp.d};
    if (g->setup.venue == VENUE_ARENA) Resurfacer(&m);
    else Tractor(&m);
}

/* ------------------------------------------------------------ the drills' props */

#define SLALOM_GATES 5
#define SLALOM_LIMIT 3600 /* ticks: a minute to get through */

static bool Drilling(const Game *g) { return g->setup.mode == MODE_DRILL; }
static int PropCount(const Game *g) { return g->drill.propCount < DRILL_PROPS ? g->drill.propCount : DRILL_PROPS; }

/* A rectangle w x h whose top left is (lx, ly) from a pivot, turned deg round the pivot. */
static void RotRect(Vector2 pivot, float lx, float ly, float w, float h, float deg, Color c) {
    DrawRectanglePro((Rectangle){pivot.x, pivot.y, w, h}, (Vector2){-lx, -ly}, deg, c);
}

/* how high a net's crossbar stands, to the top of the bar (the cans sit on it) */
static float NetTop(const Game *g) { return g->setup.venue == VENUE_POND ? 18.0f : 22.0f; }

static const Color kCanLabels[4] = {{214, 64, 52, 255}, {62, 150, 84, 255}, {58, 108, 214, 255}, {236, 186, 48, 255}};

/* A tin can with a coloured label, its foot at foot, turned deg (0 upright):
 * outlined dark so it stands out against the net's red frame and the snow. */
static void Can(Vector2 foot, float deg, Color label) {
    RotRect(foot, -4, -12, 9, 12, deg, (Color){22, 26, 44, 255});
    RotRect(foot, -3, -11, 7, 10, deg, (Color){196, 202, 214, 255});
    RotRect(foot, -3, -11, 7, 1, deg, (Color){236, 240, 246, 255});
    RotRect(foot, -2, -10, 1, 9, deg, (Color){240, 244, 250, 255});
    RotRect(foot, 2, -10, 1, 9, deg, (Color){140, 148, 166, 255});
    RotRect(foot, -3, -8, 7, 4, deg, label);
    RotRect(foot, -2, -8, 1, 4, deg, Shade(label, 1.3f));
    RotRect(foot, -3, -2, 7, 1, deg, (Color){150, 158, 176, 255});
}

#define CAN_FLY_TICKS 26
#define CAN_FLY_DIST 95.0f /* world units: off the bar, back over the net and into the snow */

/* A can knocked off the bar: up and back along its fly in an arc,
 * turning over, then lying in the snow behind the net. All from its
 * downTicks, so a replayed drill draws the same. */
static void KnockedCan(const Game *g, const Prop *p, Color label) {
    float fx = Fx_ToFloat(p->fly.x), fy = Fx_ToFloat(p->fly.y), t = (float)p->downTicks;
    if (fx == 0.0f && fy == 0.0f) fx = 1.0f;
    float side = fx >= 0.0f ? 1.0f : -1.0f, u = Clamp01(t / CAN_FLY_TICKS);
    float wx = Fx_ToFloat(p->pos.x) + fx * CAN_FLY_DIST * u, wy = Fx_ToFloat(p->pos.y) + fy * CAN_FLY_DIST * u;
    Vector2 ground = WorldF(wx, wy);
    if (u < 1.0f) {
        float z = NetTop(g) * (1.0f - u) + 34.0f * 4.0f * u * (1.0f - u);
        DrawEllipse((int)ground.x, (int)ground.y + 1, 4.0f, 1.6f, (Color){40, 60, 110, (unsigned char)(70.0f * (1.0f - z / 50.0f))});
        Can((Vector2){ground.x, ground.y - z}, side * 640.0f * u, label);
        return;
    }
    /* landed: it rolls a little further, then lies still */
    float roll = Smooth(0.0f, 14.0f, t - CAN_FLY_TICKS);
    Vector2 at = {ground.x + side * 5.0f * roll, ground.y};
    DrawEllipse((int)at.x, (int)at.y + 1, 5.0f, 1.6f, (Color){120, 140, 190, 80});
    Can(at, side * (90.0f + 180.0f * roll), label);
}

/* The cans on the net whose side of the ice they stand at. */
static void CansOn(const Game *g, int side) {
    for (int i = 0; i < PropCount(g); i++) {
        const Prop *p = &g->drill.prop[i];
        if (p->kind != PROP_CAN || (p->pos.x > 0) != (side == 1)) continue;
        Color label = kCanLabels[i % 4];
        if (p->down) {
            KnockedCan(g, p, label);
        } else {
            Vector2 at = Render_ToScreen(p->pos);
            Can((Vector2){at.x, at.y - NetTop(g)}, 0.0f, label);
        }
    }
}

/* One part of a boot: (lx, ly, w, h) for a boot whose toe points right, mirrored for dir -1. */
static void BootPart(Vector2 foot, int dir, float lx, float ly, float w, float h, float deg, Color c) {
    RotRect(foot, dir > 0 ? lx : -(lx + w), ly, w, h, deg, c);
}

/* A little winter boot, its sole on the ice at foot, the toe toward dir; deg tips it over. */
static void Boot(Vector2 foot, int dir, float deg) {
    Color leather = {124, 78, 46, 255}, dark = {80, 50, 32, 255}, fur = {242, 234, 216, 255}, sole = {40, 32, 30, 255};
    BootPart(foot, dir, -3, -2, 8, 2, deg, sole);
    BootPart(foot, dir, -3, -5, 8, 3, deg, leather);
    BootPart(foot, dir, -3, -10, 5, 5, deg, leather);
    BootPart(foot, dir, -1, -9, 1, 4, deg, dark);
    BootPart(foot, dir, 3, -4, 2, 1, deg, Shade(leather, 1.3f));
    BootPart(foot, dir, -4, -12, 7, 2, deg, fur);
}

/* The next gate's flag, planted in a boot: a pennant with the gate's number. */
static void GateFlag(Vector2 foot, int gate) {
    float wave = (float)sin(sTime * 6.0f + foot.y * 0.1f);
    Vector2 top = {foot.x, foot.y - 27.0f};
    DrawCircleV((Vector2){top.x + 5.0f, top.y + 4.0f}, 9.0f, Alpha(kGold, 0.18f + 0.08f * wave));
    DrawLineEx((Vector2){foot.x, foot.y - 11.0f}, top, 1.0f, (Color){70, 54, 40, 255});
    Tri(top, (Vector2){top.x + 11.0f, top.y + 4.0f + wave}, (Vector2){top.x, top.y + 9.0f}, kGold);
    if (gate >= 0 && gate <= 9) StrokeDigit(gate, top.x + 1.4f, top.y + 2.3f, 0.95f, 1.1f, 0.75f, kInk);
}

/* The far boot of its gate still standing (the flag goes in that one: one
 * in the near boot would stand right in front of the opening, the way we
 * look at it). */
static bool FarBoot(const Game *g, int i) {
    const Prop *p = &g->drill.prop[i];
    for (int k = 0; k < PropCount(g); k++) {
        const Prop *q = &g->drill.prop[k];
        if (k != i && q->kind == PROP_BOOT && q->group == p->group && !q->down && q->pos.y < p->pos.y) return false;
    }
    return true;
}

/* A drill's prop that stands up on the ice (drawn in depth order). */
static void DrawProp(const Game *g, int i) {
    const Prop *p = &g->drill.prop[i];
    Vector2 at = Render_ToScreen(p->pos);
    if (p->kind == PROP_PUCK) {
        if (p->down) return; /* taken: it's the puck in play now */
        DrawEllipse((int)at.x, (int)at.y, 4.5f, 2.6f, kInk);
        DrawEllipse((int)at.x - 1, (int)at.y - 1, 2.0f, 1.0f, (Color){90, 94, 110, 255});
        return;
    }
    if (p->kind != PROP_BOOT) return;
    if (!p->down) {
        Boot(at, 1, 0.0f);
        if (p->lit && FarBoot(g, i)) GateFlag(at, p->group + 1);
        return;
    }
    /* knocked over: it skids a little away from what hit it, falling onto its side */
    float t = (float)p->downTicks, side = p->fly.x >= 0 ? 1.0f : -1.0f, e = Smooth(0.0f, 14.0f, t);
    Vector2 slid = WorldF(Fx_ToFloat(p->pos.x) + Fx_ToFloat(p->fly.x) * 9.0f * e, Fx_ToFloat(p->pos.y) + Fx_ToFloat(p->fly.y) * 9.0f * e);
    Boot(slid, 1, side * 90.0f * Smooth(0.0f, 8.0f, t));
}

/* What the drills paint on the ice, under everything: the one-timers'
 * spots, a guide through the next gate and, once the gates are done, the
 * net to finish in. */
static void DrillFloor(const Game *g) {
    float pulse = 0.5f + 0.5f * (float)sin(sTime * 5.0f), ripple = (float)fmod(sTime * 0.9f, 1.0f);
    int boots[2], nb = 0;
    for (int i = 0; i < PropCount(g); i++) {
        const Prop *p = &g->drill.prop[i];
        Vector2 c = Render_ToScreen(p->pos);
        if (p->kind == PROP_SPOT) {
            if (p->lit) {
                DrawEllipse((int)c.x, (int)c.y, 24.0f, 24.0f * Y_SQUASH, Alpha(kGold, 0.16f + 0.14f * pulse));
                Ring(c, 24.0f, Alpha(kGold, 0.95f));
                Ring(c, 24.0f + 10.0f * ripple, Alpha(kGold, 0.6f * (1.0f - ripple)));
            } else {
                DrawEllipse((int)c.x, (int)c.y, 24.0f, 24.0f * Y_SQUASH, Alpha(kLineBlue, 0.10f));
                Ring(c, 24.0f, Alpha(kLineBlue, 0.45f));
            }
        } else if (p->kind == PROP_BOOT && p->lit && !p->down) {
            DrawEllipse((int)c.x, (int)c.y, 9.0f + 2.0f * pulse, 3.5f + pulse, Alpha(kGold, 0.42f));
        }
        if (p->kind == PROP_BOOT && p->lit && nb < 2) boots[nb++] = i;
    }
    if (nb == 2) {
        /* the line to cross, dashed between the next gate's two boots */
        Vector2 a = Render_ToScreen(g->drill.prop[boots[0]].pos), b = Render_ToScreen(g->drill.prop[boots[1]].pos);
        float len = hypotf(b.x - a.x, b.y - a.y);
        for (float d = 8.0f; d + 4.0f < len - 6.0f; d += 8.0f) {
            float t0 = d / len, t1 = (d + 4.0f) / len;
            DrawLineEx((Vector2){a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0}, (Vector2){a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1}, 2.0f,
                       Alpha(kGold, 0.45f + 0.35f * pulse));
        }
    }
    if (g->setup.drill == DRILL_SLALOM && g->drill.step >= SLALOM_GATES && !g->drill.finished) {
        /* through every gate: now the net */
        float gx = Fx_ToFloat(g->ice.goalX), nw = Fx_ToFloat(g->ice.netHalfW);
        Vector2 m = WorldF(gx - 12.0f, 0.0f);
        float rx = 18.0f + 3.0f * pulse, ry = nw * Y_SQUASH + 2.0f * pulse;
        DrawEllipse((int)m.x, (int)m.y, rx, ry, Alpha(kGold, 0.20f + 0.14f * pulse));
        DrawEllipseLines((int)m.x, (int)m.y, rx, ry, Alpha(kGold, 0.95f));
        DrawEllipseLines((int)m.x, (int)m.y, rx - 1.0f, ry - 1.0f, Alpha(kGold, 0.95f));
        DrawEllipseLines((int)m.x, (int)m.y, rx + 6.0f * ripple, ry + 6.0f * ripple, Alpha(kGold, 0.6f * (1.0f - ripple)));
    }
}

/* Seconds with a tenth, from ticks (up to 9999.9). */
static void Tenths(char *out, size_t size, long ticks) {
    if (ticks < 0) ticks = 0;
    if (ticks > 9999L * TICK_HZ) ticks = 9999L * TICK_HZ;
    snprintf(out, size, "%d.%d", (int)(ticks / TICK_HZ), (int)(ticks % TICK_HZ * 10 / TICK_HZ));
}

/* Where a drill's pop-ups go up: over the net it's aimed at, over you, over centre ice. */
static Vector2 OverNet(const Game *g) {
    Vector2 p = WorldF(Fx_ToFloat(g->ice.goalX), 0.0f);
    return (Vector2){p.x - 10.0f, p.y - 66.0f};
}
static Vector2 OverYou(const Game *g) {
    Vector2 p = Render_ToScreen(g->sk[0].pos);
    return (Vector2){p.x, p.y - 90.0f}; /* above the P1 tag */
}

/* What a try that just ended says, from drill.lastResult and lastPoints. */
static void DrillTryPop(const Game *g) {
    const Drill *d = &g->drill;
    Color good = kGold, bad = {255, 150, 130, 255};
    char t[48];
    switch (g->setup.drill) {
        case DRILL_CANS:
            if (d->lastResult == 1) {
                /* a can is worth 200 at most, so more means the rack's bonus came with it */
                bool rack = d->lastPoints > 200;
                snprintf(t, sizeof(t), "+%d", rack ? d->lastPoints - 150 : d->lastPoints);
                SpawnPop(t, OverNet(g), good);
                if (rack) SpawnPop("Rack cleared! +150", OverNet(g), good);
            } else {
                SpawnPop("Miss", OverNet(g), bad);
            }
            break;
        case DRILL_SLALOM:
            if (d->lastResult == 1) {
                snprintf(t, sizeof(t), "In! Time bonus +%d", d->lastPoints);
                SpawnPop(t, OverNet(g), good);
            } else if (d->step < SLALOM_GATES && g->puck.pos.x > g->ice.goalX) {
                SpawnPop("Skate the gates first", OverNet(g), bad);
            } else {
                SpawnPop("Lost it", OverYou(g), bad);
            }
            break;
        case DRILL_KEEPAWAY:
            /* a spell with the puck is over: they've got it, it's loose, or the time's up */
            if (d->lastResult == 1 && d->lastPoints > 0) {
                char h[16];
                Tenths(h, sizeof(h), d->lastPoints);
                snprintf(t, sizeof(t), "Held %s s: +%d", h, d->lastPoints);
                SpawnPop(t, OverYou(g), good);
            } else {
                SpawnPop("Lost it", OverYou(g), bad);
            }
            break;
        case DRILL_ONETIMER:
            if (d->lastResult == 1) {
                snprintf(t, sizeof(t), d->lastPoints >= 300 ? "One-timer! +%d" : "Goal +%d", d->lastPoints);
                SpawnPop(t, OverNet(g), good);
            } else {
                SpawnPop(g->gk[1].hold > 0 || g->gk[1].recover > 0 ? "Saved" : "No goal", OverNet(g), bad);
            }
            break;
        case DRILL_FACEOFF: {
            Vector2 at = WorldF(0.0f, 0.0f);
            at.y -= 84.0f;
            if (d->reaction < 0) {
                SpawnPop("Too early!", at, bad);
            } else if (d->lastResult == 1) {
                snprintf(t, sizeof(t), "Won it! %d.%02d s", d->reaction / TICK_HZ, d->reaction % TICK_HZ * 100 / TICK_HZ);
                SpawnPop(t, at, good);
            } else if (d->reaction < 99) {
                snprintf(t, sizeof(t), "Too slow: %d.%02d s", d->reaction / TICK_HZ, d->reaction % TICK_HZ * 100 / TICK_HZ);
                SpawnPop(t, at, bad);
            } else {
                SpawnPop("Too slow", at, bad);
            }
            break;
        }
        default: break;
    }
}

/* The drills' effects, from the tick's events: a clank of light where a
 * can stood, snow off a boot, a sparkle through a gate, the try's pop-up. */
static void DrillEvents(const Game *g) {
    const Drill *d = &g->drill;
    uint32_t ev = g->events;
    for (int i = 0; i < PropCount(g); i++) {
        const Prop *p = &d->prop[i];
        if (!p->down || p->downTicks > 0) continue; /* only this tick's */
        Vector2 at = Render_ToScreen(p->pos);
        if (p->kind == PROP_CAN && (ev & EV_CAN)) {
            at.y -= NetTop(g) + 4.0f;
            Spawn(PK_FLASH, at, (Vector2){0, 0}, 0.22f, 7.0f, (Color){255, 255, 236, 240});
            for (int k = 0; k < 5; k++) Spawn(PK_STAR, at, (Vector2){RandRange(-50, 70), RandRange(-90, -30)}, 0.6f, 1.6f, kGold);
            Burst(at, 6, 90.0f, (Color){214, 220, 232, 255}, PK_SNOW, 0.4f);
        } else if (p->kind == PROP_BOOT && (ev & EV_BOOT)) {
            Burst((Vector2){at.x, at.y - 5.0f}, 12, 100.0f, kSnow, PK_SNOW, 0.6f);
            sBootFlash = 1.0f;
            SpawnPop("Boot! +2 s", OverYou(g), (Color){255, 150, 130, 255});
        }
    }
    if (ev & EV_GATE) {
        /* the gate just skated through: the step has moved on past it */
        Vector2 c = {0, 0};
        int n = 0;
        for (int i = 0; i < PropCount(g); i++) {
            const Prop *p = &d->prop[i];
            if (p->kind != PROP_BOOT || p->group != d->step - 1) continue;
            Vector2 at = Render_ToScreen(p->pos);
            c.x += at.x;
            c.y += at.y;
            n++;
        }
        if (n > 0) {
            c.x /= (float)n;
            c.y /= (float)n;
            for (int k = 0; k < 10; k++) Spawn(PK_STAR, c, (Vector2){RandRange(-80, 80), RandRange(-110, -30)}, 0.7f, 1.8f, kGold);
            char t[32];
            if (d->count >= SLALOM_GATES) snprintf(t, sizeof(t), "Gate %d: now the net!", d->count);
            else snprintf(t, sizeof(t), "Gate %d", d->count);
            SpawnPop(t, OverYou(g), kGold); /* you're right there, skating through it */
        }
    }
    if (ev & EV_DRILL_TRY) {
        DrillTryPop(g);
        if (g->setup.drill == DRILL_FACEOFF && d->lastResult == 1 && d->reaction >= 0) sLastWin = d->reaction;
        if (d->lastResult == 1 && (g->setup.drill == DRILL_ONETIMER || g->setup.drill == DRILL_SLALOM)) {
            /* in the net: a drill's goals aren't the game's, so they get their own bit of snow and sparkle */
            Vector2 pk = Render_ToScreen(g->puck.pos);
            Burst(pk, 18, 130.0f, kSnow, PK_SNOW, 0.7f);
            for (int k = 0; k < 8; k++) Spawn(PK_STAR, pk, (Vector2){RandRange(-90, 50), RandRange(-120, -40)}, 0.7f, 1.8f, kGold);
        }
    }
    if (g->setup.drill == DRILL_CANS) {
        if (sLastRack >= 0 && d->step != sLastRack) {
            /* a fresh rack on the bar */
            for (int i = 0; i < PropCount(g); i++) {
                const Prop *p = &d->prop[i];
                if (p->kind != PROP_CAN || p->down) continue;
                Vector2 at = Render_ToScreen(p->pos);
                at.y -= NetTop(g) + 5.0f;
                for (int k = 0; k < 3; k++) Spawn(PK_STAR, at, (Vector2){RandRange(-30, 30), RandRange(-60, -20)}, 0.5f, 1.4f, (Color){236, 242, 255, 255});
            }
        }
        sLastRack = d->step;
    }
    if (sLastPhase == PH_READY && g->phase != PH_READY) sGoFlash = 0.5f;
}

/* ------------------------------------------------------------ the puck, and everything in depth order */

static void DrawPuck(const Game *g) {
    if (g->puck.buried > 0) return;
    int held = g->puck.heldBy;
    if (held >= 0 && held < 2 && g->gk[held].present && g->gk[held].hold > 0) return; /* under the goalie's glove */
    if (g->phase == PH_FACEOFF && !Game_PuckDropped(g)) {
        int left = g->dropAt - g->phaseTicks;
        if (left > 36) return;
        Vector2 c = WorldF(0, 0);
        float h = (float)left * 3.2f;
        DrawEllipse((int)c.x, (int)c.y, 4.5f * (1.0f - left / 60.0f), 2.0f, (Color){40, 60, 110, 90});
        DrawEllipse((int)c.x, (int)(c.y - h), 4.5f, 2.6f, kInk);
        return;
    }
    if (sTrailMax == TRAIL_LONG) {
        /* a slapshot leaves a streak, not just a few dots */
        for (int k = sTrailN - 1; k > 0; k--) {
            float f = 1.0f - (float)k / (float)TRAIL_LONG;
            DrawLineEx(sPuckTrail[k], sPuckTrail[k - 1], 1.0f + 3.0f * f, (Color){20, 24, 40, (unsigned char)(120.0f * f)});
        }
    }
    for (int k = sTrailN - 1; k > 0; k--) {
        int a = sTrailMax == TRAIL_SHORT ? 90 - k * 14 : 90 - k * 84 / sTrailMax;
        Color t = {20, 24, 40, (unsigned char)a};
        DrawEllipse((int)sPuckTrail[k].x, (int)sPuckTrail[k].y, 3.5f, 2.0f, t);
    }
    Vector2 p = Render_ToScreen(g->puck.pos);
    DrawEllipse((int)p.x, (int)p.y, 4.5f, 2.6f, kInk);
    DrawEllipse((int)p.x - 1, (int)p.y - 1, 2.0f, 1.0f, (Color){90, 94, 110, 255});
}

/* The pond's break: kids 0, 2 and 4 are out with the shovels (Shovellers). */
static bool Shovelling(const Game *g) { return g->phase == PH_BREAK && g->setup.venue == VENUE_POND && (float)g->phaseTicks / 220.0f <= 1.15f; }

/* skaters, goalies, nets, the puck, the break's machine and a drill's props, far to near */
static void Entities(const Game *g, const RenderInfo *ri) {
    int order[SKATERS + 6 + DRILL_PROPS];
    float key[SKATERS + 6 + DRILL_PROPS];
    int n = 0;
    bool shovelling = Shovelling(g);
    for (int i = 0; i < SKATERS; i++) {
        if (g->sk[i].benched || (shovelling && i % 2 == 0)) continue;
        order[n] = i;
        key[n++] = Fx_ToFloat(g->sk[i].pos.y);
    }
    for (int t = 0; t < 2; t++) {
        /* a net goes down just before its goalie, who stands in front of it */
        float netKey = 0.0f;
        if (g->gk[t].present) {
            float gy = Fx_ToFloat(g->gk[t].pos.y);
            netKey = gy - 0.01f;
            order[n] = 110 + t;
            key[n++] = gy;
        }
        order[n] = 100 + t;
        key[n++] = netKey;
    }
    /* the puck; on a stick it goes on top, so a skater's body never hides it */
    order[n] = 102; key[n++] = g->puck.carrier >= 0 ? 1e9f : Fx_ToFloat(g->puck.pos.y) + 0.5f;
    const Shape *shape = NULL;
    if (g->phase == PH_BREAK && g->ice.boards) {
        shape = ShapeOf(&g->ice);
        order[n] = 104;
        key[n++] = MachineAt(shape, g->phaseTicks).y;
    }
    if (Drilling(g)) {
        /* boots and spare pucks stand among the skaters (cans go with their net, spots are paint) */
        for (int i = 0; i < PropCount(g); i++) {
            const Prop *p = &g->drill.prop[i];
            if (p->kind != PROP_BOOT && !(p->kind == PROP_PUCK && !p->down)) continue;
            order[n] = 120 + i;
            key[n++] = Fx_ToFloat(p->pos.y);
        }
    }
    for (int a = 1; a < n; a++) {
        for (int b = a; b > 0 && key[b - 1] > key[b]; b--) {
            float tk = key[b]; key[b] = key[b - 1]; key[b - 1] = tk;
            int to = order[b]; order[b] = order[b - 1]; order[b - 1] = to;
        }
    }
    bool rink = g->setup.venue != VENUE_POND;
    for (int k = 0; k < n; k++) {
        if (order[k] == 100 || order[k] == 101) {
            Net(order[k] - 100, &g->ice, rink);
            if (Drilling(g)) CansOn(g, order[k] - 100);
        }
        else if (order[k] == 102) DrawPuck(g);
        else if (order[k] == 104) Machine(g, shape);
        else if (order[k] >= 120) DrawProp(g, order[k] - 120);
        else if (order[k] >= 110) GoalieSprite(g, order[k] - 110, ri);
        else {
            Look look = SkaterLook(g, order[k], ri);
            Skater_(g, order[k], &look, false, (Vector2){0, 0}, false);
        }
    }
}

/* A tag over a goalie a player is playing, and the time left holding on. */
static void GoalieTag(const Game *g, int t) {
    int pl = GoaliePlayer(g, t);
    if (pl < 0) return;
    const Goalie *k = &g->gk[t];
    Vector2 f = Render_ToScreen(k->pos);
    int top = (int)(f.y - GoalieTop(k->recover > 0 ? GPOSE_SPRAWL : k->down ? GPOSE_FLY : GPOSE_STAND));
    char tag[16];
    snprintf(tag, sizeof(tag), "P%d", pl + 1);
    Color c = Render_PlayerColor(pl);
    int y = top - 20;
    Render_TextCentred(tag, (int)f.x, y, 10, c);
    DrawTriangle((Vector2){f.x - 3, (float)y + 11}, (Vector2){f.x + 3, (float)y + 11}, (Vector2){f.x, (float)y + 15}, c);
    if (k->hold > 0 && g->phase == PH_PLAY) {
        /* the whistle comes at a second and a half: the bar runs down to it */
        float left = Clamp01(1.0f - (float)k->againstTicks / 90.0f);
        int bw = 24, bx = (int)f.x - bw / 2, by = y - 8;
        DrawRectangle(bx - 1, by - 1, bw + 2, 6, (Color){8, 10, 24, 210});
        DrawRectangle(bx, by, (int)((float)bw * left), 4, left < 0.3f && (float)fmod(sTime * 8.0f, 2.0f) < 1.0f ? WHITE : c);
    }
}

/* In goal: the kid skating in, by name. */
static void ShooterTag(const Game *g, const RenderInfo *ri) {
    const Skater *s = &g->sk[0];
    if (s->benched || (g->phase != PH_SO_READY && g->phase != PH_PLAY)) return;
    Vector2 f = Render_ToScreen(s->pos);
    Render_TextCentred(ShooterName(g, ri), (int)f.x, (int)f.y - 64, 10, (Color){236, 242, 255, 230});
}

static void Tags(const Game *g, const RenderInfo *ri) {
    for (int t = 0; t < 2; t++) GoalieTag(g, t);
    if (Keeper(g)) ShooterTag(g, ri);
    bool shovelling = Shovelling(g);
    for (int i = 0; i < SKATERS; i++) {
        const Skater *s = &g->sk[i];
        if (s->player < 0 || s->benched || (shovelling && i % 2 == 0)) continue; /* off shovelling (Entities): no tag over empty ice */
        Vector2 f = Render_ToScreen(s->pos);
        char tag[8];
        snprintf(tag, sizeof(tag), "P%d", s->player + 1);
        Color c = Render_PlayerColor(s->player);
        int y = (int)f.y - (s->stun > 0 ? 30 : 66); /* above the toque */
        Render_TextCentred(tag, (int)f.x, y, 10, c);
        DrawTriangle((Vector2){f.x - 3, (float)y + 11}, (Vector2){f.x + 3, (float)y + 11}, (Vector2){f.x, (float)y + 15}, c);
        if (s->charge >= 3) {
            /* the slapshot's wind-up, full at 40 ticks (a tap is a wrist shot: no bar for that) */
            float k = fminf(1.0f, (float)s->charge / 40.0f);
            int bw = 24, bx = (int)f.x - bw / 2, by = y - 8;
            DrawRectangle(bx - 1, by - 1, bw + 2, 6, (Color){8, 10, 24, 210});
            Color fill = k >= 1.0f ? ((float)fmod(sTime * 8.0f, 2.0f) < 1.0f ? (Color){255, 255, 255, 255} : kGold) : c;
            DrawRectangle(bx, by, (int)((float)bw * k), 4, fill);
        }
    }
}

static void Shovellers(const Game *g, const RenderInfo *ri) {
    if (!Shovelling(g)) return;
    float progress = (float)g->phaseTicks / 220.0f;
    float x = -440.0f + 880.0f * progress;
    for (int row = 0; row < 3; row++) {
        int i = row * 2 % SKATERS;
        Vector2 feet = WorldF(x - 16.0f - (row % 2) * 10.0f, -130.0f + row * 130.0f);
        Look look = SkaterLook(g, i, ri);
        Skater_(g, i, &look, true, feet, true);
        DrawEllipse((int)feet.x + 18, (int)feet.y, 8, 4, (Color){250, 252, 255, 220});
    }
}

/* WIND: snow driven across the ice, each flake with a streak behind it */
static void WindStreaks(const Game *g) {
    if (V2_IsZero(g->wind)) return;
    Vector2 d = WindDir(g);
    Color c = g->setup.venue == VENUE_POND ? (Color){255, 255, 255, 255} : (Color){150, 172, 206, 255};
    for (int i = 0; i < STREAK_N; i++) {
        const Streak *s = &sStreaks[i];
        Vector2 head = {s->x, s->y}, mid = {s->x - d.x * s->len * 0.4f, s->y - d.y * s->len * 0.4f}, tail = {s->x - d.x * s->len, s->y - d.y * s->len};
        DrawLineEx(mid, tail, 1.0f, Alpha(c, 0.22f));
        DrawLineEx(head, mid, 1.5f, Alpha(c, 0.5f));
        DrawRectangle((int)head.x - 1, (int)head.y - 1, 2 + (i % 3 == 0), 2 + (i % 3 == 0), Alpha(c, 0.9f));
    }
}

/* ------------------------------------------------------------ HUD */

#define BOARD_X 250
#define BOARD_Y 8
#define BOARD_W 460
#define BOARD_H 58

static const char *SideName(int side, const RenderInfo *ri) {
    if (side == 1 && ri && ri->rivalName && ri->rivalName[0]) return ri->rivalName;
    return Team_ForSide(side, ri ? ri->rivals : 0)->name;
}

/* First to N (King of the pond): both a goal away. */
static bool GamePoint(const Game *g) {
    int n = g->setup.goalsToWin;
    return n > 0 && g->score[0] == n - 1 && g->score[1] == n - 1;
}

static void PeriodLine(const Game *g, char *line, size_t size) {
    if (g->setup.goalsToWin > 0) {
        if (GamePoint(g)) snprintf(line, size, "NEXT GOAL WINS");
        else snprintf(line, size, "FIRST TO %d", g->setup.goalsToWin);
        return;
    }
    if (Game_SuddenDeath(g)) {
        snprintf(line, size, "SUDDEN DEATH");
        return;
    }
    int secs = Game_ClockSeconds(g);
    static const char *const kPeriod[3] = {"1ST", "2ND", "3RD"};
    int p = g->period - 1;
    snprintf(line, size, "%s  %d:%02d", kPeriod[p < 0 ? 0 : p > 2 ? 2 : p], secs / 60, secs % 60);
}

/* A team's name cut to fit w pixels at size 10 (a friend's crew can have a
 * name 23 letters long). Two buffers: both names can be out at once. */
static const char *FitName(const char *name, int w) {
    static char buf[2][32];
    static int which = 0;
    which ^= 1;
    char *out = buf[which];
    snprintf(out, sizeof(buf[0]), "%s", name ? name : "");
    if (Render_TextWidth(out, 10) <= w) return out;
    for (int n = (int)strlen(out) - 1; n > 1; n--) {
        snprintf(out, sizeof(buf[0]), "%.*s..", n, name);
        if (Render_TextWidth(out, 10) <= w) break;
    }
    return out;
}

/* the pond's wooden sign */
static void PondSign(void) {
    int x = BOARD_X, w = BOARD_W, y = BOARD_Y, h = BOARD_H;
    DrawRectangle(x + 3, y + 4, w, h, (Color){0, 0, 0, 90});
    DrawRectangle(x, y, w, h, (Color){120, 78, 46, 255});
    for (int k = 1; k < 3; k++) DrawLine(x + 4, y + k * h / 3, x + w - 4, y + k * h / 3, (Color){96, 60, 34, 255});
    DrawRectangleLines(x, y, w, h, (Color){70, 44, 26, 255});
    DrawRectangle(x - 2, y - 2, 6, 6, (Color){200, 200, 210, 255});
    DrawRectangle(x + w - 4, y - 2, 6, 6, (Color){200, 200, 210, 255});
}

static void Scoreboard(const Game *g, const RenderInfo *ri) {
    int rivals = ri ? ri->rivals : 0;
    int x = BOARD_X, w = BOARD_W, y = BOARD_Y;
    PondSign();
    const TeamStyle *a = Team_ForSide(0, rivals), *b = Team_ForSide(1, rivals);
    const char *bn = FitName(SideName(1, ri), 130);
    char num[12];
    DrawRectangle(x + 12, y + 12, 10, 10, RGB(a->jersey));
    Render_Text(FitName(a->name, 130), x + 28, y + 11, 10, (Color){250, 240, 220, 255});
    int bw = Render_TextWidth(bn, 10);
    DrawRectangle(x + w - 22, y + 12, 10, 10, RGB(b->jersey));
    Render_Text(bn, x + w - 28 - bw, y + 11, 10, (Color){250, 240, 220, 255});
    snprintf(num, sizeof(num), "%d", g->score[0]);
    Render_TextCentred(num, x + w / 2 - 40, y + 8, 30, kGold);
    snprintf(num, sizeof(num), "%d", g->score[1]);
    Render_TextCentred(num, x + w / 2 + 40, y + 8, 30, kGold);
    Render_TextCentred("-", x + w / 2, y + 12, 20, (Color){250, 240, 220, 255});
    char line[40];
    PeriodLine(g, line, sizeof(line));
    Render_TextCentred(line, x + w / 2, y + 40, 10, (Color){250, 240, 220, 255});
}

/* the town rink's old scoreboard, hung on chains from the roof */
static void RinkBoardFrame(void) {
    int x = BOARD_X, y = BOARD_Y, w = BOARD_W, h = BOARD_H;
    for (int k = 0; k < 2; k++) {
        int cx = k == 0 ? x + 50 : x + w - 53;
        for (int yy = -1; yy < y; yy += 4) DrawRectangle(cx, yy, 3, 3, (Color){74, 74, 80, 255});
    }
    DrawRectangle(x + 3, y + 4, w, h, (Color){0, 0, 0, 90});
    DrawRectangle(x, y, w, h, (Color){92, 62, 38, 255});
    DrawRectangleLines(x, y, w, h, (Color){54, 36, 22, 255});
    DrawRectangle(x + 5, y + 5, w - 10, h - 10, (Color){18, 22, 20, 255});
    for (int k = 0; k < 4; k++) DrawRectangle(k % 2 ? x + w - 4 : x + 2, k < 2 ? y + 2 : y + h - 4, 2, 2, (Color){214, 200, 160, 255});
}

/* the arena's big screen, hanging over centre ice */
static void JumboFrame(void) {
    int x = BOARD_X, y = BOARD_Y, w = BOARD_W, h = BOARD_H;
    DrawRectangle(x + 70, 0, 2, y, (Color){60, 64, 84, 255});
    DrawRectangle(x + w - 72, 0, 2, y, (Color){60, 64, 84, 255});
    DrawRectangle(x - 10, y - 6, w + 20, h + 20, (Color){16, 18, 26, 255});
    DrawRectangle(x - 10, y - 6, w + 20, 2, (Color){74, 80, 106, 255});
    DrawRectangleGradientV(x, y, w, h, (Color){18, 30, 70, 255}, (Color){8, 12, 34, 255});
    DrawRectangleLines(x - 1, y - 1, w + 2, h + 2, (Color){90, 170, 255, 150});
    for (int i = 0; i < w; i += 10) {
        float v = (float)sin((double)i * 0.05 - sTime * (3.0 + 6.0 * sHype));
        Color c = v > 0.3f ? (Color){90, 170, 255, 255} : (v < -0.5f ? (Color){255, 255, 255, 255} : (Color){30, 50, 110, 255});
        DrawRectangle(x + i + 1, y + h + 4, 8, 4, c);
    }
}

static void BoardMatch(const Game *g, const RenderInfo *ri, Color label, Color digits, Color clock) {
    int x = BOARD_X, y = BOARD_Y, w = BOARD_W;
    int rivals = ri ? ri->rivals : 0;
    const TeamStyle *a = Team_ForSide(0, rivals), *b = Team_ForSide(1, rivals);
    const char *bn = FitName(SideName(1, ri), 130);
    DrawRectangle(x + 12, y + 12, 10, 10, RGB(a->jersey));
    Render_Text(FitName(a->name, 130), x + 28, y + 11, 10, label);
    DrawRectangle(x + w - 22, y + 12, 10, 10, RGB(b->jersey));
    Render_Text(bn, x + w - 28 - Render_TextWidth(bn, 10), y + 11, 10, label);
    char num[12];
    for (int t = 0; t < 2; t++) {
        int cx = x + w / 2 + (t == 0 ? -40 : 40);
        snprintf(num, sizeof(num), "%d", g->score[t]);
        DrawRectangle(cx - 17, y + 6, 34, 32, Alpha(digits, 0.12f));
        Render_TextCentred(num, cx, y + 8, 30, digits);
    }
    Render_TextCentred("-", x + w / 2, y + 12, 20, label);
    char line[40];
    PeriodLine(g, line, sizeof(line));
    Render_TextCentred(line, x + w / 2, y + 40, 10, clock);
}

static void BoardShootout(const Game *g, Color label, Color digits, Color accent) {
    int x = BOARD_X, y = BOARD_Y;
    char buf[32];
    Render_Text("SHOOTOUT", x + 16, y + 11, 10, accent);
    int shot = g->phase == PH_SO_READY ? g->soAttempts + 1 : g->soAttempts;
    snprintf(buf, sizeof(buf), "Shot %d", shot > 0 ? shot : 1);
    Render_Text(buf, x + 16, y + 29, 10, label);
    Render_TextCentred("GOALS", x + 186, y + 6, 10, label);
    snprintf(buf, sizeof(buf), "%d", g->score[0]);
    Render_TextCentred(buf, x + 186, y + 19, 30, digits);
    Render_TextCentred("STREAK", x + 286, y + 6, 10, label);
    snprintf(buf, sizeof(buf), "%d", g->soStreak);
    Render_TextCentred(buf, x + 286, y + 19, 20, digits);
    snprintf(buf, sizeof(buf), "best %d", g->soBestStreak);
    Render_TextCentred(buf, x + 286, y + 41, 10, label);
    Render_TextCentred("MISSES", x + 392, y + 6, 10, label);
    for (int k = 0; k < 3; k++) {
        Vector2 c = {(float)(x + 370 + 22 * k), (float)(y + 33)};
        bool miss = k < g->soMisses;
        DrawCircleV(c, 8.0f, miss ? (Color){206, 46, 50, 255} : (Color){0, 0, 0, 110});
        DrawCircleLinesV(c, 8.0f, label);
        if (miss) {
            DrawLineEx((Vector2){c.x - 4, c.y - 4}, (Vector2){c.x + 4, c.y + 4}, 2, WHITE);
            DrawLineEx((Vector2){c.x + 4, c.y - 4}, (Vector2){c.x - 4, c.y + 4}, 2, WHITE);
        }
    }
}

/* ------------------------------------------------------------ the drills' board and In goal's */

static const Color kMedalColour[MEDAL_COUNT] = {{150, 160, 190, 255}, {214, 136, 62, 255}, {212, 220, 234, 255}, {250, 206, 84, 255}};
static const char *const kMedalWord[MEDAL_COUNT] = {"NO MEDAL", "BRONZE", "SILVER", "GOLD!"};

/* A medal on a ribbon, its disc centred at (cx, cy), r its radius. */
static void MedalIcon(int medal, int cx, int cy, int r) {
    if (medal <= MEDAL_NONE || medal >= MEDAL_COUNT) return;
    Color c = kMedalColour[medal], dark = Shade(c, 0.62f);
    float fr = (float)r;
    Quad((Vector2){cx - fr * 0.9f, cy - fr * 2.4f}, (Vector2){cx - fr * 0.2f, cy - fr * 2.4f}, (Vector2){cx + fr * 0.15f, cy - fr * 0.6f},
         (Vector2){cx - fr * 0.45f, cy - fr * 0.6f}, (Color){52, 84, 196, 255});
    Quad((Vector2){cx + fr * 0.2f, cy - fr * 2.4f}, (Vector2){cx + fr * 0.9f, cy - fr * 2.4f}, (Vector2){cx + fr * 0.45f, cy - fr * 0.6f},
         (Vector2){cx - fr * 0.15f, cy - fr * 0.6f}, (Color){206, 52, 60, 255});
    DrawCircle(cx + 1, cy + 2, fr, (Color){0, 0, 0, 70});
    DrawCircle(cx, cy, fr, c);
    DrawCircleLines(cx, cy, fr * 0.72f, dark);
    DrawPoly((Vector2){(float)cx, (float)cy}, 5, fr * 0.42f, -90.0f, dark);
    DrawCircle(cx - r / 3, cy - r / 3, fr * 0.18f, Alpha(WHITE, 0.7f));
}

/* The slalom's medals are times; its points are 100 a gate and, finished,
 * the ticks under a minute, so a target's time is what's left of it. */
static long SlalomTicks(long points) { return SLALOM_LIMIT - (points - 100L * SLALOM_GATES); }

/* The medal targets along the board's foot: reached ones lit, the next one
 * to go for picked out. */
static void MedalTargets(const Game *g, int right, int y, Color label) {
    int drill = g->setup.drill;
    bool slalom = drill == DRILL_SLALOM;
    long points = g->drill.points, time = (long)g->drill.clock + g->drill.penalty;
    int next = -1;
    bool reached[MEDAL_COUNT] = {false}, gone[MEDAL_COUNT] = {false};
    for (int m = MEDAL_BRONZE; m <= MEDAL_GOLD; m++) {
        long target = Game_DrillTarget(drill, m);
        if (slalom) {
            reached[m] = g->drill.finished && time <= SlalomTicks(target);
            gone[m] = !reached[m] && (time > SlalomTicks(target) || g->drill.done);
        } else {
            reached[m] = points >= target;
        }
    }
    /* the next: the lowest not reached yet (the slalom: the best still in reach) */
    for (int m = MEDAL_BRONZE; m <= MEDAL_GOLD; m++)
        if (!reached[m] && !gone[m]) { next = m; if (!slalom) break; }
    if (g->drill.done) next = -1;
    char text[MEDAL_COUNT][16];
    int width[MEDAL_COUNT], total = 0;
    for (int m = MEDAL_BRONZE; m <= MEDAL_GOLD; m++) {
        long target = Game_DrillTarget(drill, m);
        if (slalom) Tenths(text[m], sizeof(text[m]), SlalomTicks(target));
        else snprintf(text[m], sizeof(text[m]), "%ld", target);
        width[m] = 14 + Render_TextWidth(text[m], 10);
        total += width[m] + (m < MEDAL_GOLD ? 10 : 0);
    }
    float pulse = 0.5f + 0.5f * (float)sin(sTime * 6.0f);
    int x = right - total;
    for (int m = MEDAL_BRONZE; m <= MEDAL_GOLD; m++) {
        Vector2 c = {(float)x + 5.0f, (float)y + 5.0f};
        Color mc = kMedalColour[m];
        if (reached[m]) {
            DrawCircleV(c, 5.0f, mc);
            DrawCircleV((Vector2){c.x - 1.5f, c.y - 1.5f}, 1.2f, Alpha(WHITE, 0.8f));
        } else {
            DrawCircleV(c, 5.0f, (Color){0, 0, 0, 120});
            DrawCircleLinesV(c, 5.0f, Alpha(mc, gone[m] ? 0.35f : 0.9f));
        }
        if (m == next) DrawCircleLinesV(c, 7.0f + pulse, Alpha(WHITE, 0.5f + 0.5f * pulse));
        Color tc = reached[m] ? mc : (m == next ? WHITE : Alpha(label, gone[m] ? 0.35f : 0.65f));
        Render_Text(text[m], x + 14, y + 1, 10, tc);
        if (gone[m]) DrawLine(x + 13, y + 6, x + width[m] - 1, y + 6, Alpha(label, 0.5f));
        x += width[m] + 10;
    }
}

/* The drill's board, in the venue's frame: its name, the count, the clock
 * (the slalom's time with its penalties, the faceoff on), the points and
 * the medals. */
static void DrillBoard(const Game *g, Color label, Color digits, Color clock, Color accent) {
    int x = BOARD_X, y = BOARD_Y, w = BOARD_W, drill = g->setup.drill;
    const Drill *d = &g->drill;
    char name[32], buf[48], small[48] = "";
    snprintf(name, sizeof(name), "%s", Game_DrillName(drill));
    for (char *c = name; *c; c++) *c = (char)toupper((unsigned char)*c);
    Render_Text(name, x + 16, y + 8, 10, accent);
    const char *under = "TIME LEFT";
    long shown = d->clock;
    switch (drill) {
        case DRILL_CANS:
            snprintf(buf, sizeof(buf), "Cans %d", d->count);
            if (d->streak > 1) snprintf(small, sizeof(small), "%d in a row", d->streak);
            break;
        case DRILL_SLALOM:
            snprintf(buf, sizeof(buf), "Gates %d/%d", d->count < SLALOM_GATES ? d->count : SLALOM_GATES, SLALOM_GATES);
            if (d->penalty > 0) {
                char p[16];
                Tenths(p, sizeof(p), d->penalty);
                snprintf(small, sizeof(small), "Boots +%s s", p);
            }
            under = "TIME";
            shown = (long)d->clock + d->penalty;
            break;
        case DRILL_KEEPAWAY: {
            char h[16];
            Tenths(h, sizeof(h), d->held);
            snprintf(buf, sizeof(buf), "Held %s s", h);
            break;
        }
        case DRILL_ONETIMER:
            snprintf(buf, sizeof(buf), "One-timers %d", d->count);
            if (d->streak > 1) snprintf(small, sizeof(small), "%d in a row", d->streak);
            break;
        case DRILL_FACEOFF:
            if (d->tries > 0) snprintf(buf, sizeof(buf), "Won %d of %d", d->count, d->tries);
            else snprintf(buf, sizeof(buf), "Won 0");
            if (sLastWin >= 0) {
                char r[16];
                snprintf(r, sizeof(r), "%d.%02d", sLastWin / TICK_HZ, sLastWin % TICK_HZ * 100 / TICK_HZ);
                snprintf(small, sizeof(small), "Last win %s s", r);
            }
            break;
        default: buf[0] = 0; break;
    }
    Render_Text(buf, x + 16, y + 22, 20, label);
    if (small[0]) Render_Text(small, x + 16, y + 44, 10, Alpha(label, 0.8f));
    /* the clock, or which faceoff it is */
    if (drill == DRILL_FACEOFF) {
        int no = d->step + 1 < 10 ? d->step + 1 : 10;
        snprintf(buf, sizeof(buf), "%d/10", no);
        under = "FACEOFF";
    } else {
        Tenths(buf, sizeof(buf), shown);
    }
    Render_TextCentred(buf, x + 214, y + 6, 30, digits);
    Render_TextCentred(under, x + 214, y + 40, 10, clock);
    if (drill == DRILL_SLALOM && sBootFlash > 0.0f) {
        Color red = {255, 96, 80, (unsigned char)(255.0f * Clamp01(sBootFlash * 2.0f))};
        Render_Text("+2.0", x + 214 + Render_TextWidth(buf, 30) / 2 + 6, y + 6 - (int)(6.0f * (1.0f - sBootFlash)), 20, red);
    }
    /* the points and the medals */
    Render_Text("POINTS", x + w - 16 - Render_TextWidth("POINTS", 10), y + 6, 10, label);
    snprintf(buf, sizeof(buf), "%ld", (long)d->points);
    Render_Text(buf, x + w - 16 - Render_TextWidth(buf, 20), y + 18, 20, digits);
    MedalTargets(g, x + w - 14, y + 42, label);
}

/* In goal: the shots, your saves, and the goals against out of three. */
static void BoardKeeper(const Game *g, Color label, Color digits, Color accent) {
    int x = BOARD_X, y = BOARD_Y;
    char buf[32];
    Render_Text("IN GOAL", x + 16, y + 11, 10, accent);
    int shot = g->phase == PH_SO_READY ? g->soAttempts + 1 : g->soAttempts;
    snprintf(buf, sizeof(buf), "Shot %d", shot > 0 ? shot : 1);
    Render_Text(buf, x + 16, y + 29, 10, label);
    Render_TextCentred("SAVES", x + 200, y + 6, 10, label);
    snprintf(buf, sizeof(buf), "%d", Game_KeeperSaves(g));
    Render_TextCentred(buf, x + 200, y + 19, 30, digits);
    Render_TextCentred("GOALS AGAINST", x + 370, y + 6, 10, label);
    for (int k = 0; k < 3; k++) {
        Vector2 c = {(float)(x + 348 + 22 * k), (float)(y + 28)};
        bool in = k < g->score[0];
        DrawCircleV(c, 8.0f, in ? (Color){206, 46, 50, 255} : (Color){0, 0, 0, 110});
        DrawCircleLinesV(c, 8.0f, label);
        if (in) {
            DrawEllipse((int)c.x, (int)c.y + 1, 4.5f, 2.6f, kInk);
            DrawEllipse((int)c.x - 1, (int)c.y, 2.0f, 1.0f, (Color){120, 124, 140, 255});
        }
    }
    Render_TextCentred("three and you're out", x + 370, y + 41, 10, Alpha(label, 0.75f));
}

/* the day's twist, with a little picture of it (the wind's arrow points its way) */
static void TwistBadge(const Game *g, int x, int y) {
    int tw = g->setup.twist;
    if (tw <= TWIST_NONE || tw >= TWIST_COUNT) return;
    const char *name = Game_TwistName(tw);
    int w = Render_TextWidth(name, 10) + 30, h = 16;
    DrawRectangle(x, y, w, h, (Color){14, 18, 44, 225});
    DrawRectangleLines(x, y, w, h, Alpha(kGold, 0.8f));
    Vector2 c = {(float)x + 10.0f, (float)y + 8.0f};
    if (tw == TWIST_WIND) {
        Vector2 d = WindDir(g), p = {-d.y, d.x};
        Vector2 tip = {c.x + d.x * 6.0f, c.y + d.y * 6.0f}, tail = {c.x - d.x * 5.0f, c.y - d.y * 5.0f};
        DrawLineEx(tail, tip, 2, WHITE);
        Tri(tip, (Vector2){tip.x - d.x * 4.0f + p.x * 3.0f, tip.y - d.y * 4.0f + p.y * 3.0f}, (Vector2){tip.x - d.x * 4.0f - p.x * 3.0f, tip.y - d.y * 4.0f - p.y * 3.0f}, WHITE);
    } else if (tw == TWIST_BLIZZARD) {
        for (int k = 0; k < 3; k++) {
            float a = (float)k * 1.047f + 0.52f;
            DrawLineEx((Vector2){c.x - cosf(a) * 5.0f, c.y - sinf(a) * 5.0f}, (Vector2){c.x + cosf(a) * 5.0f, c.y + sinf(a) * 5.0f}, 1, WHITE);
        }
    } else if (tw == TWIST_GLASS_ICE) {
        Quad((Vector2){c.x, c.y - 5}, (Vector2){c.x + 5, c.y}, (Vector2){c.x, c.y + 5}, (Vector2){c.x - 5, c.y}, (Color){170, 220, 255, 255});
    } else {
        DrawRectangleLines((int)c.x - 4, (int)c.y - 3, 8, 6, (Color){255, 120, 120, 255});
    }
    Render_Text(name, x + 20, y + 3, 10, kGold);
}

/* the extra line under the scoreboard */
static void InfoLine(const RenderInfo *ri, int y) {
    if (!ri || !ri->banner || !ri->banner[0]) return;
    Backing(SCREEN_W / 2, y, Render_TextWidth(ri->banner, 10) + 24, 16);
    Render_TextCentred(ri->banner, SCREEN_W / 2, y + 3, 10, kGold);
}

static void Hud(const Game *g, const RenderInfo *ri) {
    int venue = g->setup.venue;
    bool so = g->setup.mode == MODE_SHOOTOUT, arena = venue == VENUE_ARENA, drill = Drilling(g);
    if (venue == VENUE_POND && !so) {
        if (drill) {
            PondSign();
            DrillBoard(g, (Color){250, 240, 220, 255}, kGold, (Color){250, 240, 220, 255}, (Color){255, 222, 150, 255});
        } else {
            Scoreboard(g, ri);
        }
    } else {
        if (arena) JumboFrame();
        else RinkBoardFrame();
        if (drill) DrillBoard(g, arena ? (Color){220, 232, 255, 255} : kPaper, arena ? WHITE : kAmber, arena ? kAmber : (Color){255, 100, 76, 255}, kGold);
        else if (so && Keeper(g)) BoardKeeper(g, arena ? (Color){170, 200, 255, 255} : kPaper, arena ? WHITE : kAmber, kGold);
        else if (so) BoardShootout(g, arena ? (Color){170, 200, 255, 255} : kPaper, arena ? WHITE : kAmber, kGold);
        else BoardMatch(g, ri, arena ? (Color){220, 232, 255, 255} : kPaper, arena ? WHITE : kAmber, arena ? kAmber : (Color){255, 100, 76, 255});
    }
    int under = BOARD_Y + BOARD_H + (arena ? 18 : 6);
    if (so) {
        TwistBadge(g, BOARD_X + 10, under);
        if (g->setup.twist != TWIST_NONE) under += 20;
    } else {
        TwistBadge(g, BOARD_X + 10, BOARD_Y + 38);
    }
    InfoLine(ri, under);
}

/* ------------------------------------------------------------ banners */

static const char *GoalieName(const Game *g, int t, const RenderInfo *ri) {
    if (ri && ri->goalieNames[t] && ri->goalieNames[t][0]) return ri->goalieNames[t];
    bool crew = t == 0 || Keeper(g); /* in goal, the crew's goalie guards the town's net */
    if (!crew && ri && ri->rivalName && ri->rivalName[0]) return NULL; /* a friend's crew: we don't know their goalie */
    return Team_ForSide(crew ? 0 : t, ri ? ri->rivals : 0)->goalie;
}

/* How tall the hint band at the foot of the screen is: 0 with no hint. */
static int HintHeight(const RenderInfo *ri) {
    if (!ri || !ri->hint || !ri->hint[0]) return 0;
    return Render_TextWidth(ri->hint, 20) <= SCREEN_W - 40 ? 32 : 22;
}

/* Where the players' prompts go (line 0 the first): near the foot of the
 * screen, or stacked upward from just above the hint band. */
static int PromptY(const RenderInfo *ri, int line) {
    int h = HintHeight(ri);
    return h == 0 ? 584 + line * 22 : SCREEN_H - h - 26 - line * 22;
}

static void SubLine(const char *msg, int y, Color c) {
    Backing(SCREEN_W / 2, y, Render_TextWidth(msg, 20) + 30, 32);
    Render_TextCentred(msg, SCREEN_W / 2, y + 6, 20, c);
}

static void ShootoutBanners(const Game *g, const RenderInfo *ri) {
    if (g->phase == PH_SO_READY) {
        BannerText("GET SET", SCREEN_W / 2, 150, 40, (Color){240, 248, 255, 255});
        const Skater *s = &g->sk[0];
        if (s->player >= 0) {
            char msg[80];
            const char *key = ri ? ri->shootKey[s->player] : NULL;
            if (key && key[0]) snprintf(msg, sizeof(msg), "P%d: skate in and shoot (%s)", s->player + 1, key);
            else snprintf(msg, sizeof(msg), "P%d: skate in and shoot", s->player + 1);
            Render_TextCentred(msg, SCREEN_W / 2, PromptY(ri, 0), 20, Render_PlayerColor(s->player));
        }
        return;
    }
    if (g->phase != PH_SO_RESULT) return;
    const Goalie *k = &g->gk[1];
    bool saved = k->hold > 0 || k->recover > 0 || sSoSaved;
    bool scored = !saved && g->soStreak > 0;
    float t = (float)g->phaseTicks;
    int size = t < 10 ? 40 + (int)t * 3 : 70;
    char msg[80];
    const char *who = GoalieName(g, 1, ri);
    if (scored) {
        BannerText("SCORE!", SCREEN_W / 2, 124, size, kGold);
        if (g->soStreak == 1) snprintf(msg, sizeof(msg), "That's one");
        else if (g->soStreak == g->soBestStreak) snprintf(msg, sizeof(msg), "%d in a row: your best yet", g->soStreak);
        else snprintf(msg, sizeof(msg), "%d in a row", g->soStreak);
    } else if (saved) {
        BannerText("SAVED", SCREEN_W / 2, 124, size, (Color){150, 210, 255, 255});
        snprintf(msg, sizeof(msg), k->hold > 0 ? "%s smothers it" : "%s gets a pad on it", who ? who : "The goalie");
    } else {
        BannerText("MISSED", SCREEN_W / 2, 124, size, (Color){255, 150, 130, 255});
        snprintf(msg, sizeof(msg), "Miss %d of 3", g->soMisses);
    }
    if (!scored && g->soMisses >= 3) snprintf(msg, sizeof(msg), "Three misses: that's the shootout");
    if (t > 16) SubLine(msg, 206, (Color){255, 255, 255, 255});
}

/* In goal: who's skating in, then how it went, from the goalie's side. */
static void KeeperBanners(const Game *g, const RenderInfo *ri) {
    int pl = GoaliePlayer(g, 1);
    if (g->phase == PH_SO_READY) {
        char t[64];
        snprintf(t, sizeof(t), "%s skates in", ShooterName(g, ri));
        for (char *c = t; *c; c++) *c = (char)toupper((unsigned char)*c);
        BannerText(t, SCREEN_W / 2, 150, 40, (Color){240, 248, 255, 255});
        int trait = g->sk[0].trait;
        if (trait > TRAIT_NONE && trait < TRAIT_COUNT) {
            char m[96];
            int n = snprintf(m, sizeof(m), "%s: ", Game_TraitName(trait));
            if (n > 0 && n < (int)sizeof(m) - 1) {
                snprintf(m + n, sizeof(m) - (size_t)n, "%s", Game_TraitWords(trait));
                m[n] = (char)tolower((unsigned char)m[n]); /* "Sniper: puts it where they aim" */
            }
            SubLine(m, 206, kGold);
        }
        if (pl >= 0) {
            char msg[80];
            const char *key = ri ? ri->shootKey[pl] : NULL;
            if (key && key[0]) snprintf(msg, sizeof(msg), "P%d in goal: hold %s to drop and cover the ice", pl + 1, key);
            else snprintf(msg, sizeof(msg), "P%d in goal: stop the shot", pl + 1);
            Render_TextCentred(msg, SCREEN_W / 2, PromptY(ri, 0), 20, Render_PlayerColor(pl));
        }
        return;
    }
    if (g->phase != PH_SO_RESULT) return;
    const Goalie *k = &g->gk[1];
    bool saved = k->hold > 0 || k->recover > 0 || sSoSaved;
    bool scored = sSoGoal || (!saved && g->soStreak > 0);
    float t = (float)g->phaseTicks;
    int size = t < 10 ? 40 + (int)t * 3 : 70;
    char msg[80];
    if (scored) {
        BannerText("GOAL", SCREEN_W / 2, 124, size, (Color){255, 130, 110, 255});
        if (g->score[0] >= 3) snprintf(msg, sizeof(msg), "Three goals: that's it");
        else snprintf(msg, sizeof(msg), "%s scores: %d of 3", ShooterName(g, ri), g->score[0]);
    } else {
        BannerText(saved ? "SAVED!" : sSoPoked ? "POKED AWAY!" : "WIDE!", SCREEN_W / 2, 124, size, (Color){150, 210, 255, 255});
        int saves = Game_KeeperSaves(g);
        if (saves == 1) snprintf(msg, sizeof(msg), "That's one save");
        else snprintf(msg, sizeof(msg), "%d saves", saves);
    }
    if (t > 16) SubLine(msg, 206, (Color){255, 255, 255, 255});
}

static void FaceoffBanners(const Game *g, const RenderInfo *ri) {
    if (!Game_PuckDropped(g)) {
        if ((Game_SuddenDeath(g) || GamePoint(g)) && g->phaseTicks < g->dropAt - 36) BannerText("NEXT GOAL WINS", SCREEN_W / 2, 150, 30, kGold);
        else BannerText(g->dropAt - g->phaseTicks > 36 ? "GET READY" : "WATCH THE PUCK", SCREEN_W / 2, 150, 30, (Color){240, 248, 255, 255});
    } else if (g->phaseTicks - g->dropAt < 30) {
        BannerText("GO!", SCREEN_W / 2, 140, 50, kGold);
    }
    for (int t = 0; t < 2; t++) {
        if (g->falseStart[t] <= 0) continue;
        Vector2 f = Render_ToScreen(g->sk[g->centre[t]].pos);
        Render_TextCentred("TOO EARLY!", (int)f.x, (int)f.y - 80, 10, (Color){255, 120, 120, 255}); /* above the P1 tag */
    }
    int line = 0;
    for (int t = 0; t < 2 && ri; t++) {
        const Skater *c = &g->sk[g->centre[t]];
        if (c->player < 0 || !ri->passKey[c->player]) continue;
        char msg[64];
        snprintf(msg, sizeof(msg), "P%d: press %s when the puck drops", c->player + 1, ri->passKey[c->player]);
        Render_TextCentred(msg, SCREEN_W / 2, PromptY(ri, line), 20, Render_PlayerColor(c->player));
        line++;
    }
}

/* A drill's pop-ups: a few words that float up from where it happened and fade. */
static void Pops(void) {
    for (int i = 0; i < POP_MAX; i++) {
        const Pop *p = &sPops[i];
        if (p->life <= 0.0f) continue;
        float k = p->life / p->max, a = k < 0.35f ? k / 0.35f : 1.0f;
        int y = (int)(p->at.y - (1.0f - k) * 26.0f), w = MeasureText(p->text, p->size), x = (int)p->at.x - w / 2;
        x = x < 6 ? 6 : (x + w > SCREEN_W - 6 ? SCREEN_W - 6 - w : x);
        Color ink = Alpha(kInk, a);
        for (int dx = -2; dx <= 2; dx += 2)
            for (int dy = -2; dy <= 2; dy += 2) DrawText(p->text, x + dx, y + dy, p->size, ink);
        DrawText(p->text, x, y, p->size, Alpha(p->c, a));
    }
}

/* The end of a drill: the medal, and what it came from. */
static void DrillOver(const Game *g) {
    int m = g->drill.medal < MEDAL_COUNT ? g->drill.medal : MEDAL_NONE;
    float t = sOverT * TICK_HZ; /* ticks since the end */
    int size = t < 10 ? 40 + (int)t * 3 : 70;
    if (m > MEDAL_NONE) MedalIcon(m, SCREEN_W / 2, 104, 15);
    BannerText(kMedalWord[m], SCREEN_W / 2, 132, size, m > MEDAL_NONE ? kMedalColour[m] : (Color){200, 212, 240, 255});
    char msg[64];
    long points = g->drill.points;
    if (g->setup.drill == DRILL_SLALOM && g->drill.finished) {
        char tm[16];
        Tenths(tm, sizeof(tm), (long)g->drill.clock + g->drill.penalty);
        snprintf(msg, sizeof(msg), "Through in %s s: %ld points", tm, points);
    } else if (g->setup.drill == DRILL_SLALOM) {
        snprintf(msg, sizeof(msg), "Out of time: %ld points", points);
    } else {
        snprintf(msg, sizeof(msg), "%ld points", points);
    }
    if (t > 12) SubLine(msg, 212, (Color){255, 255, 255, 255});
}

static void DrillBanners(const Game *g, const RenderInfo *ri) {
    if (g->phase == PH_READY) {
        if (g->phaseTicks < 72) {
            BannerText("READY...", SCREEN_W / 2, 150, 40, (Color){240, 248, 255, 255});
            SubLine(Game_DrillName(g->setup.drill), 206, kGold);
        } else {
            BannerText("GO!", SCREEN_W / 2, 140, 50, kGold);
        }
    } else if (sGoFlash > 0.0f && g->phase != PH_OVER) {
        BannerText("GO!", SCREEN_W / 2, 140, 50, kGold);
    }
    if (g->phase == PH_FACEOFF) FaceoffBanners(g, ri);
    Pops();
    if (g->phase == PH_OVER) DrillOver(g);
}

/* A player's goalie with the puck in the glove: what the buttons do now. */
static void GoalieHoldPrompt(const Game *g, const RenderInfo *ri) {
    if (g->phase != PH_PLAY) return;
    for (int t = 0; t < 2; t++) {
        int pl = GoaliePlayer(g, t);
        if (pl < 0 || g->gk[t].hold <= 0) continue;
        const char *pass = ri ? ri->passKey[pl] : NULL, *shoot = ri ? ri->shootKey[pl] : NULL;
        char msg[96];
        if (pass && pass[0] && shoot && shoot[0]) snprintf(msg, sizeof(msg), "P%d: %s to play it out, %s to cover it", pl + 1, pass, shoot);
        else if (pass && pass[0]) snprintf(msg, sizeof(msg), "P%d: %s to play it out", pl + 1, pass);
        else snprintf(msg, sizeof(msg), "P%d: play it out", pl + 1);
        Render_TextCentred(msg, SCREEN_W / 2, PromptY(ri, 0), 20, Render_PlayerColor(pl));
    }
}

static void Banners(const Game *g, const RenderInfo *ri) {
    int rivals = ri ? ri->rivals : 0;
    if (g->setup.mode == MODE_SHOOTOUT) {
        if (Keeper(g)) KeeperBanners(g, ri);
        else ShootoutBanners(g, ri);
        return;
    }
    if (Drilling(g)) {
        DrillBanners(g, ri);
        return;
    }
    if (g->phase == PH_FACEOFF) FaceoffBanners(g, ri);
    GoalieHoldPrompt(g, ri);
    if (g->phase == PH_GOAL) {
        float t = (float)g->phaseTicks;
        int size = t < 10 ? 40 + (int)t * 4 : 80;
        Color tc = g->lastGoalTeam >= 0 ? TeamGlow(g->lastGoalTeam, rivals) : kGold;
        BannerText("GOAL!", SCREEN_W / 2, 120, size, tc);
        if (t > 20) {
            char msg[80];
            if (g->lastScorer >= 0) {
                char who[24];
                snprintf(who, sizeof(who), "%s", Render_SkaterNameIn(g, g->lastScorer, ri));
                if (g->lastAssist >= 0) snprintf(msg, sizeof(msg), "%s scores, from %s", who, Render_SkaterNameIn(g, g->lastAssist, ri));
                else snprintf(msg, sizeof(msg), "%s scores", who);
            } else {
                snprintf(msg, sizeof(msg), "Into their own net!");
            }
            Backing(SCREEN_W / 2, 200, Render_TextWidth(msg, 20) + 30, 32);
            Render_TextCentred(msg, SCREEN_W / 2, 206, 20, (Color){255, 255, 255, 255});
        }
    }
    if (g->phase == PH_STOPPAGE) {
        BannerText("WHISTLE", SCREEN_W / 2, 140, 40, (Color){240, 248, 255, 255});
        int t = g->puck.heldBy;
        const char *who = t >= 0 && t < 2 ? GoalieName(g, t, ri) : NULL;
        char msg[64];
        snprintf(msg, sizeof(msg), "%s covers it", who ? who : "The goalie");
        if (g->phaseTicks > 6) SubLine(msg, 190, kGold);
    }
    if (g->phase == PH_BREAK) {
        BannerText(g->setup.venue == VENUE_POND ? "SHOVEL BREAK" : "RESURFACING", SCREEN_W / 2, 120, 40, (Color){240, 248, 255, 255});
        const char *next = g->period >= g->setup.periods ? "Sudden death next: first goal wins" : "Clearing the ice for the next period";
        Backing(SCREEN_W / 2, 166, Render_TextWidth(next, 20) + 30, 32);
        Render_TextCentred(next, SCREEN_W / 2, 172, 20, kGold);
    }
}

/* A line of help in a dark band at the foot of the screen (a drill's first go, say). */
static void HintLine(const RenderInfo *ri) {
    int h = HintHeight(ri), size = h == 32 ? 20 : 10;
    if (h == 0) return;
    DrawRectangle(0, SCREEN_H - h, SCREEN_W, h, (Color){8, 12, 34, 215});
    DrawRectangle(0, SCREEN_H - h, SCREEN_W, 1, (Color){150, 190, 240, 120});
    Render_TextCentred(ri->hint, SCREEN_W / 2, SCREEN_H - h + (h - size) / 2 + 1, size, (Color){236, 242, 255, 255});
}

/* ------------------------------------------------------------ the big screen's replay, and online */

/* The frame being drawn is an old state shown again: put it on the big
 * screen, washed out a little and scanlined, with a REPLAY tag and a bar
 * for how far through it is. */
static void ReplayFrame(const RenderInfo *ri) {
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){118, 126, 140, 70});
    if (sScanReady) DrawTexturePro(sScan, (Rectangle){0, 0, (float)SCREEN_W, (float)SCREEN_H}, (Rectangle){0, 0, (float)SCREEN_W, (float)SCREEN_H}, (Vector2){0, 0}, 0.0f, WHITE);
    const int b = 16, foot = 46;
    Color frame = {16, 18, 26, 255};
    DrawRectangle(0, 0, SCREEN_W, b, frame);
    DrawRectangle(0, SCREEN_H - foot, SCREEN_W, foot, frame);
    DrawRectangle(0, 0, b, SCREEN_H, frame);
    DrawRectangle(SCREEN_W - b, 0, b, SCREEN_H, frame);
    DrawRectangleLines(b - 1, b - 1, SCREEN_W - 2 * b + 2, SCREEN_H - b - foot + 2, (Color){90, 170, 255, 170});
    for (int x = 30; x < SCREEN_W - 20; x += 30) DrawRectangle(x, 6, 3, 3, (Color){60, 70, 100, 255});
    float pulse = 0.5f + 0.5f * (float)sin(sTime * 6.0f);
    DrawRectangle(b + 12, b + 12, 136, 32, (Color){12, 14, 24, 255});
    DrawRectangleLines(b + 12, b + 12, 136, 32, Alpha(kLineRed, 0.6f + 0.4f * pulse));
    DrawCircle(b + 30, b + 28, 8, Alpha(kLineRed, 0.45f + 0.55f * pulse));
    Render_Text("REPLAY", b + 46, b + 18, 20, Alpha(WHITE, 0.85f + 0.15f * pulse));
    int pw = 420, px = (SCREEN_W - pw) / 2, py = SCREEN_H - foot + 18;
    DrawRectangle(px - 2, py - 2, pw + 4, 12, (Color){44, 48, 66, 255});
    DrawRectangle(px, py, (int)((float)pw * Clamp01(ri->replayProgress)), 8, kLineRed);
}

static void Online(const RenderInfo *ri) {
    if (!ri) return;
    if (ri->pingMs >= 0) {
        char t[32];
        snprintf(t, sizeof(t), "online %d ms", ri->pingMs);
        int w = Render_TextWidth(t, 10) + 26, x = SCREEN_W - w - 10, y = SCREEN_H - 28;
        DrawRectangle(x, y, w, 18, (Color){8, 12, 34, 190});
        Color dot = ri->pingMs < 80 ? (Color){84, 214, 120, 255} : (ri->pingMs < 160 ? (Color){250, 210, 60, 255} : (Color){238, 72, 72, 255});
        DrawCircle(x + 10, y + 9, 4, dot);
        Render_Text(t, x + 18, y + 4, 10, (Color){240, 244, 255, 255});
    }
    if (ri->waiting) {
        const char *m = "Waiting for the other player...";
        Backing(SCREEN_W / 2, 300, Render_TextWidth(m, 20) + 40, 40);
        Render_TextCentred(m, SCREEN_W / 2, 310, 20, Alpha(WHITE, 0.75f + 0.25f * (float)sin(sTime * 4.0f)));
    }
}

/* ------------------------------------------------------------ the whole scene */

void Render_Game(const Game *g, const RenderInfo *ri) {
    int rivals = ri ? ri->rivals : 0;
    int venue = g->setup.venue;
    const Shape *s = ShapeOf(&g->ice);
    if (venue == VENUE_POND) {
        Sky();
        DrawParts(true);
        Town();
        Snowfield(s);
        StringLights();
        PondIce(g, s);
    } else {
        if (venue == VENUE_ARENA) ArenaBowl(rivals);
        else RinkHall();
        RinkIce(g, &g->ice, s, venue);
    }
    if (g->setup.twist == TWIST_GLASS_ICE) GlassSheen(s, venue);
    if (Drilling(g)) DrillFloor(g);
    if (venue != VENUE_POND) {
        Boards(s, venue);
        if (venue == VENUE_ARENA) Spotlights(rivals);
        else LampLight(s);
    }
    Entities(g, ri);
    if (venue == VENUE_POND) Shovellers(g, ri);
    DrawParts(false);
    if (venue == VENUE_POND) {
        Snowfall(Fx_ToFloat(g->snow));
        if (g->setup.twist == TWIST_BLIZZARD) DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){236, 242, 255, (unsigned char)(24.0f + 40.0f * Fx_ToFloat(g->snow))});
    }
    WindStreaks(g);
    if (venue == VENUE_ARENA) NearCrowd();
    Tags(g, ri);
    if (ri && ri->replay) {
        ReplayFrame(ri);
    } else {
        Hud(g, ri);
        Banners(g, ri);
        HintLine(ri);
    }
    Online(ri);
}

void Render_VenueBackdrop(int venue) {
    if (venue != VENUE_RINK && venue != VENUE_ARENA) {
        Render_Backdrop(true);
        return;
    }
    Ice ice = IceOf(venue);
    const Shape *s = ShapeOf(&ice);
    if (venue == VENUE_ARENA) ArenaBowl(0);
    else RinkHall();
    RinkIce(NULL, &ice, s, venue);
    Boards(s, venue);
    if (venue == VENUE_ARENA) {
        Spotlights(0);
        NearCrowd();
    } else {
        LampLight(s);
    }
}

/* ------------------------------------------------------------ the locker room */

/* A patch of pond ice to stand on, banked with snow: about as wide as the
 * kid with the stick and a scarf end, so a row of them stands side by side. */
static void IcePatch(void) {
    DrawEllipseV((Vector2){0.0f, 2.0f}, 21.0f, 6.0f, kSnowShade);
    DrawEllipseV((Vector2){0.0f, 1.0f}, 19.0f, 5.0f, kIceDeep);
    DrawEllipseV((Vector2){0.0f, 1.0f}, 17.4f, 4.2f, kIce);
    DrawEllipseV((Vector2){-7.0f, 0.2f}, 3.5f, 0.6f, (Color){255, 255, 255, 150});
    DrawEllipseV((Vector2){8.0f, 2.4f}, 2.4f, 0.5f, (Color){255, 255, 255, 120});
    DrawCircleV((Vector2){-19.0f, 2.2f}, 2.8f, kSnow);
    DrawCircleV((Vector2){-15.6f, 5.0f}, 2.0f, kSnow);
    DrawCircleV((Vector2){19.0f, 2.0f}, 3.0f, kSnow);
    DrawCircleV((Vector2){15.4f, 5.2f}, 2.0f, kSnow);
}

void Render_KidPreview(const Profile *p, int kid, int tryItem, int x, int y, int scale, float t) {
    if (!p) return;
    if (scale < 1) scale = 1;
    bool goalie = kid >= TEAM_SIZE;
    if (kid < 0) kid = 0;
    const CrewColour *cj = Profile_Colour(p->jersey), *ct = Profile_Colour(p->trim), *cq = Profile_Colour(p->toque);
    Look k = {{cj ? cj->r : 196, cj ? cj->g : 44, cj ? cj->b : 52, 255}, {ct ? ct->r : 244, ct ? ct->g : 240, ct ? ct->b : 232, 255},
              {cq ? cq->r : 170, cq ? cq->g : 30, cq ? cq->b : 40, 255}, kHair[(goalie ? 0 : kid) % NCOLORS(kHair)],
              GEAR_TOQUE_CLASSIC, GEAR_SCARF_CLASSIC, GEAR_STICK_WOOD, GEAR_JERSEY_PLAIN, -1};
    if (goalie) {
        k.jerseyStyle = Fit(p->jerseyStyle, GEAR_JERSEY, GEAR_JERSEY_PLAIN);
        k.number = p->goalieNumber % 100;
    } else {
        WearCrew(&k, p, kid);
    }
    /* trying something on: it replaces what's worn in its slot (a goalie can only try a jersey) */
    switch (GearSlotOf(tryItem)) {
        case GEAR_TOQUE: if (!goalie) k.toqueStyle = (uint8_t)tryItem; break;
        case GEAR_SCARF: if (!goalie) k.scarf = (uint8_t)tryItem; break;
        case GEAR_STICK: if (!goalie) k.stick = (uint8_t)tryItem; break;
        case GEAR_JERSEY: k.jerseyStyle = (uint8_t)tryItem; break;
        default: break;
    }
    rlPushMatrix();
    rlTranslatef((float)x, (float)y, 0.0f);
    rlScalef((float)scale, (float)scale, 1.0f);
    IcePatch();
    if (goalie) {
        DrawEllipseV((Vector2){0.0f, 1.2f}, 20.0f, 5.6f, (Color){40, 60, 110, 70});
        GoaliePose g = {{0.0f, 0.3f - 0.3f * cosf(t * 2.0f)}, 1.0f, GPOSE_STAND, GLOVE_SIDE, false, {0, 0}, 13.0f};
        DrawGoalie(&k, &g);
    } else {
        /* standing still, turned a little toward us, breathing and blinking, the scarf lifting in a breeze */
        KidShadow((Vector2){0.0f, 0.0f});
        KidPose kp = {{0.0f, 0.0f}, 0.55f, 0.83f, 2.2f, 0.4f, 0.0f, 0.5f - 0.5f * cosf(t * 2.4f), t * 3.1f, {12.6f, 1.6f}, 0.0f,
                      false, false, true, fmodf(t, 3.7f) < 0.13f, false};
        DrawKid(&k, &kp);
    }
    rlPopMatrix();
}

/* The menus' picture: the pond on a still night, the nets out, and (for the
 * title and the main menu) the crew standing about on the ice in their own
 * colours and gear, the goalie at his net. Nothing moves: no snow falling,
 * no twinkling, no breath. The sign and the boards go on top of this. */
typedef struct { float x, y, fx, fy; } Standing;
static const Standing kStanding[TEAM_SIZE] = {
    {70.0f, -70.0f, -0.95f, 0.3f}, {160.0f, 30.0f, -0.8f, -0.6f}, {250.0f, -110.0f, -1.0f, 0.05f},
    {290.0f, 95.0f, -0.9f, 0.45f}, {130.0f, 130.0f, -0.6f, -0.8f},
};

static void StandingKid(const Look *k, const Standing *st) {
    Vector2 f = WorldF(st->x, st->y);
    KidShadow(f);
    KidPose p = {f, st->fx, st->fy, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, {f.x + st->fx * 13.0f, f.y + st->fy * 13.0f * Y_SQUASH}, 0.0f,
                 false, false, false, false, false};
    DrawKid(k, &p);
}

void Render_MenuScene(const Profile *crew, bool kids) {
    Ice ice = IceOf(VENUE_POND);
    const Shape *s = ShapeOf(&ice);
    sStill = true;
    Sky();
    Town();
    Snowfield(s);
    StringLights();
    PondIce(NULL, s);
    sStill = false;
    const TeamStyle *team = Team_Crew();
    if (!kids) {
        Net(0, &ice, false);
        Net(1, &ice, false);
        return;
    }
    /* far to near: the nets at the goal lines, the goalie just in front of his, the kids where they stand */
    int order[TEAM_SIZE + 3];
    float key[TEAM_SIZE + 3];
    int n = 0;
    for (int i = 0; i < TEAM_SIZE; i++) { order[n] = i; key[n++] = kStanding[i].y; }
    order[n] = 100; key[n++] = 0.0f;   /* the left net */
    order[n] = 101; key[n++] = 0.0f;   /* the right net */
    order[n] = 102; key[n++] = 0.02f;  /* the goalie, in its mouth */
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0 && key[b - 1] > key[b]; b--) {
            float tk = key[b]; key[b] = key[b - 1]; key[b - 1] = tk;
            int to = order[b]; order[b] = order[b - 1]; order[b - 1] = to;
        }
    for (int q = 0; q < n; q++) {
        int o = order[q];
        if (o == 100 || o == 101) {
            Net(o - 100, &ice, false);
        } else if (o == 102) {
            Look k = PlainLook(team, 0);
            if (crew) {
                k.jerseyStyle = Fit(crew->jerseyStyle, GEAR_JERSEY, GEAR_JERSEY_PLAIN);
                k.number = crew->goalieNumber % 100;
            }
            Vector2 f = WorldF(Fx_ToFloat(ice.goalX) - 14.0f, 0.0f);
            GoaliePose gp = {f, -1.0f, GPOSE_STAND, GLOVE_SIDE, false, {0, 0}, 13.0f};
            DrawGoalie(&k, &gp);
        } else {
            Look k = PlainLook(team, o);
            if (crew) WearCrew(&k, crew, o);
            StandingKid(&k, &kStanding[o]);
            if (o == 1) {
                /* a puck at his blade */
                Vector2 f = WorldF(kStanding[o].x, kStanding[o].y);
                Vector2 b = {f.x + kStanding[o].fx * 13.0f - 5.0f, f.y + kStanding[o].fy * 13.0f * Y_SQUASH + 2.0f};
                DrawEllipse((int)b.x, (int)b.y, 4.5f, 2.6f, kInk);
                DrawEllipse((int)b.x - 1, (int)b.y - 1, 2.0f, 1.0f, (Color){90, 94, 110, 255});
            }
        }
    }
}
