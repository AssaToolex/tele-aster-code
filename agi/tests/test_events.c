/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include <string.h>
#include "../asr_tiny_lib.h"
#include "test_framework.h"

int g_pass = 0, g_fail = 0;

int main(void)
{
    struct utterance_state u;

    printf("== process_event ==\n");

    utterance_reset(&u);
    TEST_INT("partial text",
        process_event("{\"type\":\"partial\",\"text\":\"hello\"}", &u), 0);
    TEST_STR("partial value", u.partial, "hello");
    TEST_INT("partial not final", u.final_ready, 0);

    utterance_reset(&u);
    TEST_INT("partial open+tail",
        process_event("{\"type\":\"partial\",\"open\":\"hel\",\"tail\":\"lo\"}", &u), 0);
    TEST_STR("partial combined", u.partial, "hello");

    utterance_reset(&u);
    TEST_INT("commit single",
        process_event("{\"type\":\"commit\",\"words\":[{\"text\":\"hello\"}]}", &u), 0);
    TEST_STR("commit single text", u.final_text, "hello");
    TEST_INT("commit final_ready", u.final_ready, 1);

    utterance_reset(&u);
    TEST_INT("commit multi",
        process_event(
            "{\"type\":\"commit\",\"words\":["
            "{\"text\":\"hello\"},{\"text\":\"world\"},{\"text\":\"!\"}]}",
            &u), 0);
    TEST_STR("commit multi text", u.final_text, "hello world !");

    utterance_reset(&u);
    process_event("{\"type\":\"partial\",\"text\":\"abc\"}", &u);
    TEST_INT("eou", process_event("{\"type\":\"eou\"}", &u), 0);
    TEST_INT("eou flag", u.eou, 1);
    TEST_STR("eou from partial", u.final_text, "abc");

    utterance_reset(&u);
    TEST_INT("language event",
        process_event("{\"type\":\"language\",\"lang\":\"uk\"}", &u), 0);
    TEST_STR("detected_lang", u.detected_lang, "uk");

    utterance_reset(&u);
    TEST_INT("unknown type ok",
        process_event("{\"type\":\"tick\"}", &u), 0);
    TEST_INT("unknown no final", u.final_ready, 0);

    TEST_INT("no type", process_event("{\"text\":\"x\"}", &u), -1);
    TEST_INT("malformed", process_event("{not json", &u), -1);
    TEST_INT("NULL input", process_event(NULL, &u), -1);

    utterance_reset(&u);
    TEST_INT("pe array",
        process_events(
            "[{\"type\":\"partial\",\"text\":\"a\"},"
            " {\"type\":\"commit\",\"words\":[{\"text\":\"ab\"}]}]", &u), 0);
    TEST_STR("pe array final", u.final_text, "ab");

    utterance_reset(&u);
    TEST_INT("pe empty array", process_events("[]", &u), 0);
    TEST_INT("pe empty no final", u.final_ready, 0);

    /* normalize_langs */
    char out[32];
    TEST_INT("norm ru", normalize_langs("ru", out, sizeof(out)), 0);
    TEST_STR("norm ru result", out, "ru");
    TEST_INT("norm csv", normalize_langs("en,ru,uk", out, sizeof(out)), 0);
    TEST_STR("norm csv result", out, "en,ru,uk");
    TEST_INT("norm dash", normalize_langs("en-ru-uk", out, sizeof(out)), 0);
    TEST_STR("norm dash result", out, "en,ru,uk");
    TEST_INT("norm empty", normalize_langs("", out, sizeof(out)), -1);

    test_summary("process_event");
    return g_fail ? 1 : 0;
}
