/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * app_asr_tiny.c — Asterisk application: on-device ASR via TinyASR (C API).
 *
 * Usage:
 *   ASRTiny(max_duration,beep_interval,webhook_url,webhook_bearer)
 *
 * Channel variables READ:
 *   ASRTINY_LANG              — language code (default "ru")
 *                               formats: "ru", "en,ru,uk", "en-ru-uk"
 *   ASRTINY_ECHO_DRAIN_MS     — silence after beep, ms (default 250)
 *   ASRTINY_WEBHOOK_INTERVAL  — min sec between webhooks (default 0)
 *
 * Channel variables SET:
 *   ASR_TEXT       — last completed sentence
 *   ASR_TEXT_ALL   — all sentences joined by spaces
 *   ASR_TEXT_1..N  — per-sentence text
 *   ASR_PARTIAL    — live partial of active sentence
 *   ASR_TURN       — number of completed sentences
 *   ASR_LANG       — language detected by TinyASR (multilang mode)
 *   ASR_STATUS     — OK | ERROR | TIMEOUT | HANGUP
 *
 * DTMF '*': force end of current utterance.
 */

#include "asterisk.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include <jansson.h>

#include "asterisk/app.h"
#include "asterisk/astobj2.h"
#include "asterisk/channel.h"
#include "asterisk/format.h"
#include "asterisk/format_cache.h"
#include "asterisk/logger.h"
#include "asterisk/module.h"
#include "asterisk/pbx.h"
#include "asterisk/strings.h"
#include "asterisk/utils.h"

#include "webhook.h"
#include "tinyasr.h"
#include "asr_tiny_lib.h"

#define ALL_TEXT_MAX          16384
#define BEEP_FREQ             880
#define BEEP_MS               80
#define BEEP_AMP              12000.0
#define BEEP_RATE             16000
#define TINYASR_BEAM          4
#define DEFAULT_LANG          "ru"
#define DEFAULT_ECHO_DRAIN_MS 250
#define DEFAULT_WH_INTERVAL   0

static const char app_name[] = "ASRTiny";
static tinyasr_models *g_models = NULL;

/* ------------------------------------------------------------------ */
/* Real tinyasr ops (thin wrappers, 5-arg session_new)                 */
/* ------------------------------------------------------------------ */

static void *real_session_new(void *models, const char *langs,
                              const char *start_lang, void *clock, int beam)
{
    const char *lang = (start_lang && start_lang[0]) ? start_lang : langs;
    char lang_buf[64];
    if (lang && strchr(lang, ',')) {
        /* dkaraush/tinyasr C API accepts one language; use first from list */
        size_t n = strcspn(lang, ",");
        if (n >= sizeof(lang_buf)) n = sizeof(lang_buf) - 1;
        memcpy(lang_buf, lang, n);
        lang_buf[n] = '\0';
        lang = lang_buf;
    }
    return tinyasr_session_new((tinyasr_models *)models,
                               lang,
                               (double (*)(void))clock,
                               (uint32_t)beam,
                               0, NULL, 0);
}

static void real_session_free(void *session)
{
    tinyasr_session_free((tinyasr_session *)session);
}

static const char *real_session_push(void *session,
                                     const float *pcm, size_t n)
{
    return tinyasr_session_push((tinyasr_session *)session, pcm, n);
}

static const char *real_session_finish(void *session)
{
    return tinyasr_session_finish((tinyasr_session *)session);
}

static const char *real_session_lang(void *session)
{
    return tinyasr_session_lang((tinyasr_session *)session);
}

const struct tinyasr_ops asr_tiny_real_ops = {
    .session_new    = real_session_new,
    .session_free   = real_session_free,
    .session_push   = real_session_push,
    .session_finish = real_session_finish,
    .session_lang   = real_session_lang,
};

/* ------------------------------------------------------------------ */
/* Beep                                                                */
/* ------------------------------------------------------------------ */

