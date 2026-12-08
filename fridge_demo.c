/*
 * FRIDGE RUSH - a LIFO stack puzzle (raylib)
 *
 * Every shelf is a STACK. You can only touch the TOP item (last in, first out).
 * POP   = take the top item off the shelf (expired food goes in the bin,
 *         fresh food waits on the counter, which is also a stack)
 * PUSH  = put the top item of the counter back on the selected shelf
 * PEEK  = look at the top item without moving it
 * ISEMPTY = is the selected shelf empty?
 *
 * DEMO BUILD: adds an AUTO-PLAY mode. The bot uses the game's own doPop() /
 * doPush() and shelf selection (same code the Q / W / 1-4 keys and the
 * buttons call). A toggles auto-play, [ and ] change speed.
 *
 * Build (Linux/macOS):  gcc fridge_demo.c -o fridge_demo -lraylib -lm
 * Optional: put arial.ttf next to the game.
 * Set USE_IMAGE_FILES to 1 if you want to use your own milk.png, carrot.png ... instead
 * of the drawn foods.
 */
#include "raylib.h"
#include "rlgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define USE_IMAGE_FILES 0

/* ---------------- Arial font ---------------- */
static Font gFont;
static int gFontOk = 0;

static void loadArial(void)
{
    const char *paths[] = {
        "arial.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"};
    int i;
    for (i = 0; i < (int)(sizeof paths / sizeof paths[0]); i++)
    {
        if (FileExists(paths[i]))
        {
            gFont = LoadFontEx(paths[i], 64, NULL, 0);
            if (gFont.texture.id != 0)
            {
                SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
                gFontOk = 1;
                return;
            }
        }
    }
    gFont = GetFontDefault();
}

static void ArialDrawText(const char *t, int x, int y, int size, Color c)
{
    if (!gFontOk)
    {
        DrawText(t, x, y, size, c);
        return;
    }
    DrawTextEx(gFont, t, (Vector2){(float)x, (float)y}, (float)size, 0.0f, c);
}

static int ArialMeasureText(const char *t, int size)
{
    if (!gFontOk)
        return MeasureText(t, size);
    return (int)(MeasureTextEx(gFont, t, (float)size, 0.0f).x + 0.5f);
}

#define DrawText ArialDrawText
#define MeasureText ArialMeasureText

#define SCREEN_W 900
#define SCREEN_H 680
#define NUM_SHELVES 4
#define CAP 6
#define ISZ 52.0f
#define NUM_FOODS 7

/* ---------------- game data ---------------- */
static const char *shelfName[NUM_SHELVES] = {"Milk", "Vegetables", "Eggs & pizza", "Sodas & juice"};

enum
{
    MILK,
    CARROT,
    BROCCOLI,
    EGGS,
    PIZZA,
    SODA,
    JUICE
};
static const char *foodName[NUM_FOODS] = {"Milk", "Carrot", "Broccoli", "Eggs", "Pizza", "Soda", "Juice"};
static const int foodShelf[NUM_FOODS] = {0, 1, 1, 2, 2, 3, 3};
static const int shelfFoods[NUM_SHELVES][2] = {{MILK, MILK}, {CARROT, BROCCOLI}, {EGGS, PIZZA}, {SODA, JUICE}};

#define NTIPS 6
static const char *tips[NTIPS] = {
    "A stack is LIFO: Last In, First Out. The last thing you put in is the first thing out.",
    "Your browser's Back button uses a stack of the pages you visited.",
    "Undo in a text editor is a stack: the newest change is the first one undone.",
    "A stack of plates: you can only take the top one. Just like your shelves!",
    "When a program calls functions, they sit on a call stack. The newest call finishes first.",
    "POP removes the top, PUSH adds on top, PEEK only looks. That is the whole stack toolkit!"};

typedef struct
{
    int food;
    int bad;
    int day;
    float phase;
} Item;

typedef struct
{
    Item shelf[NUM_SHELVES][CAP];
    int n[NUM_SHELVES];
    Item counter[CAP];
    int cn;
    int bin;
} Fridge;

typedef struct
{
    int active;
    int kind; /* 0 = pop to bin, 1 = pop to counter, 2 = push to shelf */
    int shelf;
    Item it;
    Vector2 from, to;
    float t;
} Fly;

typedef struct
{
    Vector2 p, v;
    float life, max, size, rot, spin;
    int kind; /* 0 sparkle, 1 puff, 2 confetti, 3 snow */
    Color col;
} Part;

#define MAXP 600
static Part parts[MAXP];

static Fridge fridge, startFridge;
static int sel = 0, moves = 0, par = 0, level = 1, done = 0;
static int score = 0, streak = 0, hints = 0;
static int winStars = 0, winGain = 0, winMult = 1, winTimeBonus = 0, tipIdx = 0;
static float levelTime = 0.0f, winT = 0.0f, bannerT = 0.0f, hintT = 0.0f, lid = 0.0f, snowTimer = 0.0f;
static int hintShelf = 0;
static char msg[200] = "Click a shelf, then use POP, PUSH, PEEK or ISEMPTY.";
static int msgBad = 0;
static float peekTimer = 0.0f;
static float shake[NUM_SHELVES], landT[NUM_SHELVES], landC = 0.0f;
static Fly fly;

/* ---------------- background music (loops forever) ---------------- */
static Music gMusic;
static int gMusicOk = 0, gMuted = 0;
#define MUSIC_VOL 0.7f

static void loadMusic(void)
{
    const char *files[] = {"music.ogg", "music.mp3"};
    int i;
    InitAudioDevice();
    for (i = 0; i < 2; i++)
        if (FileExists(files[i]))
        {
            gMusic = LoadMusicStream(files[i]);
            if (gMusic.stream.buffer != NULL)
            {
                gMusic.looping = true;
                SetMusicVolume(gMusic, MUSIC_VOL);
                PlayMusicStream(gMusic);
                gMusicOk = 1;
                return;
            }
        }
}

/* ---------------- colors & helpers ---------------- */
static Color C(int r, int g, int b)
{
    Color c = {(unsigned char)r, (unsigned char)g, (unsigned char)b, 255};
    return c;
}
#define INK C(43, 58, 74)

static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float rnd(float a, float b) { return a + (b - a) * (float)(rand() % 1000) / 999.0f; }

static Color shade(Color c, float f)
{
    return C((int)clampf(c.r * f, 0, 255), (int)clampf(c.g * f, 0, 255), (int)clampf(c.b * f, 0, 255));
}

static Color mixc(Color a, Color b, float t)
{
    return C((int)(a.r * (1 - t) + b.r * t), (int)(a.g * (1 - t) + b.g * t), (int)(a.b * (1 - t) + b.b * t));
}

static Color tint(Color c, int bad)
{ /* expired food looks sickly green */
    if (!bad)
        return c;
    return mixc(c, C(95, 125, 40), 0.55f);
}

static int gBad = 0;
static Color FC(int r, int g, int b) { return tint(C(r, g, b), gBad); }

/* triangle with the winding raylib needs */
static void Tri(Vector2 a, Vector2 b, Vector2 c, Color col)
{
    float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cr > 0)
    {
        Vector2 t = b;
        b = c;
        c = t;
    }
    DrawTriangle(a, b, c, col);
}

/* convex polygon with outline */
static void Poly(const Vector2 *p, int n, Color fill, Color line, float lw)
{
    int i;
    for (i = 1; i < n - 1; i++)
        Tri(p[0], p[i], p[i + 1], fill);
    if (lw > 0)
        for (i = 0; i < n; i++)
        {
            DrawLineEx(p[i], p[(i + 1) % n], lw, line);
            DrawCircleV(p[i], lw * 0.5f, line);
        }
}

/* smooth float ellipse */
static void Ell(float cx, float cy, float rx, float ry, Color col)
{
    if (rx < 0.4f || ry < 0.4f)
        return;
    rlPushMatrix();
    rlTranslatef(cx, cy, 0);
    rlScalef(1.0f, ry / rx, 1.0f);
    DrawCircleV((Vector2){0, 0}, rx, col);
    rlPopMatrix();
}
static void EllO(float cx, float cy, float rx, float ry, Color fill)
{
    Ell(cx, cy, rx + 1.6f, ry + 1.6f, INK);
    Ell(cx, cy, rx, ry, fill);
}

/* ---------------- optional image files ---------------- */
#if USE_IMAGE_FILES
static Texture2D foodTex[NUM_FOODS];
static void loadFoodImages(void)
{
    const char *files[NUM_FOODS] = {"milk.png", "carrot.png", "broccoli.png", "eggs.png", "pizza.png", "soda.png", "juice.png"};
    int i;
    for (i = 0; i < NUM_FOODS; i++)
        if (FileExists(files[i]))
        {
            foodTex[i] = LoadTexture(files[i]);
            SetTextureFilter(foodTex[i], TEXTURE_FILTER_BILINEAR);
        }
}
static void drawFoodImage(Item it, float x, float y, float sz)
{
    Texture2D t = foodTex[it.food];
    Rectangle src = {0, 0, (float)t.width, (float)t.height};
    Rectangle dst = {x + 4, y + 4, sz - 8, sz - 8};
    DrawTexturePro(t, src, dst, (Vector2){0, 0}, 0, it.bad ? C(190, 230, 150) : WHITE);
}
#endif

/* ---------------- particles ---------------- */
static void spawn(int kind, float x, float y, float vx, float vy, float life, float size, Color col)
{
    int i;
    for (i = 0; i < MAXP; i++)
        if (parts[i].life <= 0)
        {
            Part *p = &parts[i];
            p->kind = kind;
            p->p = (Vector2){x, y};
            p->v = (Vector2){vx, vy};
            p->life = p->max = life;
            p->size = size;
            p->rot = rnd(0, 360);
            p->spin = rnd(-400, 400);
            p->col = col;
            return;
        }
}

