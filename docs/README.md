# LDC161x Docs

This directory contains maintained integration and validation guides plus
cited hardware evidence and vendor references. Start with the repository
[README](../README.md) for the public API contract.

## Maintained Docs

- [Hardware integration](HARDWARE_INTEGRATION.md) - board, sensor, timing, INTB, SD, and I2C
  integration checklist.
- [I2C owner integration](I2C_INTEGRATION.md) - injected transport, owner deadlines/budgets,
  cancellation, result identity, applied-state, and recovery contracts.
- [Native ESP-IDF integration](IDF_PORT.md) - component and diagnostic example boundaries,
  and the ESP-IDF I2C procedure for this chip: bus setup, ESP32-S3 400 kHz
  timing correction, local builds, bring-up and failure diagnosis.
- [HIL validation](HIL_VALIDATION.md) - hardware-in-the-loop procedure and evidence matrix.
- [Validation status](VALIDATION_STATUS.md) - repeatable release checks,
  retained evidence boundaries, and hardware evidence still required.
- [Code audit resolution](https://github.com/janhavelka/LDC161x/blob/main/docs/CODE_AUDIT_RESOLUTION.md) - disposition of every
  F01-F34 audit candidate, the 2026-10-03 datasheet feature matrix, and the
  resulting implementation changes.
- [Retained branch review](https://github.com/janhavelka/LDC161x/blob/main/docs/RETAINED_BRANCH_AUDIT.md) - historical audit/port
  dispositions, remaining qualification work, and retain/retire procedure.
- [Release procedure](https://github.com/janhavelka/LDC161x/blob/main/docs/RELEASING.md) - maintainer preflight, commit, annotated
  tag, push, and GitHub release steps. This repository-only guide is excluded
  from the generic library package.

The maintained examples have their own guides:

- [Arduino diagnostic CLI](../examples/01_basic_bringup_cli/README.md) -
  complete colored command surface and cooperative diagnostic sessions.
- [Native ESP-IDF diagnostic CLI](../examples/esp_idf/basic/README.md) -
  independently implemented, host-contract-checked CLI parity.

## Generated Doxygen Site

Run `doxygen Doxyfile` from the repository root. The generated site starts at
`docs/doxygen/html/index.html` and includes the public headers, the changelog,
and the reusable integration, hardware, IDF, HIL, and validation guides.
Repository/example `README.md` files remain linked from the main page rather
than duplicated as generated pages. Generation fails on undocumented public
API, missing parameter documentation, or documentation errors.

`docs/doxygen/` is ignored build output. Do not edit or commit it.
Internal engineering instructions, historical evidence, and vendor reference
material are deliberately excluded from the public site.

## Reference Material

- [Primary LDC1612/LDC1614 datasheet](reference/LDC1614_datasheet.pdf).
- [Vendor PDF manifest](https://github.com/janhavelka/LDC161x/blob/main/docs/reference/PDF_MANIFEST.md) - page counts and verified
  SHA-256 checksums for every retained PDF.
- Repository-only `reference/extracted-md/` - compact curated device notes used while
  implementing and reviewing the driver.
- Repository-only `reference/application_notes/` - vendor application-note PDFs and concise
  local summaries.
- Repository-only `reference/howto_guides/` - vendor how-to PDFs and concise local summaries.

## Evidence Boundaries

The repository-only [`reports/`](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md)
directory keeps short Markdown reports of the HIL and bench runs that current
statements rely on. Raw runner JSON and serial transcripts are kept outside the
tree; each report names its raw files and where they are, and each runner
report gives the transcript's size and SHA-256 digest. The 2026-08-04 raw files
remain recoverable from commit `695b572`. Implementation work is planned as
executable promptsets in the repository-only [`prompts/`](https://github.com/janhavelka/LDC161x/blob/main/docs/prompts/README.md)
directory, each with its status and resolution record. Superseded experiments,
generated reports and consumer-specific ledgers remain available through Git
history instead of the current tree. Current behavior is defined by the public
headers, root README, maintained guides above, and changelog. Hardware readiness
still requires the evidence defined by the HIL procedure.
