#pragma once
/* Reads one file out of an installed game's ExeFS (for Splatoon 3, main), the way nxdumptool does:
 * the console keys from the user's own prod.keys, the game's ticket from the system's ticket save,
 * then the encrypted program file (NCA). Only reads: nothing installed is changed, and no key is
 * written anywhere. */
#include "common.h"

/* The file named name from the ExeFS of app_id's newest program (its update if installed). On
 * success *out is malloc'd. On failure, why names the stage that failed and the system's code. */
bool gameread_exefs_file(u64 app_id, const char *name, size_t max, u8 **out, size_t *n, char *why, size_t whysz);

/* ---- parts, also used by the tests ---- */

/* Reads key `name` ("header_key", "titlekek_0f") from a prod.keys text. false if it isn't there or
 * isn't len bytes of hex. */
bool gameread_key(const char *text, size_t textlen, const char *name, u8 *out, size_t len);
/* Decrypts len bytes (a multiple of 0x200) of AES-128-XTS with the Switch's big-endian sector tweak. */
void gameread_xts_decrypt(const u8 key[32], u8 *buf, size_t len, u64 first_sector);
/* AES-128-CTR for NCA sections: counter = section's upper IV, then (offset / 16) big-endian. off is
 * the data's offset in the NCA and must be a multiple of 16. */
void gameread_nca_ctr(const u8 key[16], const u8 upper[8], u64 off, u8 *buf, size_t len);
/* Decrypts a volatile (encrypted) ticket using keys found in the ES service's memory. tik is 0x400
 * bytes, decrypted in place. sysver is MAKEHOSVERSION style. */
bool gameread_volatile_ticket(u8 *tik, u64 tik_off, bool personalized, const u8 *esmem, size_t esn, u32 sysver);
/* The rights ID and titlekey type of a plaintext ticket (0x400 bytes). false if it isn't one. */
bool gameread_ticket_info(const u8 *tik, u8 rights[16], u8 *type, const u8 **titlekey_block);
