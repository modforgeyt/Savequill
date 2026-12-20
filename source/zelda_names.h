#pragma once
/* English item names for Breath of the Wild and Tears of the Kingdom (see zelda_names.c). */
#include "common.h"

typedef enum { ZN_OTHER, ZN_MATERIAL, ZN_FOOD, ZN_BOW, ZN_WEAPON, ZN_SHIELD, ZN_ARMOR } ZeldaCat;
typedef struct { const char *id, *name; ZeldaCat cat; } ZeldaName;

extern const ZeldaName BOTW_NAMES[];
extern const int BOTW_NAMES_COUNT;
extern const ZeldaName TOTK_NAMES[];
extern const int TOTK_NAMES_COUNT;
/* Items that can be added to Tears of the Kingdom pouches: ZN_MATERIAL, ZN_BOW (arrows) and
 * ZN_OTHER (Zonai devices), in the order of Marc Robledo's editor. */
extern const ZeldaName TOTK_ADDABLE[];
extern const int TOTK_ADDABLE_COUNT;

/* Looks up an id in a sorted table. NULL if unknown. */
const ZeldaName *zelda_name(const ZeldaName *tab, int count, const char *id);
