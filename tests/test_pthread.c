/* Pruebas de correccion para la implementacion Pthreads. Uso: make test-pthread */
#include <stdio.h>
#include <string.h>
#include "image.h"
#include "kernels.h"
#include "pthread_kernels.h"

static int fails = 0;

#define CHECK(cond, msg) do {                                   \
    if (!(cond)) {                                              \
        printf("FALLA: %s\n", msg);                             \
        fails++;                                                \
    } else {                                                    \
        printf("ok:    %s\n", msg);                             \
    }                                                           \
} while (0)

static const int THREAD_COUNTS[] = { 1, 2, 4, 8 };
static const int N_THREADS = 4;

static Image make_pattern(int w, int h)
{
    Image img = image_alloc(w, h);
    if (!img.data) return img;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            img.data[y * w + x] = (unsigned char)((y * 37 + x * 13 + 7) & 0xFF);
        }
    }
    return img;
}

static void check_blur_all_threads(const char *label, const Image *src)
{
    Image ref = image_alloc(src->w, src->h);
    Image got = image_alloc(src->w, src->h);
    if (!ref.data || !got.data) {
        printf("FALLA: sin memoria en blur (%s)\n", label);
        fails++;
        image_free(&ref);
        image_free(&got);
        return;
    }

    blur_seq(src->data, ref.data, src->w, src->h);

    for (int i = 0; i < N_THREADS; i++) {
        int p = THREAD_COUNTS[i];
        memset(got.data, 0xAA, (size_t)got.w * (size_t)got.h);
        int rc = blur_pthread(src->data, got.data, src->w, src->h, p);
        int md = -1;
        long nd = -1;
        int eq = (rc == 0) && image_compare(&ref, &got, &md, &nd);

        char msg[160];
        snprintf(msg, sizeof msg,
                 "%s | blur p=%d (rc=%d, max_diff=%d, n_diff=%ld)",
                 label, p, rc, md, nd);
        CHECK(eq, msg);
    }

    image_free(&ref);
    image_free(&got);
}

static void check_scale_all_threads(const char *label, const Image *src,
                                    double factor)
{
    int nw = scaled_size(src->w, factor);
    int nh = scaled_size(src->h, factor);
    Image ref = image_alloc(nw, nh);
    Image got = image_alloc(nw, nh);
    if (!ref.data || !got.data) {
        printf("FALLA: sin memoria en scale (%s, %.2fx)\n", label, factor);
        fails++;
        image_free(&ref);
        image_free(&got);
        return;
    }

    scale_seq(src->data, src->w, src->h, ref.data, nw, nh);

    for (int i = 0; i < N_THREADS; i++) {
        int p = THREAD_COUNTS[i];
        memset(got.data, 0xAA, (size_t)got.w * (size_t)got.h);
        int rc = scale_pthread(src->data, src->w, src->h, got.data, nw, nh, p);
        int md = -1;
        long nd = -1;
        int eq = (rc == 0) && image_compare(&ref, &got, &md, &nd);

        char msg[160];
        snprintf(msg, sizeof msg,
                 "%s | scale %.1fx (%dx%d) p=%d (rc=%d, max_diff=%d, n_diff=%ld)",
                 label, factor, nw, nh, p, rc, md, nd);
        CHECK(eq, msg);
    }

    image_free(&ref);
    image_free(&got);
}

static void test_invalid_inputs(void)
{
    unsigned char buf[16] = {0};
    unsigned char out[16] = {0};

    CHECK(blur_pthread(NULL, out, 4, 4, 2) != 0, "blur rechaza in == NULL");
    CHECK(blur_pthread(buf, NULL, 4, 4, 2) != 0, "blur rechaza out == NULL");
    CHECK(blur_pthread(buf, buf, 4, 4, 2) != 0, "blur rechaza in == out");
    CHECK(blur_pthread(buf, out, 0, 4, 2) != 0, "blur rechaza w <= 0");
    CHECK(blur_pthread(buf, out, 4, -1, 2) != 0, "blur rechaza h <= 0");

    CHECK(scale_pthread(NULL, 4, 4, out, 2, 2, 2) != 0, "scale rechaza in == NULL");
    CHECK(scale_pthread(buf, 4, 4, buf, 2, 2, 2) != 0, "scale rechaza in == out");
    CHECK(scale_pthread(buf, 4, 4, out, 0, 2, 2) != 0, "scale rechaza nw <= 0");
    CHECK(scale_pthread(buf, 4, 4, out, 2, -3, 2) != 0, "scale rechaza nh <= 0");
}

