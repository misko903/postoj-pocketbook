#!/bin/bash
# All the scripts one after another over the same storage, pictures as PNG in build/shots.
set -eu
cd "$(dirname "$0")/../.."
rm -rf "$STORAGE" build/shots && mkdir -p "$STORAGE" build/shots
export NACHBAU_AUSGABE=build/shots TZ=Europe/Bratislava ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1
for s in 1-list 2-article 3-offline; do
    [ "$s" = 3-offline ] && export SIM_OFFLINE=1
    NACHBAU_SKRIPT="tools/simulator/scripts/$s.txt" timeout 120 build/sim
done
python3 - <<'P'
import glob
from PIL import Image
for f in glob.glob("build/shots/*.pgm"):
    Image.open(f).save(f[:-3] + "png")
P
rm build/shots/*.pgm
find "$STORAGE" -type f | sed "s|$STORAGE||" | sort | head -40
tail -n 40 "$STORAGE/system/postoj/postoj.log"
