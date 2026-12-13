/* Zwischen Ewigkeit und Nichts – DOS-Plattform: VGA Mode 13h, Sound Blaster 8-Bit-PCM per Auto-Init-DMA.
   Die Zeit der Demo kommt aus der Abspielposition des DMA-Puffers -> Bild und Ton bleiben synchron.
   Aufruf: DEMO [-t sekunden] [-nosound] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <pc.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <conio.h>
#include <crt0.h>
#include <time.h>
#include <sys/nearptr.h>
#include <sys/movedata.h>
#include "demo.h"

int _crt0_startup_flags = _CRT0_FLAG_LOCK_MEMORY | _CRT0_FLAG_NEARPTR;

/* ---------- Musikdaten ---------- */
static unsigned char *song;
static long song_len;

/* ---------- Sound Blaster ---------- */
#define BUF 32768                     /* DMA-Ringpuffer (2 Haelften) */
static int sb_base = 0x220, sb_irq = 5, sb_dma = 1, sb_ok = 0;
static unsigned long dma_phys;
static int dos_sel;
static _go32_dpmi_seginfo old_isr, new_isr;
static long start_sample;             /* Startposition im Lied */
static long filled;                   /* geschriebene Bytes (absolut, seit Start) */
static long wraps;
static int lastoff;
static volatile int irq_count;

static void dsp_write(int v)
{
    int n = 65535;
    while ((inportb(sb_base + 0xC) & 0x80) && --n) ;
    outportb(sb_base + 0xC, v);
}

static int dsp_reset(void)
{
    int i;
    outportb(sb_base + 6, 1);
    for (i = 0; i < 100; i++) inportb(sb_base + 6);
    outportb(sb_base + 6, 0);
    for (i = 0; i < 20000; i++)
        if ((inportb(sb_base + 0xE) & 0x80) && inportb(sb_base + 0xA) == 0xAA) return 1;
    return 0;
}

static void parse_blaster(void)
{
    const char *s = getenv("BLASTER");
    if (!s) return;
    while (*s) {
        int c = toupper((unsigned char)*s);
        if (c == 'A') sb_base = (int)strtol(s + 1, NULL, 16);
        else if (c == 'I') sb_irq = atoi(s + 1);
        else if (c == 'D') sb_dma = atoi(s + 1);
        while (*s && *s != ' ') s++;
        while (*s == ' ') s++;
    }
}

static void sb_isr(void)
{
    inportb(sb_base + 0xE);            /* 8-Bit-IRQ quittieren */
    irq_count++;
    if (sb_irq > 7) outportb(0xA0, 0x20);
    outportb(0x20, 0x20);
}

static int irq_vec(void) { return sb_irq < 8 ? 8 + sb_irq : 0x70 + sb_irq - 8; }
static void pic_mask(int on)
{
    int port = sb_irq < 8 ? 0x21 : 0xA1, bit = 1 << (sb_irq & 7);
    outportb(port, on ? (inportb(port) | bit) : (inportb(port) & ~bit));
}

static const int dma_addr[4] = {0x00, 0x02, 0x04, 0x06};
static const int dma_cnt[4] = {0x01, 0x03, 0x05, 0x07};
static const int dma_page[4] = {0x87, 0x83, 0x81, 0x82};

/* Bytes im Ring, die schon gespielt sind (0..BUF-1) */
static int dma_offset(void)
{
    int a, b, n = 0;
    do {
        outportb(0x0C, 0);
        a = inportb(dma_cnt[sb_dma]); a |= inportb(dma_cnt[sb_dma]) << 8;
        outportb(0x0C, 0);
        b = inportb(dma_cnt[sb_dma]); b |= inportb(dma_cnt[sb_dma]) << 8;
    } while (a != b && ++n < 8);
    if (a == 0xFFFF) return 0;
    return (BUF - (a + 1)) & (BUF - 1);
}

static void fill_to(long target)
{
    unsigned char tmp[4096];
    while (filled < target) {
        long ring = filled & (BUF - 1);
        long n = target - filled, i;
        long src = start_sample + filled;
        if (n > BUF - ring) n = BUF - ring;
        if (n > (long)sizeof tmp) n = sizeof tmp;
        for (i = 0; i < n; i++) tmp[i] = (src + i < song_len) ? song[src + i] : 0x80;
        dosmemput(tmp, n, dma_phys + ring);
        filled += n;
    }
}

static long play_pos(void)
{
    int off = dma_offset();
    if (off < lastoff) wraps++;
    lastoff = off;
    return wraps * BUF + off;
}

static int sb_start(void)
{
    int seg, i;
    unsigned long phys;
    parse_blaster();
    if (!dsp_reset()) return 0;
    /* 64 KB DOS-Speicher holen, darin 32 KB ohne 64K-Seitengrenze */
    seg = __dpmi_allocate_dos_memory(65536 / 16, &dos_sel);
    if (seg == -1) return 0;
    phys = (unsigned long)seg * 16;
    if ((phys >> 16) != ((phys + BUF - 1) >> 16)) phys = (phys + 0xFFFF) & ~0xFFFFUL;
    dma_phys = phys;
    filled = 0; wraps = 0; lastoff = 0;
    fill_to(BUF);

    /* IRQ-Handler */
    _go32_dpmi_get_protected_mode_interrupt_vector(irq_vec(), &old_isr);
    new_isr.pm_offset = (unsigned long)sb_isr;
    new_isr.pm_selector = _go32_my_cs();
    _go32_dpmi_allocate_iret_wrapper(&new_isr);
    _go32_dpmi_set_protected_mode_interrupt_vector(irq_vec(), &new_isr);
    pic_mask(0);

    /* DMA: Einzelmodus, Auto-Init, Speicher -> Geraet */
    outportb(0x0A, 4 | sb_dma);
    outportb(0x0C, 0);
    outportb(0x0B, 0x58 | sb_dma);
    outportb(dma_addr[sb_dma], phys & 0xFF);
    outportb(dma_addr[sb_dma], (phys >> 8) & 0xFF);
    outportb(dma_page[sb_dma], (phys >> 16) & 0xFF);
    outportb(dma_cnt[sb_dma], (BUF - 1) & 0xFF);
    outportb(dma_cnt[sb_dma], (BUF - 1) >> 8);
    outportb(0x0A, sb_dma);

    dsp_write(0xD1);                         /* Lautsprecher an */
    dsp_write(0x40); dsp_write(211);         /* Zeitkonstante -> 22222 Hz */
    dsp_write(0x48);                         /* Blockgroesse = halber Puffer */
    dsp_write((BUF / 2 - 1) & 0xFF); dsp_write((BUF / 2 - 1) >> 8);
    dsp_write(0x1C);                         /* 8-Bit Auto-Init los */
    for (i = 0; i < 1000; i++) inportb(0x80);
    return 1;
}

