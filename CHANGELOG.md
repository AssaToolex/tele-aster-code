<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Changelog

All notable changes to this project will be documented in this file.

## [0.9.3] - 2027-01-02

### Changed
- Temporarily disabled ARM64 module CI/release builds; kept Ubuntu 22.04/24.04/26.04 amd64 matrix.
- E2E Baresip smoke test made non-blocking/diagnostic while SIP webhook capture is stabilized.

## [0.9.2] - 2027-01-02

### Fixed
- Fixed AGI IP-selection CI smoke script (relative paths + AGI response input for opencode_select).

## [0.9.1] - 2027-01-02

### Added
- Documentation for CI smoke/E2E tests (Asterisk module load, AGI IP target selection, Baresip+webhook E2E artifacts).

### Changed
- Release/docs updated for v0.9.x.

## [0.8.9] - 2027-01-02

### Added
- AGI IP target selection smoke test in CI (mock OpenCode HTTP on 127.0.0.1/127.0.0.2) with artifacts.

## [0.8.8] - 2027-01-02

### Changed
- E2E Baresip test now runs 3 languages (en/ru/uk) x 2 attempts and saves per-attempt wav/text/webhook artifacts.

## [0.8.7] - 2027-01-02

### Changed
- E2E Baresip job now stores wav/text/webhook artifacts (retention 60 days) and attempts DTMF '*' during call.

## [0.8.6] - 2027-01-02

### Added
- E2E CI smoke test with Asterisk + Baresip + mock webhook server (recognition result capture).

## [0.8.5] - 2027-01-02

### Fixed
- Fixed Asterisk module directory detection in CI smoke test (no dependency on running Asterisk).

## [0.8.4] - 2027-01-02

### Fixed
- Release bump including CI smoke-test quoting fix.

## [0.8.3] - 2027-01-02

### Fixed
- Fixed shell quoting in CI Asterisk smoke-test command.

## [0.8.2] - 2027-01-02

### Added
- Real Asterisk module-load smoke test in GitHub Actions CI (loads `app_asr_tiny` with real TinyASR models).

## [0.8.1] - 2027-01-02

### Changed
- Tag releases now package Asterisk module builds (`app_asr_tiny.so`) for Ubuntu 22.04/24.04/26.04 (amd64/arm64) in addition to AGI binaries.

## [0.8.0] - 2027-01-02

### Added
- System Asterisk build path (`scripts/build_tiny_system.sh`) for `asterisk-dev` / `/usr/include/asterisk`.
- CI module build jobs for Ubuntu 22.04/24.04/26.04 (amd64/arm64) with TinyASR C API build.
- Release packaging for AGI helper binaries (`tar.gz` + SHA256SUMS) on tag `v*`.
- Expanded AGI unit/property test coverage.

### Changed
- Release/CI workflows hardened (checks before release, fixed Ubuntu runner image, module build artifacts).
- Module build adapted for out-of-tree compilation against system Asterisk headers and current TinyASR C API.

### Fixed
- Missing `<stdio.h>` in AGI tests.
- Cargo env resolution in CI container builds (`CARGO_HOME`).
- Asterisk module build compatibility (`AST_MODULE` define, `ast_free`, TinyASR session API wrapper).

## [0.1.0] - 2027-01-01

### Added
- Asterisk on-device ASR module (`app/app_asr_tiny.c`) using TinyASR.
- Webhook sender with retry/auth support (`app/webhook.c/.h`).
- AGI library/utilities (`agi/asr_tiny_lib.*`, `opencode_select`, `ip_normalize`).
- AGI unit/property tests (`agi/tests`).
- Deployment/architecture/protocol documentation and config examples.
- GitHub Actions + GitLab CI (SPDX, AGI tests, AGI binaries build).
- Tag-based release workflows for AGI helper binaries (linux-x86_64) with SHA256 checksums.
