#pragma once

#include <cstdint>
#include <memory>

#include "core/model/types.h"

namespace witchfinder {

struct StructurePosition {
    int x = 0;
    int z = 0;
};

struct WorldGenSettings {
    std::int64_t seed = 0;
    Platform platform = Platform::Java;
    int versionId = 6;  // default: Java 26.4 (matches SearchConfig)
    int bedrockSimDistance = kDefaultBedrockSimDistance;
    /// Java biome/world generation type (biome map only).  Bedrock adapters
    /// ignore this and always use default world generation.
    WorldGenType worldType = WorldGenType::Default;
};

/// Boundary between the search/ranking logic and the world-generation
/// implementation. v0.3 supports one adapter per (platform, version group):
/// Java through the C++-compiled cubiomes port, Bedrock through the isolated
/// cubiomes-bedrock DLL wrapper.
class WorldGenAdapter {
public:
    virtual ~WorldGenAdapter() = default;

    /// Candidate swamp-hut chunk origin for structure region (regionX, regionZ).
    virtual StructurePosition structurePosition(int regionX, int regionZ) const = 0;

    /// Biome gate: whether the candidate is in a swamp biome.
    virtual bool isViableSwampHut(int x, int z) const = 0;

    /// Approximate footprint average terrain height (Java low-Y ranking only).
    /// When `earlyStopAbove` is finite, an implementation may return any value
    /// greater than it once it can prove the final average is above it (such
    /// candidates are not hits, so the exact rank value is not needed).
    virtual int estimateFrameY(int x, int z, int earlyStopAbove = 0x7fffffff) const = 0;

    /// Surface biome at a block position (used by the biome-coloured map).
    virtual int biomeAt(int blockX, int blockY, int blockZ) const = 0;
};

/// Creates an adapter for the requested platform/version group and seed.
/// Returns nullptr when the version id is not valid for the platform or the
/// generator could not be initialized (e.g. Bedrock DLL unavailable).
std::unique_ptr<WorldGenAdapter> makeWorldGen(const WorldGenSettings& settings);

}  // namespace witchfinder