static void updateParts(float dt)
{
    int i;
    for (i = 0; i < MAXP; i++)
    {
        Part *p = &parts[i];
        if (p->life <= 0)
            continue;
        p->life -= dt;
        p->p.x += p->v.x * dt;
        p->p.y += p->v.y * dt;
        if (p->kind == 2)
        {
            p->v.y += 420 * dt;
            p->v.x *= 0.995f;
            p->rot += p->spin * dt;
        }
        else if (p->kind == 0)
            p->v.y += 90 * dt;
        else if (p->kind == 1)
        {
            p->v.y -= 14 * dt;
            p->v.x *= 0.98f;
        }
        else
        {
            p->p.x += sinf(p->life * 2.0f + p->rot) * 8 * dt;
            if (p->p.y > 596)
                p->life = 0;
        }
    }
}

static void drawParts(void)
{
    int i;
    for (i = 0; i < MAXP; i++)
    {
        Part *p = &parts[i];
        float f;
        if (p->life <= 0)
            continue;
        f = p->life / p->max;
        if (p->kind == 0)
        { /* 4-point sparkle */
            float r = p->size * (0.4f + f);
            Color c = Fade(p->col, f);
            DrawLineEx((Vector2){p->p.x - r, p->p.y}, (Vector2){p->p.x + r, p->p.y}, 2, c);
            DrawLineEx((Vector2){p->p.x, p->p.y - r}, (Vector2){p->p.x, p->p.y + r}, 2, c);
            DrawCircleV(p->p, r * 0.3f, Fade(WHITE, f));
        }
        else if (p->kind == 1)
            DrawCircleV(p->p, p->size * (1.0f + (1 - f) * 1.6f), Fade(p->col, f * 0.55f));
        else if (p->kind == 2)
            DrawRectanglePro((Rectangle){p->p.x, p->p.y, p->size, p->size * 0.55f}, (Vector2){0, 0}, p->rot, Fade(p->col, clampf(f * 3, 0, 1)));
        else
            DrawCircleV(p->p, p->size, Fade(p->col, clampf(p->life, 0, 1) * 0.7f));
    }
}

/* ---------------- food art (64x64 design box, scaled by u) ---------------- */
#define PX(a) (x + (a) * u)
#define PY(a) (y + (a) * u)
#define PV(a, b) ((Vector2){PX(a), PY(b)})
#define PR(a, b, w, h) ((Rectangle){PX(a), PY(b), (w) * u, (h) * u})
#define LW (fmaxf(1.5f, 1.8f * u))

static void foodMilk(float x, float y, float u)
{ /* grocery-store gable-top milk carton */
    Color ink = INK;
    Vector2 front[4] = {PV(12, 30), PV(42, 30), PV(42, 60), PV(12, 60)};
    Vector2 side[4] = {PV(42, 30), PV(52, 25), PV(52, 55), PV(42, 60)};
    Vector2 slopeF[4] = {PV(12, 30), PV(42, 30), PV(37, 17), PV(17, 17)};
    Vector2 slopeS[4] = {PV(42, 30), PV(52, 25), PV(47, 12), PV(37, 17)};
    Vector2 fin[4] = {PV(17, 17), PV(37, 17), PV(47, 12), PV(27, 12)};
    Vector2 band[4] = {PV(12, 35), PV(42, 35), PV(42, 47), PV(12, 47)};
    Vector2 bandS[4] = {PV(42, 35), PV(52, 30), PV(52, 42), PV(42, 47)};
    Poly(front, 4, FC(246, 249, 252), ink, LW);
    Poly(side, 4, FC(204, 218, 232), ink, LW);
    Poly(slopeF, 4, FC(232, 240, 248), ink, LW);
    Poly(slopeS, 4, FC(192, 207, 224), ink, LW);
    Poly(fin, 4, FC(66, 133, 214), ink, LW);
    Poly(band, 4, FC(52, 120, 208), ink, LW * 0.6f);
    Poly(bandS, 4, FC(34, 90, 168), ink, LW * 0.6f);
    DrawText("MILK", (int)PX(15.5f), (int)PY(36.5f), (int)(10 * u + 0.5f), WHITE);
    Ell(PX(21), PY(54), 4 * u, 2.6f * u, Fade(ink, 0.75f));
    Ell(PX(33), PY(55), 3.4f * u, 2.4f * u, Fade(ink, 0.75f));
    Ell(PX(38), PY(52), 2.2f * u, 1.8f * u, Fade(ink, 0.75f));
    DrawRectangleRec(PR(14, 31, 2.5f, 3), Fade(WHITE, 0.9f));
}

static void egg(float cx, float cy, float w, float h, Color base)
{ /* realistic shaded egg */
    Color dk = shade(base, 0.78f);
    Ell(cx, cy + h * 0.14f, w + 1.6f, h * 0.60f + 1.6f, INK);
    Ell(cx, cy - h * 0.16f, w * 0.82f + 1.6f, h * 0.56f + 1.6f, INK);
    Ell(cx, cy + h * 0.14f, w, h * 0.60f, dk);
    Ell(cx, cy - h * 0.16f, w * 0.82f, h * 0.56f, dk);
    Ell(cx - w * 0.12f, cy + h * 0.08f, w * 0.80f, h * 0.50f, base);
    Ell(cx - w * 0.12f, cy - h * 0.16f, w * 0.64f, h * 0.46f, base);
    Ell(cx - w * 0.34f, cy - h * 0.24f, w * 0.20f, h * 0.18f, Fade(WHITE, 0.6f));
    Ell(cx + w * 0.30f, cy + h * 0.34f, w * 0.30f, h * 0.18f, Fade(shade(base, 0.7f), 0.5f));
}

static void foodEggs(float x, float y, float u)
{
    Color ink = INK;
    Vector2 tray[4] = {PV(5, 43), PV(59, 43), PV(55, 60), PV(9, 60)};
    egg(PX(19), PY(29), 9 * u, 13 * u, FC(247, 238, 218));
    egg(PX(45), PY(29), 9 * u, 13 * u, FC(206, 150, 102));
    egg(PX(32), PY(32), 9.5f * u, 13.5f * u, FC(226, 176, 126));
    Poly(tray, 4, FC(181, 163, 142), ink, LW);
    DrawLineEx(PV(20, 44), PV(18, 59), 1.4f * u, shade(FC(181, 163, 142), 0.7f));
    DrawLineEx(PV(44, 44), PV(46, 59), 1.4f * u, shade(FC(181, 163, 142), 0.7f));
    DrawLineEx(PV(9, 49), PV(55, 49), 1.4f * u, Fade(WHITE, 0.35f));
}

static void foodCarrot(float x, float y, float u)
{
    Color ink = INK;
    Vector2 body[6] = {PV(18, 25), PV(46, 25), PV(41, 42), PV(34, 61), PV(30, 61), PV(23, 42)};
    Vector2 hl[4] = {PV(22, 27), PV(27, 27), PV(31, 52), PV(29, 52)};
    Vector2 ends[3] = {PV(20, 5), PV(32, 1), PV(44, 5)};
    int k;
    for (k = 0; k < 3; k++)
    { /* leafy top */
        DrawLineEx(PV(32, 27), ends[k], 6 * u, ink);
        DrawCircleV(ends[k], 3.6f * u, ink);
    }
    for (k = 0; k < 3; k++)
    {
        DrawLineEx(PV(32, 27), ends[k], 3.8f * u, FC(67, 160, 71));
        DrawCircleV(ends[k], 2.4f * u, FC(98, 190, 90));
    }
    Poly(body, 6, FC(244, 124, 30), ink, LW);
    Poly(hl, 4, FC(255, 160, 70), ink, 0);
    EllO(PX(32), PY(25), 14 * u, 4.4f * u, FC(255, 150, 60));
    Ell(PX(32), PY(25), 5 * u, 1.8f * u, FC(214, 100, 20));
    DrawLineEx(PV(25, 33), PV(32, 35), 1.8f * u, FC(190, 82, 12));
    DrawLineEx(PV(34, 40), PV(41, 38), 1.8f * u, FC(190, 82, 12));
    DrawLineEx(PV(27, 47), PV(33, 48), 1.6f * u, FC(190, 82, 12));
    DrawLineEx(PV(31, 55), PV(35, 54), 1.5f * u, FC(190, 82, 12));
}

static void foodBroccoli(float x, float y, float u)
{
    static const float fl[7][3] = {{32, 21, 13}, {17, 29, 10.5f}, {47, 29, 10.5f}, {23, 40, 9.5f}, {41, 40, 9.5f}, {32, 33, 11}, {32, 42, 8}};
    Color ink = INK;
    Vector2 stalk[4] = {PV(25, 61), PV(39, 61), PV(41, 40), PV(23, 40)};
    Vector2 stalkS[4] = {PV(33, 61), PV(39, 61), PV(41, 40), PV(35, 40)};
    int k;
    Poly(stalk, 4, FC(150, 200, 92), ink, LW);
    Poly(stalkS, 4, FC(118, 168, 70), ink, 0);
    for (k = 0; k < 7; k++)
        DrawCircleV(PV(fl[k][0], fl[k][1]), (fl[k][2] + 1.6f) * u, ink);
    for (k = 0; k < 7; k++)
        DrawCircleV(PV(fl[k][0], fl[k][1]), fl[k][2] * u, FC(40, 142, 62));
    for (k = 0; k < 7; k++)
    {
        DrawCircleV(PV(fl[k][0] - fl[k][2] * 0.22f, fl[k][1] - fl[k][2] * 0.28f), fl[k][2] * 0.58f * u, FC(78, 178, 92));
        DrawCircleV(PV(fl[k][0] - fl[k][2] * 0.35f, fl[k][1] - fl[k][2] * 0.40f), fl[k][2] * 0.22f * u, FC(150, 224, 140));
    }
    for (k = 0; k < 12; k++)
        DrawCircleV(PV(14 + (k * 17) % 36, 14 + (k * 11) % 30), 1.3f * u, Fade(FC(24, 98, 44), 0.7f));
}

