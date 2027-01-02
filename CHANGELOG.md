<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Changelog

All notable changes to this project will be documented in this file.

## [0.1.0] - Unreleased

### Added
- Asterisk on-device ASR module (`app/app_asr_tiny.c`) using TinyASR.
- Webhook sender with retry/auth support (`app/webhook.c/.h`).
- AGI library/utilities (`agi/asr_tiny_lib.*`, `opencode_select`, `ip_normalize`).
- AGI unit/property tests (`agi/tests`).
- Deployment/architecture/protocol documentation and config examples.
- GitHub Actions + GitLab CI (SPDX, AGI tests, AGI binaries build).
- Tag-based release workflows for AGI helper binaries (linux-x86_64) with SHA256 checksums.
