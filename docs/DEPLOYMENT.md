<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Развёртывание: от чистой Ubuntu до рабочего ASR-сценария

> **Что вы получите:** позвоните с Android-телефона на Asterisk, скажете
> фразу, услышите короткий пик-подтверждение, а распознанный текст уйдёт
> HTTP-вебхуком в вашу систему (например, в OpenCode).

---

## 📋 Что понадобится

| Компонент | Версия / примечание |
|---|---|
| **ОС** | Ubuntu 22.04 LTS (рекомендуется) или 24.04 |
| **Asterisk** | 20 LTS (сборка из исходников) |
| **Rust** | 1.85+ (для сборки `libtinyasr.a`) |
| **Модель ASR** | `en-ru-uk.tzf` (~33 МБ) + `silero_vad.onnx` |
| **Софтфон** | Linphone для Android (Google Play / F-Droid) |
| **Опционально** | Сервер с OpenCode v2 API для вебхука |

---

## 🗺️ Архитектура
```

┌─────────────┐    SIP/RTP     ┌──────────────────────┐
│   Android   │ ◄────────────► │   Asterisk 20 (Ubuntu)│
│  Linphone   │                │                      │
└─────────────┘                │  app_asr_tiny.so     │
│        │             │
│        ▼             │
│  TinyASR (in-process)│
│  • Silero VAD        │
│  • Streaming decode  │
│        │             │
│        ▼             │
│  webhook (async) ────┼──► OpenCode API
└──────────────────────┘

```

---

## 🛠️ Часть 1. Установка Asterisk 20 из исходников

> Если вы уже установили Asterisk из пакетов (`apt install asterisk`),
> этот раздел можно пропустить — но убедитесь, что версия ≥ 20.

**Вариант 2 (системные пакеты, проще):** установите `asterisk` + `asterisk-dev` и используйте `scripts/build_tiny_system.sh` (см. README). В этом случае заголовки берутся официально из пакетов дистрибутива (`/usr/include/asterisk/`).

### 1.1. Зависимости

```bash
sudo apt update && sudo apt -y upgrade
sudo apt -y install \
    build-essential wget curl git subversion \
    libncurses5-dev libncursesw5-dev \
    libssl-dev libedit-dev \
    libxml2-dev uuid-dev \
    libsqlite3-dev sqlite3 \
    libjansson-dev libcurl4-openssl-dev \
    libspeexdsp-dev pkg-config
```

1.2. Скачивание и сборка

```bash
cd /usr/src
sudo wget -O asterisk.tar.gz \
  https://downloads.asterisk.org/pub/telephony/asterisk/asterisk-20-current.tar.gz
sudo tar -xzf asterisk.tar.gz
cd asterisk-20*/

# Устанавливаем зависимости, специфичные для дистрибутива
sudo contrib/scripts/install_prereq install

# Конфигурация и выбор модулей
sudo ./configure
sudo make menuselect
```

В menuselect убедитесь, что включены:

· chan_pjsip (PJSIP-канал)
· res_pjsip и связанные модули
· codec_ulaw, codec_alaw, codec_g722

```bash
# Сборка и установка
sudo make -j"$(nproc)"
sudo make install
sudo make samples
sudo make config
sudo ldconfig
```

1.3. Запуск и проверка

```bash
sudo systemctl enable asterisk
sudo systemctl start asterisk
sudo asterisk -rx "core show version"
```

Ожидаемый вывод: Asterisk 20.x.x

---

🦀 Часть 2. Сборка TinyASR (C API)

2.1. Rust

```bash
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
source "$HOME/.cargo/env"
rustc --version   # должно быть ≥ 1.85
```

2.2. Клонирование и сборка

```bash
cd /opt
sudo git clone https://github.com/dkaraush/tinyasr.git
cd tinyasr
cargo build --release --features c-api
```

После сборки:

· target/release/libtinyasr.a — статическая библиотека
· include/tinyasr.h — заголовок для C API

2.3. Модели

```bash
mkdir -p /opt/models
cd /opt/models
# ASR-модель (пакет ru + en + uk)
hf download TelegramMessenger/TinyASR models/en-ru-uk.tzf.gz --local-dir .
gunzip en-ru-uk.tzf.gz
```

Модель silero_vad.onnx обычно поставляется вместе с пакетом tinyasr —
проверьте models/ в репозитории.

