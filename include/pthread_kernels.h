
#ifndef PTHREAD_KERNELS_H
#define PTHREAD_KERNELS_H

/* ---------- Version paralela con POSIX Threads (Pthreads) ----------
 *
 * Divide las filas de salida de manera uniforme entre hasta num_threads hilos
 * usando pthread_create() y pthread_join(), reutilizando blur_rows() y
 * scale_rows() para garantizar resultados identicos al secuencial.
 *
 * Devuelven 0 si todo salio bien, o -1 si hay parametros invalidos (punteros
 * nulos, dimensiones <= 0 o in == out) o si falla la creacion de hilos.
 */

int blur_pthread(const unsigned char *in, unsigned char *out,
                 int w, int h, int num_threads);

int scale_pthread(const unsigned char *in, int w, int h,
                  unsigned char *out, int nw, int nh, int num_threads);

/* Wrappers con la firma esperada por src/bench.c (origin/main). */
void blur_pth(const unsigned char *in, unsigned char *out, int w, int h, int p);

void scale_pth(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh, int p);

#endif