static int play_beep(struct ast_channel *chan, const int16_t *beep,
                     size_t nsamples)
{
    const size_t chunk = 320;
    size_t off = 0;

    while (off < nsamples) {
        size_t cur = (nsamples - off > chunk) ? chunk : (nsamples - off);
        struct ast_frame f = {
            .frametype = AST_FRAME_VOICE,
            .subclass.format = ast_format_slin16,
            .data.ptr = (void *)(beep + off),
            .datalen = (int)(cur * sizeof(int16_t)),
            .samples = (int)cur,
        };
        if (ast_write(chan, &f)) return -1;
        off += cur;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Webhook                                                             */
/* ------------------------------------------------------------------ */

static void fire_webhook(struct ast_channel *chan,
                         const char *url_tmpl,
                         const char *bearer,
                         const char *text,
                         int turn,
                         int64_t elapsed_ms)
{
    struct webhook_job *job;
    json_t *root;
    char *payload;
    char url_subst[1024];
    const char *caller_num;
    const char *allow = getenv("ASRTINY_WEBHOOK_ALLOW_PREFIX");
    const char *insecure = getenv("ASRTINY_WEBHOOK_INSECURE_TLS");

    if (ast_strlen_zero(url_tmpl) || ast_strlen_zero(text)) {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "SKIPPED");
        return;
    }

    pbx_substitute_variables_helper(chan, url_tmpl, url_subst,
                                    sizeof(url_subst) - 1);
    url_subst[sizeof(url_subst) - 1] = '\0';
    if (ast_strlen_zero(url_subst)) {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "SKIPPED");
        return;
    }

    if (!url_has_allowed_prefix(url_subst, allow)) {
        ast_log(LOG_WARNING, "ASRTiny: webhook URL blocked by ASRTINY_WEBHOOK_ALLOW_PREFIX\n");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "BLOCKED");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "allowlist");
        return;
    }

    caller_num = S_COR(ast_channel_caller(chan)->id.number.valid,
                       ast_channel_caller(chan)->id.number.str, "");

    root = json_pack("{s:s, s:i, s:I, s:s, s:s, s:s}",
                     "text", text,
                     "turn", turn,
                     "duration_ms", (json_int_t)elapsed_ms,
                     "caller", caller_num,
                     "channel", ast_channel_name(chan),
                     "uniqueid", ast_channel_uniqueid(chan));
    if (!root) {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "ERROR");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "json_pack");
        return;
    }

    payload = json_dumps(root, JSON_COMPACT | JSON_ENSURE_ASCII);
    json_decref(root);
    if (!payload) {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "ERROR");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "json_dumps");
        return;
    }

    job = ast_calloc(1, sizeof(*job));
    if (!job) {
        ast_free(payload);
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "ERROR");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "oom");
        return;
    }

    job->url        = ast_strdup(url_subst);
    job->payload    = ast_strdup(payload);
    job->bearer     = ast_strdup(bearer ? bearer : "");
    job->timeout_ms = 5000;
    job->insecure_tls = (insecure && strcmp(insecure, "1") == 0) ? 1 : 0;
    ast_free(payload);

    if (!job->url || !job->payload || !job->bearer) {
        webhook_free(job);
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "ERROR");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "oom");
        return;
    }
    if (webhook_fire_async(job) == 0) {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "QUEUED");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "");
    } else {
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_STATUS", "ERROR");
        pbx_builtin_setvar_helper(chan, "ASR_WEBHOOK_LAST_ERROR", "queue");
    }
}

/* ------------------------------------------------------------------ */
/* Per-call state + finalizer                                          */
/* ------------------------------------------------------------------ */

struct call_state {
    struct ast_channel *chan;
    const char *webhook_url;
    const char *webhook_bearer;

    int16_t *beep;
    size_t beep_n;
    int beep_interval;
    int echo_drain_ms;
    int webhook_interval;

    time_t last_beep;
    time_t last_webhook;
    struct timeval suppress_until;

    int turn;
    char all_text[ALL_TEXT_MAX];
    char last_lang[LANG_MAX];
    struct timeval overall_start;
};

static void finalize_utterance(struct call_state *st,
                               struct utterance_runner *runner)
{
    if (!runner->has_pending_final || !runner->pending_final[0]) return;

    int64_t elapsed = ast_tvdiff_ms(ast_tvnow(), st->overall_start);
    const char *text = runner->pending_final;
    char var[32];

    st->turn++;

    pbx_builtin_setvar_helper(st->chan, "ASR_TEXT", text);

    snprintf(var, sizeof(var), "ASR_TEXT_%d", st->turn);
    pbx_builtin_setvar_helper(st->chan, var, text);

