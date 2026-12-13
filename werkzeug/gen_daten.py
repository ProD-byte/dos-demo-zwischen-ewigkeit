"""Erzeugt src/gen_env.h (Lautstaerke-Huellkurven, 50/s) aus dem Lied und daten/LIED.RAW (8 Bit, 22222 Hz).
Die Schrift src/gen_font.h stammt unveraendert aus der Demo Getting 8 Bit (VGA 8x16)."""
import subprocess, numpy as np, pathlib, sys
R = pathlib.Path(__file__).resolve().parent.parent
MP3 = sys.argv[1] if len(sys.argv) > 1 else "D:/Projekte/_temp/zen/lied.mp3"
def carr(name, data, per=24):
    s = f"static const unsigned char {name}[{len(data)}] = {{\n"
    for i in range(0, len(data), per):
        s += ",".join(str(b) for b in data[i:i+per]) + ",\n"
    return s + "};\n"
SR = 22050
raw = subprocess.run(["ffmpeg","-v","error","-i",MP3,"-ac","1","-ar",str(SR),"-f","f32le","-"],capture_output=True).stdout
a = np.frombuffer(raw, np.float32)
hop = SR//50; n = len(a)//hop
fr = a[:n*hop].reshape(n, hop)
spec = np.abs(np.fft.rfft(fr*np.hanning(hop), axis=1))
fq = np.fft.rfftfreq(hop, 1/SR)
def band(lo, hi):
    e = np.sqrt(spec[:, (fq>=lo)&(fq<hi)].sum(1)); e /= np.percentile(e, 99.5)
    return np.clip(e*255, 0, 255).astype(np.uint8)
bass = band(30, 160); mid = band(400, 3000); hoch = band(3000, 10000)
lvl = np.sqrt((fr**2).mean(1)); lvl = np.clip(lvl/np.percentile(lvl,99.5)*255,0,255).astype(np.uint8)
# Einsaetze (Onsets) fuer Blitze: positive Bass-Flanke
b = bass.astype(float); d = np.maximum(0, b - np.convolve(b, np.ones(8)/8, 'same'))
s = f"#define ENV_N {n}\n" + carr("env_bass", bass) + carr("env_mid", mid) + carr("env_hoch", hoch) + carr("env_lvl", lvl)
(R/"src/gen_env.h").write_text(s, encoding="ascii")
for i in range(0, n, 150):
    print(f"{i/50:6.0f}s lvl {lvl[i:i+150].mean():5.0f} bass {bass[i:i+150].mean():5.0f} mid {mid[i:i+150].mean():5.0f} hoch {hoch[i:i+150].mean():5.0f}")
# Tempo grob: Autokorrelation der Bass-Flanke
ac = np.correlate(d - d.mean(), d - d.mean(), 'full')[len(d)-1:]
lag = np.argmax(ac[20:75]) + 20
print("Takt-Abstand", lag/50, "s =", 60*50/lag, "BPM")
