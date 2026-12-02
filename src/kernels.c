#include <math.h>
#include "kernels.h"

/* ------------------------- Box Blur 3x3 ------------------------- */

void blur_rows(const unsigned char *in, unsigned char *out,
               int w, int h, int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        for (int x = 0; x < w; x++) {
            int sum = 0;
            for (int dy = -1; dy <= 1; dy++) {
                int yy = y + dy;
                if (yy < 0 || yy >= h) continue;      /* fuera = 0 (zero-padding) */
                for (int dx = -1; dx <= 1; dx++) {
                    int xx = x + dx;
                    if (xx < 0 || xx >= w) continue;  /* fuera = 0 */
                    sum += in[yy * w + xx];
                }
            }
            out[y * w + x] = (unsigned char)((sum + 4) / 9);  /* siempre /9 */
        }
    }
}

void blur_seq(const unsigned char *in, unsigned char *out, int w, int h)
{
    blur_rows(in, out, w, h, 0, h);
}

/* ------------------------- Bilinear ------------------------- */

int scaled_size(int n, double factor)
{
    int s = (int)(n * factor + 0.5);
    return s < 1 ? 1 : s;
}

static inline int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void scale_rows(const unsigned char *in, int w, int h,
                unsigned char *out, int nw, int nh, int y0, int y1)
{
    const float fx = (float)nw / (float)w;   /* factor de escala en x */
    const float fy = (float)nh / (float)h;   /* factor de escala en y */

    for (int y = y0; y < y1; y++) {
        float sy = ((float)y + 0.5f) / fy - 0.5f;
        int   iy = (int)floorf(sy);
        float ty = sy - (float)iy;
        int   ya = clampi(iy,     0, h - 1);   /* clamp al borde */
        int   yb = clampi(iy + 1, 0, h - 1);

        for (int x = 0; x < nw; x++) {
            float sx = ((float)x + 0.5f) / fx - 0.5f;
            int   ix = (int)floorf(sx);
            float tx = sx - (float)ix;
            int   xa = clampi(ix,     0, w - 1);
            int   xb = clampi(ix + 1, 0, w - 1);

            float p00 = in[ya * w + xa], p10 = in[ya * w + xb];
            float p01 = in[yb * w + xa], p11 = in[yb * w + xb];

            float top = p00 + (p10 - p00) * tx;
            float bot = p01 + (p11 - p01) * tx;
            float val = top + (bot - top) * ty;

            out[y * nw + x] = (unsigned char)clampi((int)(val + 0.5f), 0, 255);
        }
    }
}

void scale_seq(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh)
{
    scale_rows(in, w, h, out, nw, nh, 0, nh);
}
