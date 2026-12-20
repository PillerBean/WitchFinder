#include "core/worldgen/biome_map.h"

#include <algorithm>
#include <unordered_map>

#include "core/worldgen/biome_palette.h"
#include "core/worldgen/world_gen_adapter.h"

namespace witchfinder {
namespace {

constexpr int kMaxGridSide = 256;

int sampleCoord(int lo, int hi, int index, int count) {
    // Centre of the index-th equal cell over [lo, hi], using 64-bit math.
    const std::int64_t span = static_cast<std::int64_t>(hi) - lo + 1;
    const std::int64_t offset = ((2LL * index + 1) * span) / (2LL * count);
    const std::int64_t value = static_cast<std::int64_t>(lo) + offset;
    return static_cast<int>(std::clamp<std::int64_t>(value, lo, hi));
}

}  // namespace

BiomeGrid sampleBiomeGrid(const WorldGenSettings& settings, int x0, int z0, int x1, int z1,
                          int cols, int rows) {
    BiomeGrid out;
    out.x0 = x0;
    out.z0 = z0;
    out.x1 = x1;
    out.z1 = z1;
    out.cols = cols;
    out.rows = rows;
    if (cols < 1 || rows < 1 || cols > kMaxGridSide || rows > kMaxGridSide) {
        out.error = "invalid grid size";
        return out;
    }
    if (x0 > x1 || z0 > z1 || x0 < -kWorldBorder || x1 > kWorldBorder ||
        z0 < -kWorldBorder || z1 > kWorldBorder) {
        out.error = "grid bounds outside world border";
        return out;
    }
    out.colors.assign(static_cast<std::size_t>(cols) * rows, 0x2A2A2Au);

    auto adapter = makeWorldGen(settings);
    if (!adapter) {
        out.error = "world generator unavailable";
        return out;
    }

    std::unordered_map<int, int> counts;
    counts.reserve(64);
    for (int row = 0; row < rows; ++row) {
        const int wz = sampleCoord(z0, z1, row, rows);
        for (int col = 0; col < cols; ++col) {
            const int wx = sampleCoord(x0, x1, col, cols);
            const int biome = adapter->biomeAt(wx, 63, wz);
            const std::uint32_t rgb = biomeColor(biome);
            out.colors[static_cast<std::size_t>(row) * cols + col] = rgb;
            counts[biome]++;
        }
    }

    out.legend.reserve(counts.size());
    for (const auto& [id, count] : counts) {
        BiomeLegendEntry entry;
        entry.id = id;
        entry.name = biomeName(id);
        entry.rgb = biomeColor(id);
        entry.cells = count;
        out.legend.push_back(std::move(entry));
    }
    std::sort(out.legend.begin(), out.legend.end(), [](const BiomeLegendEntry& a,
                                                        const BiomeLegendEntry& b) {
        if (a.cells != b.cells) return a.cells > b.cells;
        if (a.name != b.name) return a.name < b.name;
        return a.id < b.id;
    });
    out.legendAll = out.legend;
    if (out.legend.size() > 8) out.legend.resize(8);
    out.ok = true;
    return out;
}

}  // namespace witchfinder
