/* Zwischen Ewigkeit und Nichts – Effekte und Szenen.
   Alles ist eine reine Funktion der Zeit t: die Demo kann ueberall einsteigen und bleibt mit der Musik synchron.

   Palette (wird jedes Bild neu berechnet, Szenen ueberblenden ueber die Palette):
     0..63    Rampe A  Himmel, Licht, Nebel (dunkel -> hell)
     64..127  Rampe B  Bluetenrosa / zweite Farbe
     128..191 Rampe C  Silhouetten, Boden, Fotos
     192..223 Rampe D  warmes Licht (Laterne, Gold, Stein)
     224..239 Rampe E  Weiss, Sterne
     240..255 Schrift (240 Rand, 255 Text)
   Licht wird innerhalb der Rampe eines Pixels addiert (addl). */
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "demo.h"
#include "gen_font.h"
#include "gen_env.h"
#include "gen_lyrics.h"

unsigned char fb[W * H];
unsigned char pal[768];
int demo_ohne_text = 0, demo_statisch = 0;

#undef PI
#define PI 3.14159265f
#define RA 0
#define RB 64
#define RC 128
#define RD 192
#define RE 224
#define T_OUT 240
#define T_TXT 255

static float fp[256][3];
static unsigned char rbase[256], rlen[256];
static short sint[1024];                       /* sin * 256 */
static unsigned short rtab[W * H];             /* Abstand zur Mitte * 4 */
static unsigned short atab[W * H];             /* Winkel 0..1023 */
static unsigned char tuntex[256 * 256];
static unsigned char kaltex[256 * 64];
static unsigned char poltex[48 * 56];
static unsigned short zb[W * H];
static unsigned char gnz[W * H];
#define TOR_N (128 * 28)
static float tor_p[TOR_N][3], tor_n[TOR_N][3];
static const unsigned char bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static float flash, fade, glitch;

/* ---------- Helfer ---------- */
static unsigned hash(unsigned x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float frand(unsigned x) { return (hash(x) & 0xFFFF) / 65535.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static float sstep(float a, float b, float x)
{
    float k = clampf((x - a) / (b - a), 0, 1);
    return k * k * (3 - 2 * k);
}
static float lerp(float a, float b, float k) { return a + (b - a) * k; }
static float win(float t, float a, float b, float f) { return sstep(a, a + f, t) * (1 - sstep(b - f, b, t)); }
static float env(const unsigned char *e, float t)
{
    int i = (int)(t * 50);
    if (i < 0) i = 0;
    if (i >= ENV_N) i = ENV_N - 1;
    return e[i] / 255.0f;
}
static float envs(const unsigned char *e, float t)
{
    return (env(e, t) * 2 + env(e, t - 0.02f) + env(e, t - 0.04f) + env(e, t - 0.06f) + env(e, t - 0.08f)) / 6;
}
#define S(i) sint[(i) & 1023]

/* Palette: Verlauf durch Stuetzpunkte {pos, r, g, b} */
typedef struct { float p, r, g, b; } Stop;
static void grad(int base, int n, const Stop *s, int ns)
{
    int i, k;
    for (i = 0; i < n; i++) {
        float x = n > 1 ? (float)i / (n - 1) : 0;
        for (k = 0; k < ns - 1 && x > s[k + 1].p; k++) ;
        if (k >= ns - 1) { fp[base + i][0] = s[ns - 1].r; fp[base + i][1] = s[ns - 1].g; fp[base + i][2] = s[ns - 1].b; continue; }
        {
            float f = clampf((x - s[k].p) / (s[k + 1].p - s[k].p + 1e-6f), 0, 1);
            fp[base + i][0] = lerp(s[k].r, s[k + 1].r, f);
            fp[base + i][1] = lerp(s[k].g, s[k + 1].g, f);
            fp[base + i][2] = lerp(s[k].b, s[k + 1].b, f);
        }
    }
}
/* zwei Verlaeufe mischen (Tag/Nacht usw.) */
static void grad2(int base, int n, const Stop *a, int na, const Stop *b, int nb, float k)
{
    static float tmp[64][3];
    int i, j;
    grad(base, n, b, nb);
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) tmp[i][j] = fp[base + i][j];
    grad(base, n, a, na);
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) fp[base + i][j] = lerp(fp[base + i][j], tmp[i][j], k);
}
static void gray_ramp(int base, int n, float r, float g, float b)
{
    Stop s[2] = {{0, 0, 0, 0}, {1, 0, 0, 0}};
    s[1].r = r; s[1].g = g; s[1].b = b;
    grad(base, n, s, 2);
}

static void pset(int x, int y, int c)
{
    if ((unsigned)x < W && (unsigned)y < H) fb[y * W + x] = c;
}
/* Licht addieren, in der Rampe des Pixels (v in 1/64 der Rampe) */
static void addp(int i, int v)
{
    int c = fb[i], n;
    if (c >= 240 || v <= 0) return;
    n = c + ((v * rlen[c]) >> 6);
    if (n > rbase[c] + rlen[c] - 1) n = rbase[c] + rlen[c] - 1;
    fb[i] = n;
}
static void addl(int x, int y, int v)
{
    if ((unsigned)x < W && (unsigned)y < H) addp(y * W + x, v);
}
static void fill(int c) { memset(fb, c, sizeof fb); }
static void hline(int x0, int x1, int y, int c)
{
    if ((unsigned)y >= H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (x0 <= x1) memset(fb + y * W + x0, c, x1 - x0 + 1);
}
static void rect(int x0, int y0, int x1, int y1, int c)
{
    int y;
    for (y = y0; y <= y1; y++) hline(x0, x1, y, c);
}
static void disc(float cx, float cy, float r, int c)
{
    int y, y0 = (int)(cy - r), y1 = (int)(cy + r);
    for (y = y0; y <= y1; y++) {
        float d = r * r - (y + 0.5f - cy) * (y + 0.5f - cy);
        if (d < 0) continue;
        d = sqrtf(d);
        hline((int)(cx - d + 0.5f), (int)(cx + d - 0.5f), y, c);
    }
}
static void ellipse(float cx, float cy, float rx, float ry, int c)
{
    int y, y0 = (int)(cy - ry), y1 = (int)(cy + ry);
    for (y = y0; y <= y1; y++) {
        float v = (y + 0.5f - cy) / ry, d = 1 - v * v;
        if (d < 0) continue;
        d = rx * sqrtf(d);
        hline((int)(cx - d + 0.5f), (int)(cx + d - 0.5f), y, c);
    }
}
static void line(int x0, int y0, int x1, int y1, int c)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, n = 0;
    for (;;) {
        pset(x0, y0, c);
        if ((x0 == x1 && y0 == y1) || ++n > 2000) break;
        {
            int e2 = 2 * e;
            if (e2 >= dy) { e += dy; x0 += sx; }
            if (e2 <= dx) { e += dx; y0 += sy; }
        }
    }
}
static void addline(float x0, float y0, float x1, float y1, int v)
{
    float dx = x1 - x0, dy = y1 - y0, l = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    int i, n = (int)l + 1;
    if (n > 600) n = 600;
    for (i = 0; i <= n; i++) addl((int)(x0 + dx * i / n), (int)(y0 + dy * i / n), v);
}
/* weicher Lichtfleck: v * 1/(1 + q + q^2/2), q = d^2/r^2; Rechnung ganzzahlig ueber Zeilen-/Spaltentabellen */
static unsigned short glut[1025];                 /* f(q) * 65535, q = i/64 */
static void glow(float cx, float cy, float r, float v, float reach)
{
    static int ax[W], ay[H];
    int x, y, x0, x1, y0, y1, vi = (int)(v * 256), qmax;
    float s, rr;
    if (v < 0.6f || r <= 0.1f) return;
    /* Reichweite: bis f(q) * v < 0.5 */
    for (qmax = 0; qmax < 1024 && (long)glut[qmax] * vi >= (1L << 24); qmax += 4) ;
    rr = r * sqrtf(qmax / 64.0f) + 1;
    if (rr > r * reach) rr = r * reach;
    x0 = (int)(cx - rr); x1 = (int)(cx + rr); y0 = (int)(cy - rr); y1 = (int)(cy + rr);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    if (x0 > x1 || y0 > y1) return;
    s = 64.0f / (r * r);
    for (x = x0; x <= x1; x++) { float d = (x - cx) * (x - cx) * s; ax[x] = d > 1024 ? 1024 : (int)d; }
    for (y = y0; y <= y1; y++) { float d = (y - cy) * (y - cy) * s; ay[y] = d > 1024 ? 1024 : (int)d; }
    for (y = y0; y <= y1; y++) {
        int qy = ay[y], i0 = y * W;
        if (qy >= qmax) continue;
        for (x = x0; x <= x1; x++) {
            int q = ax[x] + qy, a;
            if (q >= qmax) continue;
            a = (int)(((long)glut[q] * vi) >> 24);
            if (a > 0) addp(i0 + x, a);
        }
    }
}
/* weiche Scheibe (Bokeh): flach mit hellem, weichem Rand */
static void bokeh(float cx, float cy, float r, int v, int base)
{
    int x, y, x0 = (int)(cx - r - 1), x1 = (int)(cx + r + 1), y0 = (int)(cy - r - 1), y1 = (int)(cy + r + 1);
    float r2 = r * r, ri2 = (r - 1.5f) * (r - 1.5f), ir2 = 1 / r2;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (y = y0; y <= y1; y++) {
        float dy2 = (y - cy) * (y - cy);
        for (x = x0; x <= x1; x++) {
            float d2 = (x - cx) * (x - cx) + dy2, k;
            int i = y * W + x, c = fb[i], a;
            if (d2 >= r2) continue;
            k = d2 > ri2 ? (r - sqrtf(d2)) / 1.5f : 1;
            a = (int)(v * k * (0.75f + 0.25f * d2 * ir2));
            if (c >= base && c < base + 64) addp(i, a);
            else if (c < 240) {
                int bg = rbase[c] == base ? 0 : (c - rbase[c]) * 64 / rlen[c];
                fb[i] = base + clampi(bg / 2 + a, 0, 63);
            }
        }
    }
}

