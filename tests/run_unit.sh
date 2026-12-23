#!/bin/sh
# Runs the unit tests on PC. Build first with build_host.sh.
set -e
OUT=${OUT:-/tmp/sse-host}
T=$(cd "$(dirname "$0")" && pwd)
R=$(mktemp -d)
printf 'wait 1\n' > "$R/script.txt"
PYTHONPATH="$T:${BYML_PY:-}" python3 -c "
import smo_fake
open('$R/smo.bin', 'wb').write(smo_fake.make(345))
open('$R/smo_full.bin', 'wb').write(smo_fake.make(7, full_stickers=True))"
ZS_TOOL="$OUT/zs_tool" PYTHONPATH="$T" python3 "$T/game_fixtures.py" "$R"
PYTHONPATH="$T" python3 -c "import fake_romfs; fake_romfs.make('$R', '$OUT/zs_tool')"
HOST_ROOT="$R" HOST_SCRIPT="$R/script.txt" HOST_FONT=${HOST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf} \
  SDL_VIDEODRIVER=dummy UNIT_PY=python3 UNIT_TESTS="$T" "$OUT/unit"
PYTHONPATH="$T" python3 "$T/check_s3_unlock.py" "$R/s3_unlocked.bin"
PYTHONPATH="$T" python3 "$T/check_btd5.py" "$R/btd5_unlocked.save" "$R/btd5.save"
PYTHONPATH="$T" python3 "$T/btd5_ref.py"
PYTHONPATH="$T" python3 "$T/acnh_ref.py"
PYTHONPATH="$T" python3 "$T/check_acnh.py" "$R"
PYTHONPATH="$T" python3 "$T/hk_ref.py"
PYTHONPATH="$T" python3 "$T/check_hk.py" "$R"
PYTHONPATH="$T" python3 "$T/swish_ref.py"
PYTHONPATH="$T" python3 "$T/check_pkmn.py" "$R"
python3 "$T/check_nxs.py" "$OUT/nxs_tool" "$R/nxs"
"$OUT/note_fit" "${HOST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
rm -rf "$R"
