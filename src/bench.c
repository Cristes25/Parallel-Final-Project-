/* Benchmark + correctness check for every version (Cristiana).
 *
 *   ./build/bench [-o results/bench.csv] [-r 5] [-t 1,2,4,8] [image ...]
 *
 * With no images it runs the benchmark suite: portrait/landscape x 512/1024.
 * For every image and operation (blur, bilinear 0.5x, bilinear 2.0x) it times:
 *   sequential                         (Thelma: blur_seq / scale_seq)
 *   OpenMP static and dynamic, p = 1, 2, 4, 8   (blur_omp / scale_omp)
 *   Pthreads, p = 1, 2, 4, 8           (blur_pth / scale_pth, once
 *                                       src/pthread_kernels.c exists)
 *
 * Timing protocol (spec section 4): 1 untimed warm-up + R timed runs (default
 * 5); median, min, max and range are reported. Only the compute call is
 * timed: loading, saving and allocation are outside the timed region.
 *
 * Before anything is timed, the CPU is kept busy for ~0.5 s so laptop
 * frequency scaling has ramped up; otherwise the first configuration measured
 * (the sequential baseline) can run at a lower clock and inflate every speedup.
 *
 * Correctness: every parallel output is compared with the sequential one using
 * image_compare (max_diff and number of differing pixels must both be 0).
 * The program exits with code 2 if any version differs.
 *
 * Outputs: one CSV row per configuration, plus the images in
 * results/<image>/ (blur_seq.png, down_0.5x_seq.png, up_2.0x_seq.png and the
 * same names with _omp / _pth from the last parallel run).
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <omp.h>
#include "image.h"
#include "kernels.h"
#include "omp_kernels.h"
#ifdef HAVE_PTHREADS
#include "pthread_kernels.h"
#endif

#define MAX_REPS    50
#define MAX_THREADS 16

typedef enum { OP_BLUR, OP_DOWN, OP_UP, OP_COUNT } op_t;
static const char  *OP_NAME[OP_COUNT]  = { "blur", "down_0.5x", "up_2.0x" };
static const double OP_SCALE[OP_COUNT] = { 1.0, 0.5, 2.0 };

typedef enum { M_SEQ, M_OMP, M_PTH } mech_t;
static const char *MECH_NAME[] = { "sequential", "openmp", "pthreads" };
static const char *MECH_TAG[]  = { "seq", "omp", "pth" };

typedef struct { double median, min, max; } stats_t;

static const char *DEFAULT_IMAGES[] = {
    "images/portrait_512.png", "images/portrait_1024.png",
    "images/landscape_512.png", "images/landscape_1024.png",
};

/* ------------------------------------------------------------ helpers */
static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static stats_t summarize(double *t, int n)
{
    qsort(t, n, sizeof *t, cmp_double);
    stats_t s;
    s.min = t[0];
    s.max = t[n - 1];
    s.median = (n % 2) ? t[n / 2] : 0.5 * (t[n / 2 - 1] + t[n / 2]);
    return s;
}

/* Runs one configuration once. */
static void run_once(op_t op, mech_t m, int p, schedule_t sched,
                     const Image *in, Image *out)
{
    (void)p; (void)sched;
    if (op == OP_BLUR) {
        switch (m) {
        case M_SEQ: blur_seq(in->data, out->data, in->w, in->h); break;
        case M_OMP: blur_omp(in->data, out->data, in->w, in->h, p, sched); break;
        case M_PTH:
#ifdef HAVE_PTHREADS
            blur_pth(in->data, out->data, in->w, in->h, p);
#endif
            break;
        }
    } else {
        switch (m) {
        case M_SEQ: scale_seq(in->data, in->w, in->h, out->data, out->w, out->h); break;
        case M_OMP: scale_omp(in->data, in->w, in->h, out->data, out->w, out->h, p, sched); break;
        case M_PTH:
#ifdef HAVE_PTHREADS
            scale_pth(in->data, in->w, in->h, out->data, out->w, out->h, p);
#endif
            break;
        }
    }
}

