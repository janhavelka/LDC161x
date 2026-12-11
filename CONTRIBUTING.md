# Contributing

Thank you for considering contributing to this project!

## Quick Start

1. Fork the repository
2. Create a feature branch: `git checkout -b feature/my-feature`
3. Make your changes
4. Run the [local checks](#local-checks)
5. Commit with a clear, imperative message: `git commit -m "Add X"`
6. Push and open a Pull Request

## Local checks

Run the
[required software checks](docs/VALIDATION_STATUS.md#required-software-checks)
from the repository root with Python 3.11 and the tools pinned in
`requirements-dev.txt`. That list is the single copy. CI
(`.github/workflows/ci.yml`) runs the same checks, except `git diff --check`,
on every push and pull request to `main`.

- On Windows, run PlatformIO only through `.\scripts\pio.cmd`; do not install a
  second PlatformIO Core for this repository. On Linux or macOS, use `pio`.
- CI also builds `examples/esp_idf/basic` for ESP32-S2, ESP32-S3 and ESP32-P4
  with the ESP-IDF version pinned in the workflow. To build it locally, use a checkout
  directory named `LDC161x` and follow
  [the local build notes](docs/IDF_PORT.md#building-the-native-example).
- `doxygen Doxyfile` treats warnings as errors.
- `python tools/check_repository_hygiene.py` requires every local Markdown link
  to resolve and rejects generated output such as `docs/doxygen/`.

## Guidelines

### Code Style
- Follow existing code style (see `.clang-format`)
- Use `constexpr` instead of macros for constants
- Prefer explicit over implicit
- No heap allocations in steady-state library code

### Commits
- Write a short imperative subject naming the change, matching the existing
  history (for example `Read each DATA MSB/LSB pair in the wake drain`).
  No commit-message format is enforced by CI.
- [Conventional Commits](https://www.conventionalcommits.org/) prefixes
  (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`) are accepted but
  not required.

### Pull Requests
- Keep PRs focused (one feature/fix per PR)
- Update documentation if needed
- Add changelog entry under `[Unreleased]`
- Ensure CI passes

### Documentation

- Keep public API comments, README examples, integration guides, and the
  changelog consistent in the same change.
- Do not edit or commit `docs/doxygen/`. It is generated output.
- Keep hardware and CI claims evidence-based. A build or dry run is not HIL.
- Update both diagnostic CLI implementations, the host CLI manifest, behavioral
  tests, and HIL parser together when the command or output contract changes.
- The per-class transfer maxima (13/23, 15/25, 16/26, wake 5/9, and `2 + 2N`
  up to 10) are restated in `README.md`, `docs/I2C_INTEGRATION.md`, and the
  `start*()` doc comments in `include/LDC161x/LDC161x.h`. They derive from
  `configurationTransferCount()` and the `start*()` admission counts in
  `src/LDC161x.cpp`; change all four together, together with the
  software-reset and destructive-read prose.
- Hardware claims require a short report under `docs/reports/`, indexed in
  `docs/reports/README.md`, that names the firmware-reported revision and
  source status and the raw files with their SHA-256 digests. Keep the raw
  runner JSON and transcript outside the repository tree.
- Retained HIL counts (matrix command totals, soak duration/cycles/commands)
  are restated in `README.md`, `docs/VALIDATION_STATUS.md`,
  `docs/HIL_VALIDATION.md`, `docs/IDF_PORT.md`, `docs/reports/README.md`,
  both example READMEs, and any released `CHANGELOG.md` entry that quotes
  them. Update every current copy in the same
  change; never leave one describing a superseded run.
- Maintainers follow [the release procedure](https://github.com/janhavelka/LDC161x/blob/main/docs/RELEASING.md) and create a
  new annotated tag only after the exact release commit passes CI.

### What We Accept
- Bug fixes
- Documentation improvements
- Performance improvements (with benchmarks)
- New examples (if they demonstrate a common use case)

### What We Probably Won't Accept
- Breaking API changes without discussion
- Heavy dependencies
- Platform-specific code in the library core
- Features that add heap allocations in steady state

## Questions?

Open a GitHub Discussion or Issue for questions.
