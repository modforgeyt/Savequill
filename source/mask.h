#pragma once
// Anti-aliased shapes drawn into a coverage mask (0..1 per pixel), for the home screen's own
// button pictures. Each shape is a signed distance (negative inside); a pixel's coverage is how
// much of it the edge leaves inside, so edges come out smooth without supersampling.
#include "common.h"

typedef struct { int w, h; float *a; } Mask;

/* ADD: union. CUT: removes the shape. KEEP: keeps only what is inside the shape. */
enum { MK_ADD, MK_CUT, MK_KEEP };

bool mask_new(Mask *m, int w, int h);   /* 1..1024 each side, all zero */
void mask_free(Mask *m);
/* Coverage of one pixel (0 outside the mask). */
float mask_at(const Mask *m, int x, int y);
/* Writes coverage as 0..255 into out (w*h bytes). */
void mask_to_alpha(const Mask *m, u8 *out);

void mask_circle(Mask *m, int op, float cx, float cy, float r);
/* A ring whose stroke is centred on radius r. */
void mask_ring(Mask *m, int op, float cx, float cy, float r, float thick);
void mask_rbox(Mask *m, int op, float x, float y, float w, float h, float rad);
/* The outline of a rounded box, its stroke inside the box. */
void mask_rbox_ring(Mask *m, int op, float x, float y, float w, float h, float rad, float thick);
/* A line with round ends. */
void mask_capsule(Mask *m, int op, float x1, float y1, float x2, float y2, float width);
/* A convex polygon of 3..16 points (either winding). */
void mask_poly(Mask *m, int op, const float *xy, int n);
/* Everything on the side of the line through (px,py) that the normal (nx,ny) points to. */
void mask_half(Mask *m, int op, float px, float py, float nx, float ny);
/* A leaf: the overlap of two circles, with tips at the two points and half-width bulge. */
void mask_lens(Mask *m, int op, float x1, float y1, float x2, float y2, float bulge);
/* A soft shadow of a rounded box: strength at the centre, fading over blur pixels at the edge. */
void mask_soft_rbox(Mask *m, float x, float y, float w, float h, float rad, float blur, float strength);
