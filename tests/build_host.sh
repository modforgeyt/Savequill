#!/bin/sh
# Builds the PC test version of the app (Linux, needs SDL2, SDL2_ttf, SDL2_gfx, SDL2_image dev packages).
set -e
cd "$(dirname "$0")"
OUT=${OUT:-/tmp/sse-host}
mkdir -p "$OUT"
LIB="../source/aes.c ../source/splat2.c ../source/splat3.c ../source/backup.c ../source/byml.c ../source/bymlview.c ../source/collect.c ../source/fields.c ../source/mk8.c ../source/smo.c ../source/fsutil.c ../source/gfx.c ../source/hexedit.c ../source/saves.c ../source/settings.c ../source/splat.c ../source/ui.c ../source/games.c ../source/gdsav.c ../source/miitopia.c ../source/ltd.c ../source/botw.c ../source/totk.c ../source/wonder.c ../source/lm2.c ../source/hwde.c ../source/pmok.c ../source/jsontext.c ../source/smash.c ../source/celeste.c ../source/undertale.c ../source/acnh.c ../source/hk.c ../source/pkmn.c ../source/sha256.c ../source/pictures.c ../source/layout.c ../source/skin.c ../source/art.c ../source/texdec.c ../source/acnh_recipes.c ../source/zelda_names.c ../source/ltd_lists.c ../source/s3items.c ../source/btd5.c ../source/sha1.c ../source/unzip.c ../source/nxsaves.c ../source/sdv.c ../source/jsongames.c ../source/etg_flags.c ../source/lgpe.c ../source/lgpe_items.c ../source/hades.c ../source/named.c ../source/more.c ../source/appdir.c ../source/zipw.c ../source/catalog.c ../source/home.c ../source/mask.c ../source/sound.c ../source/slots.c ../source/search.c ../source/transfer.c ../source/mtp.c ../source/web.c ../source/history.c ../source/favs.c ../source/health.c ../source/lang.c ../source/lang_table.c ../source/gameread.c ../source/es_tickets.c ../source/fat_ro.c ../source/nxdt_save.c plat_host.c"
FLAGS="-g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer -DCATALOG_OWNER=\"tester\" -DCATALOG_REPO=\"Savequill\" $(pkg-config --cflags sdl2)"
LIBS="$(pkg-config --libs SDL2_ttf SDL2_gfx SDL2_image sdl2) -lzstd -lz -lm"
cc $FLAGS -o "$OUT/savequill" ../source/main.c $LIB $LIBS
cc $FLAGS -o "$OUT/unit" unit.c $LIB $LIBS
cc $FLAGS -o "$OUT/s2_tool" s2_tool.c $LIB $LIBS
cc $FLAGS -o "$OUT/game_tool" game_tool.c $LIB $LIBS
cc $FLAGS -o "$OUT/s3_tool" s3_tool.c $LIB $LIBS
cc $FLAGS -o "$OUT/nxs_tool" nxs_tool.c ../source/nxsaves.c ../source/unzip.c ../source/sha1.c ../source/fsutil.c -lz
cc $FLAGS -o "$OUT/zs_tool" zs_tool.c -lzstd
cc $FLAGS -o "$OUT/byml_tool" byml_tool.c ../source/byml.c
cc $FLAGS -o "$OUT/note_fit" note_fit.c $LIB $LIBS
cc $FLAGS -fno-sanitize-recover=all -o "$OUT/fuzz" fuzz.c $LIB $LIBS
echo built "$OUT"
