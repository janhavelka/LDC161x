# LDC161x functional bug audit

2026-12-25 · [`main` at `4ba038c389a6`](https://github.com/janhavelka/LDC161x/commit/4ba038c389a64cb98ceb7a48be014632b926d10c)

**1 confirmed functional bug.**

## Scope and evidence

Framework-independent core configuration, conversion/timing helpers, cooperative lifecycle and acquisition, raw/status diagnostics, Arduino and native ESP-IDF CLI cached batch handling

Reviewed mode masks, configuration writes and replay bounds, deadlines/cancellation, acquisition status and quality flags, diagnostic admission, helper arithmetic and both CLI cache paths. Built a focused C++17 host probe against unchanged core, Arduino CLI and repository behavioral fake using g++. After acquiring raw 0x1234567 at revision 1 with FIN divider 2, the last command printed 3057777.691633 Hz. After sleep, findiv 0 3, and profile commit confirm, the same revision-1 cached sample printed 4586666.537449 Hz. Native ESP-IDF implementation contains the identical calculation and cache path, verified statically. No physical hardware or full suite was run.

[`src/LDC161x.cpp:370-626`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/src/LDC161x.cpp#L370-L626) · [`src/LDC161x.cpp:672-1085`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/src/LDC161x.cpp#L672-L1085) · [`src/LDC161x.cpp:1178-1371`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/src/LDC161x.cpp#L1178-L1371) · [`src/LDC161x.cpp:1374-1722`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/src/LDC161x.cpp#L1374-L1722) · [`examples/common/Ldc161xCli.cpp:1364-1405`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L1364-L1405) · [`examples/common/Ldc161xCli.cpp:1459-1493`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L1459-L1493) · [`examples/common/Ldc161xCli.cpp:3738-3768`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L3738-L3768) · [`examples/esp_idf/basic/main/Ldc161xIdfCli.cpp:1398-1439`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1398-L1439) · [`test/test_cli.cpp:299-331`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/test/test_cli.cpp#L299-L331) · [`test/test_cli.cpp:371-389`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/test/test_cli.cpp#L371-L389)

## 1. Cached measurements are recalculated using a later configuration

[`examples/common/Ldc161xCli.cpp:1364-1405`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L1364-L1405) · [`examples/common/Ldc161xCli.cpp:1479-1492`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L1479-L1492) · [`examples/common/Ldc161xCli.cpp:3297-3304`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L3297-L3304) · [`examples/common/Ldc161xCli.cpp:3738-3768`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/common/Ldc161xCli.cpp#L3738-L3768) · [`examples/esp_idf/basic/main/Ldc161xIdfCli.cpp:1398-1439`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1398-L1439) · [`examples/esp_idf/basic/main/Ldc161xIdfCli.cpp:3772-3802`](https://github.com/janhavelka/LDC161x/blob/4ba038c389a64cb98ceb7a48be014632b926d10c/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L3772-L3802)

**Reproduction** Acquire a CH0 sample with raw 0x1234567 and FIN divider 2, issue sleep, findiv 0 3, and profile commit confirm. Invoke last without acquiring another conversion.

**Observed behavior** The cached batch retains revision 1 and raw 0x1234567 but the CLI computes frequency and bounds from current desired revision 2, changing 3057777.691633 Hz to 4586666.537449 Hz while still labeling it as the original sample. Both diagnostic interfaces can falsely report historical frequency and range acceptance.

**Recommended fix** Retain the acquisition-time conversion parameters or derived frequency and bounds with the cached batch and use them whenever rendering that revision. If those parameters cannot be retained, print derived values as unavailable when the revision differs.

**Regression test** Extend the CLI fixture with a fresh sample, commit a valid changed FIN divider and assert last retains the historical frequency/bounds (or explicitly marks them unavailable), while the raw count and revision remain unchanged. Cover both CLI implementations.