static void foodPizza(float x, float y, float u)
{
    Color ink = INK;
    Vector2 cheese[3] = {PV(9, 22), PV(55, 22), PV(32, 61)};
    Vector2 sauce[4] = {PV(9, 22), PV(55, 22), PV(52, 28), PV(12, 28)};
    int k;
    DrawRectangleRounded((Rectangle){PX(4) - 1.6f, PY(10) - 1.6f, 56 * u + 3.2f, 14 * u + 3.2f}, 0.9f, 8, ink);
    DrawRectangleRounded(PR(4, 10, 56, 14), 0.9f, 8, FC(226, 170, 92));
    DrawRectangleRounded(PR(7, 11.5f, 50, 5), 0.9f, 8, FC(244, 202, 128));
    Poly(cheese, 3, FC(252, 200, 64), ink, LW);
    Poly(sauce, 4, FC(214, 84, 44), ink, 0);
    for (k = 0; k < 4; k++)
        DrawCircleV(PV(16 + k * 10, 14), 1.1f * u, FC(190, 138, 70));
    EllO(PX(23), PY(34), 6.4f * u, 6.2f * u, FC(196, 48, 40));
    EllO(PX(41), PY(34), 6.4f * u, 6.2f * u, FC(196, 48, 40));
    EllO(PX(32), PY(46), 5.6f * u, 5.4f * u, FC(196, 48, 40));
    Ell(PX(21), PY(32), 2 * u, 1.6f * u, FC(230, 110, 90));
    Ell(PX(39), PY(32), 2 * u, 1.6f * u, FC(230, 110, 90));
    Ell(PX(30.5f), PY(44), 1.8f * u, 1.4f * u, FC(230, 110, 90));
    Ell(PX(31), PY(26.5f), 2.6f * u, 1.3f * u, FC(70, 156, 70));
    Ell(PX(46), PY(29), 2.2f * u, 1.2f * u, FC(70, 156, 70));
    DrawCircleV(PV(32, 57), 2.2f * u, FC(255, 214, 90));
    DrawCircleV(PV(15, 27), 1.6f * u, FC(255, 228, 130));
    DrawCircleV(PV(48, 38), 1.4f * u, FC(255, 228, 130));
}

static void foodSoda(float x, float y, float u)
{
    Color ink = INK;
    Vector2 stripe[4] = {PV(18, 36), PV(46, 27), PV(46, 36), PV(18, 45)};
    Ell(PX(32), PY(56), 14 * u + 1.6f, 4.4f * u + 1.6f, ink);
    DrawRectangleRec((Rectangle){PX(18) - 1.6f, PY(12), 28 * u + 3.2f, 44 * u}, ink);
    Ell(PX(32), PY(56), 14 * u, 4.4f * u, FC(150, 22, 22));
    DrawRectangleGradientH((int)PX(18), (int)PY(12), (int)(14 * u + 1), (int)(44 * u), FC(150, 20, 22), FC(236, 62, 46));
    DrawRectangleGradientH((int)(PX(18) + 14 * u), (int)PY(12), (int)(14 * u + 1), (int)(44 * u), FC(236, 62, 46), FC(140, 18, 20));
    Poly(stripe, 4, FC(255, 250, 240), ink, 0);
    DrawRectangleGradientH((int)PX(21), (int)PY(14), (int)(5 * u + 1), (int)(40 * u), Fade(WHITE, 0.5f), Fade(WHITE, 0));
    Ell(PX(32), PY(12), 14 * u + 1.6f, 4.4f * u + 1.6f, ink);
    Ell(PX(32), PY(12), 14 * u, 4.4f * u, FC(205, 213, 220));
    Ell(PX(32), PY(12), 11.5f * u, 3.1f * u, FC(150, 160, 170));
    DrawRectangleRounded(PR(27, 10.5f, 10, 3.2f), 0.8f, 6, FC(226, 232, 238));
    DrawCircleV(PV(26, 22), 1.5f * u, Fade(WHITE, 0.7f));
    DrawCircleV(PV(36, 50), 1.7f * u, Fade(WHITE, 0.6f));
    DrawCircleV(PV(28, 51), 1.2f * u, Fade(WHITE, 0.6f));
    DrawText("POP", (int)PX(22.5f), (int)PY(32), (int)(9 * u + 0.5f), FC(150, 22, 22));
}

static void foodJuice(float x, float y, float u)
{
    Color ink = INK;
    Vector2 front[4] = {PV(12, 25), PV(42, 25), PV(42, 60), PV(12, 60)};
    Vector2 side[4] = {PV(42, 25), PV(52, 20), PV(52, 55), PV(42, 60)};
    Vector2 top[4] = {PV(12, 25), PV(42, 25), PV(52, 20), PV(22, 20)};
    int k;
    Poly(front, 4, FC(255, 164, 32), ink, LW);
    Poly(side, 4, FC(214, 114, 10), ink, LW);
    Poly(top, 4, FC(255, 206, 100), ink, LW);
    Ell(PX(35), PY(22.5f), 3.2f * u, 1.2f * u, FC(120, 70, 20));
    DrawLineEx(PV(35, 22), PV(35, 5), 4.8f * u, ink);
    DrawLineEx(PV(35, 5), PV(46, 5), 4.8f * u, ink);
    DrawLineEx(PV(35, 22), PV(35, 5), 3.0f * u, FC(230, 50, 50));
    DrawLineEx(PV(35, 5), PV(46, 5), 3.0f * u, FC(230, 50, 50));
    for (k = 0; k < 3; k++)
        DrawLineEx(PV(35, 8 + k * 5), PV(35, 10 + k * 5), 3.0f * u, WHITE);
    DrawText("JUICE", (int)PX(14.5f), (int)PY(27), (int)(9 * u + 0.5f), WHITE);
    EllO(PX(27), PY(46), 9 * u, 9 * u, FC(255, 120, 0));
    Ell(PX(27), PY(46), 7.2f * u, 7.2f * u, FC(255, 196, 80));
    for (k = 0; k < 6; k++)
    {
        float a = k * 60.0f * DEG2RAD;
        DrawLineEx(PV(27, 46), PV(27 + cosf(a) * 7, 46 + sinf(a) * 7), 1.1f * u, Fade(WHITE, 0.8f));
    }
    Ell(PX(36), PY(37), 3 * u, 1.6f * u, FC(70, 156, 70));
    DrawRectangleGradientH((int)PX(13), (int)PY(26), (int)(4 * u + 1), (int)(32 * u), Fade(WHITE, 0.45f), Fade(WHITE, 0));
}

#undef LW

/* draw any food in an un-rotated ISZ box, incl. rot/flies when expired */
static void drawFoodRaw(Item it, float x, float y, float sz)
{
    float u = sz / 64.0f;
    gBad = it.bad;
#if USE_IMAGE_FILES
    if (foodTex[it.food].id != 0)
        drawFoodImage(it, x, y, sz);
    else
#endif
        switch (it.food)
        {
        case MILK:
            foodMilk(x, y, u);
            break;
        case CARROT:
            foodCarrot(x, y, u);
            break;
        case BROCCOLI:
            foodBroccoli(x, y, u);
            break;
        case EGGS:
            foodEggs(x, y, u);
            break;
        case PIZZA:
            foodPizza(x, y, u);
            break;
        case SODA:
            foodSoda(x, y, u);
            break;
        default:
            foodJuice(x, y, u);
            break;
        }
    if (it.bad)
    { /* green fog, flies, stink and EXP tag */
        float tm = (float)GetTime();
        int k;
        Ell(x + sz * 0.5f, y + sz * 0.55f, sz * 0.5f, sz * 0.4f, Fade(C(120, 190, 50), 0.22f));
        for (k = 0; k < 3; k++)
        {
            float fx = x + 32 * u + cosf(tm * (5.0f + k * 1.3f) + k * 2.1f) * (16 + k * 3) * u;
            float fy = y + (10 + k * 4) * u + sinf(tm * (7.0f + k) + k) * 8 * u;
            Ell(fx - 2.4f, fy - 2, 2.6f, 1.4f, Fade(WHITE, 0.7f));
            Ell(fx + 2.4f, fy - 2, 2.6f, 1.4f, Fade(WHITE, 0.7f));
            DrawCircleV((Vector2){fx, fy}, 2.4f, C(25, 25, 25));
        }
        DrawText("~", (int)(x + 46 * u), (int)(y - 6 - fmodf(tm * 14.0f, 10.0f)), 18, C(95, 160, 42));
        DrawRectangleRounded((Rectangle){x, y + sz - 13, 28, 13}, 0.4f, 6, C(214, 57, 47));
        DrawText("EXP", (int)x + 3, (int)(y + sz - 12), 10, C(255, 255, 255));
    }
}

/* draw with rotation / squash pivoting at the bottom-centre of the item */
static void drawFoodXf(Item it, float x, float y, float sz, float rot, float sx, float sy)
{
    float px = x + sz / 2, py = y + sz;
    rlPushMatrix();
    rlTranslatef(px, py, 0);
    rlRotatef(rot, 0, 0, 1);
    rlScalef(sx, sy, 1);
    rlTranslatef(-px, -py, 0);
    drawFoodRaw(it, x, y, sz);
    rlPopMatrix();
}

/* ---------------- game logic ---------------- */
static void say(const char *t, int bad)
{
    snprintf(msg, sizeof msg, "%s", t);
    msgBad = bad;
}

static void oops(void) { shake[sel] = 0.4f; }

static int expiredLeft(const Fridge *f)
{
    int s, i, c = 0;
    for (s = 0; s < NUM_SHELVES; s++)
        for (i = 0; i < f->n[s]; i++)
            if (f->shelf[s][i].bad)
                c++;
    return c;
}

/* fewest moves possible: pop to the deepest expired item, push fresh ones back */
static int parOf(const Fridge *f)
{
    int s, i, p = 0;
    for (s = 0; s < NUM_SHELVES; s++)
    {
        int deepest = -1, e = 0, k;
        for (i = 0; i < f->n[s]; i++)
            if (f->shelf[s][i].bad)
            {
                deepest = i;
                break;
            }
        if (deepest < 0)
            continue;
        k = f->n[s] - deepest;
        for (i = deepest; i < f->n[s]; i++)
            if (f->shelf[s][i].bad)
                e++;
        p += k + (k - e);
    }
    return p;
}

/* ---------------- DEMO: auto-play ---------------- */
/* The bot presses every control the player has:
     H hint (start of each level), E peek (before every pop), Q pop,
     R isempty (before putting items back), W push,
     RESTART button (part-way through levels 1, 4, 7, ...).        */