/* ---------- Schrift ---------- */
static void draw_char(int x, int y, unsigned char ch, int col, int sx, int sy, float dis)
{
    int r, c, i, j;
    for (r = 0; r < 16; r++) {
        unsigned char bits = font16[ch * 16 + r];
        if (!bits) continue;
        for (c = 0; c < 8; c++)
            if (bits & (0x80 >> c))
                for (j = 0; j < sy; j++)
                    for (i = 0; i < sx; i++) {
                        int px = x + c * sx + i, py = y + r * sy + j;
                        if (dis < 1 && bayer[(py & 3) * 4 + (px & 3)] >= dis * 16) continue;
                        pset(px, py, col);
                    }
    }
}
static void draw_text(int x, int y, const char *s, int col, int sx, int sy, float dis)
{
    for (; *s; s++, x += 8 * sx) draw_char(x, y, (unsigned char)*s, col, sx, sy, dis);
}
static void text_outline(int x, int y, const char *s, int col, int sx, int sy, float dis)
{
    static const int ox[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, oy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
    int k;
    for (k = 0; k < 8; k++) draw_text(x + ox[k], y + oy[k], s, T_OUT, sx, sy, dis);
    draw_text(x, y, s, col, sx, sy, dis);
}
static void text_center(int y, const char *s, int col, int sx, int sy, float dis)
{
    text_outline((W - (int)strlen(s) * 8 * sx) / 2, y, s, col, sx, sy, dis);
}

/* ---------- Init ---------- */
void demo_init(void)
{
    int i, x, y;
    for (i = 0; i < 1024; i++) sint[i] = (short)(256 * sinf(2 * PI * i / 1024));
    for (i = 0; i <= 1024; i++) { float q = i / 64.0f; glut[i] = (unsigned short)(65535 / (1 + q + q * q * 0.5f)); }
    for (i = 0; i < W * H; i++) gnz[i] = (unsigned char)(2 + (int)(2 * frand(i % W * 977 + i / W * 31) * frand(i / W)));
    for (i = 0; i < 256; i++) {
        int b = i < 64 ? 0 : i < 128 ? 64 : i < 192 ? 128 : i < 224 ? 192 : i < 240 ? 224 : 240;
        rbase[i] = b; rlen[i] = b < 192 ? 64 : b == 192 ? 32 : 16;
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            float dx = x - 159.5f, dy = (y - 99.5f) * 1.2f, r = sqrtf(dx * dx + dy * dy);
            rtab[y * W + x] = (unsigned short)(r * 4);
            atab[y * W + x] = (unsigned short)((int)((atan2f(dy, dx) / (2 * PI) + 1) * 1024) & 1023);
        }
    /* Tunnel-Textur: weiche Nebelwolken + Sternpunkte */
    for (y = 0; y < 256; y++)
        for (x = 0; x < 256; x++) {
            float a = 2 * PI * x / 256, b = 2 * PI * y / 256;
            float v = 30 + 12 * sinf(a * 3 + 2 * sinf(b * 2)) + 10 * sinf(b * 5 + sinf(a * 6)) * cosf(a * 2) + 6 * sinf((a + b) * 7);
            if ((hash(y * 256 + x) & 255) < 3) v = 63;
            tuntex[y * 256 + x] = (unsigned char)clampf(v, 0, 63);
        }
    /* Kaleidoskop-Textur in Polarkoordinaten: Ringe aus Bluetenblaettern (r 0..255, Winkel 0..63 = halbes Segment) */
    for (y = 0; y < 256; y++)
        for (x = 0; x < 64; x++) {
            int ring = y / 32;
            float rl = (y % 32) / 32.0f, a = x / 64.0f, v = 0;
            float off = (ring & 1) ? 0.5f : 0.0f;
            float aa = fabsf(a - off);                      /* Abstand zur Blattmitte */
            float w = sinf(PI * rl) * (0.55f + 0.25f * (ring % 3 == 0));
            if (aa < w * 0.9f) v = 18 + 40 * (1 - rl) * (1 - aa / (w + 0.01f) * 0.6f);
            if (aa < w * 0.9f && aa > w * 0.75f) v += 8;
            if (fabsf(rl - 0.5f) < 0.04f && ring % 2 == 0 && (x & 7) < 3) v = 50;
            kaltex[y * 64 + x] = (unsigned char)clampf(v, 0, 63);
        }
    /* Polaroid 48x56: weisser Rahmen, Foto mit zwei Menschen */
    for (y = 0; y < 56; y++)
        for (x = 0; x < 48; x++) {
            int c = RE + 13 + (x + y) % 3 / 2;
            if (x >= 4 && x < 44 && y >= 4 && y < 44) {
                float u = (x - 4) / 40.0f, v = (y - 4) / 40.0f;
                float s = 30 + 22 * (1 - v);                 /* heller Himmel */
                float p1 = (u - 0.36f) * (u - 0.36f) / 0.012f + (v - 0.42f) * (v - 0.42f) / 0.012f;
                float p2 = (u - 0.64f) * (u - 0.64f) / 0.010f + (v - 0.47f) * (v - 0.47f) / 0.010f;
                float b1 = (u - 0.36f) * (u - 0.36f) / 0.03f + (v - 0.80f) * (v - 0.80f) / 0.09f;
                float b2 = (u - 0.64f) * (u - 0.64f) / 0.028f + (v - 0.84f) * (v - 0.84f) / 0.08f;
                if (p1 < 1 || p2 < 1 || b1 < 1 || b2 < 1) s = 10 + 6 * v;
                if (v > 0.8f && !(b1 < 1 || b2 < 1)) s = 22;
                c = RC + (int)clampf(s, 0, 63);
            }
            poltex[y * 48 + x] = c;
        }
    /* Torus (Ring), Einheitsmasse R = 1, r = 0.22 */
    for (i = 0; i < TOR_N; i++) {
        float u = 2 * PI * (i / 28) / 128, v = 2 * PI * (i % 28) / 28;
        float cu = cosf(u), su = sinf(u), cv = cosf(v), sv = sinf(v);
        tor_p[i][0] = (1 + 0.22f * cv) * cu; tor_p[i][1] = (1 + 0.22f * cv) * su; tor_p[i][2] = 0.22f * sv;
        tor_n[i][0] = cv * cu; tor_n[i][1] = cv * su; tor_n[i][2] = sv;
    }
}

/* ---------- Bausteine ---------- */
/* Nebel / Plasma in Rampe base: Werte lo..hi */
static void plasma(float t, int base, int lo, int hi, float sc, int warp)
{
    static int cx[W], cy[H], dx[W], dy[H];
    int x, y, a = (int)(t * 60), b = (int)(t * 47), c = (int)(t * 33);
    int span = (hi - lo) * 64;
    for (x = 0; x < W; x++) {
        cx[x] = S((int)(x * 3.1f * sc) + a) + S((int)(x * 1.3f * sc) - c);
        dx[x] = (int)(x * 2.2f * sc) + (S((int)(x * 1.7f * sc) + b) >> 2) * warp / 4;
    }
    for (y = 0; y < H; y++) {
        cy[y] = S((int)(y * 3.7f * sc) - b) + S((int)(y * 1.1f * sc) + a);
        dy[y] = (int)(y * 2.9f * sc) + (S((int)(y * 2.3f * sc) - a) >> 2) * warp / 4 + c;
    }
    for (y = 0; y < H; y++) {
        unsigned char *p = fb + y * W;
        int ry = cy[y], ddy = dy[y];
        for (x = 0; x < W; x++) {
            int v = cx[x] + ry;                                  /* -1024..1024 */
            v = S(v + dx[x] + ddy) + (v >> 1) + 512;              /* verschachtelt -> organisch */
            p[x] = base + lo + ((clampi(v, 0, 1023) * span) >> 16);
        }
    }
}
/* Sterne */
static void stars(float t, int n, int ymax, int v, unsigned seed)
{
    int i;
    for (i = 0; i < n; i++) {
        int x = hash(i * 7 + seed) % W, y = hash(i * 13 + seed + 5) % (ymax > 0 ? ymax : 1);
        float tw = 0.6f + 0.4f * sinf(t * (1.5f + frand(i + seed) * 3) + i);
        int b = (int)(v * tw * (0.4f + 0.6f * frand(i * 3 + seed)));
        addl(x, y, b);
        if (frand(i * 5 + seed) > 0.93f) { addl(x + 1, y, b / 2); addl(x - 1, y, b / 2); addl(x, y + 1, b / 2); addl(x, y - 1, b / 2); }
    }
}
/* fallende Bluetenblaetter (Rampe B) */
static void petals(float t, int n, float wind, float fall, unsigned seed, float size)
{
    int i;
    for (i = 0; i < n; i++) {
        float sp = 0.6f + frand(i * 3 + seed) * 0.8f;
        float x = frand(i + seed) * 420 - 50 + wind * t * sp + 10 * sinf(t * (1 + frand(i * 7 + seed)) + i);
        float y = frand(i * 11 + seed) * 260 + fall * t * sp;
        float ph = sinf(t * 4 * sp + i);
        int c = RB + 34 + (int)(20 * frand(i * 17 + seed)) + (int)(8 * ph);
        float s = size * (0.6f + 0.8f * frand(i * 19 + seed));
        x = fmodf(x, 420); if (x < 0) x += 420; x -= 50;
        y = fmodf(y, 240); if (y < 0) y += 240; y -= 20;
        if (s < 1.2f) { pset((int)x, (int)y, c); if (ph > 0) pset((int)x + 1, (int)y, c); }
        else ellipse(x, y, s * (0.5f + 0.5f * fabsf(ph)), s * 0.6f, c);
    }
}
/* Silhouetten-Huegel */
static int hill(float x, float base, float amp, unsigned seed)
{
    /* 1024 Schritte je Umlauf: x * k * 1024 / (2 pi) */
    int a = (int)(x * 2.119f) + seed * 163, b = (int)(x * 5.05f) + seed * 489, c = (int)(x * 17.93f) + seed * 163;
    return (int)base + (int)(amp * (S(a) * 0.6f + S(b) * 0.3f + S(c) * 0.08f) / 256);
}

/* ---------- Kamera fuer die Friedhofsszene ---------- */
static float cz = 1, cfx = 160, cfy = 100;
static float CX(float x) { return (x - cfx) * cz + 160; }
static float CY(float y) { return (y - cfy) * cz + 100; }

static void stone(float x0, float y0, float w, float h, int base, int lit)
{
    /* Grabstein mit runder Oberkante; lit = Laternenlicht von rechts unten */
    int x, y, X0 = (int)CX(x0), X1 = (int)CX(x0 + w), Y0 = (int)CY(y0), Y1 = (int)CY(y0 + h);
    float r = (X1 - X0) / 2.0f, mx = (X0 + X1) / 2.0f;
    static int uu[W + 1], vv[H + 1];
    if (lit) {
        for (x = clampi(X0, 0, W - 1); x <= clampi(X1, 0, W - 1); x++) uu[x] = (x - X0) * 256 / (X1 - X0 + 1);
        for (y = clampi(Y0, 0, H - 1); y <= clampi(Y1, 0, H - 1); y++) vv[y] = (y - Y0) * 256 / (Y1 - Y0 + 1);
    }
    for (y = Y0; y <= Y1; y++) {
        if ((unsigned)y >= H) continue;
        for (x = X0; x <= X1; x++) {
            float dy = Y0 + r - y;
            if ((unsigned)x >= W) continue;
            if (dy > 0 && (x - mx) * (x - mx) + dy * dy > r * r) continue;
            if (lit) {
                int u = uu[x], v = vv[y];
                int l = 3 + ((14 * u * u >> 8) * (102 + (154 * v >> 8)) >> 16) + ((256 - u) * (256 - v) >> 16);
                if (x - X0 < 2 || X1 - x < 2) l -= 2;
                fb[y * W + x] = RD + clampi(l + (gnz[(y * W + x) % (W * H)] & 1), 0, 31);
            } else fb[y * W + x] = base;
        }
    }
}
static void crossmark(float x, float y, float s, int c)
{
    rect((int)CX(x - 0.6f * s), (int)CY(y), (int)CX(x + 0.6f * s), (int)CY(y + 4 * s), c);
    rect((int)CX(x - 2 * s), (int)CY(y + 1 * s), (int)CX(x + 2 * s), (int)CY(y + 1.8f * s), c);
}
static void lantern(float x, float y, float s, float t, float on)
{
    /* Laterne: Dach, rotes Glas, Licht */
    float fl = 0.85f + 0.15f * sinf(t * 23) * sinf(t * 7.3f);
    int i;
    float X = CX(x), Y = CY(y), k = s * cz;
    for (i = 0; i < (int)(4 * k); i++) hline((int)(X - i * 0.9f), (int)(X + i * 0.9f), (int)(Y - 9 * k + i), RC + 1);
    rect((int)(X - 3 * k), (int)(Y - 5 * k), (int)(X + 3 * k), (int)(Y + 4 * k), RD + (int)(10 + 20 * on * fl));
    rect((int)(X - 3.6f * k), (int)(Y + 4 * k), (int)(X + 3.6f * k), (int)(Y + 5 * k), RC + 1);
    if (on > 0) {
        glow(X, Y, 6 * k, 40 * on * fl, 6);
        glow(X, Y, 18 * k, 12 * on * fl, k > 2 ? 2.2f : 4);
    }
}

/* Friedhof bei Nacht/Morgen. dawn 0..1, Kamera cz/cfx/cfy, Extras per Flags */
#define F_GEIST 1
#define F_STURM 2
#define F_RINGE 4
static void pal_friedhof(float dawn)
{
    static const Stop sky_n[] = {{0, .00f, .00f, .02f}, {.3f, .04f, .05f, .16f}, {.55f, .22f, .22f, .44f}, {.8f, .55f, .55f, .78f}, {1, 1, 1, 1}};
    static const Stop sky_d[] = {{0, .18f, .10f, .22f}, {.3f, .55f, .32f, .42f}, {.55f, .92f, .62f, .55f}, {.8f, 1, .85f, .65f}, {1, 1, .98f, .92f}};
    static const Stop pk_n[] = {{0, .08f, .03f, .07f}, {.4f, .45f, .22f, .34f}, {.75f, .85f, .5f, .62f}, {1, 1, .85f, .9f}};
    static const Stop pk_d[] = {{0, .2f, .08f, .14f}, {.4f, .7f, .35f, .45f}, {.75f, 1, .62f, .7f}, {1, 1, .92f, .92f}};
    static const Stop sil_n[] = {{0, 0, 0, .01f}, {.25f, .03f, .03f, .08f}, {.6f, .14f, .14f, .26f}, {1, .5f, .5f, .7f}};
    static const Stop sil_d[] = {{0, .06f, .03f, .08f}, {.25f, .2f, .12f, .22f}, {.6f, .45f, .3f, .45f}, {1, .9f, .7f, .75f}};
    static const Stop warm[] = {{0, .05f, .02f, .01f}, {.35f, .35f, .17f, .07f}, {.7f, .85f, .45f, .15f}, {.9f, 1, .3f, .1f}, {1, 1, .9f, .6f}};
    static const Stop wh[] = {{0, .3f, .3f, .4f}, {1, 1, 1, 1}};
    grad2(RA, 64, sky_n, 5, sky_d, 5, dawn);
    grad2(RB, 64, pk_n, 4, pk_d, 4, dawn);
    grad2(RC, 64, sil_n, 4, sil_d, 4, dawn);
    grad(RD, 32, warm, 5);
    grad(RE, 16, wh, 2);
}
static void friedhof(float t, float dawn, int flags, float extra)
{
    int x, y, i;
    float hz = CY(118);
    pal_friedhof(dawn);
    /* Himmel mit Wolkenschleiern */
    {
        int ymax = clampi((int)CY(123), 0, H), t14 = (int)(t * 14);
        for (y = 0; y < ymax; y++) {
            int g = clampi((int)(6 + 22 * y / (hz > 10 ? hz : 10)), 0, 30);
            unsigned char *p = fb + y * W;
            int wy = (int)(y * 5.1f) + (int)(t * 9);
            for (x = 0; x < W; x += 2) {
                int c = S(x * 3 + S(wy + x) / 6 + t14) + S(wy * 2 - x * 2);
                int cl = c > 120 ? (c - 120) >> 4 : 0;
                p[x] = p[x + 1] = RA + clampi(g + cl, 0, 50);
            }
        }
        for (y = ymax; y < H; y++) memset(fb + y * W, RA + 28, W);
    }
    stars(t, 160, (int)hz, 34 - (int)(30 * dawn), 11);
    /* Mond (Nacht) bzw. Sonne (Morgen) */
    {
        float mx = CX(lerp(38, 290, dawn)), my = CY(lerp(22, 60, dawn));
        disc(mx, my, 8 * (cz > 1.5f ? 1.5f : cz), RA + 62);
        glow(mx, my, 10, 34, 9);
        glow(mx, my, 40, 10, 2.5f);
    }
    /* ferne Huegel, Kirche */
    for (x = 0; x < W; x++) {
        float wx = (x - 160) / cz + cfx;
        int h1 = (int)CY(hill(wx * 0.7f, 114, 7, 3)), h2 = (int)CY(hill(wx, 121, 5, 9));
        for (y = clampi(h1, 0, H); y < H; y++) fb[y * W + x] = RC + 6 + (y < h2 ? 4 : 0);
    }
    /* Kirche mit Turm */
    rect((int)CX(244), (int)CY(104), (int)CX(276), (int)CY(120), RC + 4);
    rect((int)CX(250), (int)CY(78), (int)CX(259), (int)CY(105), RC + 4);
    for (i = 0; i < 9 * cz; i++) hline((int)CX(254.5f) - i / 2, (int)CX(254.5f) + i / 2, (int)CY(70) + i, RC + 4);
    pset((int)CX(254.5f), (int)CY(86), RD + 26);
    addl((int)CX(254.5f), (int)CY(86), 40);
    /* Boden: Gras, Weg */
    for (y = (int)CY(124); y < H; y++) {
        if (y < 0) continue;
        for (x = 0; x < W; x++) fb[y * W + x] = RC + gnz[y * W + x];
    }
    /* kleine Grabsteine und Kreuze */
    for (i = 0; i < 26; i++) {
        float gx = frand(i * 3 + 400) * 340 - 10, gy = 122 + frand(i * 3 + 401) * 34;
        float s = 0.5f + (gy - 120) / 40;
        if (gx > 180 && gx < 248 && gy > 135) continue;
        if (i % 3 == 0) crossmark(gx, gy - 6 * s, s * 1.6f, RC + 3);
        else stone(gx, gy - 9 * s, 7 * s, 9 * s, RC + 3 + (i & 1), 0);
    }
    /* Baum mit Bluetenkrone hinter dem grossen Stein */
    {
        float tx = 222, ty = 106;
        float sw = sinf(t * 0.9f) * 1.5f;
        line((int)CX(220), (int)CY(140), (int)CX(219 + sw / 2), (int)CY(112), RC + 2);
        line((int)CX(221), (int)CY(140), (int)CX(224 + sw / 2), (int)CY(110), RC + 2);
        for (i = 0; i < 520; i++) {
            float a = frand(i * 2 + 900) * 2 * PI, r = sqrtf(frand(i * 2 + 901));
            float px = tx + cosf(a) * r * 30 + sw * (1 - r * 0.3f) + 2 * sinf(t * 2 + i), py = ty + sinf(a) * r * 15 - 2 * (1 - r);
            int c = RB + 14 + (int)(30 * (1 - (py - ty + 15) / 34)) + (int)(14 * frand(i + 77));
            float s = (1.2f + 1.4f * frand(i + 33)) * cz;
            c = clampi(c, RB + 4, RB + 63);
            if (s < 1.5f) pset((int)CX(px), (int)CY(py), c);
            else disc(CX(px), CY(py), s * 0.7f, c);
        }
    }
    /* grosser Grabstein mit Laterne */
    stone(200, 120, 36, 52, 0, 1);
    {
        int sx = (int)CX(203), sy = (int)CY(134);
        int sc = cz > 2.5f ? 2 : 1;
        if (cz > 1.8f) {
            int mx = (int)CX(218);
            (void)sc;
            draw_text(mx - 43, sy + 1, "UNVERGESSEN", RD + 13, 1, 1, 1);
            draw_text(mx - 44, sy, "UNVERGESSEN", RD + 1, 1, 1, 1);
            draw_text(mx - 11, sy + 21, "\305", RD + 13, 1, 2, 1);
            draw_text(mx - 12, sy + 20, "\305", RD + 1, 1, 2, 1);
        } else {
            hline(sx + 4, sx + (int)(24 * cz), sy, RD + 2);
            hline(sx + 8, sx + (int)(20 * cz), sy + (int)(5 * cz), RD + 2);
        }
    }
    /* Lichtpunkte am Grab (Kerzen, Glas) */
    for (i = 0; i < 40; i++) {
        float lx = 196 + frand(i + 1200) * 46, ly = 172 + frand(i + 1300) * 8;
        int c = (i % 3 == 0) ? RB + 50 : RD + 22 + (i & 7);
        pset((int)CX(lx), (int)CY(ly), c);
    }
    lantern(232, 166, 1.0f, t, 1);
    if (flags & F_GEIST) {
        /* Lichtgestalt zwischen den Steinen */
        float k = extra, gx = CX(130), gy = CY(118);
        float p = 0.8f + 0.2f * sinf(t * 3);
        glow(gx, gy - 4, 3 * cz, 40 * k * p, 5);
        for (i = 0; i < 9; i++) glow(gx, gy + i * 3 * cz, (2 + i * 0.4f) * cz, 26 * k * p, 4);
        glow(gx, gy + 10, 30 * cz, 8 * k, 3);
    }
    /* Nebelschwaden am Boden */
    for (y = (int)CY(110); y < (int)CY(150); y++) {
        if ((unsigned)y >= H) continue;
        int o1 = (int)(t * 20) + S(y * 9) / 8, o2 = y * 7 - (int)(t * 13);
        for (x = 0; x < W; x += 2) {
            int f = S(x * 2 + o1) + S(x * 5 + o2);
            if (f > 140) { addp(y * W + x, (f - 100) / 40); addp(y * W + x + 1, (f - 100) / 40); }
        }
    }
    if (flags & F_RINGE) {
        /* Klangwellen: Ringe um das Grab */
        for (i = 0; i < 6; i++) {
            float r = fmodf(extra * 40 + i * 30, 180), a;
            int v = (int)(30 * (1 - r / 180));
            float rx = r * 1.6f * cz, ry = r * 0.45f * cz, mx = CX(218), my = CY(170);
            for (a = 0; a < 2 * PI; a += 0.6f / (rx + 4)) {
                int px = (int)(mx + cosf(a) * rx), py = (int)(my + sinf(a) * ry);
                addl(px, py, v); addl(px + 1, py, v / 2);
                if ((unsigned)(px + 2) < W && (unsigned)py < H) fb[py * W + px + 2] = RB + 30;   /* Farbsaum */
            }
        }
    }
    petals(t, (flags & F_STURM) ? 140 : 40, (flags & F_STURM) ? 70 : 18, (flags & F_STURM) ? 25 : 14, 5, 1.3f * (cz > 2 ? 2 : cz));
}

/* ---------- Szenen ---------- */
static void sz_titel(float t, float lt)
{
    cz = 1; cfx = 160 - lt * 1.2f; cfy = 100;
    friedhof(t, 0, 0, 0);
}
static void sz_laterne(float t, float lt)
{
    static const Stop warm[] = {{0, 0, 0, 0}, {.3f, .25f, .1f, .04f}, {.65f, .9f, .4f, .12f}, {.85f, 1, .25f, .1f}, {1, 1, .95f, .7f}};
    static const Stop a[] = {{0, .02f, .01f, .01f}, {.4f, .35f, .18f, .08f}, {1, 1, .85f, .6f}};
    static const Stop b[] = {{0, 0, 0, 0}, {.5f, .5f, .2f, .5f}, {1, 1, .8f, 1}};
    int i;
    float fl = 0.8f + 0.2f * sinf(t * 21) * sinf(t * 5.7f) + 0.25f * envs(env_mid, t);
    grad(RA, 64, a, 3); grad(RB, 64, b, 3); grad(RD, 32, warm, 5);
    gray_ramp(RC, 64, .3f, .25f, .22f); gray_ramp(RE, 16, 1, 1, 1);
    fill(RA + 2);
    /* Grabplatte (unten) */
    for (i = 120; i < H; i++) hline(0, W - 1, i, RA + 5 + (i - 120) / 12);
    /* Laterne gross */
    cz = 5; cfx = 160; cfy = 92;
    {
        float X = 160, Y = 92 + 0 * lt;
        int k;
        rect(124, 30, 196, 150, RD + 1);
        for (k = 0; k < 30; k++) hline(160 - k * 2, 160 + k * 2, 2 + k, RC + 2);
        disc(160, 0, 9, RC + 2);
        rect(130, 36, 190, 144, RD + (int)(17 + 9 * fl));
        rect(156, 36, 164, 144, RD + 2);
        rect(130, 88, 190, 92, RD + 2);
        disc(X, Y + 10, 9 + 2 * fl, RD + 31);
        glow(X, Y + 10, 24, 30 * fl, 6);
        rect(118, 146, 202, 154, RC + 4);
    }
    /* Lichtflecken (bunt) auf der Platte */
    for (i = 0; i < 46; i++) {
        float x = frand(i + 70) * 320, y = 128 + frand(i + 71) * 70, r = 1 + frand(i + 72) * 4;
        float tw = 0.5f + 0.5f * sinf(t * 3 + i);
        bokeh(x, y, r, (int)(30 * tw * fl), (i % 3) ? RA : RB);
    }
    (void)lt;
}
static void uhr(float t, float lt, float speed, float tint)
{
    static const Stop a[] = {{0, .01f, .01f, .04f}, {.4f, .08f, .08f, .2f}, {.8f, .5f, .5f, .7f}, {1, 1, 1, 1}};
    static const Stop g[] = {{0, .02f, .02f, .02f}, {.4f, .12f, .12f, .13f}, {.8f, .5f, .5f, .5f}, {1, 1, 1, 1}};
    static const Stop pk[] = {{0, .1f, .03f, .06f}, {.5f, .75f, .35f, .5f}, {1, 1, .8f, .85f}};
    static const Stop face[] = {{0, .1f, .1f, .12f}, {.5f, .6f, .6f, .62f}, {1, .97f, .97f, .95f}};
    int i, x, y;
    float cx = 160, cy = 96, R = 66;
    grad2(RA, 64, a, 4, g, 4, tint);
    grad(RB, 64, pk, 3); gray_ramp(RC, 64, .4f, .4f, .5f); grad(RD, 32, face, 3); gray_ramp(RE, 16, 1, 1, 1);
    for (y = 0; y < H; y++) hline(0, W - 1, y, RA + 4 + y / 20);
    stars(t, 90, H, 20, 3);
    if (tint < 0.5f) rect(96, 0, 224, H - 1, RC + 2);                /* Turm */
    for (y = (int)(cy - R); y <= cy + R; y++)
        for (x = (int)(cx - R); x <= cx + R; x++) {
            float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
            if ((unsigned)x >= W || (unsigned)y >= H) continue;
            if (d < R - 5) fb[y * W + x] = RD + 26 + (int)(5 * (1 - d / R));
            else if (d < R) fb[y * W + x] = RC + 1;
        }
    for (i = 0; i < 60; i++) {
        float a = i * 2 * PI / 60, l = (i % 5) ? 4 : 9;
        line((int)(cx + cosf(a) * (R - 8)), (int)(cy + sinf(a) * (R - 8)), (int)(cx + cosf(a) * (R - 8 - l)), (int)(cy + sinf(a) * (R - 8 - l)), RD + 2);
    }
    {
        float h = lt * speed * 0.3f, m = lt * speed * 3.6f, s = lt * speed * 25;
        int k;
        for (k = -1; k <= 1; k++) {
            line((int)cx + k, (int)cy, (int)(cx + k + cosf(h - PI / 2) * 34), (int)(cy + sinf(h - PI / 2) * 34), RD + 0);
            line((int)cx, (int)cy + k, (int)(cx + cosf(m - PI / 2) * 50), (int)(cy + k + sinf(m - PI / 2) * 50), RD + 0);
        }
        line((int)cx, (int)cy, (int)(cx + cosf(s - PI / 2) * 54), (int)(cy + sinf(s - PI / 2) * 54), RB + 40);
        disc(cx, cy, 3, RD + 0);
    }
    petals(t, 70, 60, 10, 9, 2.2f);
    if (tint > 0.5f) glitch = 0.15f + 0.6f * (sinf(t * 1.7f) > 0.92f);
}
static void sz_uhr(float t, float lt) { uhr(t, lt, 1.0f, 0); }
static void sz_uhr2(float t, float lt) { uhr(t, lt, -1.6f, 1); }

static void sz_friedhof(float t, float lt)
{
    /* 24.8 .. 58: langsame Fahrt, ab 48 Zoom zum Grab und Bluetensturm */
    float z = sstep(48 - 24.8f, 58 - 24.8f, lt);
    cz = lerp(1.0f, 2.1f, z); cfx = lerp(150 + lt * 0.4f, 214, z); cfy = lerp(100, 140, z);
    friedhof(t, 0, lt > 23 ? F_STURM : 0, 0);
}
static void sz_geist(float t, float lt)
{
    cz = 1.6f + lt * 0.03f; cfx = 150; cfy = 112;
    friedhof(t, 0, F_GEIST, sstep(0, 2, lt) * (1 - sstep(6.5f, 8, lt)) * (0.7f + 0.6f * envs(env_mid, t)));
}
static void sz_grab(float t, float lt)
{
    cz = 3.2f + lt * 0.03f; cfx = 220; cfy = 150;
    friedhof(t, 0, 0, 0);
}
static void sz_grab_morgen(float t, float lt)
{
    cz = 3.0f - lt * 0.12f; cfx = 220; cfy = 148;
    friedhof(t, 1, 0, 0);
}
static void sz_friedhof_morgen(float t, float lt)
{
    float z = sstep(0, 14, lt);
    cz = lerp(2.0f, 1.0f, z); cfx = lerp(210, 160, z); cfy = lerp(130, 100, z);
    friedhof(t, sstep(0, 3, lt) * 0.6f + 0.4f, F_STURM, 0);
}
static void sz_friedhof_ende(float t, float lt)
{
    cz = 1.0f + lt * 0.02f; cfx = 170; cfy = 104;
    friedhof(t, 1, F_STURM, 0);
}
static void sz_wellen(float t, float lt)
{
    cz = 1.3f; cfx = 205; cfy = 130;
    friedhof(t, 0, F_RINGE, lt + envs(env_bass, t) * 0.3f);
}

/* Licht im Universum: Sternfeld faehrt zurueck, ein Lichtpunkt */
static void sz_universum(float t, float lt)
{
    static const Stop a[] = {{0, 0, 0, .01f}, {.4f, .1f, .12f, .3f}, {.8f, .7f, .75f, 1}, {1, 1, 1, 1}};
    int i;
    float lx = lerp(30, 160, sstep(0, 6, lt)), ly = 100;
    grad(RA, 64, a, 4); gray_ramp(RE, 16, 1, 1, 1);
    fill(RA + 1);
    for (i = 0; i < 700; i++) {
        float x = frand(i) * 2 - 1, y = frand(i + 999) * 2 - 1;
        float z = fmodf(frand(i + 5555) * 4 + lt * 0.6f, 4) + 0.2f;     /* entfernt sich */
        int sx = (int)(160 + x * 140 / z), sy = (int)(100 + y * 100 / z);
        int v = (int)(40 / z);
        addl(sx, sy, v);
    }
    glow(lx, ly, 22 - lt * 2.5f, 60, 10);
    glow(lx, ly, 90 - lt * 9, 22 * (1 - lt / 8), 4);
    disc(lx, ly, 4 - lt * 0.4f, RA + 63);
}

/* Zwei goldene Ringe: Torus-Punktwolke mit Z-Puffer */
static void torus(float cx, float cy, float sc, float ax, float ay, float az, float ox, float oy, float oz)
{
    float ca = cosf(ax), sa = sinf(ax), cb = cosf(ay), sb = sinf(ay), cc = cosf(az), sc2 = sinf(az);
    float m[3][3];
    int i;
    /* R = Rz * Ry * Rx */
    m[0][0] = cc * cb; m[0][1] = cc * sb * sa - sc2 * ca; m[0][2] = cc * sb * ca + sc2 * sa;
    m[1][0] = sc2 * cb; m[1][1] = sc2 * sb * sa + cc * ca; m[1][2] = sc2 * sb * ca - cc * sa;
    m[2][0] = -sb; m[2][1] = cb * sa; m[2][2] = cb * ca;
    for (i = 0; i < TOR_N; i++) {
        float *p = tor_p[i], *n = tor_n[i];
        float x = m[0][0] * p[0] + m[0][1] * p[1] + m[0][2] * p[2] + ox;
        float y = m[1][0] * p[0] + m[1][1] * p[1] + m[1][2] * p[2] + oy;
        float z = m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + oz + 4;
        float nx = m[0][0] * n[0] + m[0][1] * n[1] + m[0][2] * n[2];
        float ny = m[1][0] * n[0] + m[1][1] * n[1] + m[1][2] * n[2];
        float nz = m[2][0] * n[0] + m[2][1] * n[1] + m[2][2] * n[2];
        float iz = 1 / z, l, sp;
        int sx = (int)(cx + x * sc * iz), sy = (int)(cy + y * sc * iz), zz = (int)(z * 4000), k;
        if (nz > 0.3f) continue;                                  /* Rueckseite */
        l = clampf(-0.5f * nx - 0.6f * ny - 0.62f * nz, 0, 1);
        sp = l * l; sp *= sp; sp *= sp;
        k = clampi((int)(4 + 18 * l + 10 * sp), 0, 31);
        {
            int dx, dy;
            for (dy = 0; dy < 2; dy++)
                for (dx = 0; dx < 2; dx++) {
                    int X = sx + dx, Y = sy + dy, j;
                    if ((unsigned)X >= W || (unsigned)Y >= H) continue;
                    j = Y * W + X;
                    if (zz < zb[j]) { zb[j] = zz; fb[j] = RD + k; }
                }
        }
    }
}
static void sz_ringe(float t, float lt)
{
    static const Stop a[] = {{0, .3f, .29f, .28f}, {.6f, .78f, .77f, .75f}, {1, 1, 1, .98f}};
    static const Stop gold[] = {{0, .12f, .06f, .01f}, {.35f, .5f, .3f, .08f}, {.7f, .9f, .65f, .25f}, {1, 1, .97f, .8f}};
    int y;
    float sep = sstep(2.0f, 5.5f, lt);
    grad(RA, 64, a, 3); grad(RD, 32, gold, 4); gray_ramp(RE, 16, 1, 1, 1);
    for (y = 0; y < H; y++) hline(0, W - 1, y, RA + 30 + y / 8 - (y > 140 ? (y - 140) / 4 : 0));
    /* Schatten */
    {
        int x, yy;
        for (yy = 150; yy < 175; yy++)
            for (x = 90; x < 240; x++) {
                float u = (x - 160 - sep * 30) / 80.0f, v = (yy - 162) / 10.0f;
                if (u * u + v * v < 1) fb[yy * W + x] -= (int)(10 * (1 - u * u - v * v));
            }
    }
    for (y = 0; y < W * H; y++) zb[y] = 0xFFFF;
    torus(160, 100, 260, 1.2f + 0.15f * sinf(t), lt * 0.5f, 0.3f, -0.55f - sep * 0.9f, -0.05f, 0);
    torus(160, 100, 260, 0.1f + sep * 1.4f, lt * 0.6f + 1.2f, -0.3f + sep * 0.5f, 0.55f + sep * 1.4f, 0.05f + sep * 0.5f, sep * 1.5f);
    (void)t;
}

/* Bokeh-Kugeln, ein fallendes Bluetenblatt / ein rosa Ei */
static void sz_bokeh(float t, float lt, int ei)
{
    static const Stop a[] = {{0, 0, 0, .01f}, {.5f, .15f, .25f, .55f}, {1, .8f, .9f, 1}};
    static const Stop b[] = {{0, 0, 0, 0}, {.3f, .3f, .1f, .2f}, {.7f, .9f, .45f, .6f}, {1, 1, .85f, .9f}};
    static const Stop d[] = {{0, 0, 0, 0}, {.6f, .8f, .5f, .2f}, {1, 1, .9f, .6f}};
    int i;
    grad(RA, 64, a, 3); grad(RB, 64, b, 4); grad(RD, 32, d, 3); gray_ramp(RC, 64, .35f, .22f, .18f); gray_ramp(RE, 16, 1, 1, 1);
    fill(RA + 1);
    for (i = 0; i < 34; i++) {
        float z = 0.5f + frand(i + 300);
        float x = frand(i + 100) * 360 - 20 + 8 * sinf(t * 0.3f + i), y = frand(i + 200) * 220 - 10 + 6 * cosf(t * 0.4f + i) - lt * 2 * z;
        float r = (5 + 12 * frand(i + 400)) * z;
        int base = (i % 3 == 0) ? RB : (i % 3 == 1) ? RA : RB;
        int v = (int)(16 + 14 * frand(i + 500) + 10 * envs(env_mid, t));
        bokeh(x, y, r, v, base);
    }
    if (!ei) {
        /* Bluetenblatt faellt, dreht sich */
        float px = 160 + 40 * sinf(lt * 0.9f), py = -20 + lt * 26, a = lt * 1.3f;
        int k;
        for (k = 0; k < 400; k++) {
            float u = (k % 20) / 19.0f * 2 - 1, v = (k / 20) / 19.0f * 2 - 1;
            float w = (1 - v * v) * (0.6f + 0.4f * v);
            float lx = u * 10 * w * fabsf(cosf(a)) + 0.0f, ly = v * 14;
            float rx = lx * cosf(a * 0.5f) - ly * sinf(a * 0.5f), ry = lx * sinf(a * 0.5f) + ly * cosf(a * 0.5f);
            ellipse(px + rx, py + ry, 1.2f, 1.2f, RB + 30 + (int)(16 * (1 - fabsf(u))));
        }
    } else {
        /* Ast und rosa Ei (Samen, Neubeginn) */
        int x, y;
        for (x = 60; x < 200; x++) for (y = -3; y <= 3; y++) pset(x, (int)(150 + (x - 160) * 0.25f) + y, RC + 10 + y);
        for (y = 70; y < 140; y++)
            for (x = 130; x < 190; x++) {
                float u = (x - 160) / 24.0f, v = (y - 105) / 34.0f;
                float r2 = u * u + v * v * (v < 0 ? 1.15f : 0.9f);
                if (r2 < 1) {
                    float l = 0.4f + 0.6f * clampf(-0.5f * u - 0.6f * v + 0.6f * sqrtf(1 - r2), 0, 1);
                    float spec = clampf(1 - ((u + 0.35f) * (u + 0.35f) + (v + 0.45f) * (v + 0.45f)) * 12, 0, 1);
                    fb[y * W + x] = RB + clampi((int)(14 + 36 * l + 14 * spec), 0, 63);
                }
            }
        glow(160, 105, 50, 10 * (0.6f + 0.4f * sinf(lt * 1.5f)), 3);
    }
}
static void sz_bluete(float t, float lt) { sz_bokeh(t, lt, 0); }
static void sz_ei(float t, float lt) { sz_bokeh(t, lt, 1); }

/* Spiralgalaxie (violett), zerbricht */
#define GAL_N 7000
static float gal_r[GAL_N], gal_a[GAL_N], gal_h[GAL_N], gal_w[GAL_N];
static void galaxy(float t, float lt, float cam, int n, float tilt)
{
    int i;
    float ct = cosf(tilt), st = sinf(tilt);
    if (gal_r[0] == 0)
        for (i = 0; i < GAL_N; i++) {
            float r = powf(frand(i + 7000), 1.6f) * 1.2f + 0.02f;
            gal_r[i] = r;
            gal_a[i] = ((i & 1) ? PI : 0) + r * 5.5f + (frand(i + 8000) - 0.5f) * (0.9f - r * 0.3f);
            gal_h[i] = (frand(i + 9000) - 0.5f) * 0.08f;
            gal_w[i] = 0.25f / (r + 0.3f) * 1024 / (2 * PI);
        }
    if (n > GAL_N) n = GAL_N;
    fill(RA + 0);
    stars(t, 120, H, 18, 21);
    for (i = 0; i < n; i++) {
        float r = gal_r[i], h = gal_h[i];
        int ai = (int)(gal_a[i] * (1024 / (2 * PI)) - t * gal_w[i]);
        float x = S(ai + 256) * r * (1 / 256.0f), y = S(ai) * r * (1 / 256.0f);
        float ry = y * ct - h * st, rz = y * st + h * ct;
        float z = rz + cam;
        int sx, sy, v;
        if (z < 0.1f) continue;
        sx = (int)(160 + x * 150 / z); sy = (int)(100 + ry * 150 / z);
        v = (int)((10 + 14 * (1 - r)) / z);
        addl(sx, sy, v);
    }
    glow(160, 100, 9 / cam, 50, 8);
    glow(160, 100, 40 / cam, 14, 4);
    (void)lt;
}
static void sz_galaxie(float t, float lt)
{
    static const Stop a[] = {{0, 0, 0, .02f}, {.3f, .2f, .06f, .35f}, {.6f, .6f, .35f, .85f}, {.85f, .9f, .8f, 1}, {1, 1, 1, 1}};
    grad(RA, 64, a, 5); gray_ramp(RE, 16, 1, 1, 1);
    galaxy(lt * 0.8f + 2, lt, 1.6f - lt * 0.08f, 6000, 1.0f);
    glitch = clampf(1 - lt / 1.5f, 0, 1) * 0.9f;
}

/* Kaleidoskop (Mandala aus Bluetenblaettern) */
static void sz_kaleido(float t, float lt)
{
    static const Stop a[] = {{0, .02f, .03f, .18f}, {.5f, .08f, .12f, .48f}, {1, .5f, .5f, .9f}};
    static const Stop b[] = {{0, .2f, .06f, .25f}, {.4f, .7f, .35f, .45f}, {.8f, .97f, .6f, .62f}, {1, 1, .9f, .9f}};
    int i, sym = 12;
    float zoom = 1.6f - 0.4f * sstep(0, 12, lt) - 0.25f * envs(env_bass, t);
    int rot = (int)(t * 40), mov = (int)(t * 22), zi = (int)(zoom * 256);
    grad(RA, 64, a, 3); grad(RB, 64, b, 4); gray_ramp(RE, 16, 1, 1, 1);
    for (i = 0; i < W * H; i++) {
        int r = (rtab[i] * zi) >> 10, ring, aa, s, v;
        int ang = atab[i] * sym;                         /* 0..12*1024 */
        ring = (r - mov) & 255;
        aa = ((ang + ((ring / 32) & 1 ? rot : -rot)) >> 3) & 127;   /* 0..127 je Segment */
        if (aa > 63) aa = 127 - aa;                       /* spiegeln */
        s = r < 230 ? kaltex[ring * 64 + aa] : 0;
        v = 16 + (S(r * 4 - (int)(t * 90)) >> 6) - r / 12;
        fb[i] = s > 0 ? RB + clampi(s - r / 14, 4, 63) : RA + clampi(v, 0, 40);
    }
    glow(160, 100, 12, 20 + 30 * envs(env_bass, t), 5);
    petals(t, 30, 15, 12, 41, 1.5f);
    (void)lt;
}

/* Tunnel durch den Nebel */
static void pal_nebel(float t)
{
    Stop a[6] = {{0, 0, 0, .02f}, {.25f, .35f, .05f, .45f}, {.45f, .95f, .2f, .75f}, {.65f, .1f, .8f, .8f}, {.85f, .95f, .95f, .4f}, {1, 1, 1, 1}};
    float k = 0.5f + 0.5f * sinf(t * 0.25f);
    a[2].r = lerp(.95f, .2f, k); a[2].g = lerp(.2f, .5f, k); a[2].b = lerp(.75f, .95f, k);
    grad(RA, 64, a, 6);
    gray_ramp(RE, 16, 1, 1, 1);
}
static void sz_tunnel(float t, float lt)
{
    int i;
    int mv = (int)(t * 160), rot = (int)(t * 30) + (int)(40 * sinf(t * 0.7f));
    float b = envs(env_bass, t);
    pal_nebel(t);
    for (i = 0; i < W * H; i++) {
        int r = rtab[i] + 1;
        int u = (atab[i] >> 2) + rot + (r >> 4), v = (32768 / r + mv) & 255;
        int c = tuntex[v * 256 + (u & 255)] - (int)(2200 / (r + 40)) * 0 ;
        int sh = r < 600 ? 64 - r / 10 : 4;
        c = c * (64 - clampi(6000 / (r + 20), 0, 64)) / 64 + (int)(b * 10);
        (void)sh;
        fb[i] = RA + clampi(c, 0, 63);
    }
    glow(160, 100, 10, 50, 6);
    glow(160, 100, 30, 12, 4);
    (void)lt;
}
static void sz_nebel(float t, float lt)
{
    pal_nebel(t + 3);
    plasma(t * 0.6f, RA, 2, 58, 0.9f, 4);
    stars(t, 200, H, 30, 77);

    glow(160 + 30 * sinf(lt * 0.3f), 100, 8, 40 + 30 * envs(env_bass, t), 8);
}

/* Licht erlischt */
static void sz_erlischt(float t, float lt)
{
    static const Stop warm[] = {{0, 0, 0, 0}, {.4f, .35f, .05f, .03f}, {.8f, 1, .25f, .1f}, {1, 1, .8f, .5f}};
    int i;
    float on = (1 - sstep(4.0f, 6.2f, lt)) * (0.75f + 0.25f * (sinf(t * 17) > -0.6f ? 1 : 0.2f));
    gray_ramp(RA, 64, .5f, .4f, .4f); grad(RD, 32, warm, 4); gray_ramp(RC, 64, .2f, .2f, .25f); gray_ramp(RE, 16, 1, 1, 1);
    fill(RA + 0);
    cz = 3; cfx = 160; cfy = 120;
    lantern(160, 120, 1, t, on);
    for (i = 0; i < 60; i++) {
        float x = 160 + (frand(i) - 0.5f) * 60 + 8 * sinf(t + i), y = 140 - fmodf(frand(i + 50) * 120 + lt * 12, 140);
        addl((int)x, (int)y, (int)(8 * on));
    }
}

/* Echo: Lichtspur im Rauch, mit nachhallenden Kopien */
static void spur(float t, float len, float scale, int v)
{
    int k;
    for (k = 0; k < 160; k++) {
        float tt = t - len * k / 160.0f;
        float x = 160 + scale * (110 * sinf(tt * 1.3f) + 20 * sinf(tt * 3.1f));
        float y = 95 + scale * (55 * sinf(tt * 0.9f + 1) * cosf(tt * 0.6f));
        int b = (int)(v * (1 - k / 160.0f));
        addl((int)x, (int)y, b); addl((int)x + 1, (int)y, b / 2); addl((int)x, (int)y + 1, b / 2);
        if (k == 0) glow(x, y, 3, 40, 6);
    }
}
static void sz_echo(float t, float lt)
{
    static const Stop a[] = {{0, .02f, .015f, .02f}, {.4f, .3f, .24f, .24f}, {.7f, .7f, .62f, .58f}, {1, 1, 1, 1}};
    int e;
    grad(RA, 64, a, 4); gray_ramp(RE, 16, 1, 1, 1);
    plasma(t * 0.3f, RA, 2, 30, 0.6f, 6);
    for (e = 0; e < 4; e++) spur(t - e * 0.35f, 1.6f, 1 - e * 0.18f, 40 - e * 9);
    glow(260, 60, 4, 30, 6);
    (void)lt;
}

/* Polaroids fliegen durchs All */
static void tri(float x0, float y0, float u0, float v0, float x1, float y1, float u1, float v1, float x2, float y2, float u2, float v2)
{
    float t;
    int y;
#define SWP(a, b) t = a; a = b; b = t
    if (y1 < y0) { SWP(x0, x1); SWP(y0, y1); SWP(u0, u1); SWP(v0, v1); }
    if (y2 < y0) { SWP(x0, x2); SWP(y0, y2); SWP(u0, u2); SWP(v0, v2); }
    if (y2 < y1) { SWP(x1, x2); SWP(y1, y2); SWP(u1, u2); SWP(v1, v2); }
    if (y2 - y0 < 0.5f) return;
    for (y = (int)ceilf(y0); y <= (int)(y2); y++) {
        float k = (y - y0) / (y2 - y0), xa = x0 + (x2 - x0) * k, ua = u0 + (u2 - u0) * k, va = v0 + (v2 - v0) * k, xb, ub, vb;
        int x, xs, xe;
        if (y < y1) {
            float k2 = (y1 - y0) > 0.001f ? (y - y0) / (y1 - y0) : 0;
            xb = x0 + (x1 - x0) * k2; ub = u0 + (u1 - u0) * k2; vb = v0 + (v1 - v0) * k2;
        } else {
            float k2 = (y2 - y1) > 0.001f ? (y - y1) / (y2 - y1) : 0;
            xb = x1 + (x2 - x1) * k2; ub = u1 + (u2 - u1) * k2; vb = v1 + (v2 - v1) * k2;
        }
        if (xb < xa) { SWP(xa, xb); SWP(ua, ub); SWP(va, vb); }
        if ((unsigned)y >= H || xb - xa < 0.5f) continue;
        xs = (int)ceilf(xa); xe = (int)xb;
        if (xs < 0) xs = 0;
        if (xe > W - 1) xe = W - 1;
        {
            float du = (ub - ua) / (xb - xa), dv = (vb - va) / (xb - xa);
            float u = ua + du * (xs - xa), v = va + dv * (xs - xa);
            for (x = xs; x <= xe; x++, u += du, v += dv)
                fb[y * W + x] = poltex[clampi((int)v, 0, 55) * 48 + clampi((int)u, 0, 47)];
        }
    }
#undef SWP
}
typedef struct { float z; int i; } ZI;
static int zcmp(const void *a, const void *b) { float d = ((const ZI *)b)->z - ((const ZI *)a)->z; return d > 0 ? 1 : d < 0 ? -1 : 0; }
static void polaroids(float t, int n, float speed)
{
    ZI o[24];
    int i, k;
    for (i = 0; i < n; i++) {
        o[i].z = fmodf(frand(i + 3100) * 8 - t * speed, 8);
        if (o[i].z < 0) o[i].z += 8;
        o[i].z += 0.4f; o[i].i = i;
    }
    qsort(o, n, sizeof o[0], zcmp);
    for (k = 0; k < n; k++) {
        int i2 = o[k].i;
        float z = o[k].z, x = (frand(i2 + 3200) - 0.5f) * 3.2f, y = (frand(i2 + 3300) - 0.5f) * 2.0f;
        float a = t * (frand(i2 + 3400) - 0.5f) + i2, sa = sinf(a), ca = cosf(a);
        float yw = cosf(t * 0.5f + i2);
        yw = (yw < 0 ? -1 : 1) * (0.45f + 0.55f * fabsf(yw));                                    /* Kippen um die Hochachse */
        float px[4], py[4];
        static const float cxs[4] = {-0.24f, 0.24f, 0.24f, -0.24f}, cys[4] = {-0.28f, -0.28f, 0.28f, 0.28f};
        int j;
        if (z < 0.5f) continue;
        for (j = 0; j < 4; j++) {
            float lx = cxs[j] * yw, ly = cys[j], lz = cxs[j] * sinf(t * 0.7f + i2) * 0.5f;
            float rx = lx * ca - ly * sa, ry = lx * sa + ly * ca, zz = z + lz;
            px[j] = 160 + (x + rx) * 160 / zz; py[j] = 100 + (y + ry) * 160 / zz;
        }
        glow((px[0] + px[2]) / 2, (py[0] + py[2]) / 2, 30 / z, 22 / z + 4, 3);
        tri(px[0], py[0], 0, 0, px[1], py[1], 47, 0, px[2], py[2], 47, 55);
        tri(px[0], py[0], 0, 0, px[2], py[2], 47, 55, px[3], py[3], 0, 55);
    }
}
static void pal_foto(void)
{
    static const Stop c[] = {{0, .05f, .04f, .06f}, {.4f, .4f, .38f, .42f}, {.8f, .85f, .8f, .78f}, {1, 1, .97f, .92f}};
    static const Stop e[] = {{0, .5f, .5f, .55f}, {1, 1, 1, 1}};
    grad(RC, 64, c, 4); grad(RE, 16, e, 2);
}
static void sz_polaroid(float t, float lt)
{
    pal_nebel(t * 1.3f);
    pal_foto();
    plasma(t * 0.8f, RA, 0, 44, 0.8f, 5);
    stars(t, 240, H, 26, 5);
    polaroids(t, 14, 0.9f);
    (void)lt;
}

/* Oldschool: Copper-Balken, Plasma, Sinus-Laufschrift */
static const char scrolltext[] =
    "          ZWISCHEN EWIGKEIT UND NICHTS  \372\372\372  EINE DOS-DEMO F\201R DIE DAVE BOX  \372\372\372  "
    "MUSIK UND TEXT: PRODMUSICKI  \372\372\372  CODE: CLAUDE  \372\372\372  VGA 320x200, 256 FARBEN, SOUND BLASTER  \372\372\372  "
    "GR\232SSE AN ALLE, DIE NACHTS NOCH DEMOS SCHAUEN  \372\372\372  ALLES VERGEHT, ALLES ENTSTEHT ...          ";
static void sz_oldschool(float t, float lt)
{
    static const Stop d[] = {{0, .1f, 0, .15f}, {.3f, .9f, .2f, .6f}, {.6f, 1, .8f, .3f}, {.8f, .3f, 1, .9f}, {1, 1, 1, 1}};
    int i, x, y, len = (int)strlen(scrolltext);
    float b = envs(env_bass, t);
    pal_nebel(t * 2);
    grad(RD, 32, d, 5);
    plasma(t * 1.5f, RA, 0, 40, 1.4f, 8);
    /* Copper-Balken */
    for (i = 0; i < 6; i++) {
        float yc = 100 + 70 * sinf(t * 1.7f + i * 0.55f);
        for (y = -7; y <= 7; y++) {
            int yy = (int)yc + y, c = RD + clampi(31 - abs(y) * 4, 0, 31);
            if ((unsigned)yy < H) memset(fb + yy * W, c, W);
        }
    }
    /* 3D-Sterne */
    for (i = 0; i < 160; i++) {
        float z = fmodf(frand(i + 40) * 3 - t * 1.5f, 3); if (z < 0) z += 3; z += 0.05f;
        int sx = (int)(160 + (frand(i) - 0.5f) * 320 / z), sy = (int)(100 + (frand(i + 9) - 0.5f) * 200 / z);
        if ((unsigned)sx < W && (unsigned)sy < H) fb[sy * W + sx] = RE + clampi((int)(15 / z / 2), 2, 15);
    }
    /* Laufschrift: 2x breit, 3x hoch, jede Spalte auf einer Sinuswelle */
    {
        float pos = lt * 110;
        int first = (int)(pos / 16);
        for (x = 0; x < W + 16; x++) {
            int gx = x + (int)pos, ci = gx / 16, cx = (gx % 16) / 2, r;
            unsigned char ch;
            int yo;
            if (ci >= len) ci %= len;
            ch = (unsigned char)scrolltext[ci];
            yo = (int)(76 + 34 * sinf(x * 0.022f + t * 2.2f) + 8 * b * sinf(x * 0.1f + t * 9));
            (void)first;
            if (x >= W) continue;
            for (r = 0; r < 16; r++)
                if (font16[ch * 16 + r] & (0x80 >> cx)) {
                    int k;
                    for (k = 0; k < 3; k++) {
                        int yy = yo + r * 3 + k;
                        if ((unsigned)yy < H) fb[yy * W + x] = RE + clampi(15 - abs(r - 6), 6, 15);
                        if ((unsigned)(yy + 3) < H && (unsigned)(x + 2) < W) fb[(yy + 3) * W + x + 2] = RA + 1;  /* Schatten */
                    }
                }
        }
    }
}

/* Galaxieflug mit Polaroids */
static void sz_galaxieflug(float t, float lt)
{
    pal_nebel(t * 1.6f);
    pal_foto();
    galaxy(lt * 1.5f + 2, lt, 1.4f - lt * 0.1f, 7000, 1.15f - lt * 0.05f);
    polaroids(t + 40, 8, 1.4f);
}

/* Fenster: Zimmer mit Tisch und zwei Tassen, dann rosa Himmel mit Sonne */
static void sz_fenster(float t, float lt)
{
    static const Stop g[] = {{0, .02f, .02f, .025f}, {.4f, .16f, .16f, .18f}, {.8f, .6f, .62f, .68f}, {1, 1, 1, 1}};
    static const Stop pk[] = {{0, .2f, .08f, .1f}, {.4f, .8f, .45f, .45f}, {.75f, 1, .72f, .62f}, {1, 1, .97f, .9f}};
    int x, y, i;
    float p = sstep(8.5f, 10.5f, lt);                 /* 0 Zimmer, 1 Fenster nah */
    grad(RA, 64, g, 4); grad(RB, 64, pk, 4); gray_ramp(RC, 64, .3f, .26f, .24f); gray_ramp(RE, 16, 1, 1, 1);
    {
        static const Stop w[] = {{0, .05f, .03f, .02f}, {.6f, .45f, .3f, .2f}, {1, .9f, .7f, .5f}};
        grad(RD, 32, w, 3);
    }
    if (p < 1) {
        /* Zimmer */
        for (y = 0; y < H; y++) hline(0, W - 1, y, y < 130 ? RA + 8 + y / 30 : RA + 5 + (y - 130) / 14);
        /* Fenster rechts oben */
        for (y = 14; y < 90; y++)
            for (x = 210; x < 300; x++) {
                int c = RB + 20 + (int)(30 * (1 - (y - 14) / 76.0f) * (0.4f + 0.6f * sstep(0, 9, lt)));
                if (abs(x - 255) < 2 || abs(y - 52) < 2) c = RA + 3;
                fb[y * W + x] = c;
            }
        rect(206, 10, 304, 13, RA + 3); rect(206, 90, 304, 94, RA + 3); rect(206, 10, 209, 94, RA + 3); rect(301, 10, 304, 94, RA + 3);
        /* Lichtstrahl auf den Boden */
        for (y = 94; y < H; y++) {
            float k = (y - 94) / 106.0f;
            int xa = (int)lerp(210, 120, k), xb = (int)lerp(300, 250, k);
            for (x = xa; x < xb; x++) addl(x, y, 6 + (int)(4 * sinf(x * 0.2f + t)));
        }
        /* Tisch mit zwei Tassen */
        rect(60, 120, 200, 126, RD + 8); rect(68, 126, 74, 180, RD + 4); rect(186, 126, 192, 180, RD + 4);
        rect(100, 108, 110, 120, RE + 12); rect(150, 108, 160, 120, RE + 12);
        for (i = 0; i < 2; i++) {
            int k;
            for (k = 0; k < 40; k++) {
                float yy = 106 - k, xx = 105 + i * 50 + 3 * sinf(k * 0.25f - t * 3 + i);
                addl((int)xx, (int)yy, (int)(10 * (1 - k / 40.0f)));
            }
        }
        /* Staub im Licht */
        for (i = 0; i < 50; i++) {
            float k = frand(i + 60);
            float yy = 94 + fmodf(frand(i + 61) * 100 + lt * 3, 100), xx = lerp(220, 140, (yy - 94) / 106) + k * 70;
            addl((int)xx, (int)yy, 14);
        }
        if (sinf(t * 2.3f) > 0.85f || (lt > 2 && lt < 2.6f)) glitch = 0.5f;
    }
    if (p > 0) {
        /* Fenster nah: rosa Himmel, Sonne, Fensterkreuz */
        int top = (int)lerp(200, 0, p);
        for (y = top; y < H; y++)
            for (x = 0; x < W; x++) fb[y * W + x] = RB + clampi(10 + (int)(40 * (1 - y / 200.0f)) + (S(x * 2 + y * 3 + (int)(t * 20)) >> 6), 0, 60);
        if (p > 0.5f) {
            float sy = 130 + (lt - 10) * 2;
            glow(200, sy, 6, 60, 8); glow(200, sy, 30, 14, 5);
            rect(140, 0, 150, H - 1, RC + 2); rect(0, 150, W - 1, 160, RC + 2);
            for (i = 0; i < 12; i++) disc(40 + i * 22 + 3 * sinf(t + i), 175, 3, RB + 50);     /* Blueten auf der Fensterbank */
        }
    }
}

/* Sonnenuntergang auf dem Feld; grosse Worte */
static void sz_feld(float t, float lt)
{
    static const Stop a[] = {{0, .12f, .07f, .16f}, {.3f, .5f, .3f, .35f}, {.6f, .95f, .62f, .42f}, {.85f, 1, .85f, .6f}, {1, 1, 1, .92f}};
    static const Stop c[] = {{0, .03f, .02f, .02f}, {.3f, .2f, .12f, .08f}, {.6f, .5f, .32f, .16f}, {1, 1, .8f, .45f}};
    int x, y, i;
    float sunx = 245, suny = 112 + lt * 0.6f;
    grad(RA, 64, a, 5); grad(RC, 64, c, 4); gray_ramp(RE, 16, 1, 1, 1);
    for (y = 0; y < H; y++) hline(0, W - 1, y, RA + clampi(14 + y / 3, 0, 52));
    disc(sunx, suny, 9, RA + 63);
    glow(sunx, suny, 12, 30, 8); glow(sunx, suny, 60, 10, 4);
    for (x = 0; x < W; x++) {
        int h = hill(x + lt * 3, 124, 6, 4);
        for (y = h; y < H; y++) fb[y * W + x] = RC + clampi(14 - (y - h) / 5, 2, 63);
    }
    /* Grashalme */
    for (i = 0; i < 700; i++) {
        float gx = frand(i + 1500) * 340 - 10, gy = 128 + powf(frand(i + 1600), 0.7f) * 80;
        float hgt = 6 + (gy - 128) * 0.25f + frand(i) * 6;
        float sw = 3 * sinf(t * 1.4f + gx * 0.03f) + 2 * envs(env_mid, t);
        int c = RC + clampi(4 + (int)(20 * frand(i + 1700)), 0, 40);
        line((int)gx, (int)gy, (int)(gx + sw), (int)(gy - hgt), c);
        if (gx > sunx - 120 && gx < sunx + 60) addl((int)(gx + sw), (int)(gy - hgt), 18);
    }
    /* Linsenreflexe */
    for (i = 1; i < 4; i++) {
        float k = i * 0.45f;
        float fx = sunx + (160 - sunx) * k * 2, fy = suny + (100 - suny) * k * 2;
        glow(fx, fy, 5 + i * 3, 8, 3);
    }
}

/* Sterne werden Staub */
static void sz_staub(float t, float lt)
{
    static const Stop a[] = {{0, .01f, .01f, .04f}, {.4f, .2f, .18f, .38f}, {.75f, .65f, .6f, .85f}, {1, 1, 1, 1}};
    int i, k;
    grad(RA, 64, a, 4); gray_ramp(RE, 16, 1, 1, 1);
    plasma(t * 0.25f, RA, 0, 26, 0.5f, 6);
    for (i = 0; i < 40; i++) {
        float sx = frand(i + 20) * W, sy = frand(i + 21) * 150 + 10;
        float zerf = sstep(frand(i + 22) * 4, frand(i + 22) * 4 + 1.5f, lt);
        if (zerf < 1) glow(sx, sy, 2, 50 * (1 - zerf), 6);
        for (k = 0; k < 30 * zerf; k++) {
            float a = frand(i * 50 + k) * 2 * PI, sp = frand(i * 50 + k + 7) * 30;
            float d = (lt - frand(i + 22) * 4) * sp * 0.4f;
            addl((int)(sx + cosf(a) * d + d * 0.6f), (int)(sy + sinf(a) * d * 0.6f + d * 0.3f), (int)(20 * (1 - zerf * 0.5f)));
        }
    }
}

/* Sonnenaufgang: grosse Lichtkuppel */
static void sz_aufgang(float t, float lt)
{
    static const Stop a[] = {{0, 0, 0, 0}, {.3f, .25f, .15f, .08f}, {.6f, .85f, .6f, .3f}, {.85f, 1, .9f, .6f}, {1, 1, 1, 1}};
    int x, y;
    float r = 40 + lt * 9, cy = 175 - lt * 2;
    grad(RA, 64, a, 5);
    fill(RA + 0);
    glow(160, cy, r, 50, 3);
    for (y = 0; y < H; y++) {
        float dy = (y - cy) * (y - cy) * 1.4f, w2 = r * r * 0.6f - dy;
        int hw;
        if (w2 <= 0) continue;
        hw = (int)sqrtf(w2);
        for (x = 160 - hw; x <= 160 + hw; x++) if ((unsigned)x < W) addp(y * W + x, 20);
    }
    for (x = 0; x < W; x++) { int h = hill(x, 168, 4, 7); rect(x, h, x, H - 1, RA + 2); }
    (void)t;
}

/* Weisser Rauch */
static void sz_weiss(float t, float lt)
{
    static const Stop a[] = {{0, .2f, .17f, .14f}, {.5f, .7f, .65f, .6f}, {1, 1, 1, 1}};
    grad(RA, 64, a, 3);
    plasma(t * 0.4f, RA, 6 + (int)(lt * 3), 40 + (int)(lt * 2), 0.5f, 8);
    glow(160, 100, 30 + lt * 6, 40, 4);
}

/* Lichtbaum waechst im Nebel */
static int bast_max;
static void ast(float x, float y, float a, float l, int d, float g, float t)
{
    float x2, y2, k = clampf(g - d, 0, 1);
    int c;
    if (d > bast_max || k <= 0) return;
    x2 = x + cosf(a) * l * k; y2 = y + sinf(a) * l * k;
    c = RB + clampi(18 + d * 5, 0, 52);
    {
        int th = d < 2 ? 2 : d < 4 ? 1 : 0, o;
        for (o = -th; o <= th; o++) line((int)x + o, (int)y, (int)x2 + o, (int)y2, c);
    }
    if (k < 1) { if (d < 6) glow(x2, y2, 1.5f, 24, 4); return; }
    if (d == bast_max) { addl((int)x2, (int)y2, 22); addl((int)x2 + 1, (int)y2, 10); return; }
    {
        float sw = 0.08f * sinf(t * 1.3f + d);
        ast(x2, y2, a - 0.42f + sw, l * 0.74f, d + 1, g, t);
        ast(x2, y2, a + 0.38f + sw, l * 0.72f, d + 1, g, t);
        if (d % 2 == 1) ast(x2, y2, a + sw * 2, l * 0.6f, d + 1, g, t);
    }
}
static void sz_baum(float t, float lt)
{
    static const Stop b[] = {{0, .25f, .05f, .35f}, {.35f, .95f, .3f, .85f}, {.65f, .4f, .9f, 1}, {.85f, .85f, 1, .9f}, {1, 1, 1, 1}};
    int i;
    float g = 1 + lt * 0.5f;
    float hit = envs(env_bass, t);
    pal_nebel(t * 1.2f);
    {
        /* Nebel dunkler: Rampe A bis 40 */
    }
    grad(RB, 64, b, 5);
    plasma(t * 0.5f, RA, 0, 34 + (int)(10 * hit), 0.8f, 6);
    /* Ringe um den Baum */
    for (i = 0; i < 5; i++) {
        float r = fmodf(lt * 12 + i * 30, 150), a;
        for (a = 0; a < 2 * PI; a += 0.01f) addl((int)(160 + cosf(a) * r * 1.5f), (int)(150 + sinf(a) * r * 0.5f), (int)(10 * (1 - r / 150)));
    }
    bast_max = lt < 12 ? 8 : 9;
    ast(160, 196, -PI / 2, 46, 0, g, t);
    glow(160, 110, 50, 6 + 14 * hit, 3);
    /* Lichtteilchen steigen auf */
    for (i = 0; i < 80; i++) {
        float x = frand(i + 5000) * W + 10 * sinf(t + i), y = H - fmodf(frand(i + 5001) * H + lt * (10 + 20 * frand(i)), H);
        addl((int)x, (int)y, 30);
    }
    if (lt > 12) flash = flash > hit * hit * 0.35f ? flash : hit * hit * 0.35f;
}

/* Ende: Titel auf Nebel */
static void sz_ende(float t, float lt)
{
    static const Stop a[] = {{0, 0, 0, .02f}, {.4f, .15f, .12f, .3f}, {.75f, .55f, .5f, .75f}, {1, 1, 1, 1}};
    grad(RA, 64, a, 4); gray_ramp(RE, 16, 1, 1, 1);
    plasma(t * 0.3f, RA, 0, 30, 0.6f, 5);
    stars(t, 160, H, 30, 91);
    glow(160, 70, 20, 12, 4);
    {
        float k = sstep(0.3f, 2.0f, lt);
        text_center(46, "ZWISCHEN EWIGKEIT", T_TXT, 2, 2, k);
        text_center(82, "UND NICHTS", T_TXT, 2, 2, k);
        text_center(130, "Musik und Text: ProDMusicKI", T_TXT, 1, 1, sstep(1.2f, 2.5f, lt));
        text_center(150, "Code: Claude \372 f\201r die Dave Box", T_TXT, 1, 1, sstep(1.8f, 3.0f, lt));
    }
}

/* ---------- Ablauf ---------- */
typedef struct { float a, b; void (*f)(float, float); float fin, fout; int weiss; } Szene;
static const Szene szenen[] = {
    {0.0f, 12.4f, sz_titel, 2.5f, 0.4f, 0},
    {12.4f, 17.6f, sz_laterne, 0.4f, 0.4f, 0},
    {17.6f, 24.8f, sz_uhr, 0.4f, 0.5f, 0},
    {24.8f, 58.2f, sz_friedhof, 0.8f, 0.5f, 0},
    {58.2f, 66.0f, sz_geist, 0.6f, 0.5f, 0},
    {66.0f, 84.6f, sz_grab, 0.8f, 0.3f, 0},
    {84.6f, 91.6f, sz_universum, 0.15f, 0.3f, 1},
    {91.6f, 97.0f, sz_ringe, 0.3f, 0.3f, 0},
    {97.0f, 102.6f, sz_bluete, 0.4f, 0.05f, 0},
    {102.6f, 108.3f, sz_galaxie, 0.1f, 0.4f, 1},
    {108.3f, 120.6f, sz_kaleido, 0.4f, 0.4f, 0},
    {120.6f, 126.4f, sz_wellen, 0.4f, 0.1f, 0},
    {126.4f, 132.0f, sz_tunnel, 0.1f, 0.2f, 1},
    {132.0f, 136.6f, sz_nebel, 0.2f, 0.4f, 0},
    {136.6f, 143.2f, sz_erlischt, 0.4f, 0.3f, 0},
    {143.2f, 152.4f, sz_echo, 0.5f, 0.2f, 0},
    {152.4f, 163.0f, sz_polaroid, 0.15f, 0.2f, 1},
    {163.0f, 173.0f, sz_oldschool, 0.1f, 0.2f, 1},
    {173.0f, 182.6f, sz_galaxieflug, 0.1f, 0.4f, 1},
    {182.6f, 188.6f, sz_uhr2, 0.3f, 0.3f, 0},
    {188.6f, 208.2f, sz_fenster, 0.5f, 0.6f, 0},
    {208.2f, 222.0f, sz_feld, 0.8f, 0.4f, 0},
    {222.0f, 228.6f, sz_staub, 0.4f, 0.4f, 0},
    {228.6f, 235.6f, sz_aufgang, 0.5f, 0.8f, 0},
    {235.6f, 249.5f, sz_friedhof_morgen, 0.1f, 0.3f, 1},
    {249.5f, 257.0f, sz_weiss, 0.5f, 0.5f, 0},
    {257.0f, 264.4f, sz_feld, 0.4f, 0.2f, 0},
    {264.4f, 288.2f, sz_baum, 0.1f, 1.0f, 1},
    {288.2f, 294.0f, sz_grab_morgen, 0.8f, 0.2f, 0},
    {294.0f, 305.0f, sz_friedhof_ende, 0.1f, 0.6f, 1},
    {305.0f, 318.6f, sz_ei, 0.6f, 0.8f, 0},
    {318.6f, 330.0f, sz_ende, 0.8f, 0.1f, 0},
};
#define NSZ (int)(sizeof szenen / sizeof szenen[0])

static void do_glitch(float amt, float t)
{
    int y, blk = (int)(t * 25);
    static unsigned char row[W];
    if (amt <= 0.01f) return;
    for (y = 0; y < H; y++) {
        unsigned hsh = hash((y / 6) * 977 + blk * 131);
        int off;
        if ((hsh & 255) > amt * 200) continue;
        off = (int)(((hsh >> 8) & 63) - 32) * amt;
        memcpy(row, fb + y * W, W);
        {
            int x;
            for (x = 0; x < W; x++) fb[y * W + x] = row[(x + off + W) % W];
        }
    }
}

static void lyrics(float t)
{
    int i, c = (int)(t * 100);
    for (i = 0; i < NZEILEN; i++) {
        const Zeile *z = &zeilen[i];
        float k;
        float e = z->b / 100.0f + 0.4f;
        if (i + 1 < NZEILEN && zeilen[i + 1].a / 100.0f - 0.08f < e) e = zeilen[i + 1].a / 100.0f - 0.08f;
        if (c < z->a - 40 || t > e) continue;
        k = sstep(z->a / 100.0f - 0.3f, z->a / 100.0f + 0.15f, t) * (1 - sstep(e - 0.3f, e, t));
        if (k <= 0.02f) continue;
        if (z->stil == 1) text_center(70, z->s, T_TXT, 3, 3, k);
        else if (z->stil == 2) text_center(84, z->s, T_TXT, 2, 2, k);
        else text_center(174, z->s, T_TXT, 1, 1, k);
    }
}

void demo_render(float t)
{
    int i, s = 0;
    float k;
    flash = 0; glitch = 0;
    for (i = 0; i < NSZ; i++) if (t >= szenen[i].a) s = i;
    {
        const Szene *z = &szenen[s];
        float lt = t - z->a;
        z->f(t, lt);
        fade = sstep(z->a, z->a + z->fin, t) * (1 - sstep(z->b - z->fout, z->b, t));
        if (z->weiss) flash += (1 - sstep(z->a, z->a + 0.6f, t)) * 0.9f;
        if (s == NSZ - 1) fade *= 1 - sstep(SONG_LEN - 2.5f, SONG_LEN, t);
    }
    do_glitch(glitch, t);
    /* Palette: Szenenfarben -> Ueberblendung, Blitz */
    for (i = 0; i < 240; i++) {
        int j;
        for (j = 0; j < 3; j++) {
            k = fp[i][j] * fade;
            k += (1 - k) * clampf(flash, 0, 1);
            pal[i * 3 + j] = (unsigned char)(clampf(k, 0, 1) * 63 + 0.5f);
        }
    }
    for (i = 240; i < 255; i++) pal[i * 3] = pal[i * 3 + 1] = pal[i * 3 + 2] = 0;
    pal[255 * 3] = 58; pal[255 * 3 + 1] = 60; pal[255 * 3 + 2] = 62;
    if (!demo_ohne_text) {
        if (t > 2.2f && t < 12.0f) {
            float kt = sstep(2.4f, 4.0f, t) * (1 - sstep(10.4f, 11.8f, t));
            text_center(52, "ZWISCHEN EWIGKEIT", T_TXT, 2, 2, kt);
            text_center(88, "UND NICHTS", T_TXT, 2, 2, kt);
            text_center(126, "P R O D M U S I C K I", T_TXT, 1, 1, sstep(3.0f, 4.6f, t) * (1 - sstep(10.4f, 11.8f, t)));
        }
        lyrics(t);
    }
}
