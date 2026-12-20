#pragma once
// A small MTP (Media Transfer Protocol) device, the way phones show up on a PC over USB.
// It offers one storage with two folders, From Switch and To Switch (see transfer.h): the PC can copy
// zips out of both, put .zip files into To Switch, and delete files. Nothing else on the console is reachable.
// The USB side is behind MtpIo, so the PC test build can drive it with a pretend PC.
#include "transfer.h"

typedef struct {
    void *ud;
    /* One USB transfer from the PC into buf: bytes (0 for an empty packet), -1 when the link was reset
     * (unplugged, or the PC started over), -2 when the screen asked to stop. */
    int (*read)(void *ud, void *buf, size_t max);
    /* One USB transfer to the PC: 0, -1 or -2 as above. n may be 0 (an empty packet). */
    int (*write)(void *ud, const void *buf, size_t n);
    size_t packet;            /* bulk endpoint packet size: 64, 512 or 1024 */
    XfEvent event;            /* may be NULL */
} MtpIo;

/* Serves the PC until io->read or io->write returns -2. Returns 0, or -1 if out of memory. */
int mtp_serve(const MtpIo *io);

/* For tests: the size of the data buffer (each USB transfer is at most this big). */
#define MTP_BUF (256 * 1024)
