#ifndef IMAGE_H
#define IMAGE_H

/* Imagen en escala de grises (1 canal, 8 bits), fila por fila:
 * pixel (x,y) = data[y * w + x] */
typedef struct {
    int w, h;
    unsigned char *data;
} Image;

Image image_alloc(int w, int h);          /* data == NULL si falla */
void  image_free(Image *img);

/* Carga en escala de grises. Con stb: PNG/JPG/BMP. Sin stb: solo PGM (P5). */
int image_load(const char *path, Image *out);   /* 0 = ok */

/* Guarda segun extension: .png (requiere stb) o .pgm */
int image_save(const char *path, const Image *img);   /* 0 = ok */

/* Compara dos imagenes. Devuelve 1 si son identicas.
 * max_diff = mayor diferencia absoluta, n_diff = # de pixeles distintos. */
int image_compare(const Image *a, const Image *b, int *max_diff, long *n_diff);

#endif
