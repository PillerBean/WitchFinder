# Third-Party Notices

WitchFinder is an independent application. It is not a fork of, and does not
embed application code from, any existing witch-hut finder. Its QML interface
layout, shared visual components/icons and biome colour palette are adapted from
the same author's SlimeFinder project (see "SlimeFinder UI adaptation" below).
World generation uses two independent MIT-licensed cubiomes ports (Java
approximation and Bedrock) plus, since v0.3.1, the MIT-licensed
LowYSwampHutFinderBase 2.0.3 C core for the Java exact precision tier; the
vendored C sources are built as an isolated Bedrock DLL / a static library
and are excluded from language statistics.

## cubiomes — Java port (MIT)

The Java world-generation knowledge and the adapted low-level port under
`src/core/worldgen/cubiomes_port/` are derived from **cubiomes**, specifically
the `xpple/cubiomes` fork at commit
`d7321b4892b59efb08a704c233a8e34c44207bc9` (2026-12-03). The pinned upstream
snapshot is kept for provenance and review as the git submodule
`reference/cubiomes`; it is **not compiled or linked into the application**.

Since v0.3 the port's C sources are compiled as C++20 translation units
(`*.cpp`) so the project's own code is C++-primary. This is a language change
only; the port keeps the same C-style algorithms and, apart from the v0.3
footprint-only sampling + early-stop optimisation, the same results (verified
bit-identical for Java hits by tests).

- Upstream: <https://github.com/xpple/cubiomes>
- Original project: <https://github.com/Cubitect/cubiomes>
- License: MIT — Copyright (c) 2020 Cubitect; fork additions by xpple and contributors.
- Upstream license text: `reference/cubiomes/LICENSE` (also copied to
  `licenses/cubiomes-MIT.txt`).
- Local adaptation notes: `src/core/worldgen/cubiomes_port/PORT_NOTES.md`.
- v0.4.0: `src/core/worldgen/java263/early/mineshaft263.c` is a copy of the
  cubiomes 26.3 mineshaft piece generator (MIT, Cubitect/xpple) extended with
  the trailing RNG so `moveBelowSeaLevel` can be replayed; it includes
  `reference/cubiomes` headers and is used only for early-risk piece geometry.
  The new Java 26.3 terrain/gate/HPos port under `java263/` is original
  reverse-engineering code from the 26.3 bytecode plus oracle validation.

## cubiomes-bedrock — Bedrock port (MIT, vendored C, isolated DLL)

The Bedrock world generation (Swamp_Hut structure positions, swamp-biome gate
and biome map) uses **cubiomes-bedrock**, an MIT-licensed Bedrock Edition fork
of cubiomes.

