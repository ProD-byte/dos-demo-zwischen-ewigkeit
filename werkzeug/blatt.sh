#!/bin/bash
# blatt.sh name t1 t2 ... -> shots/name.png (2 Spalten, 2x vergroessert)
cd "$(dirname "$0")/.."
n=$1; shift
for t in "$@"; do timeout 10 ./werkzeug/pcshot.exe shots/_$t.bmp $t || echo "FEHLER bei $t"; done
python - "$n" "$@" <<'PY'
import sys
from PIL import Image, ImageDraw
n, ts = sys.argv[1], sys.argv[2:]
rows=(len(ts)+1)//2
B=Image.new('RGB',(640,rows*210),(40,40,40))
for i,t in enumerate(ts):
    im=Image.open(f'shots/_{t}.bmp').convert('RGB'); x,y=(i%2)*320,(i//2)*210
    B.paste(im,(x,y)); ImageDraw.Draw(B).text((x+2,y+200),f"t={t}",fill=(255,255,0))
B.resize((1280,rows*420),Image.NEAREST).save(f'shots/{n}.png')
PY
