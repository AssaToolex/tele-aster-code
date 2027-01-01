<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Архитектура
```

Linphone ──SIP/RTP──► Asterisk 20
│
├── app_asr_tiny.so
│      ├──► TinyASR (in-process, C API)
│      │      ├─ Silero VAD
│      │      └─ Streaming decode
│      ├──► DTMF '*' → force end
│      ├──► beep → caller (880 Hz, 80 ms)
│      └──► webhook (async, libcurl)
│
└── AGI: opencode_select, ip_normalize

```

## API TinyASR

```c
tinyasr_models *tinyasr_load(void *asr_bytes, size_t asr_len,
                             void *vad_bytes, size_t vad_len,
                             char *err, size_t err_size);
tinyasr_session *tinyasr_session_new(tinyasr_models *models,
                                     const char *langs,
                                     const char *start_lang,
                                     void *clock, int beam);
const char *tinyasr_session_push(tinyasr_session *s,
                                 const float *pcm, size_t n);
const char *tinyasr_session_finish(tinyasr_session *s);
const char *tinyasr_session_lang(tinyasr_session *s);
void tinyasr_session_free(tinyasr_session *s);
void tinyasr_set_threads(tinyasr_models *m, int n);
void tinyasr_free(tinyasr_models *m);
unsigned int tinyasr_version(void);
```

Потоки

· Главный: ast_read → tinyasr_session_push → события → beep/webhook
· Webhook: detached thread, retry 2×, 1 с backoff
· Модели: g_models шарится между сессиями

Обработка языка

ASRTINY_LANG из канала: ru, en,ru,uk, en-ru-uk. Первый — start_lang.
Событие {"type":"language","lang":"uk"} обновляет ASR_LANG.
