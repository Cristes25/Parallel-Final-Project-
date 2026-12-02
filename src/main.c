/* Demo secuencial: aplica blur y escalado (0.5x y 2.0x) a una imagen.
 * Uso: ./build/seq_demo <imagen> <carpeta_salida>
 * Ejemplo: ./build/seq_demo images/portrait_512.png results */
#include <stdio.h>
#include <stdlib.h>
#include "image.h"
#include "kernels.h"

#ifdef USE_STB
#define EXT ".png"
#else
#define EXT ".pgm"
#endif

static void scale_and_save(const Image *in, double f, const char *dir, const char *tag)
{
    int nw = scaled_size(in->w, f), nh = scaled_size(in->h, f);
    Image out = image_alloc(nw, nh);
    scale_seq(in->data, in->w, in->h, out.data, nw, nh);
    char path[512];
    snprintf(path, sizeof path, "%s/%s" EXT, dir, tag);
    image_save(path, &out);
    printf("  %s -> %dx%d  (%s)\n", tag, nw, nh, path);
    image_free(&out);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <imagen> <carpeta_salida>\n", argv[0]);
        return 1;
    }
    Image in;
    if (image_load(argv[1], &in)) {
        fprintf(stderr, "No se pudo cargar %s\n", argv[1]);
        return 1;
    }
    printf("Cargada: %dx%d\n", in.w, in.h);

    Image blur = image_alloc(in.w, in.h);
    blur_seq(in.data, blur.data, in.w, in.h);
    char path[512];
    snprintf(path, sizeof path, "%s/blur_seq" EXT, argv[2]);
    image_save(path, &blur);
    printf("  blur -> %dx%d  (%s)\n", blur.w, blur.h, path);

    scale_and_save(&in, 0.5, argv[2], "down_0.5x_seq");
    scale_and_save(&in, 2.0, argv[2], "up_2.0x_seq");

    image_free(&blur);
    image_free(&in);
    return 0;
}
