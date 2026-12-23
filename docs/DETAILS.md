# Savequill: full details

The short version is in the README. This page has every game's fields, sources, the build steps, the tests and the version history.

Made by Modforge.

A homebrew app for a Switch running Atmosphère. It lists your games' saves, backs them up to the SD card, lets you change coins, items and other collectables by name in Splatoon 2, Splatoon 3, Super Mario Odyssey, Mario Kart 8 Deluxe, Breath of the Wild, Tears of the Kingdom, Miitopia, Tomodachi Life: Living the Dream, Bloons TD 5, Luigi's Mansion 2 HD, Super Mario Bros. Wonder, Hyrule Warriors: Definitive Edition, Paper Mario: The Origami King, Super Smash Bros. Ultimate and Celeste, lets you edit bytes or values in any file (`save.dat` by default), writes changes back safely, restores backups, and can download other players' saves from the NX_Saves collection. It has a Switch-style screen with a light and dark theme, and works with the touch screen or a controller.

> **Warning: don't take edited saves online.** Nintendo checks saves when you go online, above all in Splatoon 2 and Splatoon 3. Using an edited or swapped save online can get your console banned. Test on emuMMC with the console offline (airplane mode). Keep your backups.
>
> **None of the editors has been tried on a real Switch yet.** They were checked against made-up saves in the real layouts, for the two Zelda games against the sample saves that come with Marc Robledo's editors, and for Hyrule Warriors DE, Origami King, Smash and Celeste against real saves from NX_Saves (edited on a PC and checked byte by byte, not loaded in the game). The Splatoon 3 editor was checked with a made-up key table, because the real one is only in the game. Every editor backs up the whole save before it writes.

| Main screen | Settings (light theme) |
|---|---|
| ![Main screen](main.png) | ![Settings](settings-light.png) |
| **Hex editor** | **Splatoon 2 save info** |
| ![Hex editor](hex-editor.png) | ![Splatoon 2 info](splatoon2-info.png) |
| **Odyssey collectables** | **Odyssey outfits after Unlock all** |
| ![Odyssey collectables](odyssey-collectables.png) | ![Odyssey outfits](odyssey-outfits.png) |
| **Mario Kart 8 Deluxe stats** | **Splatoon 2 editor** |
| ![Mario Kart 8 Deluxe stats](mk8-stats.png) | ![Splatoon 2 editor](splatoon2-editor.png) |
| **Breath of the Wild items after Max all** | **Tears of the Kingdom stats** |
| ![Breath of the Wild items](botw-items.png) | ![Tears of the Kingdom stats](totk-stats.png) |
| **Miitopia outing tickets** | **Splatoon 3 Side Order after Max all** |
| ![Miitopia outing tickets](miitopia-tickets.png) | ![Splatoon 3 editor](splatoon3-editor.png) |
| **Download a save** | **Restore a backup** |
| ![Download a save](download-list.png) | ![Restore a backup](restore-backup.png) |

These screenshots come from the PC test build with test saves. All artwork in the app is drawn by the app itself. On the Switch, text uses the console's own system font, loaded at runtime. Screenshots of every menu in 0.15.0 are in `docs/screens/0.15.0`, with one overview picture per group (`overview-*.png`); test builds 0.16.0 to 1.2.0 and release 1.0.0 add no new screenshots here.

## What it does

- **Home screen**: the app opens on a home screen of its own. Its layout follows the console's home screen, but every picture, colour, sound and name on it is Savequill's own, drawn or made by the app (no Nintendo artwork, sounds or names). Since 0.21.0 the pictures are drawn with smooth edges and soft shadows, the selection ring glides from tile to tile and gives a little nudge at the end of a row, and moving, choosing and going back each make a short sound.
  - **Top left**: a picture for each user with saves (their own profile picture, or a letter in a circle), and a two-person circle for **every user**. Pick one to show only that user's games. Console-wide saves are shown for everyone.
  - **Top right**: the clock (12 or 24-hour, see Settings), the Wi-Fi signal (crossed out when offline, or "wired") and the battery, with a bolt while charging.
  - **Game row**: every game with a save, with its real icon read from the console and a quill badge on games with an editor. **A** opens the game's page. **X** starts the game (it asks first, and Savequill closes). **Y** searches (see **Search**). Starting a game only works when Savequill runs with full access (hold R while starting a game); in Album mode the option is hidden.
  - **Round buttons**:

    | Button | What it does |
    |---|---|
    | Apps | More homebrew from the maker of Savequill, read from a list in the maker's GitHub repository. Each download must be a release `.nro` from that one account and match the SHA-256 in the list before it is installed into `sd:/switch/<app>/`. It asks before it replaces a copy that's already there, and keeps the old copy until the new one is in place and checked. Until the list exists, it says "Nothing here yet". |
    | Downloads | Download saves from NX_Saves, as before. |
    | Album | Every backup of the games shown, newest first, with **Restore** and **Delete**. |
    | Editor | The list of saves with Saves, Backup only, Download saves, Settings and About, as before. **B** goes back to the home screen. |
    | Share | Copies one game's save into a zip file in `sd:/switch/savequill/shared`, named after the game, user and time. The zip is read back and checked before it gets its name. Nothing is sent anywhere. |
    | Settings | The app's settings, and About. |
    | Tools | Back up everything, Check save health and Check for updates (see **Tools**). |
    | Close | Closes Savequill (**+** does too). |

  - **Touch**: tap a user, a tile or a button, and drag the game row sideways to scroll.