    if (st->all_text[0])
        strncat(st->all_text, " ",
                sizeof(st->all_text) - strlen(st->all_text) - 1);
    strncat(st->all_text, text,
            sizeof(st->all_text) - strlen(st->all_text) - 1);
    pbx_builtin_setvar_helper(st->chan, "ASR_TEXT_ALL", st->all_text);

    snprintf(var, sizeof(var), "%d", st->turn);
    pbx_builtin_setvar_helper(st->chan, "ASR_TURN", var);

    if (runner->pending_lang[0] &&
        strcmp(runner->pending_lang, st->last_lang) != 0) {
        pbx_builtin_setvar_helper(st->chan, "ASR_LANG",
                                  runner->pending_lang);
        ast_copy_string(st->last_lang, runner->pending_lang,
                        sizeof(st->last_lang));
    }

    time_t now = time(NULL);
    if (st->webhook_interval == 0 ||
        now - st->last_webhook >= st->webhook_interval) {
        fire_webhook(st->chan, st->webhook_url, st->webhook_bearer,
                     text, st->turn, elapsed);
        st->last_webhook = now;
    }

    if (st->beep && st->beep_interval > 0 &&
        now - st->last_beep >= st->beep_interval) {
        if (play_beep(st->chan, st->beep, st->beep_n) == 0) {
            st->last_beep = now;
            st->suppress_until = ast_tvnow();
            st->suppress_until.tv_usec +=
                (BEEP_MS + st->echo_drain_ms) * 1000;
            if (st->suppress_until.tv_usec >= 1000000) {
                st->suppress_until.tv_sec +=
                    st->suppress_until.tv_usec / 1000000;
                st->suppress_until.tv_usec %= 1000000;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Application                                                         */
/* ------------------------------------------------------------------ */

AST_DECLARE_APP_ARGS(asrtiny_args,
    AST_APP_ARG(max_duration);
    AST_APP_ARG(beep_interval);
    AST_APP_ARG(webhook_url);
    AST_APP_ARG(webhook_bearer);
);

static int asrtiny_exec(struct ast_channel *chan, const char *data)
{
    char *args_data;
    struct ast_format *orig_read = NULL, *orig_write = NULL;
    int maxdur = 120;
    int hangup = 0, timeout = 0, error = 0;
    struct utterance_runner runner;
    float *pcm_buf = NULL;
    size_t pcm_buf_size = 0;

    memset(&runner, 0, sizeof(runner));
    char raw_lang[64] = DEFAULT_LANG;
    char langs[64] = "";
    char start_lang[16] = "";
    struct call_state st;
    const char *tmp;

    if (!g_models) {
        ast_log(LOG_ERROR, "ASRTiny: models not loaded\n");
        pbx_builtin_setvar_helper(chan, "ASR_STATUS", "ERROR");
        return 0;
    }

    args_data = ast_strdupa(data ? data : "");
    AST_STANDARD_APP_ARGS(asrtiny_args, args_data);

    memset(&st, 0, sizeof(st));
    st.chan = chan;

    maxdur = parse_int_default(asrtiny_args.max_duration, 120, 1, 86400);
    st.beep_interval = parse_int_default(asrtiny_args.beep_interval, 0, 0, 3600);
    if (!ast_strlen_zero(asrtiny_args.webhook_url))
        st.webhook_url = asrtiny_args.webhook_url;
    if (!ast_strlen_zero(asrtiny_args.webhook_bearer))
        st.webhook_bearer = asrtiny_args.webhook_bearer;

    if ((tmp = pbx_builtin_getvar_helper(chan, "ASRTINY_LANG")) &&
        !ast_strlen_zero(tmp)) {
        ast_copy_string(raw_lang, tmp, sizeof(raw_lang));
    }
    if (normalize_langs(raw_lang, langs, sizeof(langs)) < 0) {
        ast_log(LOG_WARNING, "ASRTiny: bad ASRTINY_LANG '%s', using %s\n",
                raw_lang, DEFAULT_LANG);
        ast_copy_string(langs, DEFAULT_LANG, sizeof(langs));
    }
    const char *comma = strchr(langs, ',');
    size_t startlen = comma ? (size_t)(comma - langs) : strlen(langs);
    if (startlen >= sizeof(start_lang)) startlen = sizeof(start_lang) - 1;
    memcpy(start_lang, langs, startlen);
    start_lang[startlen] = '\0';

    st.echo_drain_ms = DEFAULT_ECHO_DRAIN_MS;
    if ((tmp = pbx_builtin_getvar_helper(chan, "ASRTINY_ECHO_DRAIN_MS")) &&
        !ast_strlen_zero(tmp)) {
        int v = atoi(tmp);
        if (v >= 0 && v <= 5000) st.echo_drain_ms = v;
    }
    st.webhook_interval = DEFAULT_WH_INTERVAL;
    if ((tmp = pbx_builtin_getvar_helper(chan, "ASRTINY_WEBHOOK_INTERVAL")) &&
        !ast_strlen_zero(tmp)) {
        int v = atoi(tmp);
        if (v >= 0) st.webhook_interval = v;
    }

    if (ast_answer(chan)) return -1;

    orig_read = ast_channel_readformat(chan);
    if (orig_read) ao2_ref(orig_read, +1);
    orig_write = ast_channel_writeformat(chan);
    if (orig_write) ao2_ref(orig_write, +1);

    if (ast_set_read_format(chan, ast_format_slin16) ||
        ast_set_write_format(chan, ast_format_slin16)) {
        ast_log(LOG_ERROR, "ASRTiny: cannot set slin16\n");
        goto cleanup;
    }

    if (st.beep_interval > 0) {
        st.beep = generate_beep_samples(BEEP_FREQ, BEEP_MS, BEEP_AMP,
                                        BEEP_RATE, &st.beep_n);
        if (!st.beep) st.beep_interval = 0;
    }

    pcm_buf_size = 4096;
    pcm_buf = ast_malloc(pcm_buf_size * sizeof(float));
    if (!pcm_buf) { error = 1; goto cleanup; }

    runner_init(&runner, g_models, &asr_tiny_real_ops);
    if (runner_start(&runner, langs, start_lang, TINYASR_BEAM) < 0) {
        ast_log(LOG_ERROR, "ASRTiny: runner_start failed (langs=%s)\n", langs);
        error = 1;
        goto cleanup;
    }
    ast_log(LOG_DEBUG,
            "ASRTiny: started langs=%s start=%s echo_drain=%dms\n",
            langs, start_lang, st.echo_drain_ms);

    st.overall_start = ast_tvnow();

    while (!hangup && !timeout && !error) {
        if (ast_check_hangup(chan)) { hangup = 1; break; }
        if (ast_tvdiff_ms(ast_tvnow(), st.overall_start) >=
            (int64_t)maxdur * 1000) {
            timeout = 1;
            break;
        }

        int wf = ast_waitfor(chan, 50);
        if (wf < 0) { hangup = 1; break; }

        if (wf > 0) {
            struct ast_frame *fr = ast_read(chan);
            if (!fr) { hangup = 1; break; }

            if ((fr->frametype == AST_FRAME_DTMF_END
                 || fr->frametype == AST_FRAME_DTMF)
                && fr->subclass.integer == '*') {
                if (runner_finish(&runner) == 1) {
                    finalize_utterance(&st, &runner);
                    if (runner_reset(&runner, langs, start_lang,
                                     TINYASR_BEAM) < 0) {
                        ast_log(LOG_ERROR, "ASRTiny: reset failed\n");
                        error = 1;
                    }
                }
                ast_frfree(fr);
                continue;
            }

            if (fr->frametype == AST_FRAME_VOICE
                && ast_format_cmp(fr->subclass.format,
                                  ast_format_slin16)
                   != AST_FORMAT_CMP_NOT_EQUAL
                && fr->datalen > 1
                && ast_tvcmp(ast_tvnow(), st.suppress_until) >= 0) {

                size_t nsamples = (size_t)fr->datalen / sizeof(int16_t);
                if (nsamples > pcm_buf_size) {
                    float *nb = ast_realloc(pcm_buf,
                                            nsamples * sizeof(float));
                    if (!nb) { error = 1; ast_frfree(fr); break; }
                    pcm_buf = nb;
                    pcm_buf_size = nsamples;
                }
                convert_slin16_to_float((const int16_t *)fr->data.ptr,
                                        pcm_buf, nsamples);

                int rc = runner_push(&runner, pcm_buf, nsamples);
                if (rc < 0) {
                    ast_log(LOG_WARNING, "ASRTiny: runner_push error\n");
                    error = 1;
                    ast_frfree(fr);
                    break;
                }
                if (rc == 1) {
                    finalize_utterance(&st, &runner);
                    if (runner_reset(&runner, langs, start_lang,
                                     TINYASR_BEAM) < 0) {
                        ast_log(LOG_ERROR, "ASRTiny: reset failed\n");
                        error = 1;
                        ast_frfree(fr);
                        break;
                    }
                }
            }
            ast_frfree(fr);
        }

        if (runner.utt.partial[0]) {
            pbx_builtin_setvar_helper(chan, "ASR_PARTIAL",
                                      runner.utt.partial);
        }
    }

    if (!error && runner.session) {
        if (runner_finish(&runner) == 1 && runner.pending_final[0]) {
            finalize_utterance(&st, &runner);
        }
    }

cleanup:
    runner_free(&runner);
    ast_free(pcm_buf);
    ast_free(st.beep);

    if (orig_read) {
        ast_set_read_format(chan, orig_read);
        ao2_cleanup(orig_read);
    }
    if (orig_write) {
        ast_set_write_format(chan, orig_write);
        ao2_cleanup(orig_write);
    }

    pbx_builtin_setvar_helper(chan, "ASR_TEXT_ALL", st.all_text);
    if (error) {
        pbx_builtin_setvar_helper(chan, "ASR_STATUS", "ERROR");
    } else if (hangup) {
        pbx_builtin_setvar_helper(chan, "ASR_STATUS", "HANGUP");
    } else if (timeout) {
        pbx_builtin_setvar_helper(chan, "ASR_STATUS", "TIMEOUT");
    } else {
        pbx_builtin_setvar_helper(chan, "ASR_STATUS", "OK");
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Module lifecycle                                                    */
/* ------------------------------------------------------------------ */

static void *read_file(const char *path, long *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0) { fclose(f); return NULL; }

    void *buf = ast_malloc(len);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, len, f) != (size_t)len) {
        ast_free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = len;
    return buf;
}

static int load_module(void)
{
    const char *asr_path = getenv("TINYASR_ASR_PATH");
    const char *vad_path = getenv("TINYASR_VAD_PATH");
    char err[256] = { 0 };

    if (!asr_path || !vad_path) {
        ast_log(LOG_ERROR,
                "ASRTiny: set TINYASR_ASR_PATH and TINYASR_VAD_PATH\n");
        return AST_MODULE_LOAD_DECLINE;
    }

    long asr_len = 0, vad_len = 0;
    void *asr_bytes = read_file(asr_path, &asr_len);
    void *vad_bytes = read_file(vad_path, &vad_len);
    if (!asr_bytes || !vad_bytes) {
        ast_log(LOG_ERROR, "ASRTiny: cannot read model files\n");
        ast_free(asr_bytes);
        ast_free(vad_bytes);
        return AST_MODULE_LOAD_DECLINE;
    }

    g_models = tinyasr_load(asr_bytes, (size_t)asr_len,
                            vad_bytes, (size_t)vad_len,
                            err, sizeof(err));
    ast_free(asr_bytes);
    ast_free(vad_bytes);

    if (!g_models) {
        ast_log(LOG_ERROR, "ASRTiny: tinyasr_load failed: %s\n", err);
        return AST_MODULE_LOAD_DECLINE;
    }

    tinyasr_set_threads(g_models, 2);
    ast_log(LOG_NOTICE, "ASRTiny: models loaded (version %u)\n",
            tinyasr_version());

    return ast_register_application_xml(app_name, asrtiny_exec);
}

static int unload_module(void)
{
    int rc = ast_unregister_application(app_name);

    webhook_shutdown();

    for (int i = 0; i < 100; i++) {
        if (webhook_active_count() == 0) break;
        usleep(100 * 1000);
    }
    if (webhook_active_count() > 0) {
        ast_log(LOG_WARNING,
                "ASRTiny: %d webhook(s) still active at unload\n",
                webhook_active_count());
    }

    if (g_models) {
        tinyasr_free(g_models);
        g_models = NULL;
    }
    return rc;
}

AST_MODULE_INFO(ASTERISK_GPL_KEY, AST_MODFLAG_DEFAULT, "TinyASR on-device ASR application",
    .support_level = AST_MODULE_SUPPORT_EXTENDED,
    .load = load_module,
    .unload = unload_module,
);
