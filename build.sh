#!/bin/bash
# Baut DEMO.EXE (DJGPP, CWSDPMI eingebaut) nach dist/ und die PC-Vorschau.
set -e
cd "$(dirname "$0")"
DJ=/d/Projekte/_werkzeuge/djgpp/djgpp
export PATH=$DJ/bin:$DJ/i586-pc-msdosdjgpp/bin:$PATH
mkdir -p dist
i586-pc-msdosdjgpp-gcc -O2 -march=i586 -ffast-math -Wall -Wno-unused-function -Wno-unused-const-variable \
    src/dosmain.c src/demo.c -o dist/demo_raw.exe -lm
i586-pc-msdosdjgpp-strip dist/demo_raw.exe
# CWSDPMI-Stub davor, damit keine CWSDPMI.EXE daneben liegen muss
(cd dist && exe2coff demo_raw.exe && cat /d/Projekte/_werkzeuge/cwsdpmi/bin/CWSDSTUB.EXE demo_raw > DEMO.EXE && rm -f demo_raw demo_raw.exe)
cp daten/LIED.RAW dist/LIED.RAW
python -c "open('dist/LIESMICH.TXT','wb').write(open('werkzeug/liesmich.txt','rb').read().replace(b'\r',b'').replace(b'\n',b'\r\n'))"

# PC-Vorschau (MinGW) fuer Szenenbilder und Cover
if [ ! -f werkzeug/pcshot.exe ] || [ src/demo.c -nt werkzeug/pcshot.exe ]; then
  PATH=/d/Projekte/_werkzeuge/msys64/ucrt64/bin:$PATH gcc -O2 -Isrc src/pcshot.c src/demo.c -lm -o werkzeug/pcshot.exe
  rm -rf shots/paket
fi
# DAVEBOX/: Front- und Rueckseite, Szenenbilder, info.json, ANLEITUNG.TXT fuer den Download in der Dave Box
[ "$1" = "-schnell" ] || python werkzeug/davebox_paket.py

[ "$1" = "-schnell" ] || (cd dist && rm -f ZWISCHEN.ZIP && python -c "
import zipfile, pathlib
z = zipfile.ZipFile('ZWISCHEN.ZIP', 'w', zipfile.ZIP_DEFLATED)
for f in ('DEMO.EXE', 'LIED.RAW', 'LIESMICH.TXT'):
    z.write(f, 'ZWISCHEN/' + f)
for f in sorted(pathlib.Path('DAVEBOX').iterdir()):
    z.write(f, 'ZWISCHEN/DAVEBOX/' + f.name)
")
ls -la dist
