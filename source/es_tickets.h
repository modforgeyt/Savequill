#pragma once
/* The ES ticket system save (common tickets: 80000000000000e1, personalized: ...e2) read from the raw
 * system partition: ticket_list.bin and ticket.bin, whole. */
#include "common.h"
#include "fat_ro.h"

typedef struct {
    u8 *list;      /* ticket_list.bin: 0x20-byte entries, rights ID first */
    size_t list_n;
    u8 *tik;       /* ticket.bin: 0x400-byte tickets, in the same order */
    size_t tik_n;
} EsTicketFiles;

bool es_tickets_load(FatReadFn rd, void *rctx, bool personalized, EsTicketFiles *out, char *err, size_t errsz);
void es_tickets_free(EsTicketFiles *f);
