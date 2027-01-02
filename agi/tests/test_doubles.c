/* SPDX-License-Identifier: GPL-2.0-only */
#include "test_doubles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE_MAX 32

static const char *g_push_queue[QUEUE_MAX];
static int g_push_pos = 0;
static int g_push_len = 0;
static const char *g_finish_event = NULL;
static int g_fail_session_new = 0;
static int g_fail_push = 0;
static int g_fail_finish = 0;
static int g_session_new_calls = 0;
static int g_session_free_calls = 0;
static int g_push_calls = 0;
static int g_finish_calls = 0;
static char g_last_lang[64] = "";
static char g_last_start_lang[64] = "";

void mock_ops_reset(void)
{
    g_push_pos = 0;
    g_push_len = 0;
    g_finish_event = NULL;
    g_fail_session_new = 0;
    g_fail_push = 0;
    g_fail_finish = 0;
    g_session_new_calls = 0;
    g_session_free_calls = 0;
    g_push_calls = 0;
    g_finish_calls = 0;
    g_last_lang[0] = '\0';
    g_last_start_lang[0] = '\0';
}

void mock_ops_enqueue_push(const char *event_json)
{
    if (g_push_len < QUEUE_MAX)
        g_push_queue[g_push_len++] = event_json;
}

void mock_ops_set_finish(const char *event_json) { g_finish_event = event_json; }
void mock_ops_fail_on_session_new(void) { g_fail_session_new = 1; }
void mock_ops_fail_on_push(void)        { g_fail_push = 1; }
void mock_ops_fail_on_finish(void)      { g_fail_finish = 1; }

int mock_ops_session_new_calls(void)  { return g_session_new_calls; }
int mock_ops_session_free_calls(void) { return g_session_free_calls; }
int mock_ops_push_calls(void)         { return g_push_calls; }
int mock_ops_finish_calls(void)       { return g_finish_calls; }
const char *mock_ops_last_lang(void)  { return g_last_lang; }
const char *mock_ops_last_start_lang(void) { return g_last_start_lang; }

static void *mock_session_new(void *models, const char *langs,
                              const char *start_lang, void *clock, int beam)
{
    (void)models; (void)clock; (void)beam;
    g_session_new_calls++;
    snprintf(g_last_lang, sizeof(g_last_lang), "%s", langs ? langs : "");
    snprintf(g_last_start_lang, sizeof(g_last_start_lang), "%s",
             start_lang ? start_lang : "");
    if (g_fail_session_new) return NULL;
    return (void *)0x1234;
}

static void mock_session_free(void *session)
{
    (void)session;
    g_session_free_calls++;
}

static const char *mock_session_push(void *session,
                                     const float *pcm, size_t n)
{
    (void)session; (void)pcm; (void)n;
    g_push_calls++;
    if (g_fail_push) return NULL;
    if (g_push_pos < g_push_len)
        return g_push_queue[g_push_pos++];
    return NULL;
}

static const char *mock_session_finish(void *session)
{
    (void)session;
    g_finish_calls++;
    if (g_fail_finish) return NULL;
    return g_finish_event;
}

static const char *mock_session_lang(void *session)
{
    (void)session;
    return g_last_start_lang;
}

const struct tinyasr_ops mock_tinyasr_ops = {
    .session_new    = mock_session_new,
    .session_free   = mock_session_free,
    .session_push   = mock_session_push,
    .session_finish = mock_session_finish,
    .session_lang   = mock_session_lang,
};
