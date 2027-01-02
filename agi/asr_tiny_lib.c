/* SPDX-License-Identifier: GPL-2.0-only */
#include "asr_tiny_lib.h"

#include <jansson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void safe_copy(char *dst, const char *src, size_t size)
{
    if (size == 0) return;
    strncpy(dst, src ? src : "", size - 1);
    dst[size - 1] = '\0';
}

int normalize_langs(const char *input, char *out, size_t outsize)
{
    if (!input || !out || outsize == 0) return -1;
    size_t j = 0;
    for (size_t i = 0; input[i] && j < outsize - 1; i++) {
        char c = input[i];
        if (c == '-' || c == ';' || c == ' ' || c == '\t') {
            if (j > 0 && out[j - 1] != ',') out[j++] = ',';
        } else if (c == ',') {
            if (j > 0 && out[j - 1] != ',') out[j++] = ',';
        } else {
            out[j++] = (char)tolower((unsigned char)c);
        }
    }
    while (j > 0 && out[j - 1] == ',') j--;
    out[j] = '\0';
    return j > 0 ? 0 : -1;
}

void utterance_reset(struct utterance_state *u)
{
    if (!u) return;
    u->partial[0] = '\0';
    u->final_text[0] = '\0';
    u->detected_lang[0] = '\0';
    u->final_ready = 0;
    u->eou = 0;
}

int utterance_append(struct utterance_state *u, const char *text)
{
    if (!u || !text) return -1;
    size_t cur = strlen(u->final_text);
    size_t add = strlen(text);
    if (cur + add + 2 > TEXT_MAX) return -1;
    if (cur > 0) u->final_text[cur++] = ' ';
    memcpy(u->final_text + cur, text, add);
    u->final_text[cur + add] = '\0';
    return 0;
}

int process_event(const char *line, struct utterance_state *u)
{
    if (!line || !u) return -1;
    json_error_t err;
    json_t *ev = json_loads(line, 0, &err);
    if (!ev) return -1;

    const char *type = json_string_value(json_object_get(ev, "type"));
    if (!type) { json_decref(ev); return -1; }

    int rc = 0;
    if (strcmp(type, "partial") == 0) {
        const char *text = json_string_value(json_object_get(ev, "text"));
        if (text) {
            safe_copy(u->partial, text, TEXT_MAX);
        } else {
            const char *open = json_string_value(json_object_get(ev, "open"));
            const char *tail = json_string_value(json_object_get(ev, "tail"));
            char combined[TEXT_MAX];
            snprintf(combined, sizeof(combined), "%s%s",
                     open ? open : "", tail ? tail : "");
            safe_copy(u->partial, combined, TEXT_MAX);
        }
    } else if (strcmp(type, "commit") == 0) {
        json_t *words = json_object_get(ev, "words");
        if (json_is_array(words)) {
            char buf[TEXT_MAX] = "";
            size_t off = 0;
            size_t idx;
            json_t *w;
            json_array_foreach(words, idx, w) {
                const char *wt = json_string_value(json_object_get(w, "text"));
                if (!wt || !wt[0]) continue;
                int n = snprintf(buf + off, sizeof(buf) - off,
                                 "%s%s", off > 0 ? " " : "", wt);
                if (n < 0 || (size_t)n >= sizeof(buf) - off) { rc = -1; break; }
                off += (size_t)n;
            }
            if (rc == 0) {
                safe_copy(u->final_text, buf, TEXT_MAX);
                u->final_ready = 1;
            }
        } else {
            u->final_ready = 1;
        }
    } else if (strcmp(type, "eou") == 0) {
        u->eou = 1;
        if (u->final_text[0] == '\0')
            safe_copy(u->final_text, u->partial, TEXT_MAX);
        u->final_ready = 1;
    } else if (strcmp(type, "language") == 0) {
        const char *lang = json_string_value(json_object_get(ev, "lang"));
        if (lang && lang[0]) safe_copy(u->detected_lang, lang, LANG_MAX);
    }
    json_decref(ev);
    return rc;
}

int process_events(const char *line, struct utterance_state *u)
{
    if (!line || !u) return -1;
    if (line[0] != '[') return process_event(line, u);

    json_error_t err;
    json_t *root = json_loads(line, 0, &err);
    if (!root) return -1;
    if (!json_is_array(root)) {
        json_decref(root);
        return process_event(line, u);
    }

    int rc = 0;
    size_t idx;
    json_t *item;
    json_array_foreach(root, idx, item) {
        char *dump = json_dumps(item, 0);
        if (dump) {
            if (process_event(dump, u) < 0) rc = -1;
            free(dump);
        }
    }
    json_decref(root);
    return rc;
}

void convert_slin16_to_float(const int16_t *src, float *dst, size_t n)
{
    for (size_t i = 0; i < n; i++) dst[i] = (float)src[i] / 32768.0f;
}