#define AUTO_START_ON 1        /* 1 = demo starts playing by itself */
#define AUTO_FIRST_DELAY 1.6f  /* wait for the LEVEL banner */
#define AUTO_WIN_WAIT 3.0f     /* seconds to show the win screen */
#define AUTO_RESTART_EVERY 3   /* demo RESTART on levels 1, 1+N, 1+2N ... (0 = never) */
#define AUTO_INFO_PAUSE 3.0f   /* info actions (hint/peek/isempty/restart) wait this x longer */
#define AUTO_WAIVE_HINT_PENALTY 0 /* 1 = don't charge the -50 points for the demo hint */
static int autoOn = AUTO_START_ON;
static float autoT = AUTO_FIRST_DELAY;
static float autoDelay = 0.45f; /* pause between bot actions */
static int autoHintDone = 0, autoRestartDone = 0, autoPeeked = 0, autoEmptyChk = 0;
static int autoPress = -1; /* which button the bot just pressed (for the highlight) */
static float autoPressT = 0.0f;
enum { BTN_POP, BTN_PUSH, BTN_PEEK, BTN_ISEMPTY, BTN_HINT, BTN_RESTART };

static void doPop(void);
static void doPush(void);
static void doPeek(void);
static void doIsEmpty(void);
static void doHint(void);
static void doRestart(void);

static int shelfHasBad(int s)
{
    int i;
    for (i = 0; i < fridge.n[s]; i++)
        if (fridge.shelf[s][i].bad)
            return 1;
    return 0;
}

static void autoPressBtn(int b)
{
    autoPress = b;
    autoPressT = 0.5f;
}

/* One bot action. Returns 1 if it was an "info" action that should be
   left on screen a little longer so the message can be read.
   Works one shelf at a time (the optimal "par" strategy): POP down to the
   deepest expired item, then PUSH the fresh ones back. PEEK, ISEMPTY and
   HINT do not cost moves, so par is still reachable. */
static int autoStep(void)
{
    int w = -1, s;

    /* H: ask for a hint once per level */
    if (!autoHintDone)
    {
        autoHintDone = 1;
        doHint();
#if AUTO_WAIVE_HINT_PENALTY
        if (hints > 0)
            hints--;
#endif
        autoPressBtn(BTN_HINT);
        return 1;
    }
    /* RESTART: once, part-way through the chosen levels */
    if (!autoRestartDone && AUTO_RESTART_EVERY > 0 && (level - 1) % AUTO_RESTART_EVERY == 0 && moves >= 2)
    {
        autoRestartDone = 1;
        autoPeeked = 0;
        autoEmptyChk = 0;
        doRestart();
        autoPressBtn(BTN_RESTART);
        return 1;
    }

    if (fridge.cn > 0)
        w = foodShelf[fridge.counter[fridge.cn - 1].food]; /* finish the shelf we started */
    else
        for (s = 0; s < NUM_SHELVES && w < 0; s++)
            if (shelfHasBad(s))
                w = s;
    if (w < 0)
        return 0;
    if (sel != w) /* same as pressing 1-4 */
    {
        sel = w;
        autoPeeked = 0;
        return 0;
    }
    if (shelfHasBad(w))
    {
        if (!autoPeeked) /* E: look at the top first */
        {
            autoPeeked = 1;
            doPeek();
            autoPressBtn(BTN_PEEK);
            return 1;
        }
        autoPeeked = 0;
        autoEmptyChk = 0;
        doPop(); /* Q */
        autoPressBtn(BTN_POP);
        return 0;
    }
    if (!autoEmptyChk) /* R: is the shelf empty? (once before putting food back) */
    {
        autoEmptyChk = 1;
        doIsEmpty();
        autoPressBtn(BTN_ISEMPTY);
        return 1;
    }
    doPush(); /* W */
    autoPressBtn(BTN_PUSH);
    return 0;
}

static void buildLevel(int L)
{
    int per = 2 + L;
    int E = L;
    int tries = 0;
    if (per > 5)
        per = 5;
    if (E > 5)
        E = 5;
    do
    {
        int s, i, e, total = 0, slots[NUM_SHELVES * CAP][2];
        memset(&fridge, 0, sizeof fridge);
        for (s = 0; s < NUM_SHELVES; s++)
        {
            for (i = 0; i < per; i++)
            {
                Item *it = &fridge.shelf[s][i];
                it->food = shelfFoods[s][rand() % 2];
                it->bad = 0;
                it->day = 20 + rand() % 11;
                it->phase = rnd(0, 6.28f);
                slots[total][0] = s;
                slots[total][1] = i;
                total++;
            }
            fridge.n[s] = per;
        }
        for (e = 0; e < E; e++)
        {
            int pick = rand() % total;
            Item *it = &fridge.shelf[slots[pick][0]][slots[pick][1]];
            it->bad = 1;
            it->day = 2 + rand() % 13;
            slots[pick][0] = slots[total - 1][0];
            slots[pick][1] = slots[total - 1][1];
            total--;
        }
        tries++;
    } while (parOf(&fridge) < E + 2 && tries < 60);
    startFridge = fridge;
    par = parOf(&fridge);
    moves = 0;
    done = 0;
    fly.active = 0;
    levelTime = 0;
    hints = 0;
    winT = 0;
    hintT = 0;
    bannerT = 1.9f;
    autoT = AUTO_FIRST_DELAY;
    autoHintDone = autoRestartDone = autoPeeked = autoEmptyChk = 0;
    autoPress = -1;
    memset(shake, 0, sizeof shake);
    memset(landT, 0, sizeof landT);
    memset(parts, 0, sizeof parts);
    landC = 0;
    say("Click a shelf, then use POP, PUSH, PEEK or ISEMPTY.", 0);
}

/* ---------------- layout ---------------- */
static Rectangle shelfRect(int s)
{
    Rectangle r = {62, (float)(140 + 116 * s), 408, 106};
    return r;
}
static Vector2 shelfSlot(int s, int i)
{
    Rectangle r = shelfRect(s);
    Vector2 v = {r.x + 14 + i * 46, r.y + r.height - 10 - ISZ};
    return v;
}
static Rectangle counterRect(void)
{
    Rectangle r = {550, 216, 246, 100};
    return r;
}
static Rectangle binRect(void)
{
    Rectangle r = {806, 216, 74, 100};
    return r;
}
static Vector2 counterSlot(int i)
{
    Rectangle r = counterRect();
    Vector2 v = {r.x + 8 + i * 36, r.y + r.height - 12 - ISZ};
    return v;
}

/* ---------------- drawing: shelf contents ---------------- */
static void redArrow(float cx, float y, float bob)
{
    Tri((Vector2){cx - 8, y - 17 + bob}, (Vector2){cx, y - 5 + bob}, (Vector2){cx + 8, y - 17 + bob}, C(214, 57, 47));
    DrawLineEx((Vector2){cx - 8, y - 17 + bob}, (Vector2){cx, y - 5 + bob}, 1.5f, INK);
    DrawLineEx((Vector2){cx + 8, y - 17 + bob}, (Vector2){cx, y - 5 + bob}, 1.5f, INK);
}

static void drawShelfItems(int s)
{
    int i;
    float tm = (float)GetTime();
    float shx = shake[s] > 0 ? sinf(shake[s] * 60.0f) * 5.0f * (shake[s] / 0.4f) : 0.0f;
    for (i = 0; i < fridge.n[s]; i++)
    {
        int top = (i == fridge.n[s] - 1);
        int hidden = fly.active && fly.kind != 2 && fly.shelf == s && top;
        Item it;
        Vector2 p;
        float rot, sx = 1.0f, sy = 1.0f, bob = 0.0f;
        if (hidden)
            continue;
        it = fridge.shelf[s][i];
        p = shelfSlot(s, i);
        p.x += shx;
        rot = sinf(tm * 1.4f + it.phase) * 1.6f;
        if (it.bad)
            rot += sinf(tm * 17.0f + it.phase) * 2.2f;
        if (top && s == sel && !fly.active)
            bob = -fabsf(sinf(tm * 3.0f)) * 3.0f;
        if (top && landT[s] > 0)
        {
            float e = 0.35f - landT[s];
            float q = 0.28f * expf(-7.0f * e) * cosf(e * 22.0f);
            sy = 1.0f - q;
            sx = 1.0f + q * 0.7f;
        }
        if (top && s == sel && peekTimer > 1.6f)
        {
            float q = 0.14f * sinf((peekTimer - 1.6f) * 30.0f);
            sx += q;
            sy += q;
        }
        Ell(p.x + ISZ / 2, p.y + ISZ - 1, ISZ * 0.38f, 3.6f, Fade(C(20, 50, 70), 0.20f));
        drawFoodXf(it, p.x, p.y + bob, ISZ, rot, sx, sy);
        if (top)
            redArrow(p.x + ISZ / 2, p.y, s == sel ? -fabsf(sinf(tm * 4.0f)) * 3.0f : 0.0f);
    }
    if (peekTimer > 0 && s == sel && fridge.n[s] > 0 && !fly.active)
    { /* speech bubble from PEEK */
        Item *t = &fridge.shelf[s][fridge.n[s] - 1];
        Vector2 p = shelfSlot(s, fridge.n[s] - 1);
        char b[48];
        float a = clampf(peekTimer / 0.4f, 0, 1), bx, by, cx = p.x + ISZ / 2 + shx;
        int tw;
        Color fill = t->bad ? C(255, 226, 222) : C(226, 250, 236);
        snprintf(b, sizeof b, "Use by Nov %d  %s", t->day, t->bad ? "EXPIRED" : "Fresh");
        tw = MeasureText(b, 13);
        bx = clampf(cx - (tw + 16) / 2.0f, 68, 466 - (tw + 16));
        by = p.y - 54;
        DrawRectangleRounded((Rectangle){bx, by + 3, (float)tw + 16, 24}, 0.4f, 8, Fade(INK, a));
        DrawRectangleRounded((Rectangle){bx, by, (float)tw + 16, 24}, 0.4f, 8, Fade(fill, a));
        Tri((Vector2){cx - 6, by + 22}, (Vector2){cx + 6, by + 22}, (Vector2){cx, by + 32}, Fade(fill, a));
        DrawText(b, (int)bx + 8, (int)by + 5, 13, Fade(t->bad ? C(179, 38, 30) : C(22, 121, 79), a));
    }
}

