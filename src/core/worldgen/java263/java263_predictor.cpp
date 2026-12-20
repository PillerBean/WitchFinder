#include "java263_predictor.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

extern "C" {
#include "rng.h"
#include "gate263.h"
#include "height263.h"
}

namespace witchfinder {
namespace java263 {
namespace {

// java.util.Random / LegacyRandomSource (48-bit LCG), via the port's rng.c.
struct JavaRandom {
    lysh_lcg r;
    explicit JavaRandom(std::uint64_t seed) { lysh_lcg_set_seed(&r, seed); }
    int nextInt(int bound) { return lysh_lcg_next_int_bound(&r, bound); }
    std::uint64_t nextLong() { return lysh_lcg_next_long(&r); }
};

JavaRandom largeFeatureSeed(std::uint64_t seed, int cx, int cz) {
    JavaRandom r(seed);
    const std::uint64_t a = r.nextLong();
    const std::uint64_t b = r.nextLong();
    const std::uint64_t s = a * static_cast<std::uint64_t>(static_cast<std::int64_t>(cx)) ^
                           b * static_cast<std::uint64_t>(static_cast<std::int64_t>(cz)) ^ seed;
    return JavaRandom(s);
}

int floorDiv(int a, int b) {
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::int64_t floorDiv64(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::pair<int, int> candidateChunk(std::uint64_t seed, std::int64_t gx, std::int64_t gz) {
    const std::uint64_t s = seed +
        static_cast<std::uint64_t>(gx) * 341873128712ULL +
        static_cast<std::uint64_t>(gz) * 132897987541ULL + 14357620ULL;
    JavaRandom r(s);
    return {static_cast<int>(gx * 32 + r.nextInt(24)),
            static_cast<int>(gz * 32 + r.nextInt(24))};
}

} // namespace

bool isSwampHutPlacementCandidate(std::uint64_t seed, int cx, int cz) {
    // RandomSpreadStructurePlacement(spacing=32, separation=8, salt=14357620),
    // frequency 1.0; getPotentialStructureChunk on the linear grid.
    const int gx = floorDiv(cx, 32);
    const int gz = floorDiv(cz, 32);
    const auto c = candidateChunk(seed, gx, gz);
    return c.first == cx && c.second == cz;
}

HutPrediction predictSwampHut(std::uint64_t seed, int cx, int cz) {
    HutPrediction p;
    p.chunk_x = cx;
    p.chunk_z = cz;
    p.placement_candidate = isSwampHutPlacementCandidate(seed, cx, cz);
    if (!p.placement_candidate) return p;

    JavaRandom r = largeFeatureSeed(seed, cx, cz);
    p.orientation_index = r.nextInt(4); // Plane.HORIZONTAL: N,E,S,W
    p.wide_x = p.orientation_index == 1 || p.orientation_index == 3;
    p.x0 = cx * 16;
    p.z0 = cz * 16;
    p.x1 = p.x0 + (p.wide_x ? 8 : 6);
    p.z1 = p.z0 + (p.wide_x ? 6 : 8);

    std::unique_ptr<java263_ctx, void (*)(java263_ctx *)> ctx(
        java263_ctx_create(seed), java263_ctx_destroy);
    if (!ctx) return p;

    const int centerX = cx * 16 + 8;
    const int centerZ = cz * 16 + 8;
    p.start_y = gate263_start_y(centerX, centerZ);
    p.gate_ok = gate263_gate(p.start_y, 4 * cx + 2, 4 * cz + 2) != 0;
    if (!p.gate_ok) return p;

    int heights[256];
    java263_eval_chunk(ctx.get(), cx, cz, 1, heights);
    p.hpos = java263_mean_height(heights, p.x0, p.z0, p.x1, p.z1);
    p.bb_min_y = p.hpos;
    p.bb_max_y = p.hpos + 6; // SwampHutPiece is 7 blocks tall (y size = 7)
    p.spawn_x0 = p.x0;
    p.spawn_y0 = p.bb_min_y;
    p.spawn_z0 = p.z0;
    p.spawn_x1 = p.x1;
    p.spawn_y1 = p.bb_max_y;
    p.spawn_z1 = p.z1;
    return p;
}

ExactSearchResult searchSwampHutExact(std::uint64_t seed,
                                      std::int64_t minX, std::int64_t maxX,
                                      std::int64_t minZ, std::int64_t maxZ,
                                      int maxY) {
    ExactSearchResult result;
    if (minX > maxX || minZ > maxZ) return result;
    const std::int64_t minCx = floorDiv64(minX, 16), maxCx = floorDiv64(maxX, 16);
    const std::int64_t minCz = floorDiv64(minZ, 16), maxCz = floorDiv64(maxZ, 16);
    const std::int64_t minGx = floorDiv64(minCx, 32), maxGx = floorDiv64(maxCx, 32);
    const std::int64_t minGz = floorDiv64(minCz, 32), maxGz = floorDiv64(maxCz, 32);
    for (std::int64_t gx = minGx; gx <= maxGx; gx++) {
        for (std::int64_t gz = minGz; gz <= maxGz; gz++) {
            const auto c = candidateChunk(seed, gx, gz);
            const int cx = c.first, cz = c.second;
            if (cx < minCx || cx > maxCx || cz < minCz || cz > maxCz) continue;
            const std::int64_t ox = static_cast<std::int64_t>(cx) * 16;
            const std::int64_t oz = static_cast<std::int64_t>(cz) * 16;
            if (ox < minX || ox > maxX || oz < minZ || oz > maxZ) continue;
            HutPrediction p = predictSwampHut(seed, cx, cz);
            ++result.candidates;
            if (p.gate_ok) ++result.gatePasses;
            if (p.gate_ok && p.hpos <= maxY) result.hits.push_back(p);
        }
    }
    std::sort(result.hits.begin(), result.hits.end(),
              [](const HutPrediction &a, const HutPrediction &b) {
                  if (a.hpos != b.hpos) return a.hpos < b.hpos;
                  if (a.x0 != b.x0) return a.x0 < b.x0;
                  return a.z0 < b.z0;
              });
    return result;
}

} // namespace java263
} // namespace witchfinder