- **Backup only**: games with no named editor yet are in their own list in the sidebar, so **Saves** shows only games you can edit. Their pages still have backups, restore, the hex editor and downloads.
- **Saves**: every game save for every user, with the game's icon and name (read from the console; a letter tile if a game has none, for example when it was deleted and its icon isn't cached), and console-wide saves (like Animal Crossing's island) as "Console (every user)".
- **Search**: press **Y** on the home screen or the saves list and type part of a game's name. Case, accents and punctuation don't matter, so "pokemon" finds Pokémon and "zelda totk" isn't needed: "tears" is enough. One match opens straight away; more show a short list to pick from.
- **Save page**: Edit collectables (every game in the table below), **Restore a backup**, Edit save.dat, Pick a file, Back up now, **Save slots**, **Download a save** and **Send to PC**. For Splatoon 2 there's also **Save info**.
- **Hex editor**:

  | Button | Touch | Action |
  |---|---|---|
  | **A** | Tap a byte, then tap it again | Edit a byte (hex) |
  | **X** | Tap the hint | Edit a 32-bit value (decimal, can be negative) |
  | **Y** | Tap the hint | Go to an offset |
  | **ZL** | Tap the hint | Switch between hex view and value view (u32, s32, float) |
  | **−** | Tap the hint | Fix a CRC32 stored at offset 0 (the Super Mario Odyssey layout) |
  | **+** | Tap the hint | Save |
  | **B** | Tap the hint | Back (asks first if there are unsaved changes) |
  | D-pad, L, R | Drag up and down | Move, page or scroll |

- **Safe writes**: before the first write it backs up the whole save. It only writes the bytes you changed, never changes the file's size (except Splatoon 3, see below), and commits in chunks that fit the save's journal. If saving fails, the part that wasn't committed is thrown away and the backup is still there.
- **Save slots**: keep up to 10 named copies of one game's save for one user, and swap between them, for example one before a boss and one after. Pick an empty slot to save the current save there with a name. Pick a filled one to load it, save over it, rename it or delete it. Loading a slot backs up the current save first, like a restore, so nothing is lost. Slots are kept in a `slots` folder next to the backups, and the backup cleanup never touches them.
- **Send to PC**: copy a save to a computer, or bring one back, by cable or Wi-Fi. Each time you connect, a zip of this save is made in `sd:/switch/savequill/transfer/to-pc` for the PC to take.
  - **Connect by USB cable**: the Switch shows up in File Explorer like a phone (MTP), named Savequill, with two folders. **From Switch** has the save zips; copy them off. **To Switch** is where you drop a save zip from the PC. Needs system version 5.0 or later. Close other apps that use the USB port (like a USB file manager) first.
  - **Connect by Wi-Fi**: the screen shows an address like `http://192.168.1.20:8080` and a 6-digit code. Open the address in a web browser on a PC on the same network and type the code. The page lists the zips to download and has a button to send a zip to the Switch.
  - **Put in a save from the PC**: pick a zip that came from the PC, then **Put it in this game** or **Delete it**. It's checked the same way as a downloaded save, and your current save is backed up first, so it can be undone with **Restore a backup**.
  - Safety: nothing listens until you pick a way to connect, and it all stops when you press **B** or leave the screen. Wi-Fi only answers computers on your own local network, needs the code shown on the screen (a new one each time), stops by itself after 5 wrong codes, and checks the address the browser asked for so other websites can't reach it. The PC can only read the From Switch folder and only add zips to the To Switch folder: it can't see or change anything else on the SD card. The Switch stays awake while a screen is open.
- **Edit history**: on every save page. It lists each change made to that save with Savequill (edits, restores, saves put in from a download or the PC, slots loaded), newest first, with the date. Pick one to undo it: the backup made just before that change is put back, so anything changed after it is undone too. The current save is backed up first, so an undo can be undone. A change made with backups turned off can't be undone. The list is kept in `history.txt` in that game's backup folder (the last 100 changes).
- **Favourites**: **Add to favourites** on a save page puts that game first on the home screen, with a star on its tile, and first in the list of saves. Kept in `sd:/switch/savequill/favourites.txt`.
- **Restore a backup**: second on every save page, for when an edited or downloaded save breaks the game. It lists every backup with its date and why it was made (for example "Before saving changes" or "Before putting in a downloaded save"). Pick one and press **Restore**. The current save is backed up first, so a restore can be undone. Old backups are never overwritten, and the oldest one (the save from before your first change) is never deleted by the cleanup.
- **Touch**: everything works by touch. Tap rows, buttons and the button hints at the bottom, and drag to scroll. Text and numbers are typed on the Switch keyboard.

## Tools

On the home screen (the wrench) and at the bottom of the list's sidebar.

- **Back up everything**: makes a backup of every save on the Switch, one after another, with a progress bar. **B** stops it between saves. Before each one it checks that the SD card has room for that save plus 8 MB, and stops cleanly if it hasn't, so it never leaves a half-made backup (a backup that fails part way is deleted anyway). At the end it says how many were backed up and which couldn't be (a game that is running can't be).
- **Check save health**: opens every save read-only and reads every file to its end, so a save the console can no longer read shows up. For games with an editor it also opens each file the editor reads, the same way the editor does (sizes, markers, checksums, decryption). Problems are listed first: **Needs a look** means a file can't be read; **Editor can't open it** means a file can be read but the editor doesn't accept it, which can be damage or just a game version the editor doesn't know yet. Nothing is changed.
- **Check for updates**: asks GitHub for the newest release of Savequill. When the release has a newer version, it says so and asks; nothing is downloaded until you press **Update**. The release's `savequill.nro` must come from this app's own repository on GitHub (the account it was built with), must have a SHA-256 from GitHub, and must match that SHA-256, be an `.nro` and carry the version it was released as. The new copy replaces the one you started (or `sd:/switch/savequill/savequill.nro`), and the old one stays until the new one is in place and checked. Close and open Savequill again to use it. With **Check for updates** set to **When it starts** (the default), it also looks once a day when the app opens, only when the console is online, and says nothing unless there is an update. Turn it off in Settings. A build without a GitHub account (`make` with no `CATALOG_OWNER`) never checks.

## Languages

**Language** in Settings: Like the console (the default), English, Español, Français, Deutsch, Italiano or Português (Brasil). The menus, buttons, button hints, settings and the common questions are translated (about 170 phrases); longer messages, item names and game names stay in English. Each translation keeps the same `%` codes as the English, which the unit tests check.

## Item pictures and item pages

The app ships no game art. When you open **Edit collectables**, it reads the item pictures from the game you have installed, on the console itself:

- **Where it looks**: the game's own data, wherever it's installed: SD card, internal storage (NAND) or game card, with the update applied when the system allows it. If that can't be opened, it finds the installed game through the system's content list on the SD card, then NAND, then the game card (base game only).
- **What it reads**: only the game's `UI` and `Layout` folders, with Yaz0, SARC, zstd (with TOTK's dictionaries) and BNTX textures in BC1 to BC5, BC7, RGBA8 and a few other formats. Files that are damaged, too big or in other formats are skipped, and the app has hard limits on sizes and counts so a bad file can't use up memory.
- **Which games**: Breath of the Wild (its item pictures are at known paths). Tears of the Kingdom's formats are supported, but where its item pictures are stored is not published, so it's matched by item name and may find few or none. Other games' pictures are in formats or places the app can't read yet.
- **Fallbacks**: if the game has no picture for an item, a PNG named after the item in `sd:/switch/savequill/pictures/<title id>/` is used, then a letter tile.
- **Item pages** (setting): **Like the game's menu** shows each game's pages in its own shape (an inventory grid for Breath of the Wild and Tears of the Kingdom items, round charms for Hollow Knight, cards for outfits and characters, slots for Paper Mario items), and plain lists where the game uses lists (rupees, hearts, money). **Always a list** turns the grids off. **Y** switches one page between grid and list.

## Game menus

With **Game menus** set to **Like the game** (the default), each game's editor takes on that game's own colours, title bar, background and selection style, and moves between pages the way the game's menu does:

| Game | How it looks and moves |
|---|---|
| Super Mario Odyssey | Navy pages with a red title band. The page name sits in the middle with its neighbours to the sides and dots under it; **L**/**R**, left and right at a page's edge, or the big yellow arrows at the screen's sides turn the page, like the game's pause menu. |
| Breath of the Wild, Tears of the Kingdom, Hyrule Warriors DE | Dark Sheikah-style pages with thin lines, diamonds by the title and corner brackets on the picked item. **L**/**R** turn pages. |
| Splatoon 2 and 3 | Slanted tabs and title band, ink splats at the edges, slanted selection. Splatoon 2 is pink and green, Splatoon 3 yellow and purple. |
| Mario Kart 8 Deluxe, Smash Ultimate | Slanted tabs on a striped background (Smash has its red stage rays). |
| Animal Crossing: New Horizons | A phone screen with a clock and round app buttons, on a cream polka-dot background. Each app opens its page. |
| Undertale | Black boxes with white borders and a red heart beside the picked row; plain menus, like the game. |
| Celeste | A starry night with the mountain behind. |
| Hollow Knight | Dark, with corner brackets and the round charm grid. |
| Paper Mario, Pokémon, Miitopia, Tomodachi Life, Bloons TD 5, Wonder, Luigi's Mansion | Each in its own colours, with a big page panel or pill tabs. |

In tab menus, **−** is **Unlock everything** (every page at once), **+** saves and **B** leaves the editor (asking first if there are unsaved changes). **ZL**/**ZR** scroll long pages. Tabs can also be tapped.

These menus are modelled on each game's layout, navigation and colours. They are not exact copies: the app draws every shape itself and uses no game art, fonts or sounds, and on the Switch text uses the console's own system font. **Simple** in Settings turns the looks and tabs off and goes back to the plain menu of lists.

## Collectable editors

Open a save, then **Edit collectables**. Each value has its own row. **A** (or a tap) changes a number or turns an item on or off, **X** sets every value on the page at once (Unlock all, Max or Turn all on), **+** saves, and **B** goes back. Every game's list of pages starts with **Unlock all**, which does the same as **X** on every page of that game at once. Nothing is written until you save. Saving always backs up the whole save first (even if the backup setting is off), writes only the changed bytes and fixes the checksum for you. If a save has more than one slot file, you pick the slot first.

| Game | What you can change |
|---|---|
| Super Mario Odyssey (`File0.bin`, `File1.bin` and so on) | **Coins** (0 to 9999). **Outfits** (42), **Caps** (40), **Stickers** (17) and **Souvenirs** (26), each on or off, with Unlock all. **All values**: every other value in the save by name, such as Power Moons (`ShineData`, each with `IsGot`), captures (`HackDictionary`), total coins, achievements and settings. Numbers and on/off values can be changed. Text can't, because wrong text can stop the game loading the save. |
| Mario Kart 8 Deluxe (`userdata.dat`) | **Coins and driving stats**: coins, drifts, mini-turbos, super mini-turbos, ultra mini-turbos and jump boosts (0 to 99999). **Local wireless results**: 22 win and race counts (0 to 9999). |
| Splatoon 2 (`save.dat`, save version 8, game update 4.3.1 or later) | **Money** (0 to 9,999,999), **Super Sea Snails** (0 to 999), **Level** (1 to 99). **Ability chunks**: all 14 kinds by name, from Ink Saver (Main) to Main Power Up (0 to 999; one you already have can't go below 1, and a new one goes in the next free slot). **Food and drink tickets**: the 6 food tickets and a drink ticket for each of the 14 abilities (0 to 99, same rules). The chunk and ticket lists were checked on a real save from NX_Saves (`{ability, amount}` and `{kind, ability, amount}`, empty slots as -1). The ability names follow the game's internal order, which Splatoon 3 keeps; this order isn't published for Splatoon 2, so please report it if a name looks wrong in the game. **Hero Mode**: Power Eggs (0 to 9999) and Sardinium (0 to 99), at the place wiki.oatmealdome.me/Save documents. That place read 0 in the one real sample save, so it isn't confirmed on a save with eggs; compare the numbers with the game before saving. Weapons, gear and ranks aren't edited: wrong gear or weapon numbers can reset the save, and ranks change who you play with online. The app decrypts the save, checks its signature, and after your changes encrypts and signs it again, then decrypts its own result once more to check it before writing. |
| Splatoon 3 (`save.dat`, game versions that Kalamar's save tool knows: 11.2.0, 11.3.0 and 12.0.1, and likely others) | **Money** (0 to 9,999,999), **Super Sea Snails** (0 to 999), **Level** (1 to 999). **Side Order**: **Prlz** (0 to 9999) and **Locker Keys** (0 to 99). These limits are the ones Flexlion's editor uses. **Unlock items**: every weapon, hat, top, shoes, banner, title word and emote the game has that the save doesn't have yet (needs the game's item lists, see below). The first time, the app needs one file from your own copy of the game (see below). It decrypts the save, checks its checksum, and after your changes encrypts it again with a new seed, then decrypts its own result once more to check it before writing. |
| Breath of the Wild (`game_data.sav` in each slot folder, Switch versions that Marc Robledo's editor knows) | **Rupees** and **Mons** (0 to 999,999), **Heart containers** (1 to 30), **Stamina** in fifths of a wheel (5 to 15), uses left for **Urbosa's Fury**, **Daruk's Protection** and **Revali's Gale** (0 to 99), **Master Cycle Zero** on or off (if the save has the DLC value). **Items**: the count of every material, food item and arrow type you have (1 to 999), Korok Seeds (up to 900) and Spirit Orbs (up to 120). **Add materials, food and arrows**: any of these you don't have yet, into a free slot of the pouch. |
| Tears of the Kingdom (`progress.sav` in each slot folder) | **Rupees** (0 to 999,999), **Heart containers** (1 to 40), **Stamina** in fifths of a wheel (5 to 15), **Zonai battery cells** (3 to 48), **Pony Points** (0 to 999,999). The count of each **material**, **food item**, **arrow**, **Zonai device** and **key item that has a count** you have (1 to 999; Zonaite, Large Zonaite, Crystallized Charges and Poes up to 999,999, Korok Seeds up to 1000, Travel Medallions up to 3). **Add materials**, **Add arrows** and **Add Zonai devices**: any you don't have yet, into a free slot of the pouch. |
| Miitopia (`main.sav`) | **Gold** (0 to 999,999), **HP Bananas**, **MP Candy** and **Game tickets** (0 to 999), tickets for each of the 15 **outings** (0 to 255), all 196 **grubs** (0 to 99 each), and **Every job**, **Every amiibo outfit**, **Every sprinkle** and **Every inn option** unlocked. |
| Tomodachi Life: Living the Dream (`Player.sav`) | **Money**, in cents as the game stores it (12345 means 123.45; up to 99,999,999). Every **food**, **treasure**, **clothing item**, **clothing set** and **interior** in the game, owned or not, with its count where it has one. |
| Luigi's Mansion 2 HD (`profile1.txt` to `profile3.txt`) | **Treasure** (0 to 999,999), **Poltergust** and **Dark-Light** level (1 to 3), **Super Poltergust**. **Missions**: each of the 34 missions cleared, unlocked and gold rank. **Gems**: all 65, by mansion, in the vault's order. **Evershade ghosts**: how many of each of the 27 you've caught (0 to 99). **Tower ghosts**: each of the 45 caught. **Tower modes**: endless floors for each of the 4 modes and the random tower. Both checksums are fixed when saving. |
| Super Mario Bros. Wonder (`game_data.sav`) | **Coins** (0 to 99) and **Flower coins** (0 to 999). |
| Hyrule Warriors: Definitive Edition (`zmha.bin`) | **Rupees** (0 to 9,999,999). **Materials**: all 102 bronze, silver and gold (0 to 999 each). **Food**: all 114 (0 to 99). **Gratitude crystals**: all 15 (0 to 99). **Characters**: unlock each of 29 (turn on only). **Character levels** (1 to 255, not part of Unlock all). |
| Paper Mario: The Origami King (`data00.bin` to `data02.bin`) | **Mario**: Coins (0 to 999,999), HP and Max HP (1 to 999; HP can't go above Max HP), Confetti and Confetti bag size (0 to 9,999,999). **Items**: the count of every item in the bag (1 to 99). **Weapon and boot wear**: lower it to make a hammer or boots like new (not part of Unlock all). **Bibliofolds**: give Mario the Earth, Water, Fire and Ice books. **Records**: 21 counters like Toad points, battles won and game overs (not part of Unlock all). The CRC-32 at the end of the file is fixed when saving. |
| Super Smash Bros. Ultimate (`system_data.bin`) | **Gold**, **Spirit points** (0 to 9,999,999), **Skill points** (0 to 9999), **Tickets** (0 to 99), **Hammers** (0 to 9). **Support items and snacks**: the 12 World of Light support items (0 to 99) and Snacks S, M and L (0 to 999). |
| Celeste (`0.celeste` to `9.celeste`) | **Stats**: deaths, strawberries, golden strawberries, jumps, wall jumps and dashes as shown on the file screen (0 to 99,999,999, not part of Unlock all). **Assist and Cheat Mode**: Cheat Mode (opens every chapter, part of Unlock all), Assist Mode, Invincible, Infinite stamina and Game speed (5 to 10). **Crystal hearts and cassettes**: the cassette and the A, B and C-side hearts of chapters 1 to 7 and Core, each on or off (checked on the finished NX_Saves save, which has all 8 cassettes and 24 hearts). |
| Bloons TD 5 (any file in the save in Ninja Kiwi's DGDATA format, such as `Profile.save`) | **Monkey Money** (0 to 9,999,999), **Tokens** (0 to 99,999), **Rank** (1 to 999), **Rank experience**, **Mastery levels unlocked** (0 to 5) and **Mastery mode** on or off. **Tower experience** for every tower in the save (up to 1,000,000). **Unlocks**: all towers, all upgrade paths, all tier 4 upgrades, sandbox mode and fast track. |
| Undertale (`file0`, and its copies `file8` and `file9`) | **Stats**: LV (1 to 20), Max HP and HP (1 to 99), EXP (0 to 99,999), Gold (0 to 9999), AT and DF without gear, and fun (1 to 100, not part of Unlock all). **Items**: each of the 8 inventory slots, picked from the game's item list. **Weapon and armor**, picked by name. **Dimensional Box A and B**: every slot. **Kills**: this area, total, and each area (0 to 9999, not part of Unlock all). |
| Animal Crossing: New Horizons (each player's `personal.dat`, game 1.0 to 3.0.3, Happy Home Paradise included) | For each player: **Bells in the wallet** (0 to 99,999), **Bells in the bank** (0 to 999,999,999), **Nook Miles** (0 to 9,999,999), Nook Miles earned (not part of Unlock all), and **DIY recipes**: all 924 the game has, each on or off (construction kits are left out, because they're story items). The island (`main.dat`) isn't changed. |
| Hollow Knight (`user1.dat` to `user4.dat`, both the plain and the encrypted PC kind) | **Knight**: Geo (0 to 999,999), Masks (5 to 9), Soul vessels (0 to 3), Charm notches (3 to 11), Nail upgrades (0 to 4); Essence, Pale Ore, Simple Keys, Rancid Eggs and the four relic types (not part of Unlock all). **Spells and abilities**: each spell's level by name, and 15 abilities such as Mothwing Cloak, Mantis Claw, Crystal Heart, Dream Nail and the King's Brand (the three nail arts are one switch). **Charms**: all 40, owned or not. |
| Pokémon Sword and Shield, Scarlet and Violet, Legends: Arceus (`main`) | **Sword and Shield**: Money (0 to 9,999,999), Battle Points (0 to 9999), Watts (0 to 9,999,999). **Scarlet and Violet**: Money (0 to 9,999,999), League Points (0 to 9,999,999) and Blueberry Points (0 to 999,999, if the save has The Indigo Disk), both not part of Unlock all. **Legends: Arceus**: Money (0 to 9,999,999). Pokémon and items aren't edited: use PKHeX for those. |
| Pokémon: Let's Go, Pikachu! and Let's Go, Eevee! (`savedata.bin`) | **Money** (0 to 9,999,999). **Every bag pocket**: Medicine, TMs, Candies, Power-ups, Poké Balls, Battle items and Items, each with the count of every item you have (1 to 999; TMs, Mega Stones and key items are one each) and **Add every missing item** (TMs and Mega Stones at one, the rest at 999; key items are left out, because the story gives them). All 21 block checksums are fixed when saving. |
| Stardew Valley (the farm file, such as `Farm_123456789`) | **Money and stats**: gold (0 to 99,999,999), total earned, Qi coins, Qi gems, Golden Walnuts (0 to 130), max health and energy (1 to 999), deepest mine level. **Skills**: Farming, Fishing, Foraging, Mining, Combat and Luck (0 to 10); the experience is set to match the level. |
| Cuphead (`cuphead_player_data_v1_slot_0.sav` to `_2.sav`) | **Coins** for each player (0 to 99), **Expert difficulty**, the black and white and the 2-strip color filters. **Weapons, supers and charms**: every base-game one, for each player. |
| Enter the Gungeon (`SlotA.save` to `SlotD.save`) | **Hegemony Credits** (0 to 99,999). **Unlocks**: every flag a 100% save has (NPCs, shops, bosses, guns). |
| Slay the Spire (`STSDataVagabond`, `STSDataTheSilent`, `STSDataDefect`, `STSDataWatcher`) | For each character: **highest Ascension unlocked** (0 to 20), last Ascension, wins, losses, streaks, high score, highest floor, kills, floors climbed and play time. |
| Hades (`Profile1.sav` to `Profile4.sav`, and the mid-run `_Temp` copies) | **Darkness**, **Gemstones**, **Chthonic Keys**, **Nectar**, **Titan Blood**, **Diamonds** and **Ambrosia** (0 to 9,999,999). The game data is unpacked, changed, packed again and the checksum fixed. |
| Moonlighter (`gameslot`) | **Will's gold** in each game slot (0 to 99,999,999). |
| Cadence of Hyrule (`savedata.xml`) | **Rupees** and **Diamonds** (0 to 9999). |
| Risk of Rain 2 (`UserProfile`) | **Lunar Coins** (0 to 999,999,999). |
| Chocobo's Mystery Dungeon EVERY BUDDY! (`000000` and the other slot files) | **Gil** (Cid's, 0 to 999,999). |
| BLEED (`bleed_NNN.dat`) | **Money** (0 to 9,999,999). |
| Horizon Chase 2 (`PlayerSaveData_0`) | **Blue coins** and **Credits** (0 to 9,999,999). |
| Table Top Racing: World Tour - Nitro Edition (`Table Top Racing Save Data`) | **Coins** (0 to 9,999,999). |
| Shovel Knight: Treasure Trove (`saveData.bin`) | **Gold** of each save in use (1 to 999,999). Saves with no gold are left alone, and gold can't go to 0, which would make the save read as empty. |
| Demon's Tier+ (`savedata.sav`) | **Dragon coins** (0 to 999,999,999), **Keys**, **Silver keys**, **Master keys**, **Healing potions**, **Potions** and **Magical ropes** (0 to 99). |
| Yooka-Laylee (`slot0.dat` and the other slots) | **Pagies to spend** (0 to 145). |
| Super Monkey Ball Banana Mania (`user_param`) | **Points** for the Point Shop (0 to 9,999,999). |
| Duck Game (each profile's `.pro` file) | **Tickets** (0 to 9999). |
| KAMEN RIDER climaX scramble (`SAVEDATA_CLIMAX_FIGHTERS`) | **Nurture points**, one value set for every fighter (0 to 99,999). |

Things to know:

- **Odyssey item names** come from EdiZon's Odyssey config. Names already in your save that aren't on that list are shown too, so they can be seen or removed. Item lists have a fixed number of slots. If a list is full, the app says how many items didn't fit. The "Mario Cook" cap is left out, because its in-game name couldn't be confirmed.
- **Mario Kart 8 Deluxe positions** come from EdiZon's 2018 research, and a game update may have moved them. The app asks you to check that Coins matches the coin count the game shows before it saves. If it doesn't match, go back without saving. Online ratings and online stats are left out on purpose, because they affect other players.
- **Splatoon 2**: the editor shows a ban warning first and asks you to compare Money and Level with the game before saving. If the save doesn't decrypt with a matching signature, nothing opens and nothing is written. Gear, weapons and ranks are left out, because their layout isn't checked well enough. Ability chunks show as "Chunk type N", because no public list maps the numbers to ability names. The hex editor stays view only for Splatoon 2, because raw byte edits break the signature.
- **Splatoon 3 reads its save key from your game, once.** The save is locked with a key table that's inside the game's program, so the app doesn't include it. The Switch only lets its own loader open a game's program (an app asking gets error 0x615, 2021-0003), so the app reads it from an nxdumptool dump instead. It keeps the key only if it opens your save with a matching checksum, so a wrong table can't be used. It's kept as `splatoon3/key_table.bin` (132 bytes) and only read again when it stops working, for example after a game update.
  1. **From an nxdumptool dump (the usual way):** in nxdumptool (https://github.com/DarkMatterCore/nxdumptool), pick Splatoon 3, then **nca / nca fs dump options**, **dump update** (or **dump base application** if the game has no update), **Program #0**, **FS section #1: ExeFS**, and **start nca fs section dump**, with the output on the SD card. Then open **Edit collectables**. The app looks for files named `main` in any top-level SD card folder whose name has `nxdt` or `nxdump` in it (also inside `/switch`), up to 8 folders deep, newest first, and in `sdmc:/switch/savequill/splatoon3/`. Each one is tried against the save until one opens it. If the app says there isn't enough memory, start it by holding **R** while opening a game.
  2. **From the running game (fallback, untested on a real Switch):** start Splatoon 3, press Home, open Savequill from the Album, and choose Splatoon 3, then **Edit collectables**. The app reads the key from the game's memory (it only reads; the game isn't changed). Then close the game (Home, then X) and open **Edit collectables** again. Turn off Splatoon 3 mods first, because a modded game may behave differently. If no game is running, the message says so under **Details**.
- **Splatoon 3 Unlock items uses the game's item lists.** The app reads the `RSDB` folder from Splatoon 3 on your Switch when the system allows it, then from `sdmc:/switch/savequill/splatoon3/RSDB`, then from an nxdumptool RomFS dump (**FS section #2** in the same menu as the ExeFS, found the same way as `main`). The ability list that gear needs comes from `main`. Items are added the way Kalamar's tool does it (new weapons and gear at level 0 with no extra abilities, also marked as seen in the shop). **Unearned items are easy for Nintendo to spot online, so this carries the highest ban risk; play offline or with a save you don't mind losing.** Gear needs at least one hat, top and shoes already in the save. Badges aren't covered, because how the save records them isn't known. Items can't be picked one by one, because the game's lists have no item names, only numbers.
- **Zelda games**: weapon, bow and shield durability, armor (its count is its dye colour) and cooked meals (each meal has its own effects) are left out, because changing their count isn't a plain number of things. Items can be added (into free slots only) but not removed. Adding isn't part of **Max all** or **Unlock all** in Breath of the Wild, because the game's limits per pouch tab aren't documented. Values in a form the editor doesn't expect (for example stamina that isn't a whole fifth) aren't shown, so they can't be damaged.
- **Every list writes only to the value it came from.** Before writing, each editor finds the value again and checks that it's still the same item name and type. If not, that change is skipped. After writing, the app reads the list back. If any change didn't go in as set (like HP above Max HP, or a text save with no room for a longer value), it tells you how many, so nothing is dropped silently.
- **Bloons TD 5**: the profile format comes from the PC and Android versions (see the next section). The editor opens a file only if its DGDATA header, its checksum and its contents all check out, so a file in another format is never touched, but it hasn't been tried on a real Switch save yet. Compare Monkey Money and Rank with the game before saving. If your profile is linked to a Ninja Kiwi account, the game may put the account's values back. Unlock all doesn't change Rank or turn on Mastery mode (that makes matches harder). Left out on purpose: the developers' own "UnlockAll" and "BypassRanks" debug switches (what they turn on isn't known) and paid extras (their Switch product names aren't known). Specialty buildings are bought in the game with Monkey Money. If the save also has `OldProfile.save` (the game's own backup copy), only the file you pick is changed.
- **Luigi's Mansion 2 HD**: the layout and checksum come from TollyH's LM2_SaveEditor research, and the app checks its checksum code against that project's own test values. A profile opens only if it's the right size, both version markers match and both checksums check out. Clearing A-1 also gives Luigi the Poltergust and clearing E-3 marks Mario as found, the same as the game. Turning gold rank off sets the mission to silver. Tower ghosts and tower modes can only be turned on. Left out: which missions have a Boo (not documented), clear times, tower best times and settings. The title screen keeps its old numbers (apart from treasure) until the game saves again. Not tried on a real Switch yet.
- **Super Mario Bros. Wonder**: only coins and flower coins have a published location, from one unofficial editor (MemetendoYT's SMBW-SaveGame-Editor), so the save question asks you to compare both numbers with the game before saving. Courses, Wonder Seeds, badges and standees aren't edited, because no public source names their values reliably.
- **Hyrule Warriors: Definitive Edition**: offsets come from the EdiZon config by borntohonk, loganavatar and WilHiteWarrior, checked against a finished save from NX_Saves. `zmha.bin` has no checksum; the file states its own size at offset 0x0C and the app checks that. Ganon and Cucco are off even in a finished save (they're only playable in special modes), so they're left out. Food and crystals stop at 99 unless the save already holds more, because nothing confirms the game takes more. Weapons, maps, Gold Skulltulas and `zmhasd.bin` aren't edited: nobody has published where they are.
- **Link's Awakening, Kirby's Return to Dream Land Deluxe and Princess Peach: Showtime!** have no named editor, because nobody has published their save layouts. Backups and restores work for all three. Kirby's backup covers the main game, Merry Magoland and Magolor Epilogue, which share one save. Link's Awakening's header holds a 4-byte value that changes between slots and doesn't match any common checksum, so raw hex edits may be rejected by the game.
- **Luigi's Mansion 3** has no named editor: no public source describes what its files hold. Each `.save` file starts with a CRC-32 of the rest (from offset 8) and that length at offset 4; this was found by checking every file of a complete save. In the hex editor, press **−** to fix that checksum after an edit.
- **Paper Mario: The Origami King**: `data00.bin` is JSON text followed by a CRC-32 of that text as 8 hex digits; both were checked on a finished save and a starter save from NX_Saves. Values are changed inside the text; the file keeps its size by adding or taking out spaces between values, which JSON ignores, and the CRC is written again. The records list and its limits come from the EdiZon config by proendreeper. Treasures, hidden Toads and Not-Bottomless Holes are game flags with no public list, so they aren't edited. Item names are shown in English where known, and the game's own name otherwise.
- **Super Smash Bros. Ultimate**: `system_data.bin` must be exactly 5,982,968 bytes and has no checksum. Offsets come from the EdiZon config by Teren and Marc Robledo's Smash editor (MIT), and were checked against a finished save from NX_Saves. **Never play online with an edited Smash save: Nintendo can ban the console.** Fighters, spirits, cores, music, stages, Mii costumes and DLC fighters are left out: the only public unlocks write fixed patterns, and a real finished save doesn't match them, so they could break the save. DLC fighters also need the DLC itself.
- **Celeste**: `0.celeste` is XML text with no checksum. Values are changed inside the text and the file keeps its size by changing the indentation between tags. If a file has no spaces to spare, a longer value can't be written, and the app tells you. Cheat Mode opens every chapter the same way as turning it on in the game. Strawberries per chapter aren't edited (they're a list of map positions); the strawberry totals are the numbers the file screen shows. Element names come from WerWolv's EdiZon config and save notes.
- **Undertale**: `file0` is plain text, one value per line, with no checksum. Line numbers and item IDs come from Cofeiini's UndertaleSaveEditor (https://github.com/Cofeiini/UndertaleSaveEditor, GPL-3.0) and were checked against saves from NX_Saves. Lines the editor doesn't change are written back exactly. The continue screen shows the old LV until you save in the game.
- **Animal Crossing: New Horizons**: each `personal.dat` is AES-128 encrypted with a key made from its `personalHeader.dat`, and has two Murmur3 hashes. The layouts, hashes and recipe list come from NHSE (https://github.com/kwsch/NHSE, Kurt "kwsch", GPL-3.0), and were checked on three real saves from NX_Saves: unedited, they're written back byte for byte. Only `personal.dat` is written; the header and the island (`main.dat`) are kept as they are. Game versions after 3.0.3 aren't known to the editor, so it won't open them. **Never go online with an edited Animal Crossing save.**
- **Hollow Knight**: older Switch versions write `userN.dat` as plain JSON; 1.4.3.2 writes the PC kind, which is the JSON encrypted with AES-256 under a fixed key (published by save editors such as https://github.com/bloodorca/hollow) inside a small .NET header. Both kinds are read and written back in the kind they came in, and there's no checksum. Charm names follow the modding API's list (https://hk-modding.github.io/api/articles/charms.html). Charms you have equipped can't be turned off here, because the game would still show them worn. Turning on Kingsoul or Grimmchild sets the matching quest step, so the charm works. Checked on four real saves from NX_Saves.
- **Pokémon**: `main` is in the format PKHeX (https://github.com/kwsch/PKHeX, Kurt "kwsch", GPL-3.0) calls SwishCrypto: a fixed XOR pad, blocks each scrambled with a stream from their own key, and a SHA-256 hash at the end. The editor reads every block, refuses a save whose hash doesn't match, and makes the hash again when saving. Checked on real Scarlet, Sword, Shield and Legends: Arceus saves from NX_Saves: unedited, they're written back byte for byte, and an edit changes only the chosen value. Pokémon Violet uses the same format but had no sample to test. **Don't take an edited Pokémon save online** (trades, raids, Battle Stadium).
- **Games added from NX_Saves (0.16.0)**: every game in Viren070/NX_Saves was sorted by how many saves it has, and the popular ones were sampled. A game got an editor only where its save format is public or plain, and where the editor's changes were checked on the NX_Saves samples (Let's Go Pikachu and Eevee, Stardew Valley (2), Cuphead (3 slots), Enter the Gungeon, Slay the Spire (4 characters), Hades (4 files) and Moonlighter). Let's Go's layout and checksum come from PKHeX (https://github.com/kwsch/PKHeX, GPL-3.0): all 21 block checksums match on both samples, and item names come from PKHeX's English item list (`tools/gen_lgpe_items.py`). Hades's layout (SGB1, Adler-32, LZ4 and luabins) matches every sample to the last byte; an unchanged profile is written back as it was. **Don't take an edited Let's Go save online** (trades and GO Park transfers).
- **Games added from NX_Saves (0.17.0)**: the rest of NX_Saves (444 more games) was sampled. Only 12 games keep plain numbers in a text save with no checksum and with names that say clearly what they are, so only those 12 got editors (the goal was 50; the others weren't safe to add). Each value is found by the save's own name for it (a JSON key, an XML tag or attribute, or a `key=value` line), and only its digits change: quotes and decimals like `99.000000` stay as they were, and a save padded with zero bytes keeps its size. A name that should appear once but appears more than once isn't guessed at. What each value means comes from those names, because nobody has published these layouts, so compare the number with the game after the first edit. Checked on the NX_Saves samples: each edit changed only the chosen value, and an unchanged save is written back byte for byte.
- **Looked at in 0.17.0 and left out**, and why: a hash, checksum or signature field (ZOIDS Wild Blast Unleashed, Overcooked 2, GRINDSTONE, Part Time UFO, Goblin Sword's `game_enc`); encrypted, encoded or obfuscated values (Sky Force Reloaded, Disney Tsum Tsum, The Coma 2, Friday the 13th: Killer Puzzle, Just Dance 2023, Serious Scramblers, Minecraft Dungeons' emeralds, Immortal Redneck, Car Driver Ultimate, Carnage Battle Arena); data packed inside text strings (CrossCode, Muse Dash, Chiki-Chiki Boxy Racers and Pro Wrestling, OBAKEIDORO); a binary header or length the editor would have to fix (Thief Simulator, PictoQuest, Hakoniwa Explorer Plus); values whose names don't make clear which one the game uses (Horizon Chase Turbo keeps its tokens in three places, Hungry Shark World, Road Redemption, Cruis'n Blast, SongPop Party, The Messenger); and saves with only stats or settings (Nuclear Throne, Blazing Chrome, Blazing Beaks, TowerFall, VVVVVV, Five Nights at Freddy's 1 to 4, Risk of Rain 1, Deemo, Don't Starve). Binary saves without a public description (The Witcher 3, Astral Chain, Diablo III, BioShock, GTA, DOOM 64 and most others) stay backup only.
- **Games added in 0.18.0 (A and B)**: NX_Saves was gone through again in alphabetical order, starting with every game under A and B, and other public save research was checked against the NX_Saves samples (EdiZon's configs, turtle-insect's editors and other open save editors). Four games had a format that could be checked byte by byte on a real save:
  - **A Hat in Time**: `A Hat in Time GameState` is one archive of the game's `.ini` files and its `slotN` saves, with a CRC-32 of everything before it in the last 4 bytes. The slots use Unreal Engine 3's named values; Pons (`MyEnergyBits`) and Rift Tokens (the `Amount` of the `RouletteToken` backpack entry) come from H-A-R-D-C-O-R-E's a-hat-in-time-save-editor (MIT). The archive layout and its CRC were worked out from the NX_Saves save, and the CRC is written again when saving.
  - **Bayonetta**: `data00`, 71,168 bytes, no checksum. Halos and 14 item counts at fixed places, from the EdiZon config by madhatter; the same places are in thinktech2go's Bayo1-editor (GPL-3.0). Broken Pearl and Magic Flute are left out because the finished NX_Saves save holds 3 of each, so their limit isn't known.
  - **Bayonetta 2**: `save0000.sav`, 45,056 bytes, no checksum. Halos and 10 named items from the EdiZon config by madhatter. Its unnamed items and Witch's Recipes are left out.
  - **Bravely Default II**: `SaveGameData0` to `2` are "SAVE", a version, the unpacked size, then zlib, holding an Unreal Engine 4 save (GVAS). Money (up to 9,999,999) comes from turtle-insect's BravelyDefault2 editor (GPL-3.0). The real saves have 20 to 25 KB of other bytes after the packed data; the editor keeps them where they are and keeps the file's size, packing the save again in the same space (zlib's default level gives exactly the game's packed length). A value is found by its name and must appear once.
  - Each editor refuses a file whose size, header or values don't match what was checked. Unedited, every file is written back byte for byte, and each edit changed only the chosen value (and A Hat in Time's CRC). Only facts were used from these sources; the app's code is its own.
- **Looked at in 0.18.0 and left out**, and why: under A, Aviary Attorney (values with no names), ABZU (only counts, the collectables themselves are kept elsewhere), A Gummy's Life, Assassin's Creed III and Black Flag, Astral Chain, Asphalt 9, APE OUT, ARMS, AVICII Invector, Advance Wars, Attack on Titan 2 and Azur Lane (binary or database saves with no public layout); under B, BALAN WONDERWORLD (only stats), Big Rumble Boxing (only settings and fame) and the B games looked at before. Adventure Time: Pirates of the Enchiridion has an EdiZon config but no real save to check it on. **Animal Crossing**: Poki live in `wherearen.dat` (NHSE), but every NX_Saves Animal Crossing save is from before 2.0 and has no such file, so it couldn't be checked; island items need a map editor and the island's hashes, which couldn't be checked safely either.
- **Games added in 0.19.0 (C to M)**: the same check went on through C, D, E, F, G, H, I, J, K, L and M. Nine games had a save layout that is public and matched the NX_Saves sample byte for byte, checksum included:
  - **DARK SOULS: REMASTERED**: `DRAKSnnnn.sl2` is a BND4 archive of 11 entries (10 characters and the system data), each starting with the MD5 of its next 0x60000 bytes. Souls for each used character (level 1 to 999), from the EdiZon config by Jojo, modified by DNA. The entry's MD5 is written again when saving.
  - **DAEMON X MACHINA**: `Slot1` and `Slot2` are plain Unreal Engine 4 saves. Credits are the save's own `Cash` value, which must appear once. Nobody has published this layout, so compare the number with the game after the first edit.
  - **Disgaea 1 Complete**: `save.001` (628,012 bytes, no checksum found). HL, from the EdiZon config by findonovan95. Character stats are left out because two of them point at the same bytes in that config.
  - **Donkey Kong Country: Tropical Freeze**: `save.bin` (256 KB), big-endian, with a CRC-32 of the rest at the start. Banana Coins, red, blue and green balloons, Squawks, Crash Guard, Heart Boost, Banana Juice and the Diddy, Dixie and Cranky barrels, from the EdiZon config by kingofblues. The CRC was worked out from the NX_Saves save and is written again when saving.
  - **Fire Emblem Warriors**: `scenario0`, no checksum. Gold and 203 materials, from the EdiZon config by CrisFTW and Brawl345. Character levels and experience are left out because they depend on each other.
  - **FINAL FANTASY VII**: `ff7slotNN` holds 15 saves, each with a CRC-16. Gil and GP for each used save, from turtle-insect's FF7 editor (GPL-3.0). Empty saves are skipped; a used save with a wrong CRC makes the whole file refused.
  - **FINAL FANTASY X/X-2 HD Remaster**: `ffx_NNN` (X only; X-2's files are refused). Gil, with its CRC-16 written in both places, from turtle-insect's FF10 editor (GPL-3.0).
  - **FINAL FANTASY XII THE ZODIAC AGE**: `FFXII_NNN` is "SAFH", the unpacked size, 9, then zlib. Gil, with the CRC-32 written in both places, from turtle-insect's FF12 editor (GPL-3.0). Like Bravely Default II, the bytes after the packed data and the file's size are kept, and an unedited save is written back byte for byte.
  - **Kirby Star Allies**: `savedata.dat` (4 MB) holds 3 files in MessagePack. Lives and point stars for each started file, from kirbysa.py by Ac_K in the EdiZon configs. Both are found by the whole run of bytes under the story data's hero values, which must appear exactly once in a file; the same names elsewhere (in the Dream Friend pieces) are not touched.
  - Each editor refuses a file whose size, header, checksum or values don't match what was checked, and each refuses the other games' files. Only facts were used from these sources; the app's code is its own.
- **Games added in 0.19.0 (N to Z)**: the same check went on through the rest of the alphabet. Seven more games passed it (nine entries, since two have a second title ID):
  - **New Super Mario Bros. U Deluxe**: `rp_savedata.dat` is "RPSD", a CRC-32 of the header, then 6 files, each ending with its own CRC-32. Lives for each used file (1 to 99), from DNA's EdiZon script, which writes the same count to the 5 bytes that hold lives; so does this. The file's CRC-32 is written again when saving. Inventory is left out.
  - **Puyo Puyo Tetris** (both the US and EU title IDs): `data.bin`, Credits (up to 9,999), from Jojo's EdiZon config. Its CRC (the low half of a CRC-32 over the first 2,046 bytes) was worked out from the two NX_Saves saves and is written again when saving.
  - **SUPER DRAGON BALL HEROES WORLD MISSION** (both title IDs): `save_play_data.dat`, no checksum. Zeni and the blue, gold and dark blue ticket counts, from the DragonBallHeroes script by KranK. The second title ID has no config of its own; its NX_Saves save has the same layout and was checked the same way.
  - **Super Bomberman R**: `systemData`, coins, from Jojo's EdiZon config. No checksum.
  - **The Lost Child**: `MySaveData0` and `MySaveData1`, money and blue, purple and red karma, from the EdiZon config by Teren. No checksum. Character stats are left out.
  - **WORLD OF FINAL FANTASY MAXIMA**: `gamedata` is cut into 25 blocks, each starting with a checksum of the rest of the block. Gil, with every block checksum written again, from turtle-insect's WOFF editor (GPL-3.0). All 25 checksums matched on the NX_Saves save.
  - **Futari de! Nyanko Daisensou**: `savedata`, no checksum. Cat Cans and XP, the six battle items and the silver and gold gacha tickets, from the EdiZon config by robin5968. The Matatabi values are left out because they were all 0 in the sample, so they couldn't be checked.
- **Looked at in 0.19.0 and left out (N to Z)**, and why: an unknown checksum or what looks like one (Super Mario Party, Yoshi's Crafted World, Ys VIII); the public offsets don't match the sample (Xenoblade Chronicles 2, whose money place reads a number over the game's limit, and SpongeBob SquarePants: Battle for Bikini Bottom - Rehydrated, whose values read as nonsense); only an all-or-nothing unlock (Super Mario Party's Party Planet), or only stats (Ni no Kuni, Trials of Mana); no currency values found (Observer, Snake Pass, Spyro Reignited Trilogy, Tony Hawk's Pro Skater 1 + 2, Triangle Strategy). N to Z games that already had editors (Pokémon, Stardew Valley, Super Mario Odyssey, Super Smash Bros. Ultimate, Zelda: Breath of the Wild, Yooka-Laylee and others) were left as they were. Tales of Vesperia, Ni no Kuni II and Xenoblade Chronicles DE have no public layout that could be checked. The other games stay backup only.
- **Looked at in 0.19.0 and left out**, and why: an unknown checksum (Mega Man 11, whose blocks each start with a value that matches no known checksum, and Mario Tennis Aces); encryption (DRAGON QUEST XI S); only a checksum and no field layout is public (FINAL FANTASY Crystal Chronicles Remastered); only stats, with item names not public (DRAGON QUEST BUILDERS 1 and 2); FINAL FANTASY VIII Remastered's public tool only converts the save; Unreal Engine saves with no currency values (Crash Bandicoot 4, Creature in the Well, Ghostrunner, Journey to the Savage Planet); values that would go out of step with others (Kirby Star Allies' levels and rare pieces, Fire Emblem Warriors' levels, Disgaea's character stats). C to M games that already had editors (Cadence of Hyrule, Celeste, Chocobo's Mystery Dungeon, Cuphead, Demon's Tier+, Duck Game, Enter the Gungeon, Hades, Hollow Knight, Horizon Chase 2, Hyrule Warriors DE, KAMEN RIDER climaX scramble, Mario Kart 8 Deluxe, Moonlighter) were left as they were. The other C to M games in NX_Saves have no public layout that could be checked on their sample, so they stay backup only.
- **NX_Saves games without an editor**, and why: the save is encrypted or hashed (Super Mario Maker 2, Monster Hunter Rise, Dead Cells); the save is binary and no public description of it was checked against the samples (Monster Hunter Generations Ultimate, Xenoblade Chronicles DE, Fire Emblem: Three Houses, Mario Tennis Aces, Burnout Paradise, Guacamelee! 2, Scott Pilgrim, Bloodstained: Curse of the Moon, Mana Spark, Ultimate Chicken Horse, Atelier Ryza and Lulua, and most other titles); or the save is text but what its values do isn't documented, so editing could break progress (Cat Quest, which has a hash field whose use isn't known, ITTA, Just Shapes & Beats, Ring Fit Adventure). Adult titles in the list are left out. All of them can still be backed up, restored and downloaded.
- **Backup only, for now**: Super Mario 3D World + Bowser's Fury, Deltarune, Skyrim, WarioWare: Move It!, Super Mario Galaxy 2, Mario Party Superstars, Suika Game, Snipperclips Plus, Plants vs. Zombies, Nintendo Switch Sports, Mario + Rabbids Kingdom Battle and Sparks of Hope, UNO, Yoshi's Crafted World, Paper Mario: The Thousand-Year Door, Mario vs. Donkey Kong, Mario & Sonic at the Olympic Games Tokyo 2020, Captain Toad: Treasure Tracker, Kirby and the Forgotten Land (with Star-Crossed World) and Shovel Knight Dig. Each has its own page with backups, restore, the hex editor and the downloader, but no named editor yet. DLC progress is in the same save as the main game, so it's backed up and restored with it; edited DLC values never give you DLC you don't own. Yoshi's Crafted World has a known coin value in two places and an unknown checksum, so it isn't edited. The others have no public, checked description of their saves.
- **Other Mario games** have no editor yet, because there's no public, checked description of their saves: Super Mario Party and Mario Tennis Aces (one known value each and an unknown checksum) and New Super Mario Bros. U Deluxe (a complex save layout). You can still back them up and use the hex editor.

Sources: https://switchbrew.org/wiki/Mario_Odyssey_(Save_Format), https://github.com/WerWolv/EdiZon_CheatsConfigsAndScripts (configs and save research) and https://zeldamods.org/wiki/BYML (the BYML format Odyssey uses).

## Download a save

There are two ways in:

- **Download saves** in the main sidebar shows every game on the Switch as a tile with its icon. Games that have downloads come first, with how many. Pick a tile to see every download for that game. X gets a fresh list.
- **Download a save** on a save's page goes straight to that game's list.

**Download a save** lists the saves for that game in NX_Saves (https://github.com/Viren070/NX_Saves), a public collection of about 850 Switch saves (completed games, everything unlocked and so on). Pick one and the app:

1. Gets the list from GitHub (one request, kept for a day; **Refresh the list** gets it again).
2. Downloads the zip over HTTPS only, checking GitHub's certificate with the console's own trusted certificates, and stops anything bigger than the list says.
3. Checks the file's size and its SHA-1 hash against the list, so a changed or broken download is refused.
4. Checks every name in the zip (no `..`, drive letters, links, doubles or files over the limits), then shows how many files it will put in and asks **Replace this save?** (Downloads over 200 MB ask first, before downloading.)
5. Only after you confirm, it unpacks the zip to the SD card (checking each file's CRC), backs up your current save, then replaces it. If replacing fails, the app says so and tells you where the backup is, so you can put it back with **Restore a backup**.

Nothing downloaded is ever run; save files are only copied. Things to know:

- **Saves made by other players, from another console.** Don't take them online. Nintendo can ban a console for a swapped save, above all in online games like Splatoon and Animal Crossing.
- **The collection has no license file.** Its README says the saves were gathered from other archives, and some zips ask not to be passed on. The app downloads straight from GitHub to your console and doesn't redistribute anything.
- **Console-wide saves**: a zip that holds only a console-wide (device) save, like some Animal Crossing islands, is put into the game's console-wide save, from that save's own page ("Console (every user)").
- **Some zips can't be used**: those that hold only event (BCAT) data, such as some Animal Crossing, Monster Hunter Rise and Smash Bros. ones, and one that is over 2 GB unpacked. The app says why and changes nothing.
- **A save with several parts** (for example a game with more than one save file, or a zip with both player and console-wide parts): one menu, **Pick what to put in**, lists the whole save and each part with its size. Pick one.
- **A save from another game version** may not load, or the game may update it. If the game breaks, use **Restore a backup**.
- **GitHub allows 60 list requests an hour** from one internet connection without signing in. If they're used up, the app says how long to wait, and shows the list it kept if there is one.
- **Not tried on a real Switch yet.** In 0.18.0 every zip in the live collection (852, at its newest commit) was downloaded from the address the app makes, checked against the collection's SHA-1 by the app's own check, and unpacked like the PC build does: 828 unpacked byte for byte the same as Python's own zip reader, and the other 24 were refused for the reasons above. The list request itself goes to GitHub's API, which the test machine can't reach, so it was checked with the same commit's listing.

## Settings

Saved to `sd:/switch/savequill/settings.ini`.

| Setting | Default | What it does |
|---|---|---|
| Theme | Dark | Dark or light |
| Back up before saving | On | Backs up the whole save before the first write in the hex editor. It asks before you turn it off. The named editors always back up. |
| Ask before saving | On | Shows what will be written and asks first |
| Backups to keep per game | All | All, 3, 5, 10 or 20. Older ones are deleted, but never the oldest one (the save from before your first change) or a backup you just restored from. |
| Open files in | Hex view | Hex view or value view |
| Allow editing encrypted saves | Off | Unlocks the hex editor for Splatoon 2 and 3 `save.dat`. It warns first, because raw edits will almost certainly break the file. The named editors don't need it. |
| Backup folder | `sdmc:/switch/savequill/backups` | Must be on the SD card. Only letters, numbers, spaces, `-`, `_`, `.` and `/` are allowed. |
| Game menus | Like the game | Like the game (each editor's own look and page tabs) or Simple |
| Item pages | Like the game's menu | Like the game's menu or Always a list |
| Item pictures from the game | On | Reads item pictures from the installed game. Turn it off to open item pages faster. |
| Start on | Home screen | Home screen or List of saves (the screen from before 0.20.0) |
| Sounds | On | The short menu sounds for moving, choosing and going back |
| Clock | 12-hour | 12-hour or 24-hour, for the home screen |
| Language | Like the console | See **Languages** |
| Check for updates | When it starts | When it starts (once a day at most) or Off. See **Tools**. |

Backups go to `<backup folder>/<title id>/<user id>/<date-time>/`, with a `game.txt` that names the game and a `<date-time>.txt` beside each backup that says why it was made.

## What each game's save needs

| Game | What's known | What this app does |
|---|---|---|
| Splatoon 2 | `save.dat` has a 16-byte header (version, CRC32), an AES-128-CBC encrypted body and a footer with the IV, key seed and an AES-CMAC signature. Versions 4, 7 and 8 also shuffle the data. Sources: https://wiki.oatmealdome.me/Save and https://github.com/khang06/effective-spoon | Named editor (see above), plus **Save info**. |
| Splatoon 3 | `save.dat`: a 4-byte seed, a 4-byte check (MurmurHash3 of the encrypted body plus a value from the key), then an AES-256-CTR encrypted body. The key comes from a 32-number table in the game's `main` file and the seed. Inside is a small header with the game version and two MessagePack maps whose names are stored as MurmurHash3 values. Source: Kalamar's `s3save.py` (https://github.com/CyriacFR/Kalamar, MIT), which matches ShortCircuit's description (https://github.com/shadowninja108/ShortCircuit). | Named editor (see above). |
| Super Mario Odyssey | `FileN.bin`: a 16-byte header (CRC32 of offset 4 to the end, version, file size, data size), then BYML data. Source: https://switchbrew.org/wiki/Mario_Odyssey_(Save_Format) | Collectable editor (see above). In the hex editor, press **−** to fix the CRC. |
| Mario Kart 8 Deluxe | `userdata.dat`: CRC32 of offset 0x48 to the end, stored at 0x38. Source: EdiZon's save research. | Collectable editor (see above). |
| Breath of the Wild | `game_data.sav`: version at 0, then (hash, value) pairs. No checksum. Source: https://github.com/marcrobledo/savegame-editors (MIT) | Named editor (see above). |
| Tears of the Kingdom | `progress.sav`: a table of (hash, value) pairs, where a hash is MurmurHash3 of the value's name, with arrays stored after the table. No checksum. Source: https://github.com/marcrobledo/savegame-editors (MIT) | Named editor (see above). |
| Miitopia | `main.sav`: values at fixed offsets. No checksum. Source: https://github.com/Brionjv/Miitopia-Save-Editor-Switch-Version (MIT) | Named editor (see above). |
| Tomodachi Life: Living the Dream | `Player.sav`: the same hash table layout as Tears of the Kingdom. No checksum. Sources: https://github.com/alexislours/ltd-save-editor and https://github.com/tlmodding/ltd-save-editor-web | Named editor for money and every item list. Buildings and values like the fountain level are left out, because their highest safe value isn't documented. Four default clothes that every island starts with are left out. |
| Luigi's Mansion 2 HD | `profile1.txt` to `profile3.txt` (binary, 3908 bytes): a 26-byte title screen part and a game part, each with its own CRC-32 (start 0, no final XOR) and a fixed version CRC. Source: https://github.com/TollyH/LM2_SaveEditor (no license, so only the facts are used) | Named editor (see above). In the hex editor, **−** fixes both checksums. |
| Super Mario Bros. Wonder | `game_data.sav`: the same hash table layout as Tears of the Kingdom. No checksum. Source for the two coin keys: https://github.com/MemetendoYT/SMBW-SaveGame-Editor | Coins and flower coins (see above). |
| Hyrule Warriors: Definitive Edition | `zmha.bin` (252,132 bytes): plain little-endian values, file size at 0x0C, no checksum. Source: https://github.com/WerWolv/EdiZon_CheatsConfigsAndScripts/blob/master/Configs/0100AE00096EA000.json | Named editor (see above). |
| Paper Mario: The Origami King | `data00.bin` to `data02.bin`: JSON text with CRLF line breaks, then the CRC-32 of the text as 8 lowercase hex digits. Checked on two real saves. Record names: https://github.com/WerWolv/EdiZon_CheatsConfigsAndScripts/blob/master/Configs/0100A3900C3E2000.json | Named editor (see above). |
| Super Smash Bros. Ultimate | `system_data.bin` (5,982,968 bytes): plain little-endian values at fixed offsets, no checksum. Sources: https://github.com/marcrobledo/savegame-editors (MIT) and https://github.com/WerWolv/EdiZon_CheatsConfigsAndScripts/blob/master/Configs/01006A800016E000.json | Named editor (see above). |
| Celeste | `0.celeste` to `9.celeste`: XML text with a UTF-8 BOM, no checksum. Source: https://github.com/WerWolv/EdiZon_CheatsConfigsAndScripts/blob/master/Configs/01002B30028F6000.json | Named editor (see above). |
| Animal Crossing: New Horizons | A console-wide save. `main.dat` and each player's `personal.dat` are AES-128 encrypted with keys made from their header files, and hashed with Murmur3. Source: https://github.com/kwsch/NHSE | Named editor for each player (see above). The island is backed up and restored, not edited. |
| Undertale | `file0`: plain text, one value per line, no checksum. Source: https://github.com/Cofeiini/UndertaleSaveEditor | Named editor (see above). |
| Hollow Knight | `user1.dat` to `user4.dat`: JSON, either plain or AES-256-ECB encrypted, base64, in a .NET string record. No checksum. Source: https://github.com/bloodorca/hollow | Named editor (see above). |
| Pokémon Sword, Shield, Scarlet, Violet, Legends: Arceus | `main`: SwishCrypto (XOR pad, keyed blocks, SHA-256 with a fixed intro and outro). Source: https://github.com/kwsch/PKHeX | Named editor for money and points (see above). |
| Pokémon: Let's Go, Pikachu! and Eevee! | `savedata.bin` (1 MB): 21 blocks, each with a CRC-16 (0xA001, start 0) in a table at 0xB8600. Source: https://github.com/kwsch/PKHeX | Named editor (see above). |
| Stardew Valley | The farm file: XML text, no checksum. | Named editor (see above). |
| Cuphead | Compact JSON padded with zero bytes to 64 KB, no checksum. | Named editor (see above). |
| Enter the Gungeon | `SlotA.save`: compact JSON on Switch, no checksum. | Named editor (see above). |
| Slay the Spire | `STSData*`: JSON text where every value is a string, no checksum. | Named editor (see above). |
| Hades | `ProfileN.sav`: "SGB1", an Adler-32 of the rest, a header, then the Lua state in luabins form, LZ4-compressed. | Named editor (see above). |
| Moonlighter | `gameslot`: compact JSON, no checksum. | Named editor (see above). |
| DARK SOULS: REMASTERED, DAEMON X MACHINA, Disgaea 1, DKC: Tropical Freeze, Fire Emblem Warriors, FINAL FANTASY VII, X and XII, Kirby Star Allies, New Super Mario Bros. U Deluxe, Puyo Puyo Tetris, SUPER DRAGON BALL HEROES WORLD MISSION, Super Bomberman R, The Lost Child, WORLD OF FINAL FANTASY MAXIMA, Futari de! Nyanko Daisensou (0.19.0) | A BND4 archive with an MD5 per entry; a plain UE4 save; fixed places with no checksum; a big-endian save with a CRC-32; CRC-16 per save; zlib with a CRC-32; MessagePack; a CRC-32 per file; block checksums. Checked on NX_Saves samples. | Named editor (see above). |
| A Hat in Time, Bayonetta, Bayonetta 2, Bravely Default II (0.18.0) | An archive with a CRC-32; fixed places with no checksum; zlib'd Unreal Engine 4 save. Checked on NX_Saves samples. | Named editor (see above). |
| The 12 games added in 0.17.0 (Cadence of Hyrule, Risk of Rain 2, Chocobo's Mystery Dungeon EVERY BUDDY!, BLEED, Horizon Chase 2, Table Top Racing, Shovel Knight: Treasure Trove, Demon's Tier+, Yooka-Laylee, Super Monkey Ball Banana Mania, Duck Game, KAMEN RIDER climaX scramble) | Plain JSON, XML or `key=value` text, no checksum (some padded with zero bytes). Not documented; checked on NX_Saves samples. | Named editor (see above). |
| The Legend of Zelda: Link's Awakening | `savedata0.bin` to `savedata3.bin` (24,288 bytes each). Not documented. | Back up and restore. |
| Kirby's Return to Dream Land Deluxe | Not documented. | Back up and restore. |
| Princess Peach: Showtime! | Not documented. | Back up and restore. |
| Luigi's Mansion 3 | `LM1Aprofile.save`, `LM1Ahotel.save` and the like: CRC-32 of offset 8 to the end at 0, that length at 4. What the rest means isn't public. | Back up and restore. In the hex editor, **−** fixes the checksum. |
| Bloons TD 5 | On PC and Android, `Profile.save` is `DGDATA`, a checksum as 8 hex digits, then JSON text with byte i shifted by 21 + (i mod 6). The checksum is a CRC-32 (0xEDB88320, start 0, no final XOR) whose bit loop uses an arithmetic shift. Sources: btd5_nx's save tool (https://github.com/ChanseyIsTheBest/btd5_nx, MIT), checked byte for byte against real Bloons TD 5 4.7 saves; BloonsCrypt (https://github.com/hayleyxyz/BloonsCrypt), whose checksum test vector this app reproduces; BTDSaveEditor (https://github.com/redwireplatinum/BTDSaveEditor). Nothing public confirms the Switch version uses the same files. | Named editor (see above). It only opens files that check out. |
| Other games | Not checked. | Back up, edit, and test offline. If the game rejects the save, it has a checksum to find. |

### Splatoon 2 and 3 tools that were looked at

| Tool | What it is | Used? |
|---|---|---|
| effective-spoon by 3096 and khang06 (https://github.com/khang06/effective-spoon, GPL-3.0) | Open source decrypt and encrypt for every Splatoon 2 save version, including version 8 | **Yes.** Its method was ported to C. The port gives byte-for-byte the same files as a separate Python version written for the tests, for versions 1 to 8. |
| SciresM's `splatsave.py` | Open source, but only save versions 0 to 3 | No, current saves are version 8 |
| SplatHeX (https://github.com/MirayXS/SplatHeX) | A Windows program shipped only as an .exe | No, no source to check |
| SplatEditorNX (https://github.com/CrustySean/SplatEditorNX) | Archived, with almost no code | No |
| Kalamar's `s3save.py` (https://github.com/CyriacFR/Kalamar, MIT) | Open source Splatoon 3 save decrypt, edit and encrypt, which reads the key table from the game's own `main` | **Yes.** Its method was ported to C, credited below. The port gives byte-for-byte the same files as a separate Python version written for the tests. |
| ShortCircuit by shadowninja108 (https://github.com/shadowninja108/ShortCircuit) | A Splatoon 3 save viewer that decrypts on its own server | No code used. Its description of the format matches Kalamar's. |
| Flexlion's Splatoon 3 save editor (https://github.com/flexlion/flexlion.github.io) | A web page that uploads your save to its own server, which decrypts it there | No code used, and the app won't send your save anywhere. Its value limits were used. |
| Splatoon3SaveDataEditor and OctoHax on GitHub | Empty repositories | No |
| Splat3GearView and Splat3GearViewNX | Read gear from the running game's memory, not the save | No, a different kind of tool |
| Splatoon 3 save editor work in progress on GameBanana | No source published | No |
| Shiverbot | Changes values in the running game's memory, not the save file | No, a different kind of tool |

## Build on Windows 11

1. Download the devkitPro installer from https://github.com/devkitPro/installer/releases. Run it and tick **Switch Development**.
2. Open **Start → devkitPro → MSYS** and install the SDL2 and zstd libraries:
   ```
   pacman -S switch-sdl2 switch-sdl2_ttf switch-sdl2_gfx switch-sdl2_image switch-libzstd switch-curl switch-zlib
   ```
3. Go to this folder (if it's at `C:\savequill`) and build:
   ```
   cd /c/savequill
   make
   ```
4. Your app is `savequill.nro`.

The source and releases are at https://github.com/modforgeyt/Savequill. **Check for updates** reads that repo's newest release, and the **Apps** button reads its list from `https://raw.githubusercontent.com/modforgeyt/Savequill/main/apps.json` and only accepts downloads from `https://github.com/modforgeyt/.../releases/download/...`. The account and repo are set when the app is built, and nothing in the list can change them. To build a copy for your own account: `make CATALOG_OWNER=yourname CATALOG_REPO=yourrepo`. A build with `CATALOG_OWNER=GITHUB_USER` always shows "Nothing here yet". The list looks like this, one entry per app:

```json
{"apps": [{"id": "savequill", "name": "Savequill", "version": "1.1.1",
  "description": "Edit and back up your game saves",
  "url": "https://github.com/modforgeyt/Savequill/releases/download/v1.1.1/savequill.nro",
  "sha256": "64 hex digits of the .nro's SHA-256", "size": 1234567}]}
```

`id` is the folder and file name (`sd:/switch/<id>/<id>.nro`): lower-case letters, digits, `-` and `_`. Entries that break a rule (another account, a non-release or non-`.nro` address, `%`, `..`, a bad hash, a size over 48 MB, a repeated id) are left out.

A ready-made `savequill.nro` is attached to each release on GitHub. It was built with libnx 4.12.0, SDL2 2.28.5, zstd, curl 7.69.1 (using the console's own TLS) and zlib 1.3.1 from devkitPro's official `devkitpro/devkita64` Docker image, with no compiler warnings. SHA-256: `2c10ce14fb49ae7bf62ec8e434e662f5afec68209ddc339fea34a82c9a9f6473`.

## Version history

1.1.1 is the newest build. 1.0.0 was the first public release.

| Version | What changed | `.nro` SHA-256 |
|---|---|---|
| 1.1.2 | Splatoon 3: the key is found by itself in nxdumptool's dump on the SD card (no copying), and Unlock items can use a RomFS dump. Removed the attempt to open the installed game's program, which the Switch refuses (0x615). The message now says why each way failed. | (see the release) |
| 1.1.1 | Splatoon 2: Hero Mode Power Eggs and Sardinium. Celeste: crystal hearts and cassettes. A much shorter README, with the details moved here. | 2c10ce14fb49ae7bf62ec8e434e662f5afec68209ddc339fea34a82c9a9f6473 |
| 1.0.1 | Splatoon 2: every ability chunk by name, including ones you don't have yet, and food and drink tickets. Splatoon 3: the save's key can be read from the running game. Check for updates now accepts this repo's releases (1.0.0 refused them). | ae51251206ddb6df8312afe564fac86aa6864596cb4fe2cb140be9c24f1cce13 |
| 1.0.0 | First public release. Its Check for updates is off (it was built before the GitHub account was set), so install 1.0.1 by hand once. | 9d0f9620107d3bfbb3b1595bbfeb24082970f505b58eff45c006fe3bba325962 |

Before that, the app went through test builds that were never released. Their numbers were reset to 1.0.0 for the release, so they're listed here only so you can check a copy you kept (where only the start and end of a hash were recorded, that's what's shown). Only the newest `.nro` is included.

| Test build | What changed | `.nro` SHA-256 |
|---|---|---|
| 1.2.0 | Splatoon 3 reads its key table and item lists straight from the game installed on the Switch, with its latest update, so nothing has to be dumped and copied by hand. Copying them by hand still works when the game can't be read. Not yet tested on a real Switch. | 92f521dcdaaae3b46597cec3345ff35b334f652478335099abd54e24288ef536 |
| 1.1.2 | Modforge is now the only creator credited, on the About screens, in the author shown in the Homebrew Menu and in the store listing. | fc192643b6031690c30af4392cf2f798eb4ba8835c10921fce9e3541e2de441b |
| 1.1.1 | The kid lock is taken out: no PIN is asked for any more, and a `kidlock.txt` left on the SD card by 1.1.0 is ignored (it can be deleted). | 8c07139296cc90b75faaa0ef4d1589c0f213acb5c82d53995e3a0eef1c9004a8 |
| 1.1.0 | Tools: Back up everything, Check save health, Kid lock (a PIN, stored hashed; taken out in 1.1.1) and Check for updates (from GitHub releases, checked with SHA-256, asks first). Edit history with undo, favourites, and menus in Spanish, French, German, Italian and Brazilian Portuguese. Fixed: the progress box drew its Cancel hint over the screen's own hints. | 1f56ab8695453ed3b7f5233524657d155535846256582ae93b3eec8f99b1a24b |
| 1.0.0 | First full release. A creator credit was added on the About screens, in the app's info (the author shown in the Homebrew Menu) and in the store listing. | e878a4fa052f8375afcdd22402ab19ea443e52175ac158c68d3e10a380bec44e |
| 0.23.0 | Search: press **Y** and type part of a game's name. Send to PC: copy saves to a computer and back by USB cable (the Switch shows up like a phone) or by Wi-Fi in a web browser, locked with a code shown on the screen and only on your own network. | 7048ea8df1b4ab7b6e9e37b418881cbcfa88d5fc2148a9f055fd2d56c6f38e5c |
| 0.22.0 | Save slots: up to 10 named copies of a game's save per user, to swap between. Loading one backs up the current save first, a failed save to a slot keeps the old copy, and the backup cleanup leaves slots alone. | 781febdc132051772cd491d18014e6e6d6d8ff0c89a0d7e70fe30d6d81fa1820 |
| 0.21.0 | The home screen looks and feels closer to a console menu, still with only its own art: new smooth button pictures, soft shadows, a gliding selection ring that nudges at the end of a row, a Wi-Fi fan and battery in the top bar, a quick fade-in, and original menu sounds made by the app for moving, choosing, going back and starting a game (Sounds setting to turn them off). Menus and lists make the same sounds. | `c5b6ff04…fdb6` |
| 0.20.0 | A home screen of its own (see **What it does**): user pictures, clock, Wi-Fi and battery, a row of game tiles with their icons, and round buttons for Apps, Downloads, Album, Editor, Share, Settings and Close. New: the Album of every backup, Share a save as a zip file, Apps (more homebrew from the same maker, checked with SHA-256), Start the game (from a tile or the save page), and the Start on and Clock settings. The old list is still there under Editor. | 1760c8d7cc0a4b81a71fd882fe8908d727bdc638a2f31ca80ddde42a8d657420 |
| 0.19.0 | The app is now called Savequill, with a new icon; the file is `savequill.nro`. Settings, backups and downloads now live in `sd:/switch/savequill`, and the old `sd:/switch/switch-save-editor` folder is moved there on first start (see **Run it**). Games added from C to M: DARK SOULS: REMASTERED (souls, MD5 fixed), DAEMON X MACHINA (credits), Disgaea 1 Complete (HL), Donkey Kong Country: Tropical Freeze (coins and items, CRC fixed), Fire Emblem Warriors (gold and 203 materials), FINAL FANTASY VII (Gil and GP), X (Gil) and XII (Gil), with their CRCs fixed, and Kirby Star Allies (lives and point stars). From N to Z: New Super Mario Bros. U Deluxe (lives, CRC fixed), Puyo Puyo Tetris (credits, CRC fixed), SUPER DRAGON BALL HEROES WORLD MISSION (Zeni and tickets), Super Bomberman R (coins), The Lost Child (money and karma), WORLD OF FINAL FANTASY MAXIMA (Gil, block checksums fixed) and Futari de! Nyanko Daisensou (Cat Cans, XP, items and tickets). Fixed: Shovel Knight could set every save's gold to 0, and then the file no longer opened in the editor; gold now goes down to 1. Fire Emblem Warriors refused real scenario files under 128 KB. A plain Unreal Engine save that happened to start like the editor's own packed copy could be misread. | 65b8070e6f898d3dc0cb1a709555cec1a0655da55802fd2b92111dc856615539 |
| 0.18.0 | Games added in alphabetical order, A and B first: A Hat in Time (Pons and Rift Tokens per slot, CRC fixed), Bayonetta and Bayonetta 2 (Halos and items) and Bravely Default II (money). The downloader was tested again against every zip in the live NX_Saves. | c75760cc5e04667740045c88429a872b442ee62088e615c3d9441cc7a9ec56eb |
| 0.17.0 | Editors for 12 more NX_Saves games with plain text saves: Cadence of Hyrule, Risk of Rain 2, Chocobo's Mystery Dungeon EVERY BUDDY!, BLEED, Horizon Chase 2, Table Top Racing, Shovel Knight: Treasure Trove, Demon's Tier+, Yooka-Laylee, Super Monkey Ball Banana Mania, Duck Game and KAMEN RIDER climaX scramble. File names with `*` (like `*.pro`) are found in the save. | 3457c74705461466ed822bf7236bacaf5b9db250a5a7b4aa7f440a26895fd877 |
| 0.16.0 | Editors for the editable games from NX_Saves: Pokémon: Let's Go Pikachu and Eevee (money and every bag pocket), Stardew Valley, Cuphead, Enter the Gungeon, Slay the Spire, Hades and Moonlighter. | e5ceb9190336804d6bd77cefc5fcf8f0b60666de566de7c158da90d223b0d433 |
| 0.15.0 | Game menus: each editor looks and moves like its game's menu (Odyssey's left and right pages, Animal Crossing's phone, Undertale's heart, Splatoon's slanted tabs and more), with **L**/**R** and tappable page tabs, **−** for Unlock everything and **+** to save. New **Game menus** setting (Like the game or Simple). | `82547959fcb05b37bb56453ffb672bf522db4d6cd4751f50bdb72d6484740f3f` |
| 0.14.0 | Item pictures read from the installed game (SD card, NAND or game card), with SD folder and letter tile fallbacks. Each game's item pages are shaped like its menu (inventory grids, charms, cards, slots or lists). Games with no editor are in a separate **Backup only** list. Fixes: SD pictures named after an item now match, pictures keep their shape and are scaled smoothly, tighter limits on damaged picture files. | `df8e170589e0047dcff5e082d013169b108aa556fac5e5b8f7f62c6b44145f3f` |
| 0.13.0 | New **Download saves** screen: every game as an icon tile, pick one to see all its downloads. One **Pick what to put in** menu for saves with several parts, and no question before normal-size downloads. Game icons: the 19.0.0+ way of reading them is tried first, then the older one and the cache, and anything that isn't a picture is skipped. Icons are scaled smoothly. | `54d5041e1bf314a5c30856c5f8f15cec4dc0a433902a6e65ade30884ee509ab1` |
| 0.12.0 | Editors for Undertale, Animal Crossing: New Horizons (each player's bells, bank, Nook Miles and DIY recipes), Hollow Knight, and Pokémon Sword, Shield, Scarlet, Violet and Legends: Arceus (money and points). Console-wide saves are listed, backed up and downloaded. Downloads with several parts ask which part. Switch button icons. Long page notes no longer run under the footer. | `ad1c44f5bc951edb1d461ed4e3a265daee324ae2cee55defb74b122f69dedb1b` |
| 0.11.0 | Editors for Paper Mario: The Origami King, Super Smash Bros. Ultimate and Celeste. Backup-only pages for 22 more games. Restore rolls back if it fails, and changes that don't fit are reported. | `18777dceffc697137c0f881401c4270358dbea22534004bb67c3d57f5ff25a9f` |
| 0.10.0 | Hyrule Warriors: Definitive Edition editor. Pages for Link's Awakening, Kirby's Return to Dream Land Deluxe and Princess Peach: Showtime!. | `06008cc9c90acdb962462fe7cae3541f7ef8f13c6aa594145b4ed3a36d11d66f` |
| 0.9.0 | Super Mario Bros. Wonder and Luigi's Mansion 2 HD editors, Luigi's Mansion 3 checksum fix. | `c0fabe51…db4a4d` |
| 0.8.0 | NX_Saves downloader and Restore a backup. | `af5a439c…b4a4` |
| 0.7.0 | Bloons TD 5 editor. | `399d2563…193c` |
| 0.6.0 | Unlock all in every editor, and every collectable listed. | `0129b78c…d55d` |
| 0.5.0 | Splatoon 3 editor. | `1b4604e9a28481b64c7b8c404cf8591da649e7ac4f6411c6d2342738ee557f65` |
| 0.4.0 | Splatoon 2, Miitopia, Tomodachi Life, Breath of the Wild and Tears of the Kingdom editors. | `2ce209c98ff73a49c77af7b1e9ea634f954e73b951b7d3cf8b4222d30c29f2d0` |

## Run it

1. Copy `savequill.nro` to `sd:/switch/savequill/` on the SD card (the Homebrew App Store puts it there too). If you have the older `switch-save-editor.nro` in `sd:/switch/`, you can delete it.
2. Boot Atmosphère. emuMMC is recommended, so your real system stays untouched.
3. **Hold R while you start any game** to open the Homebrew Menu with full access. Opening it from the Album works too, but has less memory, and the app tells you so.
4. Start **Savequill**.
5. Close the game whose save you're editing first. Otherwise the save won't open.


**Moving from the old folder.** Test builds before 0.19.0 kept settings, backups and downloads in `sd:/switch/switch-save-editor`. The first time Savequill starts and finds that folder, it moves everything into `sd:/switch/savequill`:

- Every file is first copied, then compared byte for byte with the original. Nothing is deleted from the old folder until every file is in the new one and checked. Backups keep their names, so the oldest one is still the one that's never deleted.
- If a copy fails, for example because the SD card is full (it checks the free space first), every copy it made is removed again, nothing in the old folder changes, and Savequill keeps using the old folder and tries again next time. It says why.
- If a file is in both folders and they differ, the new folder's copy is kept and the old one is put in `sd:/switch/savequill/from-old-folder` (then `from-old-folder-2` and so on), so nothing is lost. Identical files are only kept once.
- If the console turns off during the move, the next start finishes it.
- A backup folder you chose inside the old folder follows the move. A backup folder anywhere else stays where it is.
- An old `.nro` directly in the old folder is left there, and the app tells you that you can delete it.

## Testing

The app has a PC build for testing (Linux with SDL2 dev packages), in `tests/`:

- `sh tests/build_host.sh` builds it with AddressSanitizer and UndefinedBehaviorSanitizer.
- `sh tests/run_unit.sh` runs the unit tests: input parsing, name cleanup, settings, Splatoon 2 header checks, chunked commits, commit failures, backup, restore and pruning, the Odyssey and Mario Kart 8 Deluxe editors, AES-128 and AES-CMAC against the FIPS-197 and RFC 4493 test vectors, the Splatoon 2 decrypt, edit, encrypt and signature check (a changed byte must be caught), AES-256 against the FIPS-197 and NIST SP 800-38A test vectors, MurmurHash3 against known values, the Splatoon 3 decrypt, edit (including values that change size), encrypt and checksum (a changed byte or a wrong key table must be caught), finding the key table in made-up `main` files (and refusing files with none, two, or damage), and every new editor: limits, wrong item names, wrong types, short files, and thousands of randomly damaged files (with AddressSanitizer watching for any read or write out of bounds).
- `tests/game_fixtures.py` makes the made-up test saves. The Splatoon 2 one is encrypted and signed by `tests/splat2_ref.py`, and the Splatoon 3 one and its fake `main` are made by `tests/splat3_ref.py`, a separate Python version of the codec (needs the `cryptography` package), so the C code is checked against code it doesn't share.
- `tests/game_tool`, `tests/s2_tool` and `tests/s3_tool` (built by `build_host.sh`) list or change fields and encrypt or decrypt Splatoon 2 and 3 saves from the command line, for checking files byte by byte.
- `python3 tests/test_byml.py /tmp/sse-host/byml_tool` checks the BYML reader and writer against the zeldamods byml-v2 reference on 300 random files.
- The Odyssey tests need byml-v2 (https://github.com/zeldamods/byml-v2) and sortedcontainers: put both on `PYTHONPATH`, or set `BYML_PY` to the folder that has them, for `run_unit.sh` and `run_gui.sh`.
- `tests/check_nxs.py` (run by `run_unit.sh`) checks the downloader's SHA-1, zip reader, list parser and unpack plan against Python's own hashlib, zipfile and json, with damaged, encrypted, linked, oversized, zip64 and randomly broken zips. Give it a folder of real zips as a third argument to check them too.
- `run_unit.sh` also checks the newer editors against separate Python versions that share no code with the app: `tests/acnh_ref.py` and `tests/check_acnh.py` (Animal Crossing), `tests/hk_ref.py` and `tests/check_hk.py` (Hollow Knight, with its own AES-256), and `tests/swish_ref.py` and `tests/check_pkmn.py` (Pokémon). Each check reads what the C editor wrote and fails if any value other than the edited ones changed. With real saves from NX_Saves in `/tmp/samp*`, the unit tests also check that each one is written back byte for byte. `tests/note_fit` checks that every game page's note fits above the footer. The 0.16.0 editors were checked on the NX_Saves samples with separate Python readers (JSON, XML, CRC-16, LZ4 and luabins) that share no code with the app.
- `sh tests/run_gui.sh tests/scripts/edit.txt /tmp/out` runs a scripted session against test saves and saves screenshots. Scripts cover the controller, touch, value view, the settings, a failed save and the collectable editors (`collect.txt`, `games.txt`, `games2.txt`, `s3.txt`, `s3_nomain.txt` (with `S3_NO_MAIN=1`), `s3_unlock.txt`, `s3_game.txt` (with `S3_FROM_GAME=1`: `main` found in a made-up nxdumptool dump and `RSDB` read from the made-up installed game in `<test folder>/romfs`; with `S3_FROM_GAME=dump`: both from nxdumptool dumps), `s2_chunks.txt` (Splatoon 2 chunks by name, one added, tickets, then saved), `s3_running.txt` (with `S3_FROM_GAME=running`: the key read from a made-up running game in `<test folder>/running`), `s3_game_wrong.txt` (with `S3_FROM_GAME=wrong`, with and without `S3_NO_MAIN=1`: the dumped table doesn't open the save, so the SD card copy is used or the app explains), `btd5.txt`, `new09.txt` for Wonder, Luigi's Mansion 2 HD and the Luigi's Mansion 3 checksum fix, `new10.txt` for Hyrule Warriors DE and the backup-only pages, `new11.txt` for Origami King, Smash and Celeste, `new12.txt` for Undertale, `new13.txt` for Animal Crossing, `new14.txt` for Hollow Knight, `new15.txt` for Pokémon, `new16.txt` for the Download saves icon screen by buttons and touch, `new17.txt` for item pictures from made-up game files and the per-game item pages, the `new18_*.txt` scripts for each game's menu look and page tabs (by buttons and touch), the `new19_*.txt` scripts for the 0.16.0 editors and the `new20_*.txt` scripts for three of the 0.17.0 ones; the 0.18.0 and 0.19.0 editors are checked by the unit tests and on the real samples (run with `HOST_EXTRA=1`, which adds ten test saves to the end of the list), and `download_part.txt` for picking one part of a download), and the downloader (`download.txt`; `download_offline.txt` with `HOST_NET_MODE=offline`, `ratelimit` or `http500`). The PC build answers downloads from files in `<test folder>/net`. After the scripted Splatoon 2 save, the Python codec decrypts the written file, the signature matches, and only Money and the header CRC changed. After the scripted Splatoon 3 save, the Python codec decrypts the written file and it matches the expected edit exactly.

- `tests/fake_romfs.py` makes made-up game files (Breath of the Wild and Tears of the Kingdom shapes, with the app's own textures) and the unit tests check that every picture decodes to the expected colours, that a broken one is skipped, and that the game data is always closed.
- `tests/fuzz SEED_FOLDER ROUNDS [SEED]` (built by `build_host.sh`) feeds randomly damaged copies of every file in a folder to every save reader and editor and to the picture readers (Yaz0, SARC, BNTX), with AddressSanitizer and UndefinedBehaviorSanitizer stopping at the first fault.
- Set `HOST_SETTINGS="key=value ..."` for `run_gui.sh` to start with those settings (the older scripts run with `game_menus=0`), and `menus on` or `menus off` in a script changes the Game menus setting at that point.
- Set `HOST_FAIL_AT=N` to make the PC build's Nth save commit fail, to check that a failed restore puts the save from before back.
- 1.1.0: unit tests (`UNIT_ONLY=new`) check the edit history (tabs and line breaks, broken letters, paths in backup names, the 100-line limit, damaged lines), favourites (order, the limit, junk lines), the health check (an unreadable file, file sizes), every translation (same `%` codes, nothing empty, no phrase twice) and the updater's reading of GitHub's answer (a good release, no SHA-256, two files, files from another account, repository or version, http, drafts and pre-releases, bad version names, sizes, junk, and 5,000 randomly damaged answers). `tools.txt` (`HOST_RELEASE=new`, from `tests/release_fixture.py`) covers the update question at start, Back up everything, Save health and installing an update; `history.txt`, `favs.txt` and `lang.txt` cover the rest. Checking for updates and the console's language haven't been tried on a real Switch.
- Search and Send to PC (0.23.0): unit tests (`UNIT_ONLY=xfer`) check name matching (case, accents, punctuation), the transfer folders (bad and too-long names, unfinished files cleaned up, names that are taken), the MTP code against a made-up PC (every operation, a session, reading and sending files, refused folders and names, a cancel part way, and 2000 runs of random packets) and the Wi-Fi server over a real local connection (wrong and right codes, the code limit, the address check, cookies, paths with `..` or `%00`, an upload cut off part way, sizes that are too big or broken, headers that are too long, and the server stopping). `search.txt` and `home_search.txt` search from the list and the home screen, and `sendpc.txt`, `sendpc_put.txt` (`HOST_FROM_PC=1`) and `sendpc_nonet.txt` (`HOST_NO_LAN=1 HOST_NO_USB=1`) cover every Send to PC screen. USB and Wi-Fi haven't been tried with a real Switch and PC.
- Save slots (0.22.0): unit tests check slot names (control characters, spaces, broken UTF-8, length), saving, listing, loading with a backup first, replacing (a failed copy keeps the old slot, and a swap cut off part way is undone), renaming, deleting, slot numbers out of range, and that backups never list or prune slots. `slots.txt` walks through every slot screen.
- The home screen (0.20.0, 0.21.0): unit tests (`UNIT_ONLY=home`) check the smooth shapes (edges, areas, cut-outs, shadows), the sounds (length, loudness, no clicks at either end) and the zip writer (nested folders, an empty folder, non-ASCII names, links left out, an existing file, an empty save, a write that fails part way and a cancel leave nothing behind, and Python's `zipfile` reads the result), the Apps list (every rule in **Build**, escapes, versions, the file check and an `.nro` version reader) and which saves each user sees. The `home_*.txt` scripts cover the buttons, users, touch, Album, Share, Settings, starting a game and Apps (`HOST_APPS=good`, `installed` or `badsha`, `HOST_NET_MODE=offline` or `noapps`). `HOST_NO_AVATAR`, `HOST_BATTERY`, `HOST_CHARGING`, `HOST_WIFI` and `HOST_USER` change the top bar and user. Older scripts run with `home_screen=0` in `HOST_SETTINGS`, so they start on the list.
- The data folder move (0.19.0) is checked by the unit tests (`UNIT_ONLY=appdir` runs just those): a normal move, both folders with matching and different files, a copy that fails part way (every copy removed, both folders unchanged), a copy that doesn't match its original, a file that changes after it was copied, a move that was stopped part way, a file where the other folder has a folder, links, overlapping folders and the backup folder setting. `run_gui.sh` with `HOST_OLD_DIR=1` (`appdir_move.txt`) or `HOST_OLD_DIR=fail` (`appdir_fail.txt`) shows what the app says.

It hasn't been run on a real Switch yet.

## Code layout

| File | What it does |
|---|---|
| `source/main.c` | Screens: saves, save page, Restore a backup, Download a save, settings, about |
| `source/ui.c` | Switch-style widgets: top bar, lists, button hints, dialogs, touch and controller input |
| `source/gfx.c` | Drawing, fonts, text cache and icons (SDL2) |
| `source/hexedit.c` | Hex and value editor, and CRC32 |
| `source/backup.c` | Backups, backup list, pruning and restore |
| `source/settings.c` | Settings file |
| `source/splat.c` | Game detection and Splatoon 2 save info |
| `source/collect.c` | Collectable editor screens, including the shared screen for the newer games |
| `source/smo.c` | Super Mario Odyssey save file and item lists |
| `source/mk8.c` | Mario Kart 8 Deluxe stat positions and checksum |
| `source/aes.c`, `source/splat2.c` | AES-128 (CBC and CMAC) and AES-256 (CTR), and the Splatoon 2 save codec and fields, ported from effective-spoon |
| `source/splat3.c` | The Splatoon 3 save codec, MessagePack reader, key table finder and fields, ported from Kalamar |
| `source/games.c` | The shared editor description, and helpers |
| `source/s3items.c` | Reads Splatoon 3's item lists (zstd-compressed BYML) from the game's RSDB folder |
| `source/btd5.c` | Bloons TD 5 DGDATA profile codec, a checked JSON reader and in-place editor, and its fields |
| `source/ltd_lists.c` | Tomodachi Life item lists, made by `tools/gen_ltd_lists.py` (AGPL-3.0) |
| `source/gdsav.c` | The hash table save layout used by Tears of the Kingdom and Tomodachi Life |
| `source/botw.c`, `source/totk.c`, `source/miitopia.c`, `source/ltd.c`, `source/wonder.c`, `source/lm2.c`, `source/hwde.c` | Fields for each game (`lm2.c` also has its checksum) |
| `source/zelda_names.c` | English item names, made by `tools/gen_zelda_names.py` from Marc Robledo's savegame-editors |
| `source/byml.c` | BYML reader and writer, with every offset checked |
| `source/bymlview.c`, `source/fields.c` | The All values list, and checked number and on/off fields |
| `source/saves.c` | Lists saves, names and icons, and works out the commit size from the journal size |
| `source/fsutil.c` | Copying, deleting and chunked writes, with commits |
| `source/plat_switch.c` | Switch services, input, system font, keyboard, save mounting and HTTPS downloads (curl) |
| `source/nxsaves.c` | NX_Saves list (GitHub's file list, with a cache), download checks, and the safe unpack plan |
| `source/unzip.c` | A small zip reader (stored and deflate only, every size and offset checked) |
| `source/sha1.c` | SHA-1, to check downloads against GitHub's file hashes |
| `source/pmok.c`, `source/smash.c`, `source/celeste.c`, `source/jsontext.c` | Origami King, Smash and Celeste fields, and the in-place JSON text reader they share |
| `source/undertale.c` | Undertale's line-based save, with numbers padded while editing so they can grow |
| `source/acnh.c`, `source/acnh_recipes.c` | Animal Crossing player saves (AES-128-CTR, Murmur3 hashes) and the recipe list from NHSE |
| `source/hk.c` | Hollow Knight saves: plain JSON, or AES-256-ECB, base64 and the .NET header |
| `source/pkmn.c`, `source/sha256.c` | Pokémon SwishCrypto saves (pad, keyed blocks, SHA-256) and SHA-256 |
| `source/art.c` | Finds and loads item pictures from the installed game's `UI` and `Layout` folders, with size and count limits |
| `source/texdec.c`, `source/bcdec.h` | Yaz0, SARC and BNTX readers, Tegra texture unswizzling and shrinking; BC1 to BC7 decoding is bcdec by Sergii Kudlai (MIT or public domain) |
| `source/pictures.c` | Item pictures from the SD card folder |
| `source/layout.c` | Which shape each game's item pages use |
| `source/sdv.c` | Stardew Valley's XML farm file |
| `source/jsongames.c`, `source/etg_flags.c` | Cuphead, Enter the Gungeon, Slay the Spire and Moonlighter (JSON text), and the Gungeon unlock flags |
| `source/appdir.c` | Moves settings, backups and downloads from the pre-Savequill folder: copies, checks byte for byte, and only then deletes |
| `source/home.c` | The home screen: user pictures, clock, Wi-Fi and battery, the game row and the round buttons, all drawn by the app |
| `source/mask.c` | Smooth shapes (circles, rings, rounded boxes, lines, polygons, soft shadows) drawn once into masks for the home screen's pictures |
| `source/sound.c` | The menu sounds, made from sine waves when the app starts, and played through SDL audio |
| `source/slots.c` | Save slots: save, list, load, rename and delete |
| `source/search.c` | Search: matching part of a game's name, ignoring case, accents and punctuation |
| `source/transfer.c` | Send to PC folders: listing, name checks and receiving files safely |
| `source/mtp.c` | The USB side of Send to PC: a small MTP server written for this app |
| `source/web.c` | The Wi-Fi side of Send to PC: a small web server locked with a code |
| `source/history.c` | The edit history of each save |
| `source/favs.c` | Favourite games |
| `source/health.c` | Reading every file of a save, and adding up its size |
| `source/lang.c`, `source/lang_table.c` | Menu languages and their phrases |
| `source/zipw.c` | Share: writes a save into a zip file and reads it all back before it gets its name |
| `source/catalog.c` | Apps: reads the list from the maker's GitHub and checks each entry and download (one account only, release `.nro` files, SHA-256) |
| `source/named.c`, `source/named_list.h` | The 0.17.0 games: one editor that finds numbers by name in JSON, XML and `key=value` saves, and the list of games, files and values |
| `source/more.c`, `source/more_list.h`, `source/more_few.h` | The 0.18.0 and 0.19.0 games: A Hat in Time's save archive, fixed-place saves (Bayonetta 1 and 2, Disgaea 1, DKC: Tropical Freeze, Fire Emblem Warriors, Puyo Puyo Tetris, Dragon Ball Heroes, Super Bomberman R, The Lost Child, WORLD OF FINAL FANTASY MAXIMA, Nyanko), New Super Mario Bros. U Deluxe, Unreal Engine 4 saves (Bravely Default II, DAEMON X MACHINA), DARK SOULS: REMASTERED's BND4, FINAL FANTASY VII, X and XII, and Kirby Star Allies |
| `source/lgpe.c`, `source/lgpe_items.c` | Let's Go block checksums, money and bag pockets, and item names made by `tools/gen_lgpe_items.py` |
| `source/hades.c` | Hades profiles: Adler-32, an LZ4 reader and writer, and a checked luabins reader |
| `source/skin.c` | Each game's menu look (colours, backgrounds, title bars, selection) and its page tabs and phone screen |
| `tests/` | PC build, unit tests and scripted screen tests |

## Learn more

- JKSV, a full save manager: https://github.com/J-D-K/JKSV
- NX_Saves, the save collection the downloader uses: https://github.com/Viren070/NX_Saves
- EdiZon, which had save editing through config and script files: https://github.com/WerWolv/EdiZon
- Splatoon 2 save format: https://wiki.oatmealdome.me/Save
- effective-spoon, the Splatoon 2 save decrypter this app's code is ported from: https://github.com/khang06/effective-spoon
- Kalamar's Splatoon 3 save tool, which this app's Splatoon 3 code is ported from: https://github.com/CyriacFR/Kalamar
- nxdumptool, to dump the game's `main` and `RSDB`: https://github.com/DarkMatterCore/nxdumptool (no nxdumptool code is used; the app only reads the files it writes)
- Marc Robledo's save editors (Breath of the Wild, Tears of the Kingdom and more, in the browser): https://github.com/marcrobledo/savegame-editors
- Super Mario Odyssey save format: https://switchbrew.org/wiki/Mario_Odyssey_(Save_Format)
- BYML format: https://zeldamods.org/wiki/BYML

## License and credits

Savequill is made by Modforge.

This app is under the GNU General Public License v3 (`LICENSE`), because its Splatoon 2 code is a port of effective-spoon by 3096 and khang06, which is GPL-3.0.

- Splatoon 3 save format, key table finder and the item unlock method: Kalamar, MIT License, Copyright (c) 2026 The Kalamar contributors. The full license is in `docs/licenses/Kalamar-MIT.txt`.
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
