"""Baut den Ordner dist/DAVEBOX fuer den Download in der Dave Box:
vorne.png (Front-Cover 900x1200), hinten.png (Rueckseite), bild1..4.png (Szenen 640x400),
info.json und ANLEITUNG.TXT. Die Szenen rendert werkzeug/pcshot.exe (vorher bauen).
Aufruf: python werkzeug/davebox_paket.py"""
import json
import random
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

R = Path(__file__).resolve().parent.parent
AUS = R / "dist" / "DAVEBOX"
TMP = R / "shots" / "paket"
FONT16 = (R / "daten" / "FONT.BIN").read_bytes()          # VGA-Schrift 8x16 (CP437)
TTF = Path("C:/Windows/Fonts")

SZENEN = [(55, "Blütennacht"), (112, "Alles entsteht"), (158, "Erinnerungen im All"), (280, "Ein Baum aus Licht")]

BESCHREIBUNG = [
    "Ein Friedhof bei Nacht, ein Baum voller Blüten, eine kleine rote Laterne – und dann öffnet sich das Universum. "
    "„Zwischen Ewigkeit und Nichts“ ist eine echte DOS-Demo zum gleichnamigen Lied von ProDMusicKI, "
    "5 Minuten 24 Sekunden über Zeit, Verlust und das, was bleibt.",
    "Die Bilder folgen dem Musikvideo Szene für Szene: Uhr und Laterne im Intro, goldene Ringe, eine Galaxie, die zerbricht, "
    "ein Kaleidoskop aus Blütenblättern, ein Flug durch den Nebeltunnel, fliegende Polaroids mit Copper-Balken und Sinus-Laufschrift, "
    "ein Sonnenuntergang auf dem Feld und am Ende ein Baum aus Licht. Der Liedtext erscheint an den passenden Stellen.",
    "Technik wie in den 90ern: VGA-Modus 13h mit 256 Farben, Ton als 8-Bit-Sample über den Sound Blaster "
    "(DMA, Auto-Init). Das Bild richtet sich nach der Abspielposition des Liedes – so bleibt alles im Takt.",
]
STICHPUNKTE = [
    "Länge 5:24 – das ganze Lied",
    "VGA 320×200, 256 Farben",
    "Sound Blaster, 8 Bit, 22 kHz",
    "Plasma, Tunnel, Kaleidoskop, 3D, Partikel",
    "Liedtext im Takt",
]


# ---------------------------------------------------------------- Hilfen
def ttf(name, groesse):
    return ImageFont.truetype(str(TTF / name), groesse)


def szene(t, bg=False):
    TMP.mkdir(parents=True, exist_ok=True)
    f = TMP / f"{'bg' if bg else 's'}{t}.bmp"
    if not f.exists():
        args = [str(R / "werkzeug" / "pcshot.exe")] + (["-bg"] if bg else []) + [str(f), str(t)]
        subprocess.run(args, check=True, timeout=30)
    return Image.open(f).convert("RGB")


def vga_text(text, sx, sy):
    """Text in der VGA-Schrift als Maske (L), Pixel sx*sy gross."""
    b = text.encode("cp437")
    m = Image.new("L", (len(b) * 8 * sx, 16 * sy), 0)
    d = ImageDraw.Draw(m)
    for i, ch in enumerate(b):
        for r in range(16):
            bits = FONT16[ch * 16 + r]
            for c in range(8):
                if bits & (0x80 >> c):
                    x, y = (i * 8 + c) * sx, r * sy
                    d.rectangle([x, y, x + sx - 1, y + sy - 1], fill=255)
    return m


def verlauf(groesse, farben):
    """senkrechter Verlauf durch die Farben."""
    w, h = groesse
    g = Image.new("RGB", (1, h))
    n = len(farben) - 1
    for y in range(h):
        p = y / max(1, h - 1) * n
        i = min(int(p), n - 1)
        f = p - i
        a, b = farben[i], farben[i + 1]
        g.putpixel((0, y), tuple(round(a[k] + (b[k] - a[k]) * f) for k in range(3)))
    return g.resize((w, h))