static void sb_stop(void)
{
    if (!sb_ok) return;
    dsp_write(0xD0);
    dsp_write(0xDA);
    dsp_write(0xD3);
    outportb(0x0A, 4 | sb_dma);
    pic_mask(1);
    _go32_dpmi_set_protected_mode_interrupt_vector(irq_vec(), &old_isr);
    _go32_dpmi_free_iret_wrapper(&new_isr);
    __dpmi_free_dos_memory(dos_sel);
    dsp_reset();
}

/* ---------- VGA ---------- */
static void set_mode(int m) { __dpmi_regs r; memset(&r, 0, sizeof r); r.x.ax = m; __dpmi_int(0x10, &r); }
static void vsync(void)
{
    while (inportb(0x3DA) & 8) ;
    while (!(inportb(0x3DA) & 8)) ;
}
static int no_vsync = 0;
static void show(void)
{
    int i;
    unsigned char *vga = (unsigned char *)(0xA0000 + __djgpp_conventional_base);
    if (!no_vsync) vsync();
    outportb(0x3C8, 0);
    for (i = 0; i < 768; i++) outportb(0x3C9, pal[i]);
    memcpy(vga, fb, W * H);
}

static int load_song(void)
{
    FILE *f = fopen("LIED.RAW", "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); song_len = ftell(f); fseek(f, 0, SEEK_SET);
    song = malloc(song_len);
    if (!song) { fclose(f); return 0; }
    if (fread(song, 1, song_len, f) != (size_t)song_len) { fclose(f); return 0; }
    fclose(f);
    return 1;
}

int main(int argc, char **argv)
{
    float t0 = 0, t = 0;
    int i, nosound = 0, quit = 0, frames = 0, lastsec = -1, mess = 0;
    float dauer = 0;
    FILE *logf = NULL;
    uclock_t uc0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc) t0 = atof(argv[++i]);
        else if (!stricmp(argv[i], "-nosound")) nosound = 1;
        else if (!stricmp(argv[i], "-dauer") && i + 1 < argc) dauer = atof(argv[++i]);
        else if (!stricmp(argv[i], "-log")) logf = fopen("DEMO.LOG", "w");
        else if (!stricmp(argv[i], "-mess")) mess = 1;
    }
    printf("ZWISCHEN EWIGKEIT UND NICHTS - Musik: ProDMusicKI\neine Demo fuer die Dave Box\nLade Musik ...\n");
    if (!load_song()) printf("LIED.RAW fehlt - Demo laeuft ohne Ton.\n");
    demo_init();
    start_sample = (long)(t0 * RATE);
    set_mode(0x13);
    memset(pal, 0, sizeof pal);
    show();
    if (mess) {
        /* Messlauf: je Stelle 8 Bilder ohne Ton und ohne Warten auf den Strahl */
        FILE *m = fopen("MESS.LOG", "w");
        float tt;
        no_vsync = 1;
        for (tt = t0; tt < SONG_LEN && !kbhit(); tt += 2) {
            uclock_t a = uclock();
            int k;
            for (k = 0; k < 8; k++) { demo_render(tt + k * 0.04f); show(); }
            fprintf(m, "%.1f %.1f\n", tt, 8.0f * UCLOCKS_PER_SEC / (float)(uclock() - a));
            fflush(m);
        }
        fclose(m);
        set_mode(3);
        return 0;
    }
    if (!nosound && song && (sb_ok = sb_start()) == 0) ;
    uc0 = uclock();
    while (!quit) {
        if (sb_ok) {
            long p = play_pos();
            fill_to(p + BUF - 1024);
            t = t0 + p / RATE;
        } else {
            t = t0 + (float)(uclock() - uc0) / UCLOCKS_PER_SEC;
        }
        if (t >= SONG_LEN) break;
        if (dauer > 0 && t - t0 >= dauer) break;
        frames++;
        if (logf && (int)t != lastsec) {
            lastsec = (int)t;
            fprintf(logf, "t=%.3f uhr=%.3f bilder=%d sb=%d irq=%d\n", t, (float)(uclock() - uc0) / UCLOCKS_PER_SEC, frames, sb_ok, irq_count);
            fflush(logf);
        }
        demo_render(t);
        show();
        while (kbhit()) {
            int k = getch();
            if (k == 27 || k == 'q' || k == 'Q') quit = 1;
            if (k == 0) getch();
        }
    }
    sb_stop();
    set_mode(3);
    if (logf) fclose(logf);
    printf("ZWISCHEN EWIGKEIT UND NICHTS - Musik: ProDMusicKI\nDemo fuer die Dave Box. Danke fuers Zuschauen!\n");
    return 0;
}
