# License files

This directory collects the third-party license texts referenced by WitchFinder
v0.3.1. The project's own license is [`../LICENSE`](../LICENSE) (PolyForm
Noncommercial 1.0.0).

| File | Applies to | Notes |
|---|---|---|
| [`cubiomes-MIT.txt`](cubiomes-MIT.txt) | Java cubiomes port (`src/core/worldgen/cubiomes_port/`) | MIT, Copyright (c) 2020 Cubitect; `xpple/cubiomes` fork @ `d7321b4892b59efb08a704c233a8e34c44207bc9`; compiled as C++20 since v0.3 |
| [`cubiomes-bedrock-MIT.txt`](cubiomes-bedrock-MIT.txt) | Bedrock cubiomes port (`src/core/worldgen/cubiomes_bedrock_port/` → `WitchFinderBedrock.dll`) | MIT, Copyright (c) 2020 Cubitect; upstream `FragrantResult186/cubiomes-bedrock`; vendored via SlimeFinder snapshot `240985950dea1decbce86fb866382bfd5f0ce31e`; 38 files unmodified. See `src/core/worldgen/cubiomes_bedrock_port/VENDORED.md` |
| [`lowyswamphut-MIT.txt`](lowyswamphut-MIT.txt) | Java exact precision tier (`third_party/lowyswamphut/` → static C11 `WitchFinderLowYSwampHut`, linked only into `witchfinder_core`) | MIT, **Copyright (c) 2026 M33Galaxy, SunnySlopes**; upstream `M33Galaxy/LowYSwampHutFinderBase` **2.0.3** @ `89df28b501c5adc7e9d62cbb2d593acee7caf427`; 44 files (17 `.c` + 24 `.h`/tables + README/LICENSE/VENDORED) unmodified; identical SHA-256 to port `LICENSE`; **not** linked into the Bedrock DLL. See `third_party/lowyswamphut/VENDORED.md` and `docs/research/v0.3.1-precision-and-map-fixes.md` |
| [`Qt-LGPLv3.txt`](Qt-LGPLv3.txt) | Qt 6.11.2 (Quick, QuickControls2, QuickLayouts, Svg, Network, Core, Gui, Linguist) | LGPLv3 text; incorporates `GPLv3.txt` by reference. Qt is also available under GPLv3 / commercial terms |
| [`GPLv3.txt`](GPLv3.txt) | Referenced by `Qt-LGPLv3.txt` | GNU GPL v3 |
| [`opencl-headers-Apache2.txt`](opencl-headers-Apache2.txt) | Khronos OpenCL Headers (`third_party/opencl/CL/`) | Apache License 2.0; compile-time-only headers for the dynamic `OpenCL.dll` loader; no OpenCL implementation is redistributed (since v0.5.0) |

Also see:

- [`../THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md) — full attribution,
  vendoring provenance and SlimeFinder UI/palette adaptation statement.
- `../src/core/worldgen/cubiomes_port/PORT_NOTES.md` — Java port notes.
- `../src/core/worldgen/cubiomes_bedrock_port/LICENSE` — upstream license text
  as vendored (identical to `cubiomes-bedrock-MIT.txt`).
- `../third_party/lowyswamphut/LICENSE` — upstream license text as vendored
  (identical to `lowyswamphut-MIT.txt`), plus upstream `README.md` and local
  `VENDORED.md` (provenance / SHA-256).
- `../docs/research/v0.3-versions-and-bedrock-mechanics.md` — research record
  (version history / Wiki / Mojira / official manifest sources; no third-party
  code is included from those sources).
- `../docs/research/v0.3.1-precision-and-map-fixes.md` — v0.3.1 research note
  (LowYSwampHut provenance / support; MCPE-102197 96-block formula; map zoom).
- `../docs/research/v0.3.2-map-zoom-tiles.md` — v0.3.2 map note (local view,
  fixed 0.5–8 px/block, world-aligned tiles + 64-tile LRU, no in-map text).

The binary portable package includes this directory so the MIT / LGPL texts
travel with the Qt libraries, the two cubiomes ports and the LowYSwampHut C core.
