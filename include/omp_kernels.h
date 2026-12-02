#ifndef OMP_KERNELS_H
#define OMP_KERNELS_H

/* OpenMP versions (Cristiana). Same results as blur_seq / scale_seq:
 * they only split the rows among p threads and call blur_rows / scale_rows. */

typedef enum { SCHED_STATIC = 0, SCHED_DYNAMIC = 1 } schedule_t;

/* Box blur 3x3 with p threads. out is w x h. */
void blur_omp(const unsigned char *in, unsigned char *out, int w, int h,
              int p, schedule_t sched);

/* Bilinear scaling to nw x nh with p threads. */
void scale_omp(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh,
               int p, schedule_t sched);

const char *schedule_name(schedule_t sched);

#endif
