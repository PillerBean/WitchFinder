#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/model/types.h"
#include "core/worldgen/world_gen_adapter.h"

namespace witchfinder {

struct BiomeLegendEntry {
    int id = -1;
    std::string name;
    std::uint32_t rgb = 0;
    int cells = 0;
};

/// One sampled biome-colour image for the interactive map. Colors are
/// row-major with row = z (north to south), column = x (west to east).
struct BiomeGrid {
    bool ok = false;
    int x0 = 0;
    int z0 = 0;
    int x1 = 0;
    int z1 = 0;
    int cols = 0;
    int rows = 0;
    std::uint32_t sampleY = 63;
    std::vector<std::uint32_t> colors;
    /// Top biomes (at most 8) for the single-view legend.
    std::vector<BiomeLegendEntry> legend;
    /// All biomes present in this grid (sorted by cell count, then name/id) so
    /// the map can aggregate a legend across multiple cached tiles.
    std::vector<BiomeLegendEntry> legendAll;
    std::string error;
};

/// Samples surface biomes (y=63) on a cols x rows grid covering the inclusive
/// block rectangle [x0..x1] x [z0..z1] for the requested platform/version/seed.
/// Every cell covers an equal share of the rectangle and is sampled at its
/// centre; no cell is sampled outside the requested (clipped) rectangle.
/// `settings.worldType` drives the Java biome layout (default / large biomes /
/// single swamp); Bedrock ignores it and always samples default generation.
BiomeGrid sampleBiomeGrid(const WorldGenSettings& settings, int x0, int z0, int x1, int z1,
                          int cols, int rows);

}  // namespace witchfinder
