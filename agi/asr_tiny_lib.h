/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ASR_TINY_LIB_H
#define ASR_TINY_LIB_H

#include <stddef.h>
#include <stdint.h>

#define TEXT_MAX 4096
#define LANG_MAX 16

struct utterance_state {
    char partial[TEXT_MAX];
    char final_text[TEXT_MAX];
    char detected_lang[LANG_MAX];
    int  final_ready;
    int  eou;
};

void utterance_reset(struct utterance_state *u);
int  utterance_append(struct utterance_state *u, const char *text);
int  process_event(const char *line, struct utterance_state *u);
int  process_events(const char *line, struct utterance_state *u);
void convert_slin16_to_float(const int16_t *src, float *dst, size_t n);
int16_t *generate_beep_samples(int freq_hz, int duration_ms,
                               double amplitude, int sample_rate,
                               size_t *out_n);

struct tinyasr_ops {
    void *(*session_new)(void *models, const char *langs,
                         const char *start_lang, void *clock, int beam);
    void  (*session_free)(void *session);
    const char *(*session_push)(void *session, const float *pcm, size_t n);
    const char *(*session_finish)(void *session);
    const char *(*session_lang)(void *session);
};

extern const struct tinyasr_ops asr_tiny_real_ops;

struct utterance_runner {
    void *session;
    void *models;
    const struct tinyasr_ops *ops;
    struct utterance_state utt;
    char pending_final[TEXT_MAX];
    char pending_lang[LANG_MAX];
    int  has_pending_final;
};

void runner_init(struct utterance_runner *r, void *models,
                 const struct tinyasr_ops *ops);
int  runner_start(struct utterance_runner *r,
                  const char *langs, const char *start_lang, int beam);
void runner_free(struct utterance_runner *r);
int  runner_push(struct utterance_runner *r, const float *pcm, size_t n);
int  runner_finish(struct utterance_runner *r);
int  runner_reset(struct utterance_runner *r,
                  const char *langs, const char *start_lang, int beam);
int  normalize_langs(const char *input, char *out, size_t outsize);
int  parse_int_default(const char *s, int def, int minv, int maxv);
int  url_has_allowed_prefix(const char *url, const char *csv_prefixes);

#endif
