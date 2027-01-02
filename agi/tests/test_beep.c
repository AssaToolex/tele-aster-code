/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../asr_tiny_lib.h"
#include "test_framework.h"

int g_pass = 0, g_fail = 0;

int main(void)
{
    size_t n = 0;
    printf("== generate_beep_samples ==\n");

    int16_t *b = generate_beep_samples(880, 80, 12000.0, 16000, &n);
    TEST("beep not NULL", b != NULL);
    TEST_INT("80ms @ 16kHz", n, 1280);
    TEST("first sample small", abs(b[0]) < 1000);
    TEST("last sample small", abs(b[n - 1]) < 1000);

    int max_abs = 0;
    for (size_t i = 0; i < n; i++) if (abs(b[i]) > max_abs) max_abs = abs(b[i]);
    TEST("peak near amplitude", max_abs > 11000 && max_abs <= 12000);
    free(b);

    b = generate_beep_samples(880, 50, 0.0, 16000, &n);
    TEST("amp 0 not NULL", b != NULL);
    int all_zero = 1;
    for (size_t i = 0; i < n; i++) if (b[i] != 0) { all_zero = 0; break; }
    TEST("amp 0 all zero", all_zero);
    free(b);

    TEST("freq 0 NULL", generate_beep_samples(0, 80, 1000.0, 16000, &n) == NULL);
    TEST("dur 0 NULL", generate_beep_samples(880, 0, 1000.0, 16000, &n) == NULL);
    TEST("rate 0 NULL", generate_beep_samples(880, 80, 1000.0, 0, &n) == NULL);
    TEST("amp neg NULL", generate_beep_samples(880, 80, -100.0, 16000, &n) == NULL);
    TEST("amp too large NULL", generate_beep_samples(880, 80, 40000.0, 16000, &n) == NULL);

    b = generate_beep_samples(880, 10, 1000.0, 16000, NULL);
    TEST("out_n NULL ok", b != NULL);
    free(b);

    test_summary("generate_beep_samples");
    return g_fail ? 1 : 0;
}
