#pragma once
// Send to PC by Wi-Fi: a small web page the PC opens in its browser, on the local network only.
// It runs only while its screen is open, asks for a 6-digit code shown on the console, and stops
// after 5 wrong codes. The PC can download zips from From Switch and upload zips into To Switch.
#include "transfer.h"

typedef struct WebServer WebServer;

/* Starts the server in its own thread on the first free port from 8080 to 8089. ip is the console's
 * address on the network, which the browser must use. ev is called from that thread. NULL with why. */
WebServer *web_start(const char *ip, XfEvent ev, void *ud, char *why, size_t whysz);
const char *web_code(const WebServer *w);   /* the 6 digits to type on the PC */
int  web_port(const WebServer *w);
/* true once it stopped by itself (5 wrong codes, or the network went away). */
bool web_ended(const WebServer *w);
/* Stops it, waits for its thread and frees it. Safe with NULL. */
void web_stop(WebServer *w);