---

🔌 Часть 3. Настройка Asterisk: PJSIP + диалплан

3.1. pjsip.conf

```ini
; /etc/asterisk/pjsip.conf

[transport-udp]
type=transport
protocol=udp
bind=0.0.0.0:5060

; ---------- Аккаунт для Android-софтфона ----------
[1001]
type=endpoint
context=asr-demo
disallow=all
allow=opus,g722,ulaw,alaw          ; широкополосные первыми!
auth=auth1001
aors=aor1001
rtp_symmetric=yes
force_rport=yes
rewrite_contact=yes
direct_media=no
dtmf_mode=rfc4733                  ; обязательно для '*'!

[auth1001]
type=auth
auth_type=userpass
username=1001
password=ChangeMe123!

[aor1001]
type=aor
max_contacts=1
remove_existing=yes
qualify_frequency=60
```

Ключевые моменты:

· allow=opus,g722 ставит широкополосные кодеки первыми — это важно для качества ASR
· dtmf_mode=rfc4733 обязателен, чтобы * доходил до приложения
· rtp_symmetric=yes, force_rport=yes, rewrite_contact=yes — для NAT

3.2. extensions.conf

```ini
; /etc/asterisk/extensions.conf

[asr-demo]
exten => _X.,1,Answer()
 same => n,Playback(beep)                              ; сигнал "говорите"
 same => n,Set(ASRTINY_LANG=ru)                        ; язык из канала
 same => n,ASRTiny(120,1,http://YOUR_HOST/api/asr,Basic YOUR_TOKEN)
 same => n,Verbose(0,Status:  ${ASR_STATUS})
 same => n,Verbose(0,Turns:   ${ASR_TURN})
 same => n,Verbose(0,Partial: ${ASR_PARTIAL})
 same => n,Verbose(0,Result:  ${ASR_TEXT_ALL})
 same => n,Verbose(0,Lang:    ${ASR_LANG})
 same => n,Playback(thankyou)
 same => n,Hangup()
```

3.3. Перезагрузка

```bash
asterisk -rx "pjsip reload"
asterisk -rx "dialplan reload"
asterisk -rx "pjsip show endpoints"
```

---

📱 Часть 4. Настройка Linphone на Android

1. Установите Linphone из Google Play или F-Droid.
2. На главном экране выберите Third-Party SIP Account.
3. Заполните:

Поле Значение
Username 1001
Password ChangeMe123! (из pjsip.conf)
Domain / SIP Server IP вашего Ubuntu-сервера (например, 192.168.1.50)
Transport UDP

4. Нажмите Login. Индикатор должен стать зелёным — Registered.

Если регистрация не проходит: проверьте, что порт 5060/udp открыт
(sudo ufw allow 5060/udp), и что pjsip.conf содержит transport-udp
с bind=0.0.0.0:5060.

---

🚀 Часть 5. Запуск модуля и первый звонок

5.1. Переменные окружения

```bash
sudo mkdir -p /etc/systemd/system/asterisk.service.d
sudo tee /etc/systemd/system/asterisk.service.d/override.conf <<'EOF'
[Service]
Environment=TINYASR_ASR_PATH=/opt/models/en-ru-uk.tzf
Environment=TINYASR_VAD_PATH=/opt/models/silero_vad.onnx
EOF
sudo systemctl daemon-reload
sudo systemctl restart asterisk
```

5.2. Загрузка модуля

```bash
asterisk -rx "module load app_asr_tiny"
asterisk -rx "module show like asrtiny"
```

В логе должно появиться:

```
ASRTiny: models loaded (version ...)
```

5.3. Звонок

1. Откройте Linphone на Android, наберите 1001 (или любой номер,
   попадающий под _X.).
2. Услышите beep → скажите: «Привет, это тест распознавания речи».
3. Через 1–2 секунды прозвучит пик-подтверждение (880 Гц, 80 мс).
4. В логе Asterisk (asterisk -rvvv) увидите:

```
ASRTiny: started langs=ru start=ru echo_drain=250ms
...
ASR_PARTIAL: привет
ASR_PARTIAL: привет это
ASR_TEXT_ALL: Привет, это тест распознавания речи.
```

5. Нажмите * — предложение принудительно завершится, и Asterisk
   проиграет thankyou.

---

🧪 Примеры от начала до конца

Пример A: минимальный (без вебхука)

