/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include <string.h>
#include "../asr_tiny_lib.h"
#include "test_framework.h"
#include "test_doubles.h"

int g_pass = 0, g_fail = 0;

static float pcm_silence[320] = {0};

static void suite_happy_path(void)
{
    printf("== runner: happy path ==\n");
    mock_ops_reset();
    mock_ops_enqueue_push("{\"type\":\"partial\",\"text\":\"hel\"}");
    mock_ops_enqueue_push("{\"type\":\"partial\",\"text\":\"hello\"}");
    mock_ops_enqueue_push(
        "{\"type\":\"commit\",\"words\":[{\"text\":\"hello\"}]}");

    struct utterance_runner r;
    runner_init(&r, NULL, &mock_tinyasr_ops);
    TEST_INT("start", runner_start(&r, "ru", "ru", 4), 0);
    TEST_INT("push1", runner_push(&r, pcm_silence, 320), 0);
    TEST_STR("partial1", r.utt.partial, "hel");
    TEST_INT("push2", runner_push(&r, pcm_silence, 320), 0);
    TEST_STR("partial2", r.utt.partial, "hello");
    TEST_INT("push3 final", runner_push(&r, pcm_silence, 320), 1);
    TEST_STR("pending final", r.pending_final, "hello");
    runner_free(&r);
    TEST_INT("freed", mock_ops_session_free_calls(), 1);
}

static void suite_lang_passthrough(void)
{
    printf("== lang passthrough ==\n");
    struct utterance_runner r;

    mock_ops_reset();
    runner_init(&r, NULL, &mock_tinyasr_ops);
    runner_start(&r, "en,ru,uk", "en", 4);
    TEST_STR("langs", mock_ops_last_lang(), "en,ru,uk");
    TEST_STR("start", mock_ops_last_start_lang(), "en");
    runner_free(&r);

    mock_ops_reset();
    runner_init(&r, NULL, &mock_tinyasr_ops);
    runner_start(&r, "ru", "ru", 4);
    TEST_STR("langs ru", mock_ops_last_lang(), "ru");
    runner_free(&r);
}

static void suite_lang_event(void)
{
    printf("== language event updates pending_lang ==\n");
    mock_ops_reset();
    mock_ops_enqueue_push("{\"type\":\"language\",\"lang\":\"uk\"}");
    mock_ops_enqueue_push(
        "{\"type\":\"commit\",\"words\":[{\"text\":\"привіт\"}]}");

    struct utterance_runner r;
    runner_init(&r, NULL, &mock_tinyasr_ops);
    runner_start(&r, "en,ru,uk", "en", 4);
    runner_push(&r, pcm_silence, 320);
    runner_push(&r, pcm_silence, 320);
    TEST_STR("pending lang", r.pending_lang, "uk");
    TEST_STR("pending final", r.pending_final, "привіт");
    runner_free(&r);
}

static void suite_reset_atomic(void)
{
    printf("== reset atomic ==\n");
    mock_ops_reset();
    struct utterance_runner r;
    runner_init(&r, NULL, &mock_tinyasr_ops);
    runner_start(&r, "ru", "ru", 4);
    TEST_INT("sessions", mock_ops_session_new_calls(), 1);

    mock_ops_fail_on_session_new();
    TEST_INT("reset fails", runner_reset(&r, "ru", "ru", 4), -1);
    TEST_INT("old not freed", mock_ops_session_free_calls(), 0);
    TEST("session intact", r.session != NULL);
    runner_free(&r);
}

static void suite_errors_and_finish(void)
{
    printf("== runner: errors/finish ==\n");
    struct utterance_runner r;

    mock_ops_reset();
    runner_init(&r, NULL, &mock_tinyasr_ops);
    TEST_INT("push no session", runner_push(&r, pcm_silence, 320), -1);
    TEST_INT("finish no session", runner_finish(&r), -1);

    TEST_INT("start ok", runner_start(&r, "ru", "ru", 4), 0);
    TEST_INT("double start fails", runner_start(&r, "ru", "ru", 4), -1);

    mock_ops_enqueue_push("{\"type\":\"partial\",\"text\":\"draft\"}");
    TEST_INT("push partial", runner_push(&r, pcm_silence, 320), 0);
    mock_ops_set_finish(NULL);
    TEST_INT("finish uses partial", runner_finish(&r), 1);
    TEST_STR("finish pending", r.pending_final, "draft");
    runner_free(&r);

    mock_ops_reset();
    runner_init(&r, NULL, &mock_tinyasr_ops);
    runner_start(&r, "ru", "ru", 4);
    TEST_INT("reset success", runner_reset(&r, "en", "en", 4), 0);
    TEST_INT("old freed on reset", mock_ops_session_free_calls(), 1);
    TEST_INT("new session created", mock_ops_session_new_calls(), 2);
    runner_free(&r);
}

int main(void)
{
    suite_happy_path();
    suite_lang_passthrough();
    suite_lang_event();
    suite_reset_atomic();
    suite_errors_and_finish();
    test_summary("utterance_runner");
    return g_fail ? 1 : 0;
}
