#include "splat.h"
#include "named.h"
#include <stdio.h>
#include <string.h>

#define TID_SPLATOON2 0x01003BC0000A0000ULL
#define TID_SPLATOON3 0x0100C2500FC20000ULL
#define TID_SMO       0x0100000000010000ULL
#define TID_MK8D      0x0100152000022000ULL
#define TID_MIITOPIA  0x01003DA010E8A000ULL
#define TID_LTD       0x010051F0207B2000ULL
#define TID_BOTW      0x01007EF00011E000ULL
#define TID_TOTK      0x0100F2C0115B6000ULL
#define TID_BTD5      0x0100B8400A1C6000ULL
#define TID_WONDER    0x010015100B514000ULL
#define TID_LM2HD     0x010048701995E000ULL
#define TID_LM3       0x0100DCA0064A6000ULL
#define TID_LA        0x01006BB00C6F0000ULL
#define TID_KIRBYRTDL 0x01006B601380E000ULL
#define TID_HWDE      0x0100AE00096EA000ULL
#define TID_PEACH     0x01007A3009184000ULL
#define TID_PMOK      0x0100A3900C3E2000ULL
#define TID_SSBU      0x01006A800016E000ULL
#define TID_CELESTE   0x01002B30028F6000ULL
#define TID_ACNH      0x01006F8002326000ULL
#define TID_SM3DWBF   0x010028600EBDA000ULL
#define TID_DELTARUNE 0x0100A0D022A68000ULL
#define TID_UNDERTALE 0x010080B00AD66000ULL
#define TID_HK        0x0100633007D48000ULL
#define TID_STARDEW   0x0100E65002BB8000ULL
#define TID_CUPHEAD   0x0100A5C00D162000ULL
#define TID_ETG       0x01009D60076F6000ULL
#define TID_STS       0x010026300BA4A000ULL
#define TID_LGPIKA    0x010003F003A34000ULL
#define TID_LGEEVEE   0x0100187003A36000ULL
#define TID_HADES     0x0100535012974000ULL
#define TID_MOONLIGHT 0x0100F4700B2E0000ULL
#define TID_PKSWORD   0x0100ABF008968000ULL
#define TID_PKSHIELD  0x01008DB008C2C000ULL
#define TID_PKSCARLET 0x0100A3D008C5C000ULL
#define TID_PKVIOLET  0x01008F6008C5E000ULL
#define TID_PKLA      0x01001F5010DFA000ULL
#define TID_SKYRIM    0x01000A10041EA000ULL
#define TID_WARIOWARE 0x010045B018EC2000ULL
#define TID_MPS       0x01006FE013472000ULL
#define TID_SUIKA     0x0100800015926000ULL
#define TID_NSS       0x0100D2F00D5C0000ULL
#define TID_MRKB      0x010067300059A000ULL
#define TID_YOSHICW   0x01006000040C2000ULL
#define TID_TTYD      0x0100ECD018EBE000ULL
#define TID_MRSOH     0x0100317013770000ULL
#define TID_MSTOKYO   0x010003000E146000ULL
#define TID_CAPTOAD   0x01009BF0072D4000ULL
#define TID_KIRBYFL   0x01004D300C5AE000ULL