| | |
|---|---|
| Upstream project | [FragrantResult186/cubiomes-bedrock](https://github.com/FragrantResult186/cubiomes-bedrock) — a Bedrock Edition fork of [Cubitect/cubiomes](https://github.com/Cubitect/cubiomes) |
| License | MIT — Copyright (c) 2020 Cubitect; the fork keeps the MIT license. Text: `src/core/worldgen/cubiomes_bedrock_port/LICENSE`, copied to `licenses/cubiomes-bedrock-MIT.txt` |
| Vendored snapshot | SlimeFinder `third_party/cubiomes-bedrock` at commit `240985950dea1decbce86fb866382bfd5f0ce31e` (2026-11-28). The upstream commit is not recorded in that snapshot; the snapshot is pinned by this commit. |
| Location | `src/core/worldgen/cubiomes_bedrock_port/` — 38 files (11 `.c`, 12 `.h`, 13 table headers, `LICENSE`, upstream `README.md`), copied **unmodified**; 0 local modifications to vendored files |
| Snapshot coverage | Bedrock 1.0–26.60 (`MC_26_60`, commented "preview 26.60.29" in upstream `biomes.h`); the 0.14–0.16 group is a WitchFinder-side `MC_1_0` proxy, not an upstream version |
| Build | Isolated C11 shared library **`WitchFinderBedrock.dll`** via `cmake/Bedrock.cmake`. It uses the same global C symbol names as the Java cubiomes port, so it cannot be linked into the same binary; only the eight `wf_bedrock_*` functions from `cubiomes_bedrock_api.h` are exported (`WINDOWS_EXPORT_ALL_SYMBOLS OFF`; `C_VISIBILITY_PRESET hidden` on other toolchains) |
| Files added by WitchFinder (outside the vendored tree) | `src/core/worldgen/cubiomes_bedrock_api.h/.c` (public C ABI + wrapper), `cmake/Bedrock.cmake`, `VENDORED.md` (file manifest / SHA-256 provenance), `TEST_VECTORS.md` (probe vectors) |

`reference/**` and `src/core/worldgen/cubiomes_bedrock_port/**` are marked
`linguist-vendored` in `.gitattributes`, so GitHub's language statistics exclude
the vendored C upstream and reflect the project's C++-primary code. The
vendoring details, upstream build quirk (`cave.c` is required even though the
upstream CMake list omits it) and file manifest are in
`src/core/worldgen/cubiomes_bedrock_port/VENDORED.md`. `tests/bedrock_coverage_probe.cpp`
and the QA tests are project code, not upstream.

## LowYSwampHutFinderBase — Java exact precision tier 2.0.3 (MIT, vendored C, static library)

Since **v0.3.1**, the Java low-Y **exact** precision tier for four Java version
groups (26.3, 26.2, 1.21.6–26.1.2, 1.21.5) is served by the MIT-licensed C core
from **LowYSwampHutFinderBase 2.0.3**. The cubiomes port above remains the
fallback / approximation for 26.4 (default), 1.21.4, 1.21–1.21.3 and all
Bedrock groups.

| | |
|---|---|
| Upstream core | [M33Galaxy/LowYSwampHutFinderBase](https://github.com/M33Galaxy/LowYSwampHutFinderBase) — **LowYSwampHutFinderBase 2.0.3**; upstream product [M33Galaxy/LowYSwampHut](https://github.com/M33Galaxy/LowYSwampHut) |
| Fixed commit | `89df28b501c5adc7e9d62cbb2d593acee7caf427` |
| License | **MIT** — Copyright (c) 2026 **M33Galaxy, SunnySlopes**; text: `third_party/lowyswamphut/LICENSE` (identical to `licenses/lowyswamphut-MIT.txt`, SHA-256 `3F822B14…19F8B`) |
| Vendored location | `third_party/lowyswamphut/` — 44 files: 17 `.c` + 24 `.h`/data tables + upstream `README.md` + `LICENSE` + local `VENDORED.md`; `src/` = 41 files; upstream `src/`, README and LICENSE are **byte-identical** to the archive; **no local algorithm changes**. `main.c` / `jni_bridge.c` are not vendored. |
| Build | `cmake/LowYSwampHut.cmake` → static **C11** library **`WitchFinderLowYSwampHut`** (17 translation units; MSVC `/W0 /fp:precise /source-charset:utf-8`; other compilers `-O2 -w -ffp-contract=off`). Linked **only** into `witchfinder_core`; not into `WitchFinderBedrock.dll`. |
| Project code outside the vendored tree | `src/core/search/lowyswamphut_engine.{h,cpp}` (adapter / scan-session loop), `cmake/LowYSwampHut.cmake`, `third_party/lowyswamphut/VENDORED.md`, `tests/test_core.cpp` (exact-tier regression) |
| Upstream version caveats | v0.3.1 maps only 4 groups: ids 0/1 (26.3 / 26.2) → `V26_2_26_3` (`biome_tree_262.h`); ids 2/3 (1.21.6–26.1.2 / 1.21.5) → `V1_19_TO_26_1` (`biome_tree_215.h`). **26.3 has no dedicated upstream branch and reuses the 26.2–26.3 tree → documented as approximate.** **26.4 is not modelled** by 2.0.3 and stays on cubiomes. The upstream 1.18.2 branch is not mapped. Exact tier is for the Normal world only. |
| Nature of the "exact" tier | Exact footprint average height (63 columns, carver + aquifer/floodedness + true swamp biome gate), not an official game oracle. Upstream validation: 11/11 public reference points (Y and direction), layered comparisons; no official headless-server/game verification. Still verify in-game. |

Licensing / language statistics: `third_party/lowyswamphut/** -text linguist-vendored`
in `.gitattributes` keeps the vendored bytes (including CRLF) and excludes
them from GitHub language statistics; the **MIT notice and attribution remain
required** and are reproduced in `licenses/lowyswamphut-MIT.txt` and here. The
upstream `README.md` (technical documentation, with its own validation and
limitation statements) travels in the vendored tree and is also copied into
the portable package. Research: `docs/research/v0.3.1-precision-and-map-fixes.md`;
decision: `docs/adr/0008-v031-exact-tier-and-pre12050-limit.md`.

## Qt 6

The desktop UI is built with Qt 6.11.2 (Qt Quick, Quick Controls 2, Quick
Layouts, Svg, Network, Core, Gui, Linguist tools). Qt is available under LGPLv3
/ GPLv3 / commercial licenses. Binary distributions of this application ship
Qt's dynamic libraries and QML modules; see `licenses/Qt-LGPLv3.txt` (which
incorporates `licenses/GPLv3.txt` by reference) and the Qt documentation for the
applicable terms.

## SlimeFinder UI adaptation

WitchFinder's QML page skeleton, theme/component conventions, several shared
QML components/icons and its **biome colour palette** (`biome_palette.cpp`,
including newer biome-id overrides) are adapted from **SlimeFinder** (same
author, PillerBean), which is distributed under PolyForm Noncommercial License
1.0.0. Only UI layout/visual code, generic widgets and the colour/name lookup
were reused. No SlimeFinder search, slime-pattern, cache, GPU or Bedrock
application logic is linked into WitchFinder. (The Bedrock world generation is
the independent MIT-licensed cubiomes-bedrock library described above; it is
vendored from SlimeFinder's `third_party` snapshot, but is not SlimeFinder
application logic.) The WitchFinder pages, purple theme, map, coverage solver
and placeholders are separate and are governed by this repository's `LICENSE`.
The map's absolute zoom limits (0.5–8.0 px/block; used since v0.3.1 and fixed
as local-view bounds in v0.3.2) reference SlimeFinder's `MapPreviewWidget`; the
rectangular plot, v0.3.2 local-view / world-aligned tile cache / removal of
in-map text and the map overlay code are WitchFinder's own implementation and
contain no SlimeFinder runtime code.

## Other

The PolyForm Noncommercial 1.0.0 license in `LICENSE` governs this repository's
original code. Required Notice:

> Copyright 2026 PillerBean (Guodong). WitchFinder — https://github.com/PillerBean/WitchFinder

Verification reference data: 11 low-Y reference points from the public README
of `M33Galaxy/LowYSwampHut` (external factual test vectors only; no code or
runtime dependency); Bedrock version history and mechanics from Minecraft Wiki
/ Mojira / Mojang's official version manifest as captured on 2026-12-17 — see
`docs/research/v0.3-versions-and-bedrock-mechanics.md` for sources and dates.
No Mojang / Microsoft code is included. Minecraft is a trademark of Mojang
Studios / Microsoft; this project is not affiliated with or endorsed by them.