Цель: убедиться, что распознавание работает.

```ini
[asr-minimal]
exten => 100,1,Answer()
 same => n,ASRTiny(60,0)          ; 60 сек, без пика
 same => n,NoOp(Текст: ${ASR_TEXT})
 same => n,Hangup()
```

Ожидаемый результат: в asterisk -rvvv появится Текст: <распознанная фраза>.

Пример B: с вебхуком и выбором языка

Цель: отправить распознанный текст в OpenCode.

```ini
[asr-opencode]
exten => 200,1,Answer()
 same => n,Set(ASRTINY_LANG=en-ru-uk)
 same => n,Set(ASRTINY_ECHO_DRAIN_MS=300)
 same => n,Set(B64=${BASE64_ENCODE(opencode:${OPENCODE_PASSWORD})})
 same => n,Set(WH_URL=http://${OPENCODE_IP}:4096/api/session/${SESSION_ID}/synthetic)
 same => n,ASRTiny(120,1,${WH_URL},Basic ${B64})
 same => n,NoOp(Статус: ${ASR_STATUS})
 same => n,Hangup()
```

Ожидаемый результат: после каждой фразы (или после *) на WH_URL
уходит POST с JSON:

```json
{
  "text": "привет как дела",
  "turn": 1,
  "duration_ms": 3500,
  "caller": "1001",
  "channel": "PJSIP/1001-0000000a",
  "uniqueid": "1700000000.10"
}
```

---

🔍 Где смотреть результат и отладочная информация

Что проверить Команда
Лог Asterisk (live) asterisk -rvvv или asterisk -rx "core set verbose 3"
Загружен ли модуль asterisk -rx "module show like asrtiny"
Активные каналы asterisk -rx "core show channels"
PJSIP endpoints asterisk -rx "pjsip show endpoints"
PJSIP регистрации asterisk -rx "pjsip show registrations"
Переменные канала после звонка В диалплане: NoOp(${ASR_TEXT_ALL})
Лог вебхука asterisk -rx "core set debug 3" → ищите webhook:
Модели загружены? При старте: ASRTiny: models loaded
Ошибки TinyASR ASRTiny: runner_push error или runner_start failed

---

⚠️ Частые проблемы и решения

Симптом Причина Решение
ERROR сразу Модели не загружены Проверьте TINYASR_ASR_PATH и TINYASR_VAD_PATH
ASR_TEXT пустой Сервер не шлёт is_final / EOU Нажмите * вручную или проверьте протокол TinyASR
* не работает dtmf_mode не RFC4733 Добавьте dtmf_mode=rfc4733 в endpoint
Регистрация Linphone не проходит Порт 5060 закрыт sudo ufw allow 5060/udp
Нет звука / однонаправленный RTP NAT rtp_symmetric=yes, force_rport=yes, rewrite_contact=yes
Вебхук не уходит URL не подставляется Проверьте ${...} в WH_URL — переменные должны быть в канале
ASRTINY_LANG игнорируется Язык не входит в пакет Проверьте, что lang ∈ en, ru, uk для en-ru-uk.tzf
ASR_LANG не обновляется Модель не шлёт language событие Одноязычные модели (ru в ru.tzf) не шлют — это нормально

---

📂 Что дальше

· ARCHITECTURE.md — как модуль взаимодействует с Asterisk, TinyASR и вебхуками
· PROTOCOL.md — формат событий TinyASR и вебхука
· ../examples/ — готовые pjsip.conf и extensions.conf

