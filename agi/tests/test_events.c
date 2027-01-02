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
    TEST_INT("norm spaces", normalize_langs("en ru uk", out, sizeof(out)), 0);
    TEST_STR("norm spaces result", out, "en,ru,uk");
    TEST_INT("norm semicolon", normalize_langs("EN;RU;UK", out, sizeof(out)), 0);
    TEST_STR("norm semicolon result", out, "en,ru,uk");
    TEST_INT("norm mixed", normalize_langs(" en, ru-uk;de ", out, sizeof(out)), 0);
    TEST_STR("norm mixed result", out, "en,ru,uk,de");
    TEST_INT("norm trailing comma", normalize_langs("ru,,en,", out, sizeof(out)), 0);
    TEST_STR("norm trailing comma result", out, "ru,en");
    TEST_INT("norm null input", normalize_langs(NULL, out, sizeof(out)), -1);
    TEST_INT("norm null out", normalize_langs("ru", NULL, sizeof(out)), -1);
    TEST_INT("norm zero size", normalize_langs("ru", out, 0), -1);

    /* more process_event cases */
    utterance_reset(&u);
    process_event("{\"type\":\"commit\",\"words\":[{\"text\":\"hi\"}]}", &u);
    process_event("{\"type\":\"partial\",\"text\":\"ignored\"}", &u);
    TEST_INT("eou keeps final", process_event("{\"type\":\"eou\"}", &u), 0);
    TEST_STR("eou keeps final text", u.final_text, "hi");

    utterance_reset(&u);
    TEST_INT("commit empty words", process_event("{\"type\":\"commit\",\"words\":[]}", &u), 0);
    TEST_INT("commit empty final_ready", u.final_ready, 1);
    TEST_STR("commit empty text", u.final_text, "");

    utterance_reset(&u);
    TEST_INT("commit no words field", process_event("{\"type\":\"commit\"}", &u), 0);
    TEST_INT("commit no words ready", u.final_ready, 1);

    utterance_reset(&u);
    TEST_INT("language empty ignored", process_event("{\"type\":\"language\",\"lang\":\"\"}", &u), 0);
    TEST_STR("language empty no change", u.detected_lang, "");

    utterance_reset(&u);
    TEST_INT("partial missing fields", process_event("{\"type\":\"partial\"}", &u), 0);
    TEST_STR("partial missing becomes empty", u.partial, "");

    utterance_reset(&u);
    TEST_INT("process_events invalid json", process_events("[not json", &u), -1);
    TEST_INT("process_events scalar json", process_events("123", &u), -1);

    utterance_reset(&u);
    TEST_INT("append null args", utterance_append(&u, NULL), -1);
    TEST_INT("append ok", utterance_append(&u, "hello"), 0);
    TEST_INT("append second", utterance_append(&u, "world"), 0);
    TEST_STR("append joined", u.final_text, "hello world");

    test_summary("process_event");
    return g_fail ? 1 : 0;
}
