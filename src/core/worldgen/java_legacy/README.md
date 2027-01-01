# java_legacy — old-era (1.19–26.2) double `final_density` for boundary cells

Source: the project's archived `lowyswamphut` legacy-double engine
(`_archive_lowy_witch_hut_20261216/third_party/lowyswamphut/src`, MIT License,
Copyright (c) 2026 M33Galaxy, SunnySlopes — see `LICENSE`).  Only the minimal
density stack was copied: `noise`, `rng`, `spline`, `terrain`, `density`,
`caves`, `interp_noise` (+ their headers/tables) and a small interpolation
wrapper `legacy_density.c`.  All `lysh_*` symbols were renamed to `lgl_*` so
they do not collide with the 26.3/26.4 engine's own `lysh_*` names.

Purpose (B-005, 2027-01-01): the 26.3 engine evaluates final density in
float32; the original 1.19–26.2 code used double noise/density.  At rare
cliff boundaries where the float value is exactly 0 or ~1e-7, the solid/air
decision flips (and the top block is off by one).  `height263.c` therefore
calls `legacy_density_at()` only for **old-era groups** (all trees except
26.3/26.4) and only when `|d263 final_density| <= 1e-4`; 26.3/26.4 keep their
exact float32 behaviour.  Threshold and usage are version-gated in
`height263.c`.

Amplified support was added here: the current `terrain_table_amplified.h`
(same numeric tables as 1.19.4–26.2) selected via `lgl_terrain_set_amplified`
and slide parameters set by `lgl_density_set_amplified` (top 304..320,
bottom target 0.4; default target -0.078125 unchanged).

Not included: old SurfaceRules, old carver, old aquifer scheduling, old
spread/fluid marks.  Those remain the 26.3/26.4 paths except for the vanilla
`spread263` source-conversion fix (see `spread263.c`).  The single known
remaining 5×5-edge column `-853420,-1369461#186` is documented in
`docs/BACKLOG.md` round 7.