static void test_synthetic_cases(void)
{
    const int sizes[][2] = {
        { 4, 4 },   /* mas hilos que filas para p=8 */
        { 7, 5 },   /* altura impar no divisible entre 2, 4 u 8 */
        { 8, 1 },   /* 1 sola fila con hasta 8 hilos */
        { 1, 8 }    /* 1 sola columna */
    };
    const char *names[] = { "sintetica 4x4", "sintetica 7x5",
                            "sintetica 8x1", "sintetica 1x8" };

    for (int i = 0; i < 4; i++) {
        Image img = make_pattern(sizes[i][0], sizes[i][1]);
        CHECK(img.data != NULL, names[i]);
        if (img.data) {
            check_blur_all_threads(names[i], &img);
            check_scale_all_threads(names[i], &img, 0.5);
            check_scale_all_threads(names[i], &img, 1.0);
            check_scale_all_threads(names[i], &img, 2.0);
        }
        image_free(&img);
    }
}

static void test_dataset_images(void)
{
#ifdef USE_STB
    const char *paths[] = {
        "images/portrait_512.png",
        "images/portrait_1024.png",
        "images/landscape_512.png",
        "images/landscape_1024.png"
    };

    for (int i = 0; i < 4; i++) {
        Image img;
        if (image_load(paths[i], &img) != 0) {
            printf("FALLA: no se pudo cargar %s\n", paths[i]);
            fails++;
            continue;
        }
        check_blur_all_threads(paths[i], &img);
        check_scale_all_threads(paths[i], &img, 0.5);
        check_scale_all_threads(paths[i], &img, 2.0);
        image_free(&img);
    }
#else
    printf("nota:  compilado sin stb_image; se omiten pruebas con PNG reales\n");
#endif
}

static void test_bench_wrappers(void)
{
    Image img = make_pattern(17, 13);
    Image ref_b = image_alloc(17, 13);
    Image got_b = image_alloc(17, 13);
    int nw = scaled_size(17, 0.5), nh = scaled_size(13, 0.5);
    Image ref_s = image_alloc(nw, nh);
    Image got_s = image_alloc(nw, nh);

    if (!img.data || !ref_b.data || !got_b.data || !ref_s.data || !got_s.data) {
        printf("FALLA: sin memoria en test_bench_wrappers\n");
        fails++;
    } else {
        blur_seq(img.data, ref_b.data, img.w, img.h);
        blur_pth(img.data, got_b.data, img.w, img.h, 4);
        int md = -1; long nd = -1;
        CHECK(image_compare(&ref_b, &got_b, &md, &nd) && md == 0 && nd == 0,
              "wrapper blur_pth coincide con blur_seq");

        scale_seq(img.data, img.w, img.h, ref_s.data, nw, nh);
        scale_pth(img.data, img.w, img.h, got_s.data, nw, nh, 4);
        md = -1; nd = -1;
        CHECK(image_compare(&ref_s, &got_s, &md, &nd) && md == 0 && nd == 0,
              "wrapper scale_pth coincide con scale_seq");
    }

    image_free(&img);
    image_free(&ref_b);
    image_free(&got_b);
    image_free(&ref_s);
    image_free(&got_s);
}

int main(void)
{
    test_invalid_inputs();
    test_synthetic_cases();
    test_bench_wrappers();
    test_dataset_images();

    printf("\n%s (fallas: %d)\n",
           fails ? "HAY FALLAS EN PTHREADS" : "TODAS LAS PRUEBAS PTHREADS OK",
           fails);
    return fails ? 1 : 0;
}
