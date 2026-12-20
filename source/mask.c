// See mask.h.
#include "mask.h"
#include <math.h>
#include <stdlib.h>

bool mask_new(Mask *m, int w, int h)
{
    m->w = m->h = 0;
    m->a = NULL;
    if (w < 1 || h < 1 || w > 1024 || h > 1024) return false;
    m->a = calloc((size_t)w * (size_t)h, sizeof(float));
    if (!m->a) return false;
    m->w = w;
    m->h = h;
    return true;
}

void mask_free(Mask *m)
{
    free(m->a);
    m->a = NULL;
    m->w = m->h = 0;
}

float mask_at(const Mask *m, int x, int y)
{
    if (!m->a || x < 0 || y < 0 || x >= m->w || y >= m->h) return 0.0f;
    return m->a[(size_t)y * (size_t)m->w + (size_t)x];
}

void mask_to_alpha(const Mask *m, u8 *out)
{
    size_t n = (size_t)m->w * (size_t)m->h;
    for (size_t i = 0; i < n; i++) {
        float v = m->a[i];
        out[i] = (u8)(v <= 0.0f ? 0 : v >= 1.0f ? 255 : lroundf(v * 255.0f));
    }
}

/* ---------- distances ---------- */

typedef struct { int kind; float p[8]; const float *xy; int n; } Shape;
enum { S_CIRCLE, S_RING, S_RBOX, S_RBOX_RING, S_CAPSULE, S_POLY, S_HALF, S_LENS };

static float sd_rbox(float px, float py, float x, float y, float w, float h, float rad)
{
    float hx = w / 2, hy = h / 2;
    if (rad > hx) rad = hx;
    if (rad > hy) rad = hy;
    if (rad < 0) rad = 0;
    float qx = fabsf(px - (x + hx)) - (hx - rad), qy = fabsf(py - (y + hy)) - (hy - rad);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - rad;
}

static float sd(const Shape *s, float x, float y)
{
    const float *p = s->p;
    switch (s->kind) {
        case S_CIRCLE: return hypotf(x - p[0], y - p[1]) - p[2];
        case S_RING: return fabsf(hypotf(x - p[0], y - p[1]) - p[2]) - p[3] / 2;
        case S_RBOX: return sd_rbox(x, y, p[0], p[1], p[2], p[3], p[4]);
        case S_RBOX_RING: {
            float t = p[5] / 2;   /* centre line half a stroke inside the box */
            float d = sd_rbox(x, y, p[0] + t, p[1] + t, p[2] - 2 * t, p[3] - 2 * t, p[4] - t);
            return fabsf(d) - t;
        }
        case S_CAPSULE: {
            float dx = p[2] - p[0], dy = p[3] - p[1], len2 = dx * dx + dy * dy;
            float t = len2 > 0 ? ((x - p[0]) * dx + (y - p[1]) * dy) / len2 : 0;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            return hypotf(x - (p[0] + t * dx), y - (p[1] + t * dy)) - p[4] / 2;
        }
        case S_POLY: {
            /* Largest distance outside any edge (exact along edges, a little short past corners). */
            float area = 0;
            for (int i = 0; i < s->n; i++) {
                int j = (i + 1) % s->n;
                area += s->xy[2 * i] * s->xy[2 * j + 1] - s->xy[2 * j] * s->xy[2 * i + 1];
            }
            float sign = area >= 0 ? 1.0f : -1.0f, d = -1e9f;
            for (int i = 0; i < s->n; i++) {
                int j = (i + 1) % s->n;
                float ex = s->xy[2 * j] - s->xy[2 * i], ey = s->xy[2 * j + 1] - s->xy[2 * i + 1];
                float len = hypotf(ex, ey);
                if (len <= 0) continue;
                float nx = ey / len * sign, ny = -ex / len * sign;   /* outward */
                float e = (x - s->xy[2 * i]) * nx + (y - s->xy[2 * i + 1]) * ny;
                if (e > d) d = e;
            }
            return d;
        }
        case S_HALF: return -((x - p[0]) * p[2] + (y - p[1]) * p[3]);
        case S_LENS: {
            float mx = (p[0] + p[2]) / 2, my = (p[1] + p[3]) / 2;
            float L = hypotf(p[2] - p[0], p[3] - p[1]) / 2, b = p[4];
            if (L <= 0 || b <= 0) return 1e9f;
            float R = (L * L + b * b) / (2 * b);
            float nx = -(p[3] - p[1]) / (2 * L), ny = (p[2] - p[0]) / (2 * L);
            float off = R - b;
            float d1 = hypotf(x - (mx + nx * off), y - (my + ny * off)) - R;
            float d2 = hypotf(x - (mx - nx * off), y - (my - ny * off)) - R;
            return d1 > d2 ? d1 : d2;
        }
    }
    return 1e9f;
}

