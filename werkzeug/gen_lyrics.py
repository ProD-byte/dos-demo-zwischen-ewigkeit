"""Liest die Untertitel des Musikvideos (text.ass, Zeiten passend zum Lied) und schreibt src/gen_lyrics.h (CP437).
Stil 0 = Untertitel unten, 1 = einzelnes Wort gross (Bridge), 2 = mittelgross in der Mitte."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parent.parent
ASS = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "D:/Projekte/ZwischenEwigkeit_webgl/text.ass")
GROSS = {"Du.", "Ich.", "Wir.", "Materie.", "Erinnerung.", "Bewusstsein."}
MITTEL = ("Alles ", "Kein ", "Vielleicht", "wieder", "Unendlichkeit")
def zeit(s):
    h, m, x = s.split(":"); return round((int(h) * 3600 + int(m) * 60 + float(x)) * 100)
def cp437(s):
    s = s.replace("…", "...").replace("·", "\u00b7").strip()
    return "".join(c if ord(c) < 128 else "\\%03o" % c.encode("cp437")[0] for c in s).replace('"', '\\"')
out = ["/* erzeugt von werkzeug/gen_lyrics.py aus den Untertiteln des Musikvideos */",
       "typedef struct { short a, b; unsigned char stil; const char *s; } Zeile;", "static const Zeile zeilen[] = {"]
roh = []
for z in ASS.read_text(encoding="utf-8").splitlines():
    if not z.startswith("Dialogue:"):
        continue
    f = z.split(",", 9)
    if f[3] != "Text":
        continue
    text = re.sub(r"\{[^}]*\}", "", f[9]).strip()
    a, b = zeit(f[1]), zeit(f[2])
    t = text.replace("…", "...").strip()
    stil = 1 if t in GROSS else 2 if t.startswith(MITTEL) else 0
    roh.append((a, b, stil, text))
for a, b, stil, text in roh:
    out.append(f'  {{{a},{b},{stil},"{cp437(text)}"}},')
    print(f"{a/100:7.2f}-{b/100:7.2f} {stil} {text}")
out.append("};\n#define NZEILEN (int)(sizeof zeilen / sizeof zeilen[0])\n")
(R / "src/gen_lyrics.h").write_text("\n".join(out), encoding="ascii")
