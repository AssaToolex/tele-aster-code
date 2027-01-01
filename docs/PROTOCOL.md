<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Протокол

## События TinyASR

`tinyasr_session_push` возвращает JSON-массив:

```json
[
  {"type": "partial", "open": "при", "tail": "вет"},
  {"type": "partial", "text": "привет как"},
  {"type": "commit", "words": [
    {"text": "Привет,", "start": 0.12, "end": 0.45},
    {"text": "как", "start": 0.48, "end": 0.72},
    {"text": "дела", "start": 0.75, "end": 1.10}
  ]},
  {"type": "eou"},
  {"type": "language", "lang": "ru"}
]
```

type Описание
partial Текущая гипотеза
commit Финальный текст
eou Конец реплики
language Определённый язык → ASR_LANG

Вебхук

POST, Content-Type: application/json:

```json
{
  "text": "привет как дела",
  "turn": 1,
  "duration_ms": 3500,
  "caller": "79991234567",
  "channel": "PJSIP/1001-0000000a",
  "uniqueid": "1700000000.10"
}
```

· Auth: Basic xxx / Bearer xxx / голый токен → Bearer
· Retry: 2 попытки, 1 с backoff
· Timeout: 5 с на попытку
· TLS: SSL_VERIFYPEER=1, SSL_VERIFYHOST=2

Переменные канала

Читаются

Переменная Default Описание
ASRTINY_LANG ru ru, en,ru,uk, en-ru-uk
ASRTINY_ECHO_DRAIN_MS 250 Тишина после пика, мс
ASRTINY_WEBHOOK_INTERVAL 0 Мин. сек между вебхуками

Устанавливаются

Переменная Описание
ASR_TEXT Текст последнего предложения
ASR_TEXT_ALL Все предложения через пробел
ASR_TEXT_N Текст N-го предложения
ASR_PARTIAL Текущий партиал
ASR_TURN Количество предложений
ASR_LANG Язык, определённый TinyASR
ASR_STATUS OK | ERROR | TIMEOUT | HANGUP