```

---

## 🔧 Сборка модуля (вариант 2, рекомендуется)

Используйте системные пакеты Asterisk (заголовки из `/usr/include/asterisk/`):

```bash
sudo apt-get install -y asterisk asterisk-dev
./scripts/build_tiny_system.sh /opt/tinyasr
```

Альтернатива (сборка в дереве исходников Asterisk): `./scripts/build_tiny.sh /usr/src/asterisk-20 /opt/tinyasr`.

Для CI/релизов также публикуются готовые пакеты `app_asr_tiny.so` для Ubuntu 22.04/24.04/26.04 (amd64/arm64) — см. `docs/RELEASING.md`.

## ⚙️ Установка модуля в Asterisk (настройки)

1. **Установить `.so` в каталог модулей Asterisk**
   - Скопируйте `app_asr_tiny.so` в каталог модулей (обычно `/usr/lib/asterisk/modules/`).
   - Проверить каталог: `asterisk -rx "core show settings" | grep "Module directory"`
   - Права: `root:root`, `755`.

2. **Задать переменные окружения для моделей (обязательно)**
   - Модуль читает при загрузке:
     - `TINYASR_ASR_PATH=/opt/tinyasr/models/<model>.tzf`
     - `TINYASR_VAD_PATH=/opt/tinyasr/models/silero_vad.onnx`
   - Если переменные не заданы или файлы недоступны, `module load app_asr_tiny` завершится ошибкой (`load declined`).
   - Для systemd (рекомендуется):
     ```bash
     sudo systemctl edit asterisk
     ```
     Добавьте:
     ```ini
     [Service]
     Environment="TINYASR_ASR_PATH=/opt/tinyasr/models/ru.tzf"
     Environment="TINYASR_VAD_PATH=/opt/tinyasr/models/silero_vad.onnx"
     ```
     Затем:
     ```bash
     sudo systemctl daemon-reload
     sudo systemctl restart asterisk
     ```

3. **Загрузить модуль и проверить**
   - `sudo asterisk -rx "module load app_asr_tiny"`
   - `sudo asterisk -rx "module show like asrtiny"`
   - В логе должен быть `ASRTiny: models loaded ...`

4. **Настроить dialplan (`extensions.conf`)**
   - Вызов: `ASRTiny(max_duration,beep_interval,webhook_url,webhook_bearer)`
   - Пример:
     ```asterisk
     exten => 7499,1,Answer()
      same => n,Set(WH_URL=https://example.com/webhook?text=${URLENCODE(${ASR_TEXT})}&turn=${ASR_TURN})
      same => n,ASRTiny(120,0,${WH_URL},)
      same => n,NoOp(TEXT=${ASR_TEXT})
      same => n,NoOp(TEXT_ALL=${ASR_TEXT_ALL})
      same => n,Hangup()
     ```

5. **(Опционально) Канальные переменные / env**
   - `ASRTINY_LANG` — язык/список языков (для текущего C API фактически используется start/первый язык).
   - `ASRTINY_ECHO_DRAIN_MS` — тишина после beep (мс).
   - `ASRTINY_WEBHOOK_INTERVAL` — минимальный интервал между webhook-запросами (сек).
   - `ASRTINY_WEBHOOK_ALLOW_PREFIX` — CSV allowlist префиксов URL для webhook (например `https://127.0.0.1,https://api.example.com`). Если пусто — ограничение выключено.
   - `ASRTINY_WEBHOOK_INSECURE_TLS=1` — отключить проверку TLS для webhook (только для отладки; по умолчанию проверка включена).
   - Переменные статуса webhook в канале: `ASR_WEBHOOK_LAST_STATUS` (`QUEUED|SKIPPED|BLOCKED|ERROR`), `ASR_WEBHOOK_LAST_ERROR`.

6. **Настройки телефонии (для сценария с SIP-телефоном)**
   - В `pjsip.conf` для endpoint: `dtmf_mode=rfc4733` (чтобы DTMF `*` завершал фразу).
   - При NAT/проблемах с RTP обычно нужны: `rtp_symmetric=yes`, `force_rport=yes`, `rewrite_contact=yes`, `direct_media=no`.

7. **Зависимости и доступы**
   - Должны быть доступны runtime-библиотеки (`libjansson`, `libcurl`; `libtinyasr` линкуется статически в `.so`).
   - Процесс Asterisk должен иметь права на чтение файлов моделей.

## 📌 Замечания по применению

1. **Совместимость TinyASR C API** — `app_asr_tiny.c` адаптирован под C API `dkaraush/tinyasr` (в т.ч. `tinyasr_session_new` с `lang/clock/beam/low_cpu/err`). При смене upstream TinyASR сверяйте `tinyasr.h` и при необходимости правьте `real_session_new`/обёртки.

2. **Мультиязычность** — текущий C API принимает один язык за сессию. Если `ASRTINY_LANG` содержит список (`en,ru,uk`), модуль использует `start_lang`/первый язык.

3. **`ASR_LANG`** — обновляется только в мультиязычном режиме, когда TinyASR присылает `{"type":"language","lang":"..."}`. В одноязычном (`ASRTINY_LANG=ru`) остаётся пустым.