/* 1 untimed warm-up + reps timed runs. */
static stats_t time_config(op_t op, mech_t m, int p, schedule_t sched,
                           const Image *in, Image *out, int reps)
{
    double t[MAX_REPS];
    run_once(op, m, p, sched, in, out);                      /* warm-up */
    for (int r = 0; r < reps; r++) {
        double t0 = omp_get_wtime();
        run_once(op, m, p, sched, in, out);
        t[r] = (omp_get_wtime() - t0) * 1000.0;              /* ms */
    }
    return summarize(t, reps);
}

/* "images/portrait_512.png" -> stem "portrait_512", class "portrait" */
static void image_names(const char *path, char *stem, size_t ns, char *cls, size_t nc)
{
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    snprintf(stem, ns, "%.*s", (int)len, base);
    const char *us = strchr(stem, '_');
    snprintf(cls, nc, "%.*s", us ? (int)(us - stem) : (int)strlen(stem), stem);
}

static int parse_threads(const char *s, int *t)
{
    int n = 0;
    char buf[128];
    snprintf(buf, sizeof buf, "%s", s);
    for (char *tok = strtok(buf, ","); tok && n < MAX_THREADS; tok = strtok(NULL, ","))
        if (atoi(tok) > 0) t[n++] = atoi(tok);
    return n;
}