/* ---------------- drawing: frost ---------------- */
static void crystal(float cx, float cy, float r, float seed, float a)
{
    int k;
    Color c = Fade(WHITE, a), c2 = Fade(C(200, 234, 250), a);
    for (k = 0; k < 6; k++)
    {
        float ang = (seed * 17.0f + k * 60.0f) * DEG2RAD;
        Vector2 e = {cx + cosf(ang) * r, cy + sinf(ang) * r};
        Vector2 m = {cx + cosf(ang) * r * 0.55f, cy + sinf(ang) * r * 0.55f};
        float b1 = ang + 0.9f, b2 = ang - 0.9f;
        DrawLineEx((Vector2){cx, cy}, e, 1.8f, c);
        DrawLineEx(m, (Vector2){m.x + cosf(b1) * r * 0.36f, m.y + sinf(b1) * r * 0.36f}, 1.3f, c2);
        DrawLineEx(m, (Vector2){m.x + cosf(b2) * r * 0.36f, m.y + sinf(b2) * r * 0.36f}, 1.3f, c2);
    }
    DrawCircleV((Vector2){cx, cy}, 2.2f, c);
}

static void drawFrost(void)
{
    static const float pts[][3] = {
        {72, 150, 16}, {96, 147, 11}, {72, 178, 12}, {69, 252, 10}, {73, 332, 13}, {68, 422, 11}, {73, 502, 14}, {72, 582, 17}, {100, 596, 12}, {152, 600, 10}, {232, 602, 13}, {312, 600, 10}, {392, 598, 12}, {440, 592, 16}, {460, 560, 12}, {462, 470, 11}, {460, 382, 13}, {462, 302, 10}, {458, 222, 12}, {462, 172, 15}, {436, 148, 12}, {382, 145, 9}, {122, 151, 10}};
    int i;
    float tm = (float)GetTime();
    /* thin cold haze: food stays visible */
    DrawRectangleGradientV(64, 140, 402, 464, Fade(C(200, 235, 255), 0.10f), Fade(C(170, 215, 245), 0.16f));
    /* edge frost, kept away from the middle */
    DrawRectangleGradientH(64, 140, 30, 464, Fade(WHITE, 0.50f), Fade(WHITE, 0));
    DrawRectangleGradientH(436, 140, 30, 464, Fade(WHITE, 0), Fade(WHITE, 0.55f));
    DrawRectangleGradientV(64, 572, 402, 32, Fade(WHITE, 0), Fade(WHITE, 0.75f));
    DrawCircleGradient((Vector2){64, 604}, 70, Fade(WHITE, 0.95f), Fade(WHITE, 0));
    DrawCircleGradient((Vector2){466, 604}, 70, Fade(WHITE, 0.95f), Fade(WHITE, 0));
    DrawCircleGradient((Vector2){64, 142}, 46, Fade(WHITE, 0.8f), Fade(WHITE, 0));
    DrawCircleGradient((Vector2){466, 142}, 46, Fade(WHITE, 0.8f), Fade(WHITE, 0));
    for (i = 0; i < (int)(sizeof pts / sizeof pts[0]); i++)
    {
        float a = 0.55f + 0.30f * sinf(tm * 1.6f + i);
        crystal(pts[i][0], pts[i][1], pts[i][2], (float)i, a);
        if (((int)(tm * 2.0f) + i) % 7 == 0)
        { /* twinkle */
            float r = 3.5f + 2.0f * sinf(tm * 12.0f);
            DrawLineEx((Vector2){pts[i][0] - r, pts[i][1]}, (Vector2){pts[i][0] + r, pts[i][1]}, 1.4f, WHITE);
            DrawLineEx((Vector2){pts[i][0], pts[i][1] - r}, (Vector2){pts[i][0], pts[i][1] + r}, 1.4f, WHITE);
        }
    }
}

/* ---------------- drawing: scene ---------------- */
static void drawFridge(int smelly)
{
    int s, i;
    float tm = (float)GetTime();
    Color mint = C(162, 223, 198), mintDark = C(112, 186, 160), ink = INK;
    float flick = smelly ? 0.88f + 0.12f * sinf(tm * 37.0f) * sinf(tm * 5.0f) : 1.0f;

    /* cabinet */
    DrawRectangleRounded((Rectangle){36, 20, 488, 608}, 0.06f, 12, ink);
    DrawRectangleRounded((Rectangle){40, 24, 480, 600}, 0.06f, 12, mintDark);
    DrawRectangleGradientH(50, 40, 240, 570, Fade(WHITE, 0.28f), Fade(WHITE, 0));
    /* freezer door */
    DrawRectangleRounded((Rectangle){45, 29, 470, 92}, 0.25f, 10, ink);
    DrawRectangleRounded((Rectangle){47, 31, 466, 88}, 0.25f, 10, mint);
    DrawRectangleGradientV(62, 34, 436, 34, Fade(WHITE, 0.55f), Fade(WHITE, 0));
    DrawRectangle(40, 119, 480, 7, ink);
    /* freezer details */
    DrawRectangleRounded((Rectangle){62, 40, 100, 26}, 0.3f, 6, C(236, 243, 246));
    DrawRectangleLinesEx((Rectangle){62, 40, 100, 26}, 2, ink);
    DrawText("Frostline", 74, 46, 16, ink);
    DrawCircle(90, 94, 14, C(190, 203, 210));
    DrawCircle(90, 94, 10, C(222, 231, 236));
    DrawLineEx((Vector2){90, 94}, (Vector2){90 + (float)cos(tm * 0.6) * 8, 94 + (float)sin(tm * 0.6) * 8}, 3, C(214, 57, 47));
    DrawRectangleRounded((Rectangle){124, 80, 96, 28}, 0.2f, 6, ink);
    DrawRectangle(127, 83, 90, 22, C(14, 26, 20));
    DrawText(smelly ? "SMELLY" : "4 C", 134, 86, 18, smelly ? C(255, 107, 94) : C(93, 255, 157));
    for (i = 0; i < 3; i++)
    {
        float a = 0.4f + 0.6f * fabsf(sinf(tm * 2.0f + i * 1.7f));
        DrawText("*", 280 + i * 60, 50 + (i % 2) * 36, 24, Fade(WHITE, a));
    }
    for (i = 0; i < 2; i++)
    { /* handles */
        float hy = i ? 150.0f : 40.0f, hh = i ? 140.0f : 62.0f;
        DrawRectangleRounded((Rectangle){485, hy - 3, 22, hh + 6}, 0.5f, 6, ink);
        DrawRectangleRounded((Rectangle){488, hy, 16, hh}, 0.5f, 6, C(205, 217, 223));
        DrawRectangleRounded((Rectangle){490, hy + 4, 4, hh - 8}, 0.5f, 4, Fade(WHITE, 0.8f));
    }
    /* door frame + gasket */
    DrawRectangle(46, 126, 468, 498, mint);
    DrawRectangle(55, 131, 420, 482, ink);
    DrawRectangle(58, 134, 414, 476, C(58, 70, 80));
    /* interior */
    DrawRectangleGradientV(64, 140, 402, 464, C(252, 254, 255), C(208, 229, 240));
    DrawRectangleGradientH(64, 140, 16, 464, Fade(C(110, 145, 168), 0.45f), Fade(WHITE, 0));
    DrawRectangleGradientH(450, 140, 16, 464, Fade(WHITE, 0), Fade(C(110, 145, 168), 0.45f));
    for (i = 0; i < 9; i++)
        DrawRectangle(96 + i * 40, 146, 2, 452, Fade(C(150, 185, 205), 0.14f));
    DrawCircleGradient((Vector2){265, 144}, 150, Fade(C(255, 250, 205), 0.9f * flick), Fade(C(255, 250, 205), 0));
    DrawRectangleRounded((Rectangle){190, 140, 150, 10}, 0.5f, 4, C(255, 252, 228));
    for (i = 0; i < 15; i++)
    { /* icicles */
        float w = 402.0f / 15, len = 12 + (float)((i * 7) % 5) * 5;
        Tri((Vector2){64 + i * w, 140}, (Vector2){64 + i * w + w / 2, 140 + len}, (Vector2){64 + (i + 1) * w, 140}, C(200, 232, 245));
        Tri((Vector2){64 + i * w + 2, 140}, (Vector2){64 + i * w + w / 2 - 1, 140 + len - 5}, (Vector2){64 + i * w + w / 2 - 3, 140}, Fade(WHITE, 0.8f));
    }
    /* glass shelves + their food */
    for (s = 0; s < NUM_SHELVES; s++)
    {
        Rectangle r = shelfRect(s);
        float by = r.y + r.height - 8;
        int p;
        if (s == sel)
        {
            float pulse = 0.8f + 0.2f * sinf(tm * 5.0f);
            DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Fade(C(255, 214, 90), 0.20f));
            DrawRectangleLinesEx(r, 3, Fade(C(227, 162, 26), pulse));
        }
        if (hintT > 0 && s == hintShelf)
            DrawRectangleLinesEx((Rectangle){r.x - 3, r.y - 3, r.width + 6, r.height + 6}, 4, Fade(C(60, 190, 230), 0.5f + 0.5f * sinf(tm * 14.0f)));
        /* glass board */
        DrawRectangleGradientV((int)r.x, (int)(by + 8), (int)r.width, 8, Fade(C(40, 80, 110), 0.18f), Fade(C(40, 80, 110), 0));
        DrawRectangle((int)r.x, (int)by, (int)r.width, 8, Fade(C(170, 220, 236), 0.88f));
        DrawRectangle((int)r.x, (int)by, (int)r.width, 2, Fade(WHITE, 0.95f));
        DrawRectangle((int)r.x, (int)by + 6, (int)r.width, 2, Fade(C(90, 150, 176), 0.8f));
        DrawRectangle((int)r.x - 2, (int)by - 2, 6, 12, C(176, 190, 198));
        DrawRectangle((int)(r.x + r.width) - 4, (int)by - 2, 6, 12, C(176, 190, 198));
        /* label tag + capacity pips */
        DrawRectangleRounded((Rectangle){r.x + 8, r.y + 4, (float)MeasureText(shelfName[s], 14) + 12, 19}, 0.4f, 6, Fade(WHITE, 0.92f));
        DrawText(shelfName[s], (int)r.x + 14, (int)r.y + 6, 14, ink);
        for (p = 0; p < CAP; p++)
            DrawCircleV((Vector2){r.x + r.width - 140 + p * 11, r.y + 13}, 4, p < fridge.n[s] ? C(227, 162, 26) : Fade(C(120, 140, 155), 0.45f));
        DrawText("top >", (int)(r.x + r.width - 50), (int)r.y + 6, 12, C(90, 105, 118));
        drawShelfItems(s);
        /* frosty patches on the glass ends */
        Ell(r.x + 8, by + 2, 24, 6, Fade(WHITE, 0.85f));
        Ell(r.x + r.width - 8, by + 2, 24, 6, Fade(WHITE, 0.85f));
    }
    drawFrost();
    /* feet */
    DrawRectangle(70, 624, 34, 10, ink);
    DrawRectangle(456, 624, 34, 10, ink);
}

