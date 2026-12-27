#include "core/worldgen/cubiomes_adapter.h"

#include <cstdint>
#include <cstring>
#include <array>
#include <memory>
#include <vector>

#include "core/worldgen/version_registry.h"

extern "C" {
#include "cubiomes_port/biomes.h"
#include "cubiomes_port/generator.h"
#include "cubiomes_port/rng.h"
#include "cubiomes_port/terrainnoise.h"
}

namespace witchfinder {
namespace {

constexpr int kColYMin = 0;
constexpr int kColYMax = 48;

// Swamp_Hut structure config for 1.13+ (unchanged through 26.4).
constexpr std::uint64_t kSwampHutSalt = 14357620ULL;
constexpr std::uint64_t kStructureSpacing = 32ULL;
constexpr std::uint64_t kStructureSeparation = 24ULL;

int floorDiv(int value, int divisor) {
    int q = value / divisor;
    int r = value % divisor;
    if (r != 0 && ((r < 0) != (divisor < 0))) --q;
    return q;
}

// Port of cubiomes' getFeatureChunkInRegion + getFeaturePos for the
// Swamp_Hut config. All arithmetic deliberately follows the unsigned
// 64-bit LCG behavior of the Java/cubiomes implementation.
StructurePosition swampHutPosition(std::int64_t worldSeed, int regX, int regZ) {
    const std::uint64_t K = 0x5deece66dULL;
    const std::uint64_t M = (1ULL << 48) - 1;
    const std::uint64_t b = 0xbULL;

    std::uint64_t s = static_cast<std::uint64_t>(worldSeed);
    s += static_cast<std::uint64_t>(static_cast<std::int64_t>(regX)) * 341873128712ULL;
    s += static_cast<std::uint64_t>(static_cast<std::int64_t>(regZ)) * 132897987541ULL;
    s += kSwampHutSalt;
    s = (s ^ K);
    s = (s * K + b) & M;

    int chunkOffsetX;
    int chunkOffsetZ;
    const std::uint64_t r = kStructureSeparation;
    if ((r & (r - 1)) != 0) {
        chunkOffsetX = static_cast<int>((s >> 17) % r);
        s = (s * K + b) & M;
        chunkOffsetZ = static_cast<int>((s >> 17) % r);
    } else {
        chunkOffsetX = static_cast<int>((r * (s >> 17)) >> 31);
        s = (s * K + b) & M;
        chunkOffsetZ = static_cast<int>((r * (s >> 17)) >> 31);
    }

    const std::uint64_t chunkX =
        static_cast<std::uint64_t>(static_cast<std::int64_t>(regX)) * kStructureSpacing +
        static_cast<std::uint64_t>(chunkOffsetX);
    const std::uint64_t chunkZ =
        static_cast<std::uint64_t>(static_cast<std::int64_t>(regZ)) * kStructureSpacing +
        static_cast<std::uint64_t>(chunkOffsetZ);

    StructurePosition pos;
    pos.x = static_cast<std::int32_t>(static_cast<std::uint32_t>(chunkX << 4));
    pos.z = static_cast<std::int32_t>(static_cast<std::uint32_t>(chunkZ << 4));
    return pos;
}

// Orientation used by the SwampHut piece placement, matching cubiomes'
// chunkGenerateRnd(worldSeed, chunkX, chunkZ).nextInt(4).
int hutOrientation(std::int64_t worldSeed, int x, int z) {
    const std::uint64_t seed = static_cast<std::uint64_t>(worldSeed);
    const int chunkX = floorDiv(x, 16);
    const int chunkZ = floorDiv(z, 16);
    std::uint64_t rng;
    setSeed(&rng, seed);
    const std::uint64_t a = nextLong(&rng);
    const std::uint64_t b = nextLong(&rng);
    rng = (a * static_cast<std::uint64_t>(chunkX)) ^
          (b * static_cast<std::uint64_t>(chunkZ)) ^ seed;
    setSeed(&rng, rng);
    return nextInt(&rng, 4);
}

}  // namespace

struct CubiomesWorldGen::State {
    Generator biome;
    TerrainNoise terrain;
    std::int64_t seed = 0;
    int mc = 0;
    WorldGenType worldType = WorldGenType::Default;
    bool terrainReady = false;
};

CubiomesWorldGen::CubiomesWorldGen(std::int64_t seed, int javaMc, WorldGenType worldType)
    : state_(std::make_unique<State>()), mc_(javaMc),
      worldType_(worldType == WorldGenType::LargeBiomes ||
                         worldType == WorldGenType::SingleSwamp ||
                         worldType == WorldGenType::Amplified
                     ? worldType
                     : WorldGenType::Default) {
    state_->seed = seed;
    state_->mc = javaMc;
    state_->worldType = worldType_;
    const std::uint64_t worldSeed = static_cast<std::uint64_t>(seed);

    // B-001a: large biomes is cubiomes' LARGE_BIOMES flag (4x climate layout).
    // It configures the biome noise (`bn`) used by both biomeAt() and the
    // swamp-hut gate below.  Default, single-swamp and Amplified keep flags = 0:
    // Amplified has the DEFAULT biome/climate layout (only terrain is
    // amplified), so biomeAt/isViableSwampHut here match Default; single-swamp
    // preview answers from the fixed biome id instead.
    const std::uint32_t flags = worldType_ == WorldGenType::LargeBiomes ? LARGE_BIOMES : 0;
    setupGenerator(&state_->biome, javaMc, flags);
    applySeed(&state_->biome, DIM_OVERWORLD, worldSeed);
}

CubiomesWorldGen::~CubiomesWorldGen() = default;

StructurePosition CubiomesWorldGen::structurePosition(int regionX, int regionZ) const {
    return swampHutPosition(state_->seed, regionX, regionZ);
}

bool CubiomesWorldGen::isViableSwampHut(int x, int z) const {
    // Single-biome swamp: the whole world is swamp, so every candidate passes
    // the biome gate (structure placement itself is unchanged).
    if (state_->worldType == WorldGenType::SingleSwamp) return true;
    // Equivalent to cubiomes' 1.18+ Swamp_Hut viability check: sample the
    // multi-noise biome at the chunk centre, quart coordinates (chunk*4+2),
    // at y-quart 319>>2, and require swamp. The 1.21-26.4 swamp-hut config and
    // gate are unchanged across the supported Java groups.  For large biomes
    // `state_->biome.bn` was configured with LARGE_BIOMES by the constructor,
    // so the same sample uses the large-biome climate layout.
    const int chunkX = floorDiv(x, 16);
    const int chunkZ = floorDiv(z, 16);
    const int quartX = chunkX * 4 + 2;
    const int quartY = 319 >> 2;
    const int quartZ = chunkZ * 4 + 2;
    const int biome =
        sampleBiomeNoise(&state_->biome.bn, nullptr, quartX, quartY, quartZ, nullptr, 0);
    return biome == swamp;
}

int CubiomesWorldGen::estimateFrameY(int x, int z, int earlyStopAbove) const {
    // Amplified is NOT supported by this cubiomes terrain estimator: upstream
    // cubiomes only implements the default/large overworld terrain router, and
    // 26.3 Amplified has its own overworld_amplified spline tables + slide
    // parameters.  Java low-Y search and HPos never call this method (Java
    // routes to runJava263ExactSearch -> searchSwampHutExactVersion -> d263
    // amplified HPos/PSL/baseheight).  Fail closed for Amplified instead of
    // silently returning the default-terrain average: 0x7fffffff can never
    // satisfy a low-Y threshold, so an accidental caller cannot report a
    // bogus amplified hit.  Use java263 HPos/PSL for Amplified terrain.
    if (state_->worldType == WorldGenType::Amplified) return 0x7fffffff;
    // Same approximation as v0.1/v0.2 (average terrain-noise surface height
    // over the oriented footprint), but v0.3 computes only the footprint
    // columns. The old path generated four full 16x16 chunk regions (1,024
    // columns, including all noise cells and block interpolation) to read 63
    // values; this path samples just the 4x4 noise cells needed by those 63
    // columns and calls the exact same generateColumn() interpolation. The
    // result is bit-for-bit identical (verified by test_core).
    //
    // dir 0/2 -> 7(x) x 9(z), dir 1/3 -> 9(x) x 7(z).
    if (!state_->terrainReady) {
        // Lazy: map-only adapters never need terrain noise, and constructing it
        // is much more expensive than constructing the biome generator.
        std::memset(&state_->terrain, 0, sizeof(state_->terrain));
        // B-001b: LargeBiomes swaps the climate noises used by terrain density
        // (same LARGE_BIOMES flag as the biome noise above).  SingleSwamp and
        // Default keep the default terrain climate.
        const std::uint32_t terrainFlags =
            state_->worldType == WorldGenType::LargeBiomes ? LARGE_BIOMES : 0;
        setupTerrainNoise(&state_->terrain, state_->mc, terrainFlags);
        initTerrainNoise(&state_->terrain, static_cast<std::uint64_t>(state_->seed), DIM_OVERWORLD);
        state_->terrainReady = true;
    }
    const int direction = hutOrientation(state_->seed, x, z);
    const int sizeX = (direction == 0 || direction == 2) ? 7 : 9;
    const int sizeZ = (direction == 0 || direction == 2) ? 9 : 7;

    constexpr int kCellWidth = 4;
    constexpr int kCellHeight = 8;
    constexpr int kWorldMinY = -64;
    constexpr int kCols = kColYMax - kColYMin + 1;
    constexpr int kInterp118 = 1;  // INTERP_1_18 from terrainnoise.h
    struct Cell {
        int cx = 0;
        int cz = 0;
        std::array<double, kCols> values{};
    };
    std::vector<Cell> cells;
    cells.reserve(24);
    auto columnFor = [&](int cx, int cz) -> const Cell& {
        for (const Cell& c : cells) {
            if (c.cx == cx && c.cz == cz) return c;
        }
        Cell c;
        c.cx = cx;
        c.cz = cz;
        sampleNoiseColumn(&state_->terrain, cx, cz, kColYMin, kColYMax, c.values.data());
        cells.push_back(c);
        return cells.back();
    };

    std::int64_t sum = 0;
    int processed = 0;
    const int total = sizeX * sizeZ;
    for (int bx = 0; bx < sizeX; ++bx) {
        for (int bz = 0; bz < sizeZ; ++bz) {
            const int wx = x + bx;
            const int wz = z + bz;
            const int cellX = floorDiv(wx, kCellWidth);
            const int cellZ = floorDiv(wz, kCellWidth);
            const double percentX = (wx - cellX * kCellWidth) / static_cast<double>(kCellWidth);
            const double percentZ = (wz - cellZ * kCellWidth) / static_cast<double>(kCellWidth);
            const Cell& c00 = columnFor(cellX, cellZ);
            const Cell& c01 = columnFor(cellX, cellZ + 1);
            const Cell& c10 = columnFor(cellX + 1, cellZ);
            const Cell& c11 = columnFor(cellX + 1, cellZ + 1);
            const int y = generateColumn(nullptr, c00.values.data(), c01.values.data(),
                                         c10.values.data(), c11.values.data(), kColYMin,
                                         kColYMax, kCellHeight, percentX, percentZ,
                                         kInterp118, kWorldMinY, 1);
            sum += y;
            ++processed;
            // Early rejection for low-Y search: surface height is always at
            // least kWorldMinY, so if even the minimum possible remaining
            // columns cannot bring the average down to the threshold, this
            // candidate is not a hit. Hits are still computed exactly.
            if (earlyStopAbove < 0x7fffffff && processed < total) {
                const std::int64_t remaining = total - processed;
                const std::int64_t minFinal = sum + remaining * kWorldMinY;
                if (static_cast<int>(minFinal / total) > earlyStopAbove) {
                    return earlyStopAbove + 1;
                }
            }
        }
    }
    return static_cast<int>(sum / (sizeX * sizeZ));
}

int CubiomesWorldGen::biomeAt(int blockX, int blockY, int blockZ) const {
    // Single-biome swamp: every map cell is swamp (id 6), no climate sampling.
    if (state_->worldType == WorldGenType::SingleSwamp) {
        return static_cast<int>(swamp);
    }
    // Map colours are sampled at 1:4 biome-cell resolution. sampleBiomeNoise
    // expects quart coordinates for x/z and a quart y (same convention as the
    // swamp-hut gate above); y=63 blocks -> quart 15 (surface layer).
    const int qx = floorDiv(blockX, 4);
    const int qy = floorDiv(blockY, 4);
    const int qz = floorDiv(blockZ, 4);
    return sampleBiomeNoise(&state_->biome.bn, nullptr, qx, qy, qz, nullptr, 0);
}

std::unique_ptr<WorldGenAdapter> makeCubiomesWorldGen(std::int64_t seed, WorldGenType worldType) {
    return std::make_unique<CubiomesWorldGen>(seed, MC_26_4, worldType);
}

std::unique_ptr<WorldGenAdapter> makeCubiomesWorldGenForVersion(std::int64_t seed, int versionId,
                                                                WorldGenType worldType) {
    const VersionInfo* info = findVersion(versionId);
    if (!info || info->platform != Platform::Java) return nullptr;
    return std::make_unique<CubiomesWorldGen>(seed, info->javaMc, worldType);
}

}  // namespace witchfinder