def titel_setzen(bild, text, x, y, sx, sy, farben=((250, 245, 255), (240, 180, 215), (170, 130, 230))):
    m = vga_text(text, sx, sy)
    rand = m.filter(ImageFilter.MaxFilter(2 * max(2, sx // 3) + 1))
    schatten = Image.new("RGB", m.size, (0, 0, 0))
    bild.paste((10, 8, 30), (x + sx, y + sy), rand)
    bild.paste(schatten, (x, y), rand)
    bild.paste(verlauf(m.size, farben), (x, y), m)
    return m.size


def text_umbrechen(d, text, schrift, breite):
    zeilen, z = [], ""
    for wort in text.split():
        probe = (z + " " + wort).strip()
        if d.textlength(probe, font=schrift) <= breite:
            z = probe
        else:
            zeilen.append(z); z = wort
    if z:
        zeilen.append(z)
    return zeilen


def sterne(d, w, h, n, seed):
    rnd = random.Random(seed)
    for _ in range(n):
        x, y = rnd.randrange(w), rnd.randrange(h)
        v = rnd.randrange(120, 256)
        r = 1 if rnd.random() < .85 else 2
        d.ellipse([x - r, y - r, x + r, y + r], fill=(v, v, min(255, v + 20)))


def plakette(d, x, y, text, schrift, farbe):
    w = d.textlength(text, font=schrift) + 28
    d.rounded_rectangle([x, y, x + w, y + 44], 8, fill=farbe, outline=(0, 0, 0), width=3)
    d.text((x + 14, y + 22), text, font=schrift, fill=(255, 255, 255), anchor="lm")
    return w


# ---------------------------------------------------------------- vorne
def vorne():
    W, H = 900, 1200
    # Szene: Mond, See, Roboter (ohne Text), 3x vergroessert, unten angesetzt
    s = szene(40, bg=True).resize((960, 600), Image.NEAREST).crop((30, 0, 930, 600))
    oben = s.crop((0, 0, W, 4)).resize((1, 1), Image.BOX).getpixel((0, 0))
    b = Image.new("RGB", (W, H), (8, 9, 20))
    b.paste(verlauf((W, 420), [(2, 2, 10), (10, 11, 36), oben]), (0, 0))
    d = ImageDraw.Draw(b)
    sterne(d, W, 400, 150, 7)
    b.paste(s, (0, 420))
    # weicher Uebergang Himmel -> Szene (Himmelfarbe ueber die oberste Szenenkante legen)
    maske = verlauf((W, 50), [(255, 255, 255), (0, 0, 0)]).convert("L")
    b.paste(Image.new("RGB", (W, 50), oben), (0, 420), maske)
    # unten: dunkles Band
    d.rectangle([0, 1020, W, H], fill=(8, 9, 20))
    d.line([0, 1020, W, 1020], fill=(240, 160, 200), width=4)
    # Titel
    sx, sy = 12, 8
    sx, sy = 6, 6
    w1 = len("ZWISCHEN") * 8 * sx
    titel_setzen(b, "ZWISCHEN", (W - w1) // 2, 60, sx, sy)
    w2 = len("EWIGKEIT") * 8 * sx
    titel_setzen(b, "EWIGKEIT", (W - w2) // 2, 60 + 16 * sy + 6, sx, sy)
    w3 = len("UND NICHTS") * 8 * 5
    titel_setzen(b, "UND NICHTS", (W - w3) // 2, 60 + 2 * (16 * sy + 6), 5, 5)
    gross = ttf("arialbd.ttf", 40)
    klein = ttf("arialbd.ttf", 30)
    d.text((W // 2, 1058), "Eine Demo für die Dave Box", font=gross, fill=(255, 240, 200), anchor="mm")
    d.text((W // 2, 1102), "Musik: ProDMusicKI", font=klein, fill=(150, 200, 255), anchor="mm")
    # Plaketten wie auf alten Huellen, mittig
    p = ttf("arialbd.ttf", 22)
    plak = (("MS-DOS", (47, 111, 181)), ("VGA", (58, 160, 85)), ("SOUND BLASTER", (226, 70, 43)))
    x = (W - sum(d.textlength(t, font=p) + 28 for t, _ in plak) - 10 * (len(plak) - 1)) / 2
    for text, farbe in plak:
        x += plakette(d, x, 1132, text, p, farbe) + 10
    # Ecke: „DEMO“
    ecke = Image.new("RGBA", (300, 300), (0, 0, 0, 0))
    e = ImageDraw.Draw(ecke)
    e.polygon([(0, 0), (300, 0), (300, 300)], fill=(190, 70, 140, 255))
    e.text((205, 95), "DEMO", font=ttf("arialbd.ttf", 30), fill=(255, 255, 255), anchor="mm")
    ecke = ecke.rotate(-45, center=(205, 95)).resize((150, 150), Image.LANCZOS)
    b.paste(ecke, (W - 150, 0), ecke)
    # Rahmen wie eine Huelle
    d.rectangle([0, 0, W - 1, H - 1], outline=(0, 0, 0), width=6)
    d.rectangle([8, 8, W - 9, H - 9], outline=(240, 160, 200), width=2)
    return b


# ---------------------------------------------------------------- hinten
def hinten():
    W, H = 900, 1200
    b = verlauf((W, H), [(14, 16, 40), (8, 9, 22)])
    d = ImageDraw.Draw(b)
    for yy in range(0, H, 4):
        d.line([0, yy, W, yy], fill=(0, 0, 0))
    b = Image.blend(verlauf((W, H), [(14, 16, 40), (8, 9, 22)]), b, 0.25)
    d = ImageDraw.Draw(b)
    titel_setzen(b, "ZWISCHEN EWIGKEIT UND NICHTS", 40, 34, 2, 3)
    d.text((W - 40, 58), "ProDMusicKI", font=ttf("arialbd.ttf", 30), fill=(150, 200, 255), anchor="rm")
    d.line([40, 100, W - 40, 100], fill=(240, 160, 200), width=3)
    t = ttf("arial.ttf", 20)
    y = 116
    for absatz in BESCHREIBUNG:
        for z in text_umbrechen(d, absatz, t, W - 80):
            d.text((40, y), z, font=t, fill=(230, 232, 245))
            y += 26
        y += 8
    # vier Szenen, 2x2
    y += 4
    bw, bh, abst = 368, 230, 84
    for i, (zeit, name) in enumerate(SZENEN):
        x0 = 40 + (i % 2) * (bw + abst)
        y0 = y + (i // 2) * (bh + 40)
        s = szene(zeit).resize((bw, bh), Image.LANCZOS)
        d.rectangle([x0 - 4, y0 - 4, x0 + bw + 3, y0 + bh + 3], fill=(0, 0, 0))
        b.paste(s, (x0, y0))
        d.text((x0 + bw // 2, y0 + bh + 18), name, font=ttf("ariali.ttf", 22), fill=(250, 200, 230), anchor="mm")
    y += 2 * (bh + 40) + 2
    # Stichpunkte links, Systemanforderungen rechts
    p = ttf("arial.ttf", 20)
    y0 = y
    for s in STICHPUNKTE:
        d.text((40, y), "\u2022  " + s, font=p, fill=(230, 232, 245))
        y += 26
    kx, ky = 520, y0 - 2
    d.rounded_rectangle([kx, ky, W - 40, ky + 136], 8, fill=(20, 24, 56), outline=(240, 160, 200), width=2)
    d.text((kx + 16, ky + 12), "Systemanforderungen", font=ttf("arialbd.ttf", 21), fill=(250, 200, 230))
    for i, z in enumerate(["MS-DOS 5.0 oder neuer", "Pentium, VGA, 16 MB RAM", "Sound Blaster (BLASTER)", "läuft in DOSBox"]):
        d.text((kx + 16, ky + 40 + i * 22), z, font=ttf("arial.ttf", 20), fill=(220, 224, 240))
    # Fusszeile
    d.rectangle([0, H - 64, W, H], fill=(4, 5, 12))
    d.text((40, H - 32), "Musik: ProDMusicKI  ·  Code: Claude  ·  2026", font=ttf("arial.ttf", 20), fill=(170, 176, 210), anchor="lm")
    d.text((W - 40, H - 32), "DAVE BOX", font=ttf("arialbd.ttf", 26), fill=(240, 160, 200), anchor="rm")
    d.rectangle([0, 0, W - 1, H - 1], outline=(0, 0, 0), width=6)
    return b


# ---------------------------------------------------------------- Texte
def liedtext():
    p = R / "daten" / "liedtext.txt"
    return p.read_text(encoding="utf-8").strip() if p.exists() else ""


ASCII = str.maketrans({"ä": "ae", "ö": "oe", "ü": "ue", "Ä": "Ae", "Ö": "Oe", "Ü": "Ue", "ß": "ss", "–": "-",
                       "…": "...", "„": '"', "“": '"', "”": '"', "’": "'", "×": "x", "·": "-"})


def anleitung():
    zeilen = """ZWISCHEN EWIGKEIT UND NICHTS - eine Demo fuer die Dave Box
==========================================================
Musik und Text: ProDMusicKI    Code: Claude    2026

Ein Friedhof bei Nacht, ein Baum voller Blueten, eine kleine rote Laterne -
und dann oeffnet sich das Universum. Eine echte DOS-Demo zum ganzen Lied
"Zwischen Ewigkeit und Nichts" (5:24 Minuten), Bild und Ton laufen im Takt.

STARTEN
  DEMO.EXE              Demo von Anfang an
  DEMO -t 120           ab Sekunde 120 starten
  DEMO -nosound         ohne Ton (Zeit vom PC-Takt)
  DEMO -dauer 30        nach 30 Sekunden beenden
  DEMO -log             schreibt DEMO.LOG (Bildrate, Zeit)
  ESC                   beenden

  LIED.RAW muss neben DEMO.EXE liegen.

SZENEN
  0:00  Intro            Friedhof bei Nacht, Titel, Laterne, Uhr
  0:25  War da jemand?   Bluetensturm, eine Lichtgestalt, der Grabstein
  1:25  Strophe 1        Licht im All, goldene Ringe, Bokeh, Galaxie zerbricht
  1:48  Alles vergeht    Kaleidoskop aus Bluetenblaettern
  2:01  Refrain          Klangwellen, Nebeltunnel, Laterne erlischt, Echo
  2:32  Zwischenspiel    Polaroids im All, Copper + Laufschrift, Galaxieflug
  3:03  Strophe 2        Uhr laeuft rueckwaerts, Zimmer mit Fenster
  3:28  Bridge           Sonnenuntergang: Du. Ich. Wir. - Sterne werden Staub
  3:56  Letzter Refrain  Friedhof im Morgenlicht, weisser Rauch
  4:24  Finale           Ein Baum aus Licht waechst im Nebel
  4:54  Outro            Bluetensturm, ein rosa Ei - Vielleicht ... wieder ...

TECHNIK
  VGA-Modus 13h (320x200, 256 Farben), Ton als 8-Bit-Sample mit 22 kHz
  ueber den Sound Blaster (DMA, Auto-Init). Das Bild richtet sich nach der
  Abspielposition des Liedes. Geschrieben in C mit DJGPP, CWSDPMI eingebaut.
  Braucht: Pentium oder besser, VGA, Sound Blaster (BLASTER-Variable),
  ca. 16 MB Speicher.
"""
    lt = liedtext()
    if lt:
        zeilen += "\nLIEDTEXT\n\n" + "\n".join("  " + z if z.strip() else "" for z in lt.splitlines()) + "\n"
    return zeilen.translate(ASCII).encode("ascii", "replace").replace(b"\n", b"\r\n")


def info():
    return {"name": "Zwischen Ewigkeit und Nichts", "genre": "Demoszene", "jahr": "2026", "von": "Dave",
            "beschreibung": "\n\n".join(BESCHREIBUNG)}


def main():
    AUS.mkdir(parents=True, exist_ok=True)
    vorne().save(AUS / "vorne.png", optimize=True)
    hinten().save(AUS / "hinten.png", optimize=True)
    for i, (zeit, _) in enumerate(SZENEN, 1):
        szene(zeit).resize((640, 400), Image.NEAREST).save(AUS / f"bild{i}.png", optimize=True)
    (AUS / "info.json").write_text(json.dumps(info(), ensure_ascii=False, indent=2), encoding="utf-8")
    (AUS / "ANLEITUNG.TXT").write_bytes(anleitung())
    for f in sorted(AUS.iterdir()):
        print(f.name, f.stat().st_size)


if __name__ == "__main__":
    main()
