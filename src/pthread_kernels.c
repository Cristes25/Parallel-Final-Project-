#include <pthread.h>
#include <stdlib.h>
#include "kernels.h"
#include "pthread_kernels.h"

#define STACK_THREADS 64

typedef enum {
    TASK_BLUR = 0,
    TASK_SCALE = 1
} TaskKind;

typedef struct {
    TaskKind kind;
    const unsigned char *in;
    unsigned char *out;
    int w;
    int h;
    int nw;
    int nh;
    int y0;
    int y1;
} PthreadTask;

/* Reparte [0, total_rows) en segmentos contiguos [y0, y1) con diferencia
 * maxima de 1 fila entre hilos cuando total_rows no es divisible por nthreads. */
static void compute_row_range(int total_rows, int tid, int nthreads,
                              int *y0, int *y1)
{
    int base = total_rows / nthreads;
    int rem  = total_rows % nthreads;
    *y0 = tid * base + (tid < rem ? tid : rem);
    *y1 = *y0 + base + (tid < rem ? 1 : 0);
}

static void run_task_slice(const PthreadTask *t)
{
    if (t->kind == TASK_BLUR) {
        blur_rows(t->in, t->out, t->w, t->h, t->y0, t->y1);
    } else {
        scale_rows(t->in, t->w, t->h, t->out, t->nw, t->nh, t->y0, t->y1);
    }
}

static void *pthread_worker(void *arg)
{
    const PthreadTask *task = (const PthreadTask *)arg;
    run_task_slice(task);
    return NULL;
}

static int dispatch_row_tasks(const PthreadTask *base_task, int total_rows,
                              int num_threads)
{
    int active = num_threads < 1 ? 1 : num_threads;
    if (active > total_rows) {
        active = total_rows;
    }

    /* Con 1 hilo o 1 fila ejecutamos directo para no pagar overhead de launch. */
    if (active <= 1) {
        PthreadTask single = *base_task;
        single.y0 = 0;
        single.y1 = total_rows;
        run_task_slice(&single);
        return 0;
    }

    pthread_t stack_threads[STACK_THREADS];
    PthreadTask stack_tasks[STACK_THREADS];
    pthread_t *threads = stack_threads;
    PthreadTask *tasks = stack_tasks;

    if (active > STACK_THREADS) {
        threads = (pthread_t *)malloc((size_t)active * sizeof(*threads));
        tasks   = (PthreadTask *)malloc((size_t)active * sizeof(*tasks));
        if (!threads || !tasks) {
            free(threads);
            free(tasks);
            return -1;
        }
    }

    int created = 0;
    int rc = 0;
    for (int t = 0; t < active; t++) {
        tasks[t] = *base_task;
        compute_row_range(total_rows, t, active, &tasks[t].y0, &tasks[t].y1);
        if (pthread_create(&threads[t], NULL, pthread_worker, &tasks[t]) != 0) {
            rc = -1;
            break;
        }
        created++;
    }

    /* Siempre hacemos join a los hilos ya creados aunque alguno haya fallado. */
    for (int t = 0; t < created; t++) {
        if (pthread_join(threads[t], NULL) != 0) {
            rc = -1;
        }
    }

    if (active > STACK_THREADS) {
        free(threads);
        free(tasks);
    }
    return rc;
}

int blur_pthread(const unsigned char *in, unsigned char *out,
                 int w, int h, int num_threads)
{
    if (!in || !out || in == out || w <= 0 || h <= 0) {
        return -1;
    }

    PthreadTask base = {
        .kind = TASK_BLUR,
        .in   = in,
        .out  = out,
        .w    = w,
        .h    = h,
        .nw   = w,
        .nh   = h,
        .y0   = 0,
        .y1   = h
    };
    return dispatch_row_tasks(&base, h, num_threads);
}

int scale_pthread(const unsigned char *in, int w, int h,
                  unsigned char *out, int nw, int nh, int num_threads)
{
    if (!in || !out || in == out || w <= 0 || h <= 0 || nw <= 0 || nh <= 0) {
        return -1;
    }

    PthreadTask base = {
        .kind = TASK_SCALE,
        .in   = in,
        .out  = out,
        .w    = w,
        .h    = h,
        .nw   = nw,
        .nh   = nh,
        .y0   = 0,
        .y1   = nh
    };
    /* En escalado el rango de filas corresponde a nh (alto destino), no a h. */
    return dispatch_row_tasks(&base, nh, num_threads);
}

void blur_pth(const unsigned char *in, unsigned char *out, int w, int h, int p)
{
    (void)blur_pthread(in, out, w, h, p);
}

void scale_pth(const unsigned char *in, int w, int h,
               unsigned char *out, int nw, int nh, int p)
{
    (void)scale_pthread(in, w, h, out, nw, nh, p);
}