static void apply(Mask *m, int op, const Shape *s)
{
    if (!m->a) return;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++) {
            float c = 0.5f - sd(s, (float)x + 0.5f, (float)y + 0.5f);
            if (c > 1) c = 1;
            float *a = &m->a[(size_t)y * (size_t)m->w + (size_t)x];
            if (op == MK_KEEP) { *a *= c > 0 ? c : 0; continue; }
            if (c <= 0) continue;
            if (op == MK_CUT) *a *= 1 - c;
            else *a = *a + c - *a * c;
        }
}

void mask_circle(Mask *m, int op, float cx, float cy, float r)
{ Shape s = { S_CIRCLE, { cx, cy, r }, NULL, 0 }; apply(m, op, &s); }

void mask_ring(Mask *m, int op, float cx, float cy, float r, float thick)
{ Shape s = { S_RING, { cx, cy, r, thick }, NULL, 0 }; apply(m, op, &s); }

void mask_rbox(Mask *m, int op, float x, float y, float w, float h, float rad)
{ Shape s = { S_RBOX, { x, y, w, h, rad }, NULL, 0 }; apply(m, op, &s); }

void mask_rbox_ring(Mask *m, int op, float x, float y, float w, float h, float rad, float thick)
{ Shape s = { S_RBOX_RING, { x, y, w, h, rad, thick }, NULL, 0 }; apply(m, op, &s); }

void mask_capsule(Mask *m, int op, float x1, float y1, float x2, float y2, float width)
{ Shape s = { S_CAPSULE, { x1, y1, x2, y2, width }, NULL, 0 }; apply(m, op, &s); }

void mask_poly(Mask *m, int op, const float *xy, int n)
{
    if (!xy || n < 3 || n > 16) return;
    Shape s = { S_POLY, { 0 }, xy, n };
    apply(m, op, &s);
}

void mask_half(Mask *m, int op, float px, float py, float nx, float ny)
{
    float len = hypotf(nx, ny);
    if (len <= 0) return;
    Shape s = { S_HALF, { px, py, nx / len, ny / len }, NULL, 0 };
    apply(m, op, &s);
}

void mask_lens(Mask *m, int op, float x1, float y1, float x2, float y2, float bulge)
{ Shape s = { S_LENS, { x1, y1, x2, y2, bulge }, NULL, 0 }; apply(m, op, &s); }

void mask_soft_rbox(Mask *m, float x, float y, float w, float h, float rad, float blur, float strength)
{
    if (!m->a || blur <= 0) return;
    for (int py = 0; py < m->h; py++)
        for (int px = 0; px < m->w; px++) {
            float d = sd_rbox((float)px + 0.5f, (float)py + 0.5f, x, y, w, h, rad);
            float t = 0.5f - d / (2 * blur);   /* 1 at blur inside the edge, 0 at blur outside */
            if (t <= 0) continue;
            if (t > 1) t = 1;
            t = t * t * (3 - 2 * t);
            float *a = &m->a[(size_t)py * (size_t)m->w + (size_t)px];
            float v = t * strength;
            if (v > *a) *a = v;
        }
}