/* ------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    const char *csv_path = "results/bench.csv";
    int reps = 5, threads[MAX_THREADS] = { 1, 2, 4, 8 }, nthreads = 4;
    const char **images = DEFAULT_IMAGES;
    int nimages = (int)(sizeof DEFAULT_IMAGES / sizeof DEFAULT_IMAGES[0]);

    int a = 1;
    for (; a < argc && argv[a][0] == '-'; a++) {
        if (!strcmp(argv[a], "-o") && a + 1 < argc) csv_path = argv[++a];
        else if (!strcmp(argv[a], "-r") && a + 1 < argc) reps = atoi(argv[++a]);
        else if (!strcmp(argv[a], "-t") && a + 1 < argc) nthreads = parse_threads(argv[++a], threads);
        else {
            fprintf(stderr, "usage: %s [-o results/bench.csv] [-r 5] [-t 1,2,4,8] [image ...]\n", argv[0]);
            return 1;
        }
    }
    if (a < argc) { images = (const char **)&argv[a]; nimages = argc - a; }
    if (reps < 1) reps = 1;
    if (reps > MAX_REPS) reps = MAX_REPS;
    if (nthreads < 1) { fprintf(stderr, "no valid thread counts\n"); return 1; }

    mkdir("results", 0755);
    FILE *csv = fopen(csv_path, "w");
    if (!csv) { perror(csv_path); return 1; }
    fprintf(csv, "image,class,size,operation,in_w,in_h,out_w,out_h,mechanism,schedule,threads,"
                 "median_ms,min_ms,max_ms,range_ms,speedup,efficiency,max_diff,n_diff\n");

#ifdef HAVE_PTHREADS
    const int have_pth = 1;
#else
    const int have_pth = 0;
#endif
    printf("Logical processors: %d   reps: 1 warm-up + %d timed   Pthreads: %s\n\n",
           omp_get_num_procs(), reps, have_pth ? "yes" : "not built yet (src/pthread_kernels.c missing)");

    /* Ramp the CPU clock up before the first timed run (see header comment). */
    {
        Image w = image_alloc(1024, 1024), o = image_alloc(1024, 1024);
        if (w.data && o.data) {
            double t0 = omp_get_wtime();
            while (omp_get_wtime() - t0 < 0.5) blur_seq(w.data, o.data, w.w, w.h);
        }
        image_free(&w);
        image_free(&o);
    }

    int failures = 0;
    for (int i = 0; i < nimages; i++) {
        Image in;
        if (image_load(images[i], &in)) {
            fprintf(stderr, "cannot load %s\n", images[i]);
            return 1;
        }
        char stem[256], cls[256], dir[512];
        image_names(images[i], stem, sizeof stem, cls, sizeof cls);
        snprintf(dir, sizeof dir, "results/%s", stem);
        mkdir(dir, 0755);

        for (int op = 0; op < OP_COUNT; op++) {
            int nw = op == OP_BLUR ? in.w : scaled_size(in.w, OP_SCALE[op]);
            int nh = op == OP_BLUR ? in.h : scaled_size(in.h, OP_SCALE[op]);
            Image ref = image_alloc(nw, nh), out = image_alloc(nw, nh);
            if (!ref.data || !out.data) { fprintf(stderr, "out of memory\n"); return 1; }
            printf("%s (%dx%d)  %s -> %dx%d\n", stem, in.w, in.h, OP_NAME[op], nw, nh);

            /* sequential reference */
            stats_t seq = time_config(op, M_SEQ, 1, SCHED_STATIC, &in, &ref, reps);
            printf("  %-22s median %9.3f ms  [%9.3f .. %9.3f]\n", "sequential", seq.median, seq.min, seq.max);
            fprintf(csv, "%s,%s,%d,%s,%d,%d,%d,%d,sequential,-,1,%.6f,%.6f,%.6f,%.6f,1.0000,1.0000,0,0\n",
                    stem, cls, in.w, OP_NAME[op], in.w, in.h, nw, nh,
                    seq.median, seq.min, seq.max, seq.max - seq.min);
            char path[1024];
            snprintf(path, sizeof path, "%s/%s_seq.png", dir, OP_NAME[op]);
            image_save(path, &ref);

            /* parallel versions: OpenMP static, OpenMP dynamic, Pthreads */
            struct { mech_t m; schedule_t s; const char *sname; } cfg[] = {
                { M_OMP, SCHED_STATIC, "static" }, { M_OMP, SCHED_DYNAMIC, "dynamic" }, { M_PTH, SCHED_STATIC, "-" },
            };
            int ncfg = have_pth ? 3 : 2;
            for (int c = 0; c < ncfg; c++) {
                for (int k = 0; k < nthreads; k++) {
                    int p = threads[k];
                    memset(out.data, 0, (size_t)nw * nh);
                    stats_t st = time_config(op, cfg[c].m, p, cfg[c].s, &in, &out, reps);
                    int md; long nd;
                    image_compare(&ref, &out, &md, &nd);
                    if (md != 0 || nd != 0) failures++;
                    double sp = seq.median / st.median;
                    char label[64];
                    snprintf(label, sizeof label, "%s %s p=%d", MECH_NAME[cfg[c].m],
                             cfg[c].m == M_OMP ? cfg[c].sname : "", p);
                    printf("  %-22s median %9.3f ms  [%9.3f .. %9.3f]  speedup %5.2fx  eff %4.0f%%  diff %d\n",
                           label, st.median, st.min, st.max, sp, 100.0 * sp / p, md);
                    fprintf(csv, "%s,%s,%d,%s,%d,%d,%d,%d,%s,%s,%d,%.6f,%.6f,%.6f,%.6f,%.4f,%.4f,%d,%ld\n",
                            stem, cls, in.w, OP_NAME[op], in.w, in.h, nw, nh,
                            MECH_NAME[cfg[c].m], cfg[c].sname, p, st.median, st.min, st.max,
                            st.max - st.min, sp, sp / p, md, nd);
                }
                /* keep one parallel output per mechanism for visual comparison */
                if (cfg[c].s == SCHED_STATIC) {
                    snprintf(path, sizeof path, "%s/%s_%s.png", dir, OP_NAME[op], MECH_TAG[cfg[c].m]);
                    image_save(path, &out);
                }
            }
            image_free(&ref);
            image_free(&out);
            printf("\n");
        }
        image_free(&in);
    }
    fclose(csv);

    printf("CSV written to %s\n", csv_path);
    if (failures) {
        printf("FAIL: %d parallel configuration(s) differ from the sequential output\n", failures);
        return 2;
    }
    printf("PASS: every parallel output is identical to the sequential output\n");
    return 0;
}