int16_t *generate_beep_samples(int freq_hz, int duration_ms,
                               double amplitude, int sample_rate,
                               size_t *out_n)
{
    if (freq_hz <= 0 || duration_ms <= 0 || sample_rate <= 0 ||
        amplitude < 0 || amplitude > 32767.0) return NULL;

    size_t n = (size_t)((long long)sample_rate * duration_ms / 1000);
    if (n == 0 || n > 1024 * 1024) return NULL;

    size_t fade = n / 10;
    int16_t *buf = malloc(n * sizeof(int16_t));
    if (!buf) return NULL;

    for (size_t i = 0; i < n; i++) {
        double t = (double)i / sample_rate;
        double env = 1.0;
        if (fade > 0) {
            if (i < fade) env = (double)i / fade;
            else if (i > n - fade) env = (double)(n - i) / fade;
        }
        double v = amplitude * env * sin(2.0 * M_PI * freq_hz * t);
        if (v > 32767.0) v = 32767.0;
        if (v < -32768.0) v = -32768.0;
        buf[i] = (int16_t)v;
    }
    if (out_n) *out_n = n;
    return buf;
}

void runner_init(struct utterance_runner *r, void *models,
                 const struct tinyasr_ops *ops)
{
    memset(r, 0, sizeof(*r));
    r->models = models;
    r->ops = ops;
    utterance_reset(&r->utt);
}

int runner_start(struct utterance_runner *r,
                 const char *langs, const char *start_lang, int beam)
{
    if (!r || !r->ops || !r->ops->session_new) return -1;
    if (r->session) return -1;
    r->session = r->ops->session_new(r->models, langs, start_lang, NULL, beam);
    if (!r->session) return -1;
    utterance_reset(&r->utt);
    r->has_pending_final = 0;
    r->pending_final[0] = '\0';
    r->pending_lang[0] = '\0';
    return 0;
}

void runner_free(struct utterance_runner *r)
{
    if (!r) return;
    if (r->session && r->ops && r->ops->session_free)
        r->ops->session_free(r->session);
    r->session = NULL;
}

int runner_push(struct utterance_runner *r, const float *pcm, size_t n)
{
    if (!r || !r->session || !r->ops || !r->ops->session_push) return -1;
    const char *ev = r->ops->session_push(r->session, pcm, n);
    if (ev && process_events(ev, &r->utt) < 0) return -1;

    if (r->utt.final_ready) {
        const char *text = r->utt.final_text[0] ? r->utt.final_text
                                                 : r->utt.partial;
        safe_copy(r->pending_final, text, TEXT_MAX);
        if (r->utt.detected_lang[0])
            safe_copy(r->pending_lang, r->utt.detected_lang, LANG_MAX);
        r->has_pending_final = 1;
        return 1;
    }
    return 0;
}

int runner_finish(struct utterance_runner *r)
{
    if (!r || !r->session || !r->ops || !r->ops->session_finish) return -1;
    const char *ev = r->ops->session_finish(r->session);
    if (ev && process_events(ev, &r->utt) < 0) return -1;

    if (r->utt.final_ready) {
        const char *text = r->utt.final_text[0] ? r->utt.final_text
                                                 : r->utt.partial;
        safe_copy(r->pending_final, text, TEXT_MAX);
        if (r->utt.detected_lang[0])
            safe_copy(r->pending_lang, r->utt.detected_lang, LANG_MAX);
        r->has_pending_final = 1;
        return 1;
    }
    if (r->utt.partial[0]) {
        safe_copy(r->pending_final, r->utt.partial, TEXT_MAX);
        r->has_pending_final = 1;
        return 1;
    }
    return 0;
}

int runner_reset(struct utterance_runner *r,
                 const char *langs, const char *start_lang, int beam)
{
    if (!r || !r->ops || !r->ops->session_new) return -1;

    void *new_session = r->ops->session_new(r->models, langs,
                                            start_lang, NULL, beam);
    if (!new_session) return -1;

    if (r->session && r->ops->session_free)
        r->ops->session_free(r->session);
    r->session = new_session;
    utterance_reset(&r->utt);
    r->has_pending_final = 0;
    r->pending_final[0] = '\0';
    r->pending_lang[0] = '\0';
    return 0;
}

int parse_int_default(const char *s, int def, int minv, int maxv)
{
    if (!s || !*s) return def;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0') return def;
    if (v < minv || v > maxv) return def;
    return (int)v;
}

int url_has_allowed_prefix(const char *url, const char *csv_prefixes)
{
    if (!url || !*url) return 0;
    if (!csv_prefixes || !*csv_prefixes) return 1; /* no allowlist configured */
    const char *p = csv_prefixes;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ',') p++;
        const char *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
        size_t n = (size_t)(end - start);
        if (n > 0 && strncmp(url, start, n) == 0) return 1;
    }
    return 0;
}
