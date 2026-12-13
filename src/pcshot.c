/* Zwischen Ewigkeit und Nichts – PC-Vorschau (nur zum Entwickeln, Windows/MinGW).
   pcshot bild.bmp t        -> ein Bild (320x200, 8 Bit) zum Zeitpunkt t
   pcshot -raw fps t0 t1    -> RGB24-Rohbilder 320x200 auf stdout (fuer ffmpeg) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <io.h>
#include "demo.h"

static void put16(FILE *f, int v) { fputc(v & 255, f); fputc(v >> 8, f); }
static void put32(FILE *f, long v) { put16(f, v & 0xFFFF); put16(f, (v >> 16) & 0xFFFF); }

static void write_bmp(const char *name)
{
    FILE *f = fopen(name, "wb");
    int i, y;
    if (!f) { perror(name); exit(1); }
    fputs("BM", f); put32(f, 14 + 40 + 1024 + W * H); put32(f, 0); put32(f, 14 + 40 + 1024);
    put32(f, 40); put32(f, W); put32(f, H); put16(f, 1); put16(f, 8); put32(f, 0); put32(f, W * H);
    put32(f, 2835); put32(f, 2835); put32(f, 256); put32(f, 0);
    for (i = 0; i < 256; i++) {
        fputc(pal[i * 3 + 2] * 255 / 63, f); fputc(pal[i * 3 + 1] * 255 / 63, f);
        fputc(pal[i * 3] * 255 / 63, f); fputc(0, f);
    }
    for (y = H - 1; y >= 0; y--) fwrite(fb + y * W, 1, W, f);
    fclose(f);
}

extern int demo_ohne_text, demo_statisch;

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-bg")) { demo_ohne_text = demo_statisch = 1; argv++; argc--; }
    demo_init();
    if (argc == 5 && !strcmp(argv[1], "-raw")) {
        float fps = atof(argv[2]), t0 = atof(argv[3]), t1 = atof(argv[4]);
        static unsigned char rgb[W * H * 3];
        long n, i;
        _setmode(_fileno(stdout), _O_BINARY);
        for (n = 0; t0 + n / fps < t1; n++) {
            demo_render(t0 + n / fps);
            for (i = 0; i < W * H; i++) {
                int c = fb[i] * 3;
                rgb[i * 3] = pal[c] * 255 / 63; rgb[i * 3 + 1] = pal[c + 1] * 255 / 63; rgb[i * 3 + 2] = pal[c + 2] * 255 / 63;
            }
            fwrite(rgb, 1, sizeof rgb, stdout);
        }
        return 0;
    }
    if (argc == 3) {
        demo_render(atof(argv[2]));
        write_bmp(argv[1]);
        return 0;
    }
    fprintf(stderr, "pcshot bild.bmp t | pcshot -raw fps t0 t1\n");
    return 1;
}
