<!-- SPDX-License-Identifier: GPL-2.0-only -->
# tele-aster-code

**On-device ASR for Asterisk via TinyASR** — a speech recognition module that runs inside the Asterisk process (no external TCP ASR server), plus AGI scripts for OpenCode v2 API integration.

**On-device ASR для Asterisk через TinyASR** — модуль распознавания речи, который работает внутри процесса Asterisk (без внешнего TCP-сервера ASR), плюс AGI-скрипты для интеграции с OpenCode v2 API.

[![GitHub CI](https://github.com/AssaToolex/tele-aster-code/actions/workflows/ci.yml/badge.svg)](https://github.com/AssaToolex/tele-aster-code/actions/workflows/ci.yml)
[![GitLab CI](https://gitlab.com/AssaToolex/tele-aster-code/badges/main/pipeline.svg)](https://gitlab.com/AssaToolex/tele-aster-code/-/pipelines)
[![License: GPL-2.0-only](https://img.shields.io/badge/License-GPL--2.0--only-blue.svg)](LICENSE)

## Features / Возможности

- **Real-time on-device ASR** — TinyASR runs in-process / распознавание в реальном времени внутри процесса
- **Multiple utterances per call** — EOU or DTMF `*` / несколько реплик за звонок — EOU или DTMF `*`
- **Caller beep confirmation** / пик-подтверждение абоненту
- **Async webhook** with retry and Basic/Bearer auth / асинхронный вебхук с retry и Basic/Bearer auth
- **Multilanguage** via `ASRTINY_LANG` (e.g. `ru`, `en-ru-uk`) / мультиязычность через `ASRTINY_LANG`
- **AGI tools**: OpenCode session selection by digit 1–9, DTMF IP validation / выбор сессии OpenCode по цифре 1–9, валидация IP из DTMF
- **Webhook controls/observability** — URL allowlist (`ASRTINY_WEBHOOK_ALLOW_PREFIX`), TLS verify toggle (`ASRTINY_WEBHOOK_INSECURE_TLS`), status vars (`ASR_WEBHOOK_LAST_STATUS/ERROR`)
- **Graceful unload** — active webhooks are canceled / активные вебхуки отменяются при выгрузке

## Project layout / Состав

- `app/` — Asterisk module (`app_asr_tiny.c`) and webhook sender (`webhook.c/.h`)
- `agi/` — AGI utilities/library (`opencode_select`, `ip_normalize`, `asr_tiny_lib`)
- `agi/tests/` — unit/property tests for AGI library
- `docs/` — deployment, architecture, protocol docs
- `examples/` — sample `pjsip.conf` and `extensions.conf`
- `scripts/` — build/install helper and SPDX check

## Quick start / Быстрый старт

```bash
# 1. Build libtinyasr.a (C API)
cd /opt/tinyasr && cargo build --release --features c-api

# 2. Build and install the Asterisk module
# Option A (recommended here): system Asterisk headers (asterisk-dev)
sudo apt-get install -y asterisk asterisk-dev
./scripts/build_tiny_system.sh /opt/tinyasr

# Option B: build inside Asterisk source tree
# ./scripts/build_tiny.sh /usr/src/asterisk-20 /opt/tinyasr

# 3. Configure models (required before loading module)
export TINYASR_ASR_PATH=/opt/models/ru.tzf
export TINYASR_VAD_PATH=/opt/models/silero_vad.onnx

# 4. Load module
asterisk -rx "module load app_asr_tiny"
asterisk -rx "module show like asrtiny"
```

> For systemd, set `TINYASR_ASR_PATH`/`TINYASR_VAD_PATH` via `systemctl edit asterisk` (`Environment=`). See [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md#️-установка-модуля-в-asterisk-настройки).

## Documentation / Документация

- [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md) — deployment guide / пошаговое развёртывание
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — architecture and API / архитектура и API
- [docs/PROTOCOL.md](docs/PROTOCOL.md) — events and webhook format / формат событий и вебхука

## Tests / Тесты

```bash
make -C agi/tests run
```

## CI / Releases

- **GitHub Actions** (`.github/workflows/ci.yml`): SPDX check, AGI tests, AGI binaries build, Asterisk module build matrix (Ubuntu 22.04/24.04/26.04 (amd64), distro `asterisk-dev`), real Asterisk module-load smoke test (with real TinyASR models), AGI IP-selection smoke test (mock OpenCode on `127.0.0.1`/`127.0.0.2`), and E2E Baresip + mock webhook smoke test.
- **GitLab CI**: base pipeline (`.gitlab-ci.yml`) for SPDX/AGI tests/builds and module build matrix (release artifacts job on tags). GitHub/GitLab can share CI logic via `scripts/ci_*.sh`.
- **Release (tag `v*`)**: runs checks, then builds and publishes AGI helper binaries and Asterisk module packages (`app_asr_tiny.so`, per Ubuntu (amd64)) as `tar.gz` + SHA256 checksums.
  - GitHub: `.github/workflows/release.yml` (GitHub Release assets)
  - GitLab: `release-artifacts` job (tag artifacts)
- **E2E artifacts** (60 days): per-case WAVs (16k/8k + Baresip RX WAV), expected/recognized texts, webhook JSONL, logs (`scripts/ci_e2e_baresip.sh`).
- Versioning: `VERSION` + `CHANGELOG.md` (see [docs/RELEASING.md](docs/RELEASING.md))

```bash
# create a release tag
git tag v0.9.2
git push origin v0.9.2
```

> Note: CI releases also publish prebuilt `app_asr_tiny.so` packages for Ubuntu 22.04/24.04/26.04 (amd64/arm64), built against distro `asterisk-dev`. You can still build locally via `scripts/build_tiny_system.sh` or `scripts/build_tiny.sh`.

## Security

See [SECURITY.md](SECURITY.md).

## License / Лицензия

GPL-2.0-only. See [LICENSE](LICENSE).

This module is a derivative work of Asterisk (GPL-2.0). TinyASR (MIT) is GPL-2.0 compatible.

Модуль — производное от Asterisk (GPL-2.0). TinyASR (MIT) совместим с GPL-2.0.
