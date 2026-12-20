#include "java263_predictor.h"

#include <cstdint>
#include <memory>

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

} // namespace

bool isSwampHutPlacementCandidate(std::uint64_t seed, int cx, int cz) {
    // RandomSpreadStructurePlacement(spacing=32, separation=8, salt=14357620),
    // frequency 1.0; getPotentialStructureChunk on the linear grid.
    const int gx = floorDiv(cx, 32);
    const int gz = floorDiv(cz, 32);
    const std::uint64_t s = seed +
        static_cast<std::uint64_t>(static_cast<std::int64_t>(gx)) * 341873128712ULL +
        static_cast<std::uint64_t>(static_cast<std::int64_t>(gz)) * 132897987541ULL + 14357620ULL;
    JavaRandom r(s);
    const int px = gx * 32 + r.nextInt(24);
    const int pz = gz * 32 + r.nextInt(24);
    return px == cx && pz == cz;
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

} // namespace java263
} // namespace witchfinder