static const struct { u64 tid; const char *name; GameKind kind; } GAMES[] = {
    { TID_SPLATOON2, "Splatoon 2", GAME_SPLATOON2 },
    { TID_SPLATOON3, "Splatoon 3", GAME_SPLATOON3 },
    { TID_SMO, "Super Mario Odyssey", GAME_SMO },
    { TID_MK8D, "Mario Kart 8 Deluxe", GAME_MK8D },
    { TID_MIITOPIA, "Miitopia", GAME_MIITOPIA },
    { TID_LTD, "Tomodachi Life: Living the Dream", GAME_LTD },
    { TID_BOTW, "The Legend of Zelda: Breath of the Wild", GAME_BOTW },
    { TID_TOTK, "The Legend of Zelda: Tears of the Kingdom", GAME_TOTK },
    { TID_BTD5, "Bloons TD 5", GAME_BTD5 },
    { TID_WONDER, "Super Mario Bros. Wonder", GAME_WONDER },
    { TID_LM2HD, "Luigi's Mansion 2 HD", GAME_LM2HD },
    { TID_LM3, "Luigi's Mansion 3", GAME_LM3 },
    { TID_LA, "The Legend of Zelda: Link's Awakening", GAME_LA },
    { TID_KIRBYRTDL, "Kirby's Return to Dream Land Deluxe", GAME_KIRBYRTDL },
    { TID_HWDE, "Hyrule Warriors: Definitive Edition", GAME_HWDE },
    { TID_PEACH, "Princess Peach: Showtime!", GAME_PEACH },
    { TID_PMOK, "Paper Mario: The Origami King", GAME_PMOK },
    { TID_SSBU, "Super Smash Bros. Ultimate", GAME_SSBU },
    { TID_CELESTE, "Celeste", GAME_CELESTE },
    { TID_ACNH, "Animal Crossing: New Horizons", GAME_ACNH },
    { TID_SM3DWBF, "Super Mario 3D World + Bowser's Fury", GAME_SM3DWBF },
    { TID_DELTARUNE, "DELTARUNE", GAME_DELTARUNE },
    { TID_UNDERTALE, "Undertale", GAME_UNDERTALE },
    { TID_SKYRIM, "The Elder Scrolls V: Skyrim", GAME_SKYRIM },
    { TID_WARIOWARE, "WarioWare: Move It!", GAME_WARIOWARE_MI },
    { 0, "Super Mario Galaxy 2", GAME_SMG2 },
    { TID_MPS, "Mario Party Superstars", GAME_MPS },
    { TID_SUIKA, "Suika Game", GAME_SUIKA },
    { 0, "Snipperclips - Cut it out, together!", GAME_SNIPPER },
    { 0, "Plants vs. Zombies: Replanted", GAME_PVZ },
    { TID_NSS, "Nintendo Switch Sports", GAME_NSS },
    { TID_MRKB, "Mario + Rabbids Kingdom Battle", GAME_MRKB },
    { 0, "UNO", GAME_UNO },
    { TID_YOSHICW, "Yoshi's Crafted World", GAME_YOSHICW },
    { TID_TTYD, "Paper Mario: The Thousand-Year Door", GAME_TTYD },
    { TID_MRSOH, "Mario + Rabbids Sparks of Hope", GAME_MRSOH },
    { 0, "Mario vs. Donkey Kong", GAME_MVDK },
    { TID_MSTOKYO, "Mario & Sonic at the Olympic Games Tokyo 2020", GAME_MSTOKYO },
    { TID_CAPTOAD, "Captain Toad: Treasure Tracker", GAME_CAPTOAD },
    { TID_KIRBYFL, "Kirby and the Forgotten Land", GAME_KIRBYFL },
    { 0, "Shovel Knight Dig", GAME_SKDIG },
    { TID_HK, "Hollow Knight", GAME_HK },
    { TID_PKSWORD, "Pokemon Sword", GAME_POKEMON },
    { TID_PKSHIELD, "Pokemon Shield", GAME_POKEMON },
    { TID_PKSCARLET, "Pokemon Scarlet", GAME_POKEMON },
    { TID_PKVIOLET, "Pokemon Violet", GAME_POKEMON },
    { TID_PKLA, "Pokemon Legends: Arceus", GAME_POKEMON },
    { TID_STARDEW, "Stardew Valley", GAME_STARDEW },
    { TID_CUPHEAD, "Cuphead", GAME_CUPHEAD },
    { TID_ETG, "Enter the Gungeon", GAME_ETG },
    { TID_STS, "Slay the Spire", GAME_STS },
    { TID_LGPIKA, "Pokemon: Let's Go, Pikachu!", GAME_LGPE },
    { TID_LGEEVEE, "Pokemon: Let's Go, Eevee!", GAME_LGPE },
    { TID_HADES, "Hades", GAME_HADES },
    { TID_MOONLIGHT, "Moonlighter", GAME_MOONLIGHTER },
#define NV(name, tid, title) { tid, title, GAME_##name },
#include "named_list.h"
#undef NV
#define MG(name, tid, title) { tid, title, GAME_##name },
#include "more_list.h"
#undef MG
};
#define NGAMES (sizeof(GAMES) / sizeof(*GAMES))

