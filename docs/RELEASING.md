<!-- SPDX-License-Identifier: GPL-2.0-only -->
# CI / Releases

## CI

### GitHub Actions
Workflow: `.github/workflows/ci.yml`

Jobs:
- `SPDX Header Check` — verifies SPDX headers in `*.c/*.h/*.sh`
- `AGI Unit Tests` — runs `make -C agi/tests run`
- `AGI Binaries Build` — builds `opencode_select` and `ip_normalize`

### GitLab CI
Pipeline: `.gitlab-ci.yml`

Stages/jobs:
- `check / spdx-check`
- `test / agi-tests`
- `build / agi-build`

## Releases (tag `v*`)

### GitHub
Workflow: `.github/workflows/release.yml`

On tag push (`v*`), GitHub Actions:
1. builds AGI helper binaries (`opencode_select-linux-x86_64`, `ip_normalize-linux-x86_64`)
2. generates `SHA256SUMS-linux-x86_64.txt`
3. publishes a GitHub Release with artifacts and generated release notes

Example:

```bash
git tag v0.1.0
git push origin v0.1.0
```

### GitLab
`.gitlab-ci.yml` includes `release-artifacts` (tag-only) that builds the same binaries and stores them as job artifacts.

## Scope / Ограничения

CI release artifacts include **AGI helper binaries only**.

The Asterisk module (`app_asr_tiny.c`) is built on the target system with:

```bash
./scripts/build_tiny.sh /usr/src/asterisk-20 /opt/tinyasr
```

Reason: module build requires Asterisk source headers/tree and TinyASR (`libtinyasr.a`, `tinyasr.h`).
