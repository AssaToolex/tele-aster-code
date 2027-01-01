/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include <math.h>
#include "../asr_tiny_lib.h"
#include "test_framework.h"

int g_pass = 0, g_fail = 0;

int main(void)
{
    printf("== convert_slin16_to_float ==\n");

    int16_t z[4] = {0, 0, 0, 0};
    float f[4];
    convert_slin16_to_float(z, f, 4);
    for (int i = 0; i < 4; i++) TEST_DBL("zero → zero", f[i], 0.0, 1e-9);

    int16_t mx[1] = {32767};
    convert_slin16_to_float(mx, f, 1);
    TEST_DBL("max → ~1.0", f[0], 32767.0 / 32768.0, 1e-6);

    int16_t mn[1] = {-32768};
    convert_slin16_to_float(mn, f, 1);
    TEST_DBL("min → -1.0", f[0], -1.0, 1e-9);

    int16_t mid[] = {16384, -16384, 8192};
    convert_slin16_to_float(mid, f, 3);
    TEST_DBL("16384 → ~0.5", f[0], 0.5, 1e-3);
    TEST_DBL("-16384 → ~-0.5", f[1], -0.5, 1e-3);
    TEST_DBL("8192 → ~0.25", f[2], 0.25, 1e-3);

    int16_t small_i[] = {1000, -1000};
    float small_f[2];
    convert_slin16_to_float(small_i, small_f, 2);
    TEST_DBL("small pos", small_f[0], 1000.0/32768.0, 1e-5);
    TEST_DBL("small neg", small_f[1], -1000.0/32768.0, 1e-5);

    test_summary("convert_slin16_to_float");
    return g_fail ? 1 : 0;
}