static void drawBin(Rectangle br, float lidOpen, int count)
{
    float x = br.x, y = br.y;
    Color ink = INK;
    int i;
    Vector2 body[4] = {{x + 10, y + 30}, {x + 64, y + 30}, {x + 58, y + 96}, {x + 16, y + 96}};
    Vector2 hl[4] = {{x + 15, y + 32}, {x + 22, y + 32}, {x + 25, y + 94}, {x + 20, y + 94}};
    Poly(body, 4, C(128, 160, 178), ink, 2.5f);
    Poly(hl, 4, C(176, 204, 218), ink, 0);
    for (i = 0; i < 3; i++)
        DrawLineEx((Vector2){x + 30 + i * 10.0f, y + 40}, (Vector2){x + 31 + i * 9.0f, y + 88}, 3, C(96, 124, 140));
    if (lidOpen > 0.1f)
        DrawRectangle((int)x + 12, (int)y + 28, 50, 6, C(30, 40, 50));
    rlPushMatrix();
    rlTranslatef(x + 8, y + 28, 0);
    rlRotatef(-lidOpen * 68.0f, 0, 0, 1);
    rlTranslatef(-(x + 8), -(y + 28), 0);
    DrawRectangleRounded((Rectangle){x + 2, y + 18, 70, 13}, 0.5f, 6, ink);
    DrawRectangleRounded((Rectangle){x + 4, y + 20, 66, 9}, 0.5f, 6, C(150, 180, 196));
    DrawRectangleRounded((Rectangle){x + 26, y + 11, 22, 9}, 0.5f, 6, ink);
    DrawRectangleRounded((Rectangle){x + 28, y + 13, 18, 5}, 0.5f, 6, C(176, 204, 218));
    rlPopMatrix();
    {
        char b[16];
        snprintf(b, sizeof b, "%d", count);
        DrawCircle((int)(br.x + br.width - 4), (int)br.y + 8, 13, C(214, 57, 47));
        DrawText(b, (int)(br.x + br.width - 4) - MeasureText(b, 16) / 2, (int)br.y, 16, C(255, 255, 255));
    }
}

