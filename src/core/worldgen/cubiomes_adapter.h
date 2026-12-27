#pragma once

#include <cstdint>
#include <memory>

#include "core/worldgen/world_gen_adapter.h"

namespace witchfinder {

/// Java WorldGenAdapter backed by the independently maintained cubiomes port
/// in cubiomes_port/ (compiled as C++ translation units in v0.3). Construct
/// one per worker thread to avoid sharing mutable state between threads.
class CubiomesWorldGen final : public WorldGenAdapter {
public:
    CubiomesWorldGen(std::int64_t seed, int javaMc,
                     WorldGenType worldType = WorldGenType::Default);
    ~CubiomesWorldGen() override;

    CubiomesWorldGen(const CubiomesWorldGen&) = delete;
    CubiomesWorldGen& operator=(const CubiomesWorldGen&) = delete;

    StructurePosition structurePosition(int regionX, int regionZ) const override;
    bool isViableSwampHut(int x, int z) const override;
    int estimateFrameY(int x, int z, int earlyStopAbove = 0x7fffffff) const override;
    int biomeAt(int blockX, int blockY, int blockZ) const override;

    int javaMc() const { return mc_; }
    WorldGenType worldType() const { return worldType_; }

private:
    struct State;
    std::unique_ptr<State> state_;
    int mc_ = 0;
    WorldGenType worldType_ = WorldGenType::Default;
};

/// Convenience overloads used by older tests/tools. The version-specific one
/// resolves the registry and requires a Java version group.
std::unique_ptr<WorldGenAdapter> makeCubiomesWorldGen(
    std::int64_t seed, WorldGenType worldType = WorldGenType::Default);
std::unique_ptr<WorldGenAdapter> makeCubiomesWorldGenForVersion(
    std::int64_t seed, int versionId, WorldGenType worldType = WorldGenType::Default);

}  // namespace witchfinder
