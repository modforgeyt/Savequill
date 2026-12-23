# Savequill

A save editor and backup manager for a Nintendo Switch running Atmosphère. Made by Modforge.

> **Don't take edited saves online.** Nintendo can ban your console for it, above all in Splatoon 2 and 3. Test offline or on emuMMC, and keep your backups. Savequill hasn't been tested on a real Switch yet.

![Main screen](docs/main.png)

## What it does

- **Back up and restore** any game's save, including games it has no editor for. Back up everything at once, keep save slots, and undo changes from each save's history.
- **Edit collectables by name** (money, items, unlocks) in Splatoon 2 and 3, Super Mario Odyssey, Mario Kart 8 Deluxe, Breath of the Wild, Tears of the Kingdom, Animal Crossing: New Horizons, Pokémon, Celeste, Hollow Knight, Hades and many more. Every save is backed up before anything is written.
- **Download saves** from NX_Saves, **send saves to a PC** by USB or Wi-Fi, and **check for updates** from this repo's releases (checked with SHA-256).
- A home screen in the style of the console's, touch controls, and menus in English, Spanish, French, German, Italian and Portuguese.

## Install

1. Copy `savequill.nro` from the [newest release](https://github.com/modforgeyt/Savequill/releases) to `sd:/switch/savequill/`.
2. Hold **R** while starting any game to open the Homebrew Menu with full memory, then start Savequill.
3. Close the game whose save you want to edit first.

**Splatoon 3:** the save is locked with a key inside the game. Savequill reads it from Splatoon 3 on your Switch, the way nxdumptool does, so you need your console's `prod.keys` in `/switch` on the SD card (make it once with Lockpick_RCM, and again after a system update). Then open Splatoon 3 and pick **Edit collectables**. The key is checked against the save's checksum before anything is changed. If reading the game fails, the message says which step failed, and an nxdumptool ExeFS dump of `main` on the SD card still works: Savequill finds it by itself.

## More

Every game's fields and sources, how to build it, the tests and the version history are in [docs/DETAILS.md](docs/DETAILS.md).

## License and credits

Savequill is made by Modforge.

This app is under the GNU General Public License v3 (`LICENSE`), because its Splatoon 2 code is a port of effective-spoon by 3096 and khang06, which is GPL-3.0.

- Splatoon 3 save format, key table finder and the item unlock method: Kalamar, MIT License, Copyright (c) 2026 The Kalamar contributors. The full license is in `docs/licenses/Kalamar-MIT.txt`.
- Reading the installed game: nxdumptool by DarkMatterCore (https://github.com/DarkMatterCore/nxdumptool), GPL-3.0-or-later. `source/nxdt_save.c` and `source/nxdt_save.h` are its system save reader (Copyright (c) 2019-2020 shchmue, 2020-2026 DarkMatterCore), with small changes noted at the top; `source/gameread.c` follows its key, ticket and NCA steps.
- Zelda save layouts, field hashes, limits and item names: Marc Robledo's savegame-editors, MIT License, Copyright (c) 2017-2023 Marc Robledo.
- Miitopia offsets: Brionjv's Miitopia Save Editor (Switch version), MIT License.
- Tomodachi Life: Living the Dream save layout: ltd-save-editor by alexislours and the TLModding web editor (AGPL-3.0). `source/ltd_lists.c` is generated from alexislours' item lists by `tools/gen_ltd_lists.py`, so that one file is under AGPL-3.0 (GPL-3.0 section 13 allows the two to be combined).
- Bloons TD 5 profile format and value names: btd5_nx's save tool by ChanseyIsTheBest, MIT License (`docs/licenses/btd5_nx-MIT.txt`). No code was copied. Checksum test vector: BloonsCrypt by hayleyxyz.
- Luigi's Mansion 2 HD save layout, checksum and names: TollyH's LM2_SaveEditor research (no license; no code was copied, the app is written from the documented facts). Super Mario Bros. Wonder coin keys: MemetendoYT's SMBW-SaveGame-Editor (no license; only two hash values are used). Hyrule Warriors: Definitive Edition offsets: the EdiZon config by borntohonk, loganavatar and WilHiteWarrior (only offsets and item names are used).
- Paper Mario: The Origami King record names: the EdiZon config by proendreeper. Super Smash Bros. Ultimate offsets: the EdiZon config by Teren and Marc Robledo's savegame-editors (MIT). Celeste element names: the EdiZon config by WerWolv. Only facts are used from the EdiZon configs, which have no license.
- Odyssey item names: EdiZon's configs. Mario Kart 8 Deluxe positions: EdiZon's save research.
- Undertale line numbers and item IDs: Cofeiini's UndertaleSaveEditor (GPL-3.0). Only the facts were used.
- Animal Crossing: New Horizons encryption, hashes, layouts and the DIY recipe list (`source/acnh_recipes.c`): NHSE by Kurt "kwsch" and contributors (GPL-3.0).
- Hollow Knight's PC save key: published by save editors such as bloodorca's hollow. Charm list: the Hollow Knight modding API docs.
- BC1 to BC7 texture decoding: bcdec by Sergii Kudlai, MIT License or public domain (the license is at the end of `source/bcdec.h`). Breath of the Wild picture paths, BNTX layout and Tegra unswizzling: public modding docs and tools (ZeldaMods wiki, tegra_swizzle, BNTX-Editor); only the facts were used.
- A Hat in Time value names: a-hat-in-time-save-editor by H-A-R-D-C-O-R-E (MIT). Bayonetta and Bayonetta 2 offsets: the EdiZon configs by madhatter; Bayonetta's also match thinktech2go's Bayo1-editor (GPL-3.0). Bravely Default II's file layout and money: turtle-insect's BravelyDefault2 editor (GPL-3.0). Only the facts were used.
- DARK SOULS: REMASTERED offsets: the EdiZon config by Jojo, modified by DNA. Disgaea 1 Complete: the EdiZon config by findonovan95. Donkey Kong Country: Tropical Freeze: the EdiZon config by kingofblues. Fire Emblem Warriors: the EdiZon config by CrisFTW and Brawl345 (`source/more_few.h` is generated from it). Kirby Star Allies: kirbysa.py by Ac_K in the EdiZon configs. FINAL FANTASY VII, X and XII layouts and checksums: turtle-insect's FF7, FF10 and FF12 editors (GPL-3.0). Only the facts were used. MD5 follows RFC 1321.
- New Super Mario Bros. U Deluxe: the EdiZon script by DNA. Puyo Puyo Tetris and Super Bomberman R: the EdiZon configs by Jojo. SUPER DRAGON BALL HEROES WORLD MISSION: the DragonBallHeroes script by KranK. The Lost Child: the EdiZon config by Teren. Futari de! Nyanko Daisensou: the EdiZon config by robin5968. WORLD OF FINAL FANTASY MAXIMA: turtle-insect's WOFF editor (GPL-3.0); facts only, no code was copied.
- Pokémon save format (SwishCrypto) and block keys: PKHeX by Kurt "kwsch" and contributors (GPL-3.0). Only the facts were used; the app's code is its own.
