# Load Test (local Docker) / Нагрузочный тест (локальный Docker)

## Profile (requested)

- Calls total: **50**
- Concurrency: **12** parallel
- Call/audio duration: **120–640s** (random per call)
- Audio format: **16-bit PCM (s16le)**, generated as 16 kHz source and 8 kHz telephony stream
- Webhook mock mode: **mixed 500/slow**
  - `MOCK_FAIL_PCT=30` (HTTP 500/503)
  - `MOCK_SLOW_PCT=50` (delay)
  - `MOCK_SLOW_MS_MIN=200`, `MOCK_SLOW_MS_MAX=2000`

## Command

```bash
TINYASR_MODELS_DIR=/tmp/tinyasr-test/models \
CALLS_TOTAL=50 \
CONCURRENCY=12 \
DUR_MIN_SEC=120 \
DUR_MAX_SEC=640 \
MOCK_MODE=mixed \
MOCK_FAIL_PCT=30 \
MOCK_SLOW_PCT=50 \
MOCK_SLOW_MS_MIN=200 \
MOCK_SLOW_MS_MAX=2000 \
./scripts/loadtest_local.sh
```

## What the script does

`scripts/loadtest_local.sh`:
1. Starts `ubuntu:24.04` Docker container (mounts repo + models + output dir).
2. Installs Asterisk/Baresip/ffmpeg/espeak-ng/build deps.
3. Builds TinyASR (`dkaraush/tinyasr`, C static lib) and builds `app_asr_tiny.so`.
4. Starts Asterisk + loads `app_asr_tiny` with real models.
5. Starts mock webhook (`scripts/ci_mock_webhook.py`) in selected mode (`ok/mixed/slow/fail500`).
6. Generates 16-bit WAV audio files (speech + silence padding to target duration).
7. Runs Baresip calls with configured total/concurrency.
8. Collects artifacts: `webhooks.jsonl`, `summary.json`, Asterisk logs, Baresip logs, channels/module status.

## Local execution result (this environment)

### Environment
- Date: 2026-04-22 (local run attempt)
- Docker: 29.1.3
- CPU/RAM: 4 cores / 59 GB RAM
- Disk: `/` 506G total, **7.5G free (99% used)**; `/tmp` tmpfs 27G free
- TinyASR models available locally: `/tmp/tinyasr-test/models/en-ru-uk.tzf.gz`, `/tmp/tinyasr-test/models/silero_vad.onnx.gz`

### Status
The **requested 50x12x120-640s full load run was NOT executed to completion** in this session because of local environment constraints:
- Disk on `/` is critically full (Docker images/layers/build deps write to `/var/lib/docker` on `/`).
- Full profile is CPU-heavy for 4 cores (12 parallel real-time ASR sessions) and long-running (~26+ minutes call time alone).

### What was validated locally
- Docker availability and cached base images (`ubuntu:24.04`, `andrius/asterisk`) confirmed.
- Real TinyASR model files present locally.
- Mock webhook enhanced for load modes (`mixed/slow/fail500`) with per-request status/delay logging.
- Load test script created: `scripts/loadtest_local.sh`.

### Recommended staged execution (safe)
Run on a host with >=20GB free disk and >=8 CPU cores for the requested profile.

1. Smoke:
```bash
CALLS_TOTAL=4 CONCURRENCY=2 DUR_MIN_SEC=15 DUR_MAX_SEC=20 MOCK_MODE=mixed ./scripts/loadtest_local.sh
```
2. Medium:
```bash
CALLS_TOTAL=20 CONCURRENCY=6 DUR_MIN_SEC=30 DUR_MAX_SEC=120 MOCK_MODE=mixed ./scripts/loadtest_local.sh
```
3. Requested full profile:
```bash
CALLS_TOTAL=50 CONCURRENCY=12 DUR_MIN_SEC=120 DUR_MAX_SEC=640 MOCK_MODE=mixed ./scripts/loadtest_local.sh
```

## Expected metrics to capture
- `summary.json`: webhook rows, HTTP status distribution
- `webhooks.jsonl`: per-request path/body/response_status/delay_ms/ts
- `asterisk-messages.tail.log`: ASRTiny load/errors/webhook failures
- `baresip_*.log`: SIP call setup/teardown/errors
- host/container CPU/RAM samples (`docker stats`)

## Notes
- `mixed` mode intentionally injects HTTP 500/503 and slow responses; webhook client errors/timeouts are expected and should be visible in Asterisk logs / channel vars (`ASR_WEBHOOK_LAST_STATUS/ERROR`).
- For stable CI E2E, keep `MOCK_MODE=ok`; use `mixed/slow/fail500` for resilience/load testing.