/* Letters and digits only, lower case, so "Mario + Rabbids(R) Sparks of Hope" and
 * "MARIO + RABBIDS SPARKS OF HOPE" match. Anything that isn't ASCII (like a trademark sign) is
 * left out too. */
static void name_key(const char *in, char *out, size_t outsz)
{
    size_t k = 0;
    for (; *in && k + 1 < outsz; in++) {
        unsigned char c = (unsigned char)*in;
        if (c >= 'A' && c <= 'Z') out[k++] = (char)(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[k++] = (char)c;
    }
    out[k] = '\0';
}

GameKind game_kind(u64 app_id, const char *name)
{
    if (app_id)
        for (size_t i = 0; i < NGAMES; i++) if (GAMES[i].tid && app_id == GAMES[i].tid) return GAMES[i].kind;
    if (name && *name) { /* other regions, test builds and games without a known title ID */
        char a[160], b[160];
        name_key(name, a, sizeof(a));
        if (!a[0]) return GAME_OTHER;
        for (size_t i = 0; i < NGAMES; i++) {
            name_key(GAMES[i].name, b, sizeof(b));
            if (!strcmp(a, b)) return GAMES[i].kind;
        }
    }
    return GAME_OTHER;
}

bool game_save_encrypted(GameKind k)
{
    return k == GAME_SPLATOON2 || k == GAME_SPLATOON3;
}

bool game_has_collectables(GameKind k)
{
    return k == GAME_SMO || k == GAME_MK8D || k == GAME_SPLATOON2 || k == GAME_SPLATOON3 || k == GAME_MIITOPIA || k == GAME_LTD ||
           k == GAME_BOTW || k == GAME_TOTK || k == GAME_BTD5 || k == GAME_WONDER || k == GAME_LM2HD || k == GAME_HWDE ||
           k == GAME_PMOK || k == GAME_SSBU || k == GAME_CELESTE || k == GAME_UNDERTALE || k == GAME_ACNH || k == GAME_HK ||
           k == GAME_POKEMON || k == GAME_STARDEW || k == GAME_CUPHEAD || k == GAME_ETG || k == GAME_STS ||
           k == GAME_LGPE || k == GAME_HADES || k == GAME_MOONLIGHTER || named_kind(k);
}

const char *game_note(GameKind k)
{
    if (named_note(k)) return named_note(k);
    switch (k) {
        case GAME_SPLATOON2:
            return "Edit collectables decrypts save.dat, changes money, snails, level and ability chunks, and "
                   "signs it again. The hex editor is view only: raw edits break the signature.";
        case GAME_SPLATOON3:
            return "Edit collectables changes money, snails, level, Prlz and keys, and unlocks weapons, gear, "
                   "banners, titles and emotes, using files from your own game. Hex view only.";
        case GAME_SMO:
            return "Edit collectables changes coins, outfits, caps, stickers, souvenirs and every other value "
                   "by name, and fixes the checksum. In the hex editor, press - to fix it.";
        case GAME_MK8D:
            return "Edit collectables changes coins and stats and fixes the checksum. "
                   "Check that the numbers match the game before saving.";
        case GAME_MIITOPIA:
            return "Edit collectables changes gold, HP Bananas, MP Candy, tickets and grubs, and unlocks jobs, "
                   "amiibo outfits, sprinkles and inn options in main.sav.";
        case GAME_LTD:
            return "Edit collectables changes money and gives any food, treasure, clothes, outfit set or "
                   "interior in Player.sav.";
        case GAME_BOTW:
            return "Edit collectables changes rupees, mons, hearts, stamina, Champion uses, Korok Seeds, Spirit Orbs "
                   "and item counts, and adds new materials, food and arrows.";
        case GAME_TOTK:
            return "Edit collectables changes rupees, hearts, stamina, battery, Pony Points and item counts, and "
                   "adds new materials, arrows and Zonai devices.";
        case GAME_BTD5:
            return "Edit collectables changes Monkey Money, rank, mastery and tower experience, and unlocks towers, "
                   "upgrades, sandbox and fast track in the profile, and fixes its checksum.";
        case GAME_WONDER:
            return "Edit collectables changes coins and flower coins in game_data.sav. Those are the only values "
                   "with a published location; courses, seeds and badges aren't known yet.";
        case GAME_LM2HD:
            return "Edit collectables changes treasure, upgrades, missions, gold ranks, gems, ghosts and tower modes "
                   "in profile1.txt to profile3.txt, and fixes both checksums.";
        case GAME_LM3:
            return "No named editor: nobody has published what the bytes in these files mean. Backups work, and in "
                   "the hex editor, press - to fix the checksum the game checks.";
        case GAME_HWDE:
            return "Edit collectables changes rupees, materials, food, gratitude crystals, character unlocks and "
                   "levels in zmha.bin. Weapons, maps and Gold Skulltulas aren't known yet.";
        case GAME_LA:
            return "No named editor: nobody has published what the bytes in savedata0.bin to savedata3.bin mean, "
                   "and the header holds a value that looks like a check. Backups and restores work.";
        case GAME_KIRBYRTDL:
            return "No named editor: nobody has published this save's layout. Backups and restores work, and they "
                   "cover the main game, Merry Magoland and Magolor Epilogue, which share one save.";
        case GAME_PEACH:
            return "No named editor: nobody has published this save's layout. Backups and restores work.";
        case GAME_PMOK:
            return "Edit collectables changes coins, HP, confetti, items, weapon wear, Bibliofolds and records in "
                   "data00.bin and fixes its checksum. Treasures and hidden Toads aren't listed.";
        case GAME_SSBU:
            return "Edit collectables changes gold, SP, skill points, tickets, hammers, support items and snacks. "
                   "Fighters and spirits aren't editable.";
        case GAME_CELESTE:
            return "Edit collectables changes the stats and turns on Cheat Mode (every chapter open) or Assist Mode "
                   "options in 0.celeste to 9.celeste.";
        case GAME_UNDERTALE:
            return "Edit collectables changes LV, HP, EXP, gold, items, gear, both boxes and kills in file0. "
                   "The continue screen shows the old LV until you save in the game.";
        case GAME_HK:
            return "Edit collectables changes geo, masks, soul vessels, notches, nail, spells, abilities and charms "
                   "in user1.dat to user4.dat. The game has no checksum.";
        case GAME_POKEMON:
            return "Edit collectables changes money, BP, Watts and League or Blueberry Points in main "
                   "and fixes its hash. Use PKHeX for Pokemon and items.";
        case GAME_STARDEW:
            return "Edit collectables changes gold, Qi coins and gems, golden walnuts, health, energy, mine depth "
                   "and skill levels in the farm file. The game has no checksum.";
        case GAME_CUPHEAD:
            return "Edit collectables changes coins, Expert mode and the color filters, and gives every base-game "
                   "weapon, super and charm in each slot file. No checksum.";
        case GAME_ETG:
            return "Edit collectables changes Hegemony Credits and adds every unlock a 100% save has "
                   "(NPCs, shops, bosses, guns) in SlotA.save and the other slots.";
        case GAME_STS:
            return "Edit collectables changes each character's highest Ascension, wins, scores and other stats "
                   "in the STSData files. No checksum.";
        case GAME_LGPE:
            return "Edit collectables changes money and every bag pocket (counts, and adds missing items, TMs and Mega Stones) in savedata.bin and fixes its checksums.";
        case GAME_HADES:
            return "Edit collectables changes Darkness, Gemstones, Keys, Nectar, Titan Blood, Diamonds and Ambrosia "
                   "in each profile and fixes the checksum.";
        case GAME_MOONLIGHTER:
            return "Edit collectables changes Will's gold in each game slot of gameslot. No checksum.";
        case GAME_ACNH:
            return "Edit collectables changes each player's bells, bank, Nook Miles and DIY recipes and fixes "
                   "the checks (game 1.0 to 3.0.3). The island itself isn't changed.";
        case GAME_SM3DWBF: case GAME_DELTARUNE: case GAME_SKYRIM: case GAME_WARIOWARE_MI:
        case GAME_SMG2: case GAME_MPS: case GAME_SUIKA: case GAME_SNIPPER: case GAME_PVZ: case GAME_NSS:
        case GAME_MRKB: case GAME_UNO: case GAME_YOSHICW: case GAME_TTYD: case GAME_MRSOH: case GAME_MVDK:
        case GAME_MSTOKYO: case GAME_CAPTOAD: case GAME_SKDIG:
            return "No named editor: nobody has published a layout for this save that the editor could check. "
                   "Backups, restores and the downloader work, and DLC progress is in the same save.";
        case GAME_KIRBYFL:
            return "No named editor: nobody has published this save's layout. Backups and restores work, and they "
                   "cover Star-Crossed World on Switch 2, which uses the same save.";
        default:
            return "Back up before editing, then test the save offline.";
    }
}

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

#define S2_HEADER 0x10
#define S2_FOOTER 0x30

static size_t s2_expected(u32 version)
{
    /* Sizes per version, from wiki.oatmealdome.me/Save. */
    switch (version) {
        case 0: return 0x483B0;
        case 1: return 0x483E0;
        case 2: return 0x86840;
        case 3: case 4: case 5: case 6: case 7: case 8: return 0x88D90;
        default: return 0;
    }
}

bool splat2_parse(const u8 *buf, size_t size, Splat2Info *out)
{
    memset(out, 0, sizeof(*out));
    if (!buf || size < S2_HEADER + S2_FOOTER + 16) return false;
    out->version = rd32(buf);
    out->dev_version = rd32(buf + 4);
    out->crc = rd32(buf + 8);
    out->size = size;
    out->expected = s2_expected(out->version);
    out->size_ok = out->expected != 0 && out->expected == size;
    out->body_aligned = ((size - S2_HEADER - S2_FOOTER) % 16) == 0;
    return true;
}

void splat2_describe(const Splat2Info *i, char *out, size_t outsz)
{
    char size_line[128];
    if (i->expected == 0)
        snprintf(size_line, sizeof(size_line), "Unknown save version, so the size can't be checked.");
    else if (i->size_ok)
        snprintf(size_line, sizeof(size_line), "Size matches version %u. The file looks complete.", (unsigned)i->version);
    else
        snprintf(size_line, sizeof(size_line), "Size should be %zu bytes for version %u. The file may be damaged.",
                 i->expected, (unsigned)i->version);

    snprintf(out, outsz,
             "Save version: %u\nFile size: %zu bytes\nHeader CRC32: %08X\n%s\n%s\n\n"
             "This save is encrypted with AES-128 and signed with an AES-CMAC. Edit collectables decrypts it, "
             "checks the signature, and signs it again when you save. The hex editor stays view only.\n\n"
             "Don't take edited or swapped saves online: Nintendo can ban the console.",
             (unsigned)i->version, i->size, (unsigned)i->crc, size_line,
             i->body_aligned ? "Encrypted body length is valid." : "Encrypted body length is not a multiple of 16.");
}