static void drawButtonRaw(Rectangle r, const char *label, Color col, int hover, int enabled)
{
    int tw = MeasureText(label, 24);
    float off = hover && enabled ? 2.0f : 0.0f;
    if (!enabled)
        col = C(150, 160, 168);
    DrawRectangleRounded((Rectangle){r.x, r.y + 5, r.width, r.height}, 0.3f, 8, INK);
    DrawRectangleRounded((Rectangle){r.x, r.y + off, r.width, r.height}, 0.3f, 8, col);
    DrawRectangleRounded((Rectangle){r.x + 4, r.y + off + 3, r.width - 8, r.height * 0.35f}, 0.5f, 6, Fade(WHITE, 0.18f));
    DrawRectangleLinesEx((Rectangle){r.x, r.y + off, r.width, r.height}, 2, INK);
    DrawText(label, (int)(r.x + (r.width - tw) / 2), (int)(r.y + off + (r.height - 24) / 2), 24, C(255, 255, 255));
}
static int button(Rectangle r, const char *label, Color col, int enabled)
{
    int hover = CheckCollisionPointRec(GetMousePosition(), r);
    drawButtonRaw(r, label, col, hover, enabled);
    return enabled && hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void drawWrapped(const char *text, int x, int y, int maxW, int size, Color col)
{
    char line[200] = "", word[64];
    const char *p = text;
    int n, ly = y;
    while (*p)
    {
        n = 0;
        while (*p && *p != ' ' && n < 63)
            word[n++] = *p++;
        word[n] = 0;
        while (*p == ' ')
            p++;
        {
            char test[300];
            snprintf(test, sizeof test, "%s%s%s", line, line[0] ? " " : "", word);
            if (MeasureText(test, size) > maxW && line[0])
            {
                DrawText(line, x, ly, size, col);
                ly += size + 4;
                snprintf(line, sizeof line, "%s", word);
            }
            else
                snprintf(line, sizeof line, "%s", test);
        }
    }
    if (line[0])
        DrawText(line, x, ly, size, col);
}

static void drawStar(float cx, float cy, float r, int on)
{
    DrawPoly((Vector2){cx, cy}, 5, r, -90, on ? C(240, 180, 30) : C(190, 196, 200));
    DrawPoly((Vector2){cx, cy}, 5, r * 0.55f, -90, on ? C(255, 214, 90) : C(214, 218, 221));
}

static float easeOutBack(float t)
{
    float c1 = 1.70158f, c3 = c1 + 1.0f;
    t = clampf(t, 0, 1) - 1.0f;
    return 1.0f + c3 * t * t * t + c1 * t * t;
}

/* ---------------- actions ---------------- */
static void startFly(int kind, int shelf, Item it, Vector2 from, Vector2 to)
{
    fly.active = 1;
    fly.kind = kind;
    fly.shelf = shelf;
    fly.it = it;
    fly.from = from;
    fly.to = to;
    fly.t = 0;
}

static void doPop(void)
{
    int top;
    Item it;
    if (fridge.n[sel] == 0)
    {
        say("The shelf is empty! (underflow)", 1);
        oops();
        return;
    }
    top = fridge.n[sel] - 1;
    it = fridge.shelf[sel][top];
    if (!it.bad && fridge.cn >= CAP)
    {
        say("The counter is full! Put something back first. (overflow)", 1);
        oops();
        return;
    }
    moves++;
    if (it.bad)
    {
        Rectangle b = binRect();
        say("Expired! Thrown in the bin.", 0);
        startFly(0, sel, it, shelfSlot(sel, top), (Vector2){b.x + b.width / 2 - ISZ / 2, b.y + 30});
    }
    else
    {
        snprintf(msg, sizeof msg, "%s moved to the counter.", foodName[it.food]);
        msgBad = 0;
        startFly(1, sel, it, shelfSlot(sel, top), counterSlot(fridge.cn));
    }
}

static void doPush(void)
{
    Item it;
    if (fridge.cn == 0)
    {
        say("The counter is empty. POP something first.", 1);
        oops();
        return;
    }
    it = fridge.counter[fridge.cn - 1];
    if (foodShelf[it.food] != sel)
    {
        moves++;
        snprintf(msg, sizeof msg, "%s belongs on the %s shelf. Wrong shelf, +1 move.", foodName[it.food], shelfName[foodShelf[it.food]]);
        msgBad = 1;
        oops();
        return;
    }
    if (fridge.n[sel] >= CAP)
    {
        say("The shelf is full! (overflow)", 1);
        oops();
        return;
    }
    moves++;
    snprintf(msg, sizeof msg, "%s put back on the %s shelf.", foodName[it.food], shelfName[sel]);
    msgBad = 0;
    startFly(2, sel, it, counterSlot(fridge.cn - 1), shelfSlot(sel, fridge.n[sel]));
}

static void doPeek(void)
{
    Item *it;
    if (fridge.n[sel] == 0)
    {
        say("Nothing to peek at. The shelf is empty.", 1);
        oops();
        return;
    }
    it = &fridge.shelf[sel][fridge.n[sel] - 1];
    snprintf(msg, sizeof msg, "Top item: %s, use by Nov %d. %s", foodName[it->food], it->day, it->bad ? "EXPIRED!" : "Still fresh.");
    msgBad = it->bad;
    peekTimer = 2.2f;
}

static void doIsEmpty(void)
{
    if (fridge.n[sel] == 0)
        snprintf(msg, sizeof msg, "Yes, the %s shelf is empty.", shelfName[sel]);
    else
        snprintf(msg, sizeof msg, "No, the %s shelf has %d item(s).", shelfName[sel], fridge.n[sel]);
    msgBad = 0;
}

static void doHint(void)
{
    int hs = -1, s, i, d = -1;
    if (done || fly.active)
        return;
    if (fridge.cn > 0)
        hs = foodShelf[fridge.counter[fridge.cn - 1].food];
    else
        for (s = 0; s < NUM_SHELVES && hs < 0; s++)
            for (i = 0; i < fridge.n[s]; i++)
                if (fridge.shelf[s][i].bad)
                {
                    hs = s;
                    break;
                }
    if (hs < 0)
        return;
    for (i = 0; i < fridge.n[hs]; i++)
        if (fridge.shelf[hs][i].bad)
        {
            d = i;
            break;
        }
    sel = hs;
    hintShelf = hs;
    hintT = 2.0f;
    hints++;
    if (d >= 0)
        snprintf(msg, sizeof msg, "Hint: the deepest expired item on the %s shelf needs %d POP(s). Everything above it comes out first (LIFO)!", shelfName[hs], fridge.n[hs] - d);
    else
        snprintf(msg, sizeof msg, "Hint: PUSH the %s back onto the %s shelf.", foodName[fridge.counter[fridge.cn - 1].food], shelfName[hs]);
    msgBad = 0;
}

static void finishFly(void)
{
    int k;
    Rectangle br = binRect();
    if (fly.kind == 0)
    {
        fridge.n[fly.shelf]--;
        fridge.bin++;
        for (k = 0; k < 9; k++)
            spawn(1, br.x + br.width / 2, br.y + 34, rnd(-30, 30), rnd(-70, -25), 0.9f, 6, C(120, 200, 60));
        for (k = 0; k < 7; k++)
            spawn(0, br.x + br.width / 2, br.y + 34, rnd(-90, 90), rnd(-120, -30), 0.7f, 6, C(255, 226, 90));
    }
    else if (fly.kind == 1)
    {
        Vector2 p;
        fridge.n[fly.shelf]--;
        fridge.counter[fridge.cn++] = fly.it;
        landC = 0.35f;
        p = counterSlot(fridge.cn - 1);
        for (k = 0; k < 5; k++)
            spawn(1, p.x + ISZ / 2, p.y + ISZ, rnd(-40, 40), rnd(-30, -5), 0.5f, 4, C(255, 255, 255));
    }
    else
    {
        Vector2 p;
        fridge.cn--;
        fridge.shelf[fly.shelf][fridge.n[fly.shelf]++] = fly.it;
        landT[fly.shelf] = 0.35f;
        p = shelfSlot(fly.shelf, fridge.n[fly.shelf] - 1);
        for (k = 0; k < 7; k++)
            spawn(0, p.x + ISZ / 2, p.y + ISZ * 0.6f, rnd(-70, 70), rnd(-90, -20), 0.6f, 5, C(190, 236, 255));
        for (k = 0; k < 4; k++)
            spawn(1, p.x + ISZ / 2, p.y + ISZ, rnd(-40, 40), rnd(-20, -5), 0.6f, 4, C(235, 250, 255));
    }
    fly.active = 0;
    if (expiredLeft(&fridge) == 0 && fridge.cn == 0)
    {
        static const Color pal[6] = {{214, 57, 47, 255}, {227, 162, 26, 255}, {31, 138, 138, 255}, {59, 130, 214, 255}, {120, 190, 80, 255}, {200, 90, 190, 255}};
        done = 1;
        winT = 0;
        winStars = moves <= par ? 3 : (moves <= par + 2 ? 2 : 1);
        winTimeBonus = (int)fmaxf(0.0f, 90.0f - levelTime) * 3;
        winMult = 1 + (streak > 2 ? 2 : streak);
        winGain = (150 + 100 * winStars + winTimeBonus) * winMult - 50 * hints;
        if (winGain < 0)
            winGain = 0;
        score += winGain;
        streak = winStars == 3 ? streak + 1 : 0;
        tipIdx = rand() % NTIPS;
        for (k = 0; k < 140; k++)
            spawn(2, rnd(150, 750), rnd(-30, 160), rnd(-120, 120), rnd(40, 240), rnd(2.0f, 3.4f), rnd(6, 11), pal[rand() % 6]);
        say("Fridge cleaned!", 0);
    }
}

static void doRestart(void)
{
    fridge = startFridge;
    moves = 0;
    done = 0;
    fly.active = 0;
    levelTime = 0;
    memset(shake, 0, sizeof shake);
    memset(landT, 0, sizeof landT);
    landC = 0;
    say("Level restarted.", 0);
}

/* ---------------- main ---------------- */
int main(void)
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(SCREEN_W, SCREEN_H, "Fridge Rush - Stack Puzzle");
    SetTargetFPS(60);
    loadArial();
    loadMusic();
#if USE_IMAGE_FILES
    loadFoodImages();
#endif
    srand((unsigned)time(NULL));
    buildLevel(level);

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        float tm;
        int s, i, left, canAct;
        Vector2 mouse = GetMousePosition();
        if (dt > 0.05f)
            dt = 0.05f;

        /* ----- update ----- */
        tm = (float)GetTime();
        if (gMusicOk)
        {
            UpdateMusicStream(gMusic); /* keeps the loop playing */
            if (IsKeyPressed(KEY_M))
            {
                gMuted = !gMuted;
                SetMusicVolume(gMusic, gMuted ? 0.0f : MUSIC_VOL);
            }
        }
        if (peekTimer > 0)
            peekTimer -= dt;
        hintT -= dt;
        bannerT -= dt;
        landC -= dt;
        for (s = 0; s < NUM_SHELVES; s++)
        {
            shake[s] -= dt;
            landT[s] -= dt;
        }
        if (done)
            winT += dt;
        else
            levelTime += dt;
        {
            float target = (fly.active && fly.kind == 0 && fly.t > 0.25f && fly.t < 0.95f) ? 1.0f : 0.0f;
            lid += (target - lid) * clampf(dt * 14.0f, 0, 1);
        }
        snowTimer -= dt;
        if (snowTimer <= 0)
        { /* drifting snow inside the fridge */
            snowTimer = 0.12f;
            spawn(3, rnd(72, 458), 150, 0, rnd(16, 30), 7.0f, rnd(1.2f, 2.4f), WHITE);
        }
        left = expiredLeft(&fridge);
        for (s = 0; s < NUM_SHELVES; s++)
            for (i = 0; i < fridge.n[s]; i++)
                if (fridge.shelf[s][i].bad && rnd(0, 1) < dt * 0.8f)
                {
                    Vector2 p = shelfSlot(s, i);
                    spawn(1, p.x + rnd(10, 42), p.y + 6, rnd(-8, 8), rnd(-30, -14), 1.1f, 5, C(130, 190, 50));
                }
        updateParts(dt);
        if (fly.active)
        {
            fly.t += dt / 0.6f;
            if (fly.t >= 1.0f)
                finishFly();
        }
        canAct = !fly.active && !done;
        if (IsKeyPressed(KEY_A))
        {
            autoOn = !autoOn;
            autoT = 0.3f;
        }
        if (IsKeyPressed(KEY_LEFT_BRACKET) && autoDelay < 2.0f)
            autoDelay += 0.1f;
        if (IsKeyPressed(KEY_RIGHT_BRACKET) && autoDelay > 0.05f)
            autoDelay -= 0.1f;
        if (autoDelay < 0.05f)
            autoDelay = 0.05f;
        autoPressT -= dt;
        if (autoOn && canAct && bannerT < 0.6f)
        {
            autoT -= dt;
            if (autoT <= 0)
            {
                autoT = autoDelay * (autoStep() ? AUTO_INFO_PAUSE : 1.0f);
            }
        }
        if (canAct)
        {
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                for (s = 0; s < NUM_SHELVES; s++)
                    if (CheckCollisionPointRec(mouse, shelfRect(s)))
                        sel = s;
            if (IsKeyPressed(KEY_ONE))
                sel = 0;
            if (IsKeyPressed(KEY_TWO))
                sel = 1;
            if (IsKeyPressed(KEY_THREE))
                sel = 2;
            if (IsKeyPressed(KEY_FOUR))
                sel = 3;
            if (IsKeyPressed(KEY_Q))
                doPop();
            if (IsKeyPressed(KEY_W))
                doPush();
            if (IsKeyPressed(KEY_E))
                doPeek();
            if (IsKeyPressed(KEY_R))
                doIsEmpty();
            if (IsKeyPressed(KEY_H))
                doHint();
        }
        left = expiredLeft(&fridge);

        /* ----- draw ----- */
        BeginDrawing();
        ClearBackground(C(246, 239, 227));
        for (i = 0; i < 12; i++)
            DrawRectangle(0, i * 54, SCREEN_W, 2, C(240, 231, 216));
        DrawRectangle(0, 634, SCREEN_W, 46, C(201, 167, 121));
        DrawRectangle(0, 634, SCREEN_W, 3, C(150, 120, 80));
        Ell(280, 636, 250, 14, Fade(BLACK, 0.25f));
        drawFridge(left > 0);
        for (i = 0; i < 2; i++)
        { /* cold mist on the floor */
            float drift = sinf(tm * (0.8f + i * 0.4f)) * 30;
            Ell(170 + i * 200 + drift, 628, 90, 14, Fade(C(225, 247, 255), 0.55f));
        }
        drawParts();

        /* HUD */
        {
            char buf[32];
            Rectangle h[4] = {{550, 24, 75, 56}, {635, 24, 75, 56}, {720, 24, 75, 56}, {805, 24, 75, 56}};
            const char *lab[4] = {"Level", "Moves", "Par", "Score"};
            int val[4];
            val[0] = level;
            val[1] = moves;
            val[2] = par;
            val[3] = score;
            for (i = 0; i < 4; i++)
            {
                int fs = 26;
                DrawRectangleRounded((Rectangle){h[i].x, h[i].y + 3, h[i].width, h[i].height}, 0.25f, 8, INK);
                DrawRectangleRounded(h[i], 0.25f, 8, C(255, 253, 246));
                DrawText(lab[i], (int)h[i].x + 10, (int)h[i].y + 8, 14, C(92, 107, 120));
                snprintf(buf, sizeof buf, "%d", val[i]);
                if (MeasureText(buf, fs) > (int)h[i].width - 14)
                    fs = 18;
                DrawText(buf, (int)h[i].x + 10, (int)h[i].y + 26 + (26 - fs) / 2, fs, INK);
            }
        }
        /* mission */
        DrawRectangleRounded((Rectangle){550, 99, 330, 64}, 0.15f, 8, INK);
        DrawRectangleRounded((Rectangle){550, 96, 330, 64}, 0.15f, 8, C(255, 253, 246));
        DrawText("MISSION", 562, 102, 12, C(92, 107, 120));
        {
            char m[160];
            if (left)
                snprintf(m, sizeof m, "Throw away the %d expired item%s, then put every fresh item back.", left, left > 1 ? "s" : "");
            else if (fridge.cn)
                snprintf(m, sizeof m, "Put the fresh food on the counter back on its shelf.");
            else
                snprintf(m, sizeof m, "All clean!");
            drawWrapped(m, 562, 118, 306, 16, C(214, 57, 47));
        }
        {
            char n[96], t[16];
            snprintf(n, sizeof n, "Working on: %s (%d of %d)", shelfName[sel], fridge.n[sel], CAP);
            DrawText(n, 550, 172, 15, C(92, 107, 120));
            snprintf(t, sizeof t, "%d:%02d", (int)levelTime / 60, (int)levelTime % 60);
            DrawText(t, 880 - MeasureText(t, 16), 172, 16, INK);
        }

        /* counter + bin */
        {
            Rectangle cr = counterRect(), br = binRect();
            int hide = fly.active && fly.kind == 2;
            float shadowW;
            DrawText("Counter (temporary stack)", (int)cr.x, (int)cr.y - 18, 14, C(92, 107, 120));
            DrawRectangleRounded((Rectangle){cr.x - 3, cr.y - 3, cr.width + 6, cr.height + 6}, 0.06f, 6, INK);
            DrawRectangle((int)cr.x, (int)cr.y, (int)cr.width, (int)cr.height, C(222, 184, 128));
            DrawRectangleGradientV((int)cr.x, (int)cr.y, (int)cr.width, (int)cr.height, Fade(WHITE, 0.15f), Fade(C(120, 80, 30), 0.15f));
            for (i = 0; i < 11; i++)
                DrawRectangle((int)cr.x + i * 24, (int)cr.y, 2, (int)cr.height, C(204, 164, 106));
            DrawRectangle((int)cr.x, (int)(cr.y + cr.height - 10), (int)cr.width, 10, C(169, 122, 66));
            DrawText("top >", (int)(cr.x + cr.width - 40), (int)cr.y + 6, 12, C(90, 70, 40));
            shadowW = 20;
            (void)shadowW;
            for (i = 0; i < fridge.cn; i++)
            {
                Vector2 p;
                Item it = fridge.counter[i];
                float rot, sx = 1.0f, sy = 1.0f;
                if (hide && i == fridge.cn - 1)
                    continue;
                p = counterSlot(i);
                rot = sinf(tm * 1.4f + it.phase) * 1.6f;
                if (it.bad)
                    rot += sinf(tm * 17.0f + it.phase) * 2.2f;
                if (i == fridge.cn - 1 && landC > 0)
                {
                    float e = 0.35f - landC;
                    float q = 0.28f * expf(-7.0f * e) * cosf(e * 22.0f);
                    sy = 1.0f - q;
                    sx = 1.0f + q * 0.7f;
                }
                Ell(p.x + ISZ / 2, p.y + ISZ - 1, ISZ * 0.36f, 3.4f, Fade(C(80, 50, 20), 0.28f));
                drawFoodXf(it, p.x, p.y, ISZ, rot, sx, sy);
                if (i == fridge.cn - 1)
                    redArrow(p.x + ISZ / 2, p.y, -fabsf(sinf(tm * 4.0f)) * 3.0f);
            }
            DrawText("Bin", (int)br.x + 24, (int)br.y - 18, 14, C(92, 107, 120));
            drawBin(br, lid, fridge.bin);
        }

        /* buttons */
        if (button((Rectangle){550, 336, 160, 48}, "POP (Q)", C(37, 64, 92), canAct))
            doPop();
        if (button((Rectangle){720, 336, 160, 48}, "PUSH (W)", C(214, 57, 47), canAct))
            doPush();
        if (button((Rectangle){550, 396, 160, 48}, "PEEK (E)", C(31, 138, 138), canAct))
            doPeek();
        if (button((Rectangle){720, 396, 160, 48}, "ISEMPTY (R)", C(227, 162, 26), canAct))
            doIsEmpty();
        if (button((Rectangle){550, 456, 160, 42}, "HINT (H)", C(124, 92, 190), canAct))
            doHint();
        if (button((Rectangle){720, 456, 160, 42}, "RESTART", C(110, 125, 138), !fly.active && !done))
            doRestart();

        /* DEMO: highlight the button the bot just pressed */
        if (autoOn && autoPress >= 0 && autoPressT > 0)
        {
            static const Rectangle br[6] = {{550, 336, 160, 48}, {720, 336, 160, 48}, {550, 396, 160, 48}, {720, 396, 160, 48}, {550, 456, 160, 42}, {720, 456, 160, 42}};
            float k = clampf(autoPressT / 0.5f, 0, 1);
            DrawRectangleRounded(br[autoPress], 0.2f, 8, Fade(WHITE, 0.45f * k));
            DrawRectangleLinesEx((Rectangle){br[autoPress].x - 3, br[autoPress].y - 3, br[autoPress].width + 6, br[autoPress].height + 6}, 3, Fade(C(255, 214, 90), k));
        }

        /* message box */
        DrawRectangleRounded((Rectangle){550, 515, 330, 100}, 0.12f, 8, INK);
        DrawRectangleRounded((Rectangle){550, 512, 330, 100}, 0.12f, 8, C(255, 253, 246));
        drawWrapped(msg, 562, 524, 306, 17, msgBad ? C(179, 38, 30) : C(22, 121, 79));
        DrawText("Keys: 1-4 shelf, Q pop, W push, E peek, R isempty, H hint", 550, 628, 12, C(92, 107, 120));
        {
            char a[64];
            snprintf(a, sizeof a, autoOn ? "AUTO-PLAY ON  (A: stop, [ ] speed)" : "AUTO-PLAY OFF  (A: start)");
            DrawText(a, 550, 662, 12, autoOn ? C(214, 57, 47) : C(92, 107, 120));
        }
        if (gMusicOk)
            DrawText(gMuted ? "M: music is off" : "M: music is on", 550, 645, 12, C(92, 107, 120));

        /* flying item (drawn on top) */
        if (fly.active)
        {
            float e = clampf(fly.t, 0, 1);
            float ease = e * e * (3 - 2 * e);
            float x = fly.from.x + (fly.to.x - fly.from.x) * ease;
            float y = fly.from.y + (fly.to.y - fly.from.y) * ease - sinf(PI * ease) * 70.0f;
            float sz = ISZ * (1.0f + 0.3f * sinf(PI * ease));
            float rot;
            if (fly.kind == 0)
            {
                sz *= (1.0f - 0.55f * ease);
                rot = ease * 540.0f;
            }
            else
                rot = sinf(PI * ease) * (fly.to.x > fly.from.x ? 16.0f : -16.0f);
            if (ease > 0.02f && ease < 0.98f && ((int)(e * 40) % 2 == 0))
                spawn(0, x + sz / 2, y + sz / 2, rnd(-20, 20), rnd(-20, 20), 0.35f, 4, fly.it.bad ? C(150, 220, 70) : C(190, 236, 255));
            drawFoodXf(fly.it, x - (sz - ISZ) / 2, y - (sz - ISZ) / 2, sz, rot, 1.0f, 1.0f);
        }

        /* level banner */
        if (bannerT > 0 && !done)
        {
            float a = clampf(bannerT / 0.5f, 0, 1) * clampf((1.9f - bannerT) / 0.25f, 0, 1);
            float slide = (1.0f - clampf((1.9f - bannerT) / 0.3f, 0, 1)) * -60.0f;
            char b[32];
            int tw;
            snprintf(b, sizeof b, "LEVEL %d", level);
            tw = MeasureText(b, 44);
            DrawRectangleRounded((Rectangle){250, 289 + slide, 400, 96}, 0.2f, 8, Fade(INK, a));
            DrawRectangleRounded((Rectangle){250, 283 + slide, 400, 96}, 0.2f, 8, Fade(C(255, 214, 90), a));
            DrawText(b, 450 - tw / 2, (int)(292 + slide), 44, Fade(INK, a));
            tw = MeasureText("Dig out the expired food!", 18);
            DrawText("Dig out the expired food!", 450 - tw / 2, (int)(342 + slide), 18, Fade(C(120, 60, 20), a));
        }

        /* win overlay */
        if (done)
        {
            char b[96];
            float pa = clampf(winT / 0.25f, 0, 1);
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(BLACK, 0.55f * pa));
            DrawRectangleRounded((Rectangle){200, 186, 500, 340}, 0.1f, 10, INK);
            DrawRectangleRounded((Rectangle){200, 180, 500, 340}, 0.1f, 10, C(255, 253, 246));
            DrawText("FRIDGE CLEANED!", 450 - MeasureText("FRIDGE CLEANED!", 36) / 2, 196, 36, C(214, 57, 47));
            for (i = 0; i < 3; i++)
            {
                float sc = easeOutBack((winT - 0.3f - 0.25f * i) / 0.35f);
                if (i < winStars && winT > 0.3f + 0.25f * i && winT < 0.3f + 0.25f * i + 0.05f)
                    spawn(0, 380 + i * 70.0f, 278, rnd(-60, 60), rnd(-80, -20), 0.6f, 7, C(255, 214, 90));
                drawStar(380 + i * 70.0f, 278, 28 * (i < winStars ? sc : clampf(winT / 0.3f, 0, 1)), i < winStars);
            }
            snprintf(b, sizeof b, "%d moves (par %d)   time %d:%02d", moves, par, (int)levelTime / 60, (int)levelTime % 60);
            DrawText(b, 450 - MeasureText(b, 20) / 2, 322, 20, INK);
            snprintf(b, sizeof b, "+%d points   (time bonus %d)", winGain, winTimeBonus);
            DrawText(b, 450 - MeasureText(b, 20) / 2, 350, 20, C(22, 121, 79));
            if (winMult > 1)
            {
                snprintf(b, sizeof b, "Perfect streak! x%d", winMult);
                DrawText(b, 450 - MeasureText(b, 16) / 2, 378, 16, C(227, 162, 26));
            }
            drawWrapped(tips[tipIdx], 230, 404, 440, 16, C(92, 107, 120));
            if (button((Rectangle){300, 466, 300, 42}, "NEXT LEVEL (Enter)", C(214, 57, 47), winT > 0.4f) || (winT > 0.4f && IsKeyPressed(KEY_ENTER)) || (autoOn && winT > AUTO_WIN_WAIT))
            {
                level++;
                buildLevel(level);
            }
            drawParts();
        }
        EndDrawing();
    }
#if USE_IMAGE_FILES
    for (int k = 0; k < NUM_FOODS; k++)
        if (foodTex[k].id != 0)
            UnloadTexture(foodTex[k]);
#endif
    if (gFontOk)
        UnloadFont(gFont);
    if (gMusicOk)
        UnloadMusicStream(gMusic);
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
