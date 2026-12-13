/* Zwischen Ewigkeit und Nichts – DOS-Demo. Gemeinsame Schnittstelle zwischen Effekten und Plattform. */
#ifndef DEMO_H
#define DEMO_H

#define W 320
#define H 200
#define RATE 22222.222f      /* Abspielrate (SB-Zeitkonstante 211) */
#define SONG_LEN 324.3f

extern unsigned char fb[W * H];   /* Bildpuffer, Farbindizes */
extern unsigned char pal[768];    /* Palette, 6 Bit je Kanal (0..63) */

void demo_init(void);
void demo_render(float t);        /* zeichnet fb + pal fuer Zeitpunkt t (Sekunden) */

#endif
