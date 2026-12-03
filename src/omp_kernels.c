/* OpenMP versions of the box blur and bilinear scaling (Cristiana).
 *
 * Decomposition: the outer loop over OUTPUT ROWS is parallelised with
 * `#pragma omp parallel for`; each iteration calls Thelma's blur_rows /
 * scale_rows for one row, so the per-pixel math is exactly the sequential
 * code and the result is identical (max_diff = 0).
 *
 *   schedule(static)     each thread gets one contiguous block of ~h/p rows:
 *                        lowest overhead, each thread streams its own band.
 *   schedule(dynamic,1)  threads take one row at a time from a shared counter:
 *                        balances uneven work, but every row costs one atomic
 *                        grab and neighbouring rows go to different threads.
 *
 * Correctness:
 *   - default(none): every variable's sharing is declared explicitly, so an
 *     accidental shared write is a compile error (as in the course example
 *     openmp/image-kernel-apply).
 *   - No data races: iteration y writes only output row y; the input is only
 *     read; w, h, nw, nh and the pointers are read-only; y is private.
 *   - No deadlock: no locks. The only synchronisation is the implicit barrier
 *     at the end of `parallel for`.
 */
#include <omp.h>
#include "kernels.h"
#include "omp_kernels.h"

#define DYN_CHUNK 1   /* rows per dynamic grab */

void blur_omp(const unsigned char *in, unsigned char *out, int w, int h,
              int p, schedule_t sched)
{
    if (sched == SCHED_STATIC) {
        #pragma omp parallel for schedule(static) num_threads(p) \
            default(none) shared(in, out, w, h)
        for (int y = 0; y < h; y++)
            blur_rows(in, out, w, h, y, y + 1);
    } else {
        #pragma omp parallel for schedule(dynamic, DYN_CHUNK) num_threads(p) \
            default(none) shared(in, out, w, h)
        for (int y = 0; y < h; y++)
            blur_rows(in, out, w, h, y, y + 1);
    }
}

void scale_omp(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh,
               int p, schedule_t sched)
{
    if (sched == SCHED_STATIC) {
        #pragma omp parallel for schedule(static) num_threads(p) \
            default(none) shared(in, out, w, h, nw, nh)
        for (int y = 0; y < nh; y++)
            scale_rows(in, w, h, out, nw, nh, y, y + 1);
    } else {
        #pragma omp parallel for schedule(dynamic, DYN_CHUNK) num_threads(p) \
            default(none) shared(in, out, w, h, nw, nh)
        for (int y = 0; y < nh; y++)
            scale_rows(in, w, h, out, nw, nh, y, y + 1);
    }
}

const char *schedule_name(schedule_t sched)
{
    return sched == SCHED_STATIC ? "static" : "dynamic";
}
