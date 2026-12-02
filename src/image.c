#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "image.h"

#ifdef USE_STB
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#endif

Image image_alloc(int w, int h)
{
    Image img = { w, h, NULL };
    img.data = (unsigned char *)calloc((size_t)w * h, 1);
    return img;
}

void image_free(Image *img)
{
    free(img->data);
    img->data = NULL;
    img->w = img->h = 0;
}

/* ---------- PGM (P5) minimo, para funcionar sin stb ---------- */
static int load_pgm(const char *path, Image *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 1;
    int w, h, maxv;
    if (fscanf(f, "P5 %d %d %d", &w, &h, &maxv) != 3 || maxv != 255) {
        fclose(f);
        return 1;
    }
    fgetc(f);                                   /* un solo whitespace */
    *out = image_alloc(w, h);
    if (!out->data) { fclose(f); return 1; }
    size_t n = fread(out->data, 1, (size_t)w * h, f);
    fclose(f);
    return n == (size_t)w * h ? 0 : 1;
}

static int save_pgm(const char *path, const Image *img)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    fprintf(f, "P5\n%d %d\n255\n", img->w, img->h);
    fwrite(img->data, 1, (size_t)img->w * img->h, f);
    fclose(f);
    return 0;
}

static int has_ext(const char *path, const char *ext)
{
    size_t lp = strlen(path), le = strlen(ext);
    return lp >= le && strcmp(path + lp - le, ext) == 0;
}

int image_load(const char *path, Image *out)
{
    if (has_ext(path, ".pgm")) return load_pgm(path, out);
#ifdef USE_STB
    int w, h, c;
    unsigned char *d = stbi_load(path, &w, &h, &c, 1);   /* 1 = fuerza grises */
    if (!d) return 1;
    *out = image_alloc(w, h);
    if (!out->data) { stbi_image_free(d); return 1; }
    memcpy(out->data, d, (size_t)w * h);
    stbi_image_free(d);
    return 0;
#else
    fprintf(stderr, "Sin stb solo se leen .pgm (agrega third_party/stb_image.h)\n");
    return 1;
#endif
}

int image_save(const char *path, const Image *img)
{
    if (has_ext(path, ".pgm")) return save_pgm(path, img);
#ifdef USE_STB
    if (has_ext(path, ".png"))
        return stbi_write_png(path, img->w, img->h, 1, img->data, img->w) ? 0 : 1;
#endif
    fprintf(stderr, "Formato no soportado: %s\n", path);
    return 1;
}

int image_compare(const Image *a, const Image *b, int *max_diff, long *n_diff)
{
    int md = 0;
    long nd = 0;
    if (a->w != b->w || a->h != b->h) {
        if (max_diff) *max_diff = -1;
        if (n_diff) *n_diff = -1;
        return 0;
    }
    long n = (long)a->w * a->h;
    for (long i = 0; i < n; i++) {
        int d = abs((int)a->data[i] - (int)b->data[i]);
        if (d) { nd++; if (d > md) md = d; }
    }
    if (max_diff) *max_diff = md;
    if (n_diff) *n_diff = nd;
    return nd == 0;
}
