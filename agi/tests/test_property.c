/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "../asr_tiny_lib.h"
#include "test_framework.h"
#include "test_doubles.h"

int g_pass = 0, g_fail = 0;

static uint64_t rng_state = 0xCAFEBABE12345678ULL;

static uint64_t rng_next(void)
{
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

static int rng_range(int lo, int hi)
{
    return lo + (int)(rng_next() % (uint64_t)(hi - lo + 1));
}

static void random_string(char *buf, size_t size, const char *alpha)
{
    size_t n = (size_t)rng_range(0, (int)size - 1);
    size_t alen = strlen(alpha);
    for (size_t i = 0; i < n; i++)
        buf[i] = alpha[rng_next() % alen];
    buf[n] = '\0';
}

static void prop_events_safe(void)
{
    printf("== prop: process_event safe on garbage ==\n");
    const char *alpha = "{}[],:\"0123456789abcdefghijklmnopqrstuvwxyz \\\n\t";
    struct utterance_state u;
    for (int i = 0; i < 500; i++) {
        char buf[512];
        random_string(buf, sizeof(buf), alpha);
        utterance_reset(&u);
        int rc = process_event(buf, &u);
        TEST("no crash", rc == 0 || rc == -1);
    }
}

static void prop_partial_roundtrip(void)
{
    printf("== prop: partial preserved ==\n");
    for (int i = 0; i < 100; i++) {
        char text[128];
        size_t n = (size_t)rng_range(0, 60);
        for (size_t j = 0; j < n; j++) text[j] = 'a' + (rng_next() % 26);
        text[n] = '\0';

        char json[512];
        snprintf(json, sizeof(json),
                 "{\"type\":\"partial\",\"text\":\"%s\"}", text);

        struct utterance_state u;
        utterance_reset(&u);
        TEST_INT("rc", process_event(json, &u), 0);
        TEST_STR("preserved", u.partial, text);
    }
}

static void prop_beep_bounded(void)
{
    printf("== prop: beep bounded ==\n");
    for (int i = 0; i < 50; i++) {
        int freq = rng_range(100, 4000);
        int dur = rng_range(10, 200);
        double amp = rng_range(100, 32000);
        size_t n = 0;
        int16_t *b = generate_beep_samples(freq, dur, amp, 16000, &n);
        TEST("beep", b != NULL);
        if (!b) continue;
        int max_abs = 0;
        for (size_t j = 0; j < n; j++) if (abs(b[j]) > max_abs) max_abs = abs(b[j]);
        TEST("peak <= amp", max_abs <= (int)amp + 1);
        free(b);
    }
}

static void prop_convert_range(void)
{
    printf("== prop: slin16→float in [-1, 1] ==\n");
    for (int i = 0; i < 50; i++) {
        int16_t src[320];
        float dst[320];
        for (int j = 0; j < 320; j++)
            src[j] = (int16_t)(rng_range(-32768, 32767));
        convert_slin16_to_float(src, dst, 320);
        int ok = 1;
        for (int j = 0; j < 320; j++)
            if (dst[j] < -1.0f || dst[j] > 1.0f) { ok = 0; break; }
        TEST("range ok", ok);
    }
}

static void prop_runner_equivalent_to_parse(void)
{
    printf("== prop: runner matches direct parse ==\n");
    for (int i = 0; i < 20; i++) {
        char word[32];
        int wlen = rng_range(1, 10);
        for (int k = 0; k < wlen; k++) word[k] = 'a' + (rng_next() % 26);
        word[wlen] = '\0';

        char event[256];
        snprintf(event, sizeof(event),
                 "{\"type\":\"commit\",\"words\":[{\"text\":\"%s\"}]}", word);

        struct utterance_state direct;
        utterance_reset(&direct);
        process_event(event, &direct);

        mock_ops_reset();
        mock_ops_enqueue_push(event);

        struct utterance_runner r;
        runner_init(&r, NULL, &mock_tinyasr_ops);
        runner_start(&r, "ru", "ru", 4);
        runner_push(&r, (float[1]){0}, 1);

        TEST_STR("runner==parse", r.pending_final, direct.final_text);
        runner_free(&r);
    }
}

int main(void)
{
    rng_state = 0xCAFEBABE12345678ULL;
    prop_events_safe();
    prop_partial_roundtrip();
    prop_beep_bounded();
    prop_convert_range();
    prop_runner_equivalent_to_parse();
    test_summary("property-based");
    return g_fail ? 1 : 0;
}
