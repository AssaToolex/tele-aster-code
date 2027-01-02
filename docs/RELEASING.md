<!-- SPDX-License-Identifier: GPL-2.0-only -->
# CI / Releases

## Versioning

- Project version is tracked in `VERSION`.
- Changes are tracked in `CHANGELOG.md`.
- Release tags use the format `vX.Y.Z` (example: `v0.8.1`).

## CI

### GitHub Actions
Workflow: `.github/workflows/ci.yml`

Jobs:
- `SPDX Header Check` — verifies SPDX headers in `*.c/*.h/*.sh`
- `AGI Unit Tests` — runs `make -C agi/tests run`
- `AGI Binaries Build` — builds `opencode_select` and `ip_normalize`
- `Asterisk Module Build (Ubuntu 22.04/24.04/26.04)` — builds TinyASR C API and compiles `app_asr_tiny.so` against distro `asterisk-dev` (artifact per Ubuntu version)

### GitLab CI
Pipeline: `.gitlab-ci.yml`

Stages/jobs:
- `check / spdx-check`
- `test / agi-tests`
- `build / agi-build`
- `build / module-build` (matrix: Ubuntu 22.04/24.04/26.04 × amd64/arm64, builds `dist/app_asr_tiny.so` against distro `asterisk-dev`; artifacts include module + TinyASR build outputs)

## Releases (tag `v*`)

### GitHub
Workflow: `.github/workflows/release.yml`

On tag push (`v*`), GitHub Actions:
1. runs checks (SPDX + AGI tests)
2. builds AGI helper binaries (`opencode_select`, `ip_normalize`) on `ubuntu-24.04` (linux-x86_64)
3. builds Asterisk module (`app_asr_tiny.so`) for Ubuntu 22.04/24.04/26.04 × amd64/arm64 against distro `asterisk-dev`
4. packages tarballs + SHA256SUMS for AGI and each module target
5. publishes a GitHub Release with artifacts and generated release notes

Example:

```bash
# update VERSION / CHANGELOG first
git tag v0.8.1
git push origin v0.8.1
```

### GitLab
`.gitlab-ci.yml` includes `release-artifacts` (tag-only) that builds the same package and stores it as job artifacts.

## Scope / Ограничения

CI release artifacts include:
- **AGI helper binaries** (linux-x86_64, dynamically linked against system glibc/libjansson/libcurl).
- **Asterisk module packages** (`app_asr_tiny.so`) for Ubuntu 22.04/24.04/26.04 × amd64/arm64, built against distro `asterisk-dev`.

The Asterisk module can also be built on the target system:

```bash
./scripts/build_tiny.sh /usr/src/asterisk-20 /opt/tinyasr
# or
./scripts/build_tiny_system.sh /opt/tinyasr
```
