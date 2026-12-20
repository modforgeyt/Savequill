#!/bin/sh
# Runs the PC build with a script of inputs. Usage: run_gui.sh script.txt OUTDIR
set -e
OUT=${OUT:-/tmp/sse-host}
R="$2"
rm -rf "$R" && mkdir -p "$R"
ZS_TOOL="$OUT/zs_tool" PYTHONPATH="$(dirname "$0"):${BYML_PY:-}" python3 "$(dirname "$0")/setup_saves.py" "$R"
# HOST_SETTINGS="key=value key=value" starts the app with those settings (for example game_menus=0).
if [ -n "${HOST_SETTINGS:-}" ]; then
  mkdir -p "$R/app"
  printf '%s\n' $HOST_SETTINGS > "$R/app/settings.ini"
fi
# HOST_OLD_DIR=1 starts with settings and a backup in the folder used before the rename;
# HOST_OLD_DIR=fail does the same, with a file in the way of the new folder so the move fails.
if [ -n "${HOST_OLD_DIR:-}" ]; then
  O="$R/switch-save-editor"
  mkdir -p "$O/backups/01003BC0000A0000/20260101-000000 Before saving changes" "$O/downloads"
  printf 'dark_theme=1\ngame_menus=0\nbackup_root=%s/backups\n' "$O" > "$O/settings.ini"
  printf 'backup' > "$O/backups/01003BC0000A0000/20260101-000000 Before saving changes/save.dat"
  printf 'NRO0' > "$O/switch-save-editor.nro"
  if [ "$HOST_OLD_DIR" = fail ]; then rm -rf "$R/app"; printf 'in the way' > "$R/app"; fi
fi
# HOST_FROM_PC=1 puts two zips in To Switch, as if a PC had sent them: a good save and a broken file.
if [ -n "${HOST_FROM_PC:-}" ]; then
  mkdir -p "$R/app/transfer/from-pc"
  python3 -I -c "
import os, sys, zipfile
d = sys.argv[1]
with zipfile.ZipFile(os.path.join(d, 'From my PC.zip'), 'w') as z:
    z.writestr('save.dat', bytes(range(256)) * 4)
open(os.path.join(d, 'broken.zip'), 'wb').write(b'not a zip at all')
os.utime(os.path.join(d, 'broken.zip'), (1500000000, 1500000000))" "$R/app/transfer/from-pc"
fi
# HOST_APPS=good|badsha|installed puts a test list of apps (and their release files) on the fake network.
if [ -n "${HOST_APPS:-}" ]; then python3 -I "$(dirname "$0")/apps_fixture.py" "$R" "$HOST_APPS"; fi
# HOST_RELEASE=new|old|nodigest|wrongver puts a GitHub release of Savequill on the fake network.
if [ -n "${HOST_RELEASE:-}" ]; then python3 -I "$(dirname "$0")/release_fixture.py" "$R" "$HOST_RELEASE"; fi
HOST_ROOT="$R" HOST_SCRIPT="$1" HOST_FONT=${HOST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf} \
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy} "$OUT/savequill"
echo "exit $?"
