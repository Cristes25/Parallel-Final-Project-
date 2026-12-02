/* Pruebas con imagenes diminutas verificables a mano. Uso: make test */
#include <stdio.h>
#include <string.h>
#include "image.h"
#include "kernels.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FALLA: %s\n", msg); fails++; } \
                              else printf("ok:    %s\n", msg); } while (0)

int main(void)
{
    /* 4x4 con valores 1..16 */
    unsigned char a[16], out[16];
    for (int i = 0; i < 16; i++) a[i] = (unsigned char)(i + 1);

    blur_seq(a, out, 4, 4);
    /* esquina (0,0): vecinos validos 1,2,5,6 = 14 -> (14+4)/9 = 2 (zero-padding, sigue /9) */
    CHECK(out[0] == 2, "blur esquina (0,0) == 2");
    /* interior (1,1): 1,2,3,5,6,7,9,10,11 = 54 -> 6 */
    CHECK(out[1 * 4 + 1] == 6, "blur interior (1,1) == 6");

    /* imagen constante 90: interior queda 90, esquina 40 (4*90/9) -> NO renormaliza */
    unsigned char c[16], co[16];
    memset(c, 90, 16);
    blur_seq(c, co, 4, 4);
    CHECK(co[1 * 4 + 1] == 90, "blur constante: interior == 90");
    CHECK(co[0] == 40, "blur constante: esquina == 40 (sin renormalizar)");
    CHECK(co[1] == 60, "blur constante: borde == 60 (6*90/9)");

    /* Escalado */
    unsigned char s[16];
    scale_seq(a, 4, 4, s, 4, 4);
    CHECK(memcmp(a, s, 16) == 0, "scale 1.0x == identidad");

    unsigned char up[64];
    scale_seq(c, 4, 4, up, 8, 8);
    int allc = 1;
    for (int i = 0; i < 64; i++) if (up[i] != 90) allc = 0;
    CHECK(allc, "scale 2.0x de imagen constante sigue constante");

    CHECK(scaled_size(512, 0.5) == 256 && scaled_size(512, 2.0) == 1024,
          "tamanos destino 512 -> 256 / 1024");

    unsigned char two[4] = { 0, 100, 100, 200 }, up2[16];
    scale_seq(two, 2, 2, up2, 4, 4);
    CHECK(up2[0] == 0 && up2[3] == 100 && up2[12] == 100 && up2[15] == 200,
          "scale 2.0x: esquinas = pixeles originales (clamp)");

    unsigned char dn[4];
    scale_seq(a, 4, 4, dn, 2, 2);
    CHECK(dn[0] == 4 && dn[1] == 6 && dn[2] == 12 && dn[3] == 14,
          "scale 0.5x de 4x4 (1..16) == {4,6,12,14}");

    /* image_compare */
    Image A = { 4, 4, a }, B = { 4, 4, s };
    int md; long nd;
    CHECK(image_compare(&A, &B, &md, &nd) == 1 && md == 0, "compare: identicas");
    s[5] += 3;
    CHECK(image_compare(&A, &B, &md, &nd) == 0 && md == 3 && nd == 1,
          "compare: detecta 1 pixel distinto (dif 3)");

    printf("\n%s\n", fails ? "HAY FALLAS" : "TODAS LAS PRUEBAS OK");
    return fails ? 1 : 0;
}
