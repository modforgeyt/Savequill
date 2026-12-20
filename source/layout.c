#include "layout.h"
#include "ui.h"
#include <string.h>

typedef struct { const char *game, *page; int shape; } PageLook;

/* page is matched as the start of the page's title. First match wins; no match is a list. */
static const PageLook LOOKS[] = {
    /* Zelda: the inventory's square slots with the amount in the corner */
    { "Tears of the Kingdom", "Materials", UI_SHAPE_SLOTS },
    { "Tears of the Kingdom", "Food", UI_SHAPE_SLOTS },
    { "Tears of the Kingdom", "Arrows", UI_SHAPE_SLOTS },
    { "Tears of the Kingdom", "Zonai devices", UI_SHAPE_SLOTS },
    { "Tears of the Kingdom", "Key items", UI_SHAPE_SLOTS },
    { "Tears of the Kingdom", "Add ", UI_SHAPE_SLOTS },
    { "Breath of the Wild", "Materials", UI_SHAPE_SLOTS },
    { "Breath of the Wild", "Add ", UI_SHAPE_SLOTS },
    { "Hyrule Warriors: Definitive Edition", "Bronze materials", UI_SHAPE_SLOTS },
    { "Hyrule Warriors: Definitive Edition", "Silver materials", UI_SHAPE_SLOTS },
    { "Hyrule Warriors: Definitive Edition", "Gold materials", UI_SHAPE_SLOTS },
    { "Hyrule Warriors: Definitive Edition", "Food", UI_SHAPE_SLOTS },
    { "Hyrule Warriors: Definitive Edition", "Characters", UI_SHAPE_CARDS },   /* the character select */
    /* Hollow Knight: the round charm notches */
    { "Hollow Knight", "Charms", UI_SHAPE_CHARMS },
    /* Odyssey: the Crazy Cap shop and the collection pages */
    { "Super Mario Odyssey", "Outfits", UI_SHAPE_CARDS },
    { "Super Mario Odyssey", "Caps", UI_SHAPE_CARDS },
    { "Super Mario Odyssey", "Stickers", UI_SHAPE_CARDS },
    { "Super Mario Odyssey", "Souvenirs", UI_SHAPE_CARDS },
    /* Splatoon: gear and item lockers, ability chunks */
    { "Splatoon 3", "Unlock items", UI_SHAPE_CARDS },
    { "Splatoon 2", "Ability chunks", UI_SHAPE_SLOTS },
    /* Tomodachi Life: shop shelves */
    { "Tomodachi Life", "Food", UI_SHAPE_SLOTS },
    { "Tomodachi Life", "Treasures", UI_SHAPE_SLOTS },
    { "Tomodachi Life", "Clothes", UI_SHAPE_CARDS },
    { "Tomodachi Life", "Clothing sets", UI_SHAPE_CARDS },
    { "Tomodachi Life", "Interiors", UI_SHAPE_CARDS },
    { "Miitopia", "Grubs", UI_SHAPE_SLOTS },
    /* Paper Mario: the item and weapon slots, the Bibliofold collection */
    { "Paper Mario: The Origami King", "Items", UI_SHAPE_SLOTS },
    { "Paper Mario: The Origami King", "Weapon and boot wear", UI_SHAPE_SLOTS },
    { "Paper Mario: The Origami King", "Bibliofolds", UI_SHAPE_CARDS },
    { "Super Smash Bros. Ultimate", "Support items and snacks", UI_SHAPE_SLOTS },
    /* Luigi's Mansion 2 HD: the vault's gem and ghost galleries */
    { "Luigi's Mansion 2 HD", "Gems", UI_SHAPE_CARDS },
    { "Luigi's Mansion 2 HD", "Evershade ghosts", UI_SHAPE_CARDS },
    { "Luigi's Mansion 2 HD", "Tower ghosts", UI_SHAPE_CARDS },
    /* Everything else is a list on purpose: Undertale's item menu, Animal Crossing's recipe list,
     * Celeste, Wonder, Bloons TD 5, Pokemon, Mario Kart, all money/stats/missions/settings pages. */
};

int layout_shape(const char *game, const char *page)
{
    if (!game || !page) return -1;
    for (size_t i = 0; i < sizeof(LOOKS) / sizeof(*LOOKS); i++)
        if (!strcmp(game, LOOKS[i].game) && !strncmp(page, LOOKS[i].page, strlen(LOOKS[i].page)))
            return LOOKS[i].shape;
    return -1;
}
