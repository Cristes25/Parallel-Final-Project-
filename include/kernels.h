#ifndef KERNELS_H
#define KERNELS_H

/* ---------- FILTRO: Box Blur 3x3 (peso 1/9) ----------
 * Zero-padding en los bordes, SIN renormalizar. Tamano de salida = entrada.
 * Aritmetica entera: out = (suma + 4) / 9  -> resultado exacto y repetible,
 * asi paralelo y secuencial dan EXACTAMENTE la misma imagen. */

/* Procesa solo las filas [y0, y1). Es lo que usan OpenMP/Pthreads/MPI. */
void blur_rows(const unsigned char *in, unsigned char *out,
               int w, int h, int y0, int y1);

/* Version secuencial completa (baseline). */
void blur_seq(const unsigned char *in, unsigned char *out, int w, int h);


/* ---------- ESCALADO: Bilinear (4 puntos) ----------
 * Imagen destino de nw x nh. Factor en x = nw/w, en y = nh/h.
 * Mapeo alineado a centros de pixel: src = (dst + 0.5) / factor - 0.5
 * Coordenadas fuera de rango se CLAMPEAN al pixel del borde. */

/* Tamano destino para un factor dado (0.5 -> mitad, 2.0 -> doble). */
int scaled_size(int n, double factor);

/* Procesa solo las filas destino [y0, y1). */
void scale_rows(const unsigned char *in, int w, int h,
                unsigned char *out, int nw, int nh, int y0, int y1);

/* Version secuencial completa (baseline). */
void scale_seq(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh);

#endif
