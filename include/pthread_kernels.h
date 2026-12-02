#ifndef PTHREAD_KERNELS_H
#define PTHREAD_KERNELS_H

/* Pthreads versions (Jorge) - implement these in src/pthread_kernels.c.
 * Same rule as OpenMP: split the rows into p ranges [y0, y1), give one to each
 * thread, have each thread call blur_rows / scale_rows on its range, then join.
 * The benchmark (src/bench.c) picks this file up automatically once it exists. */

void blur_pth(const unsigned char *in, unsigned char *out, int w, int h, int p);

void scale_pth(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh, int p);

#endif
