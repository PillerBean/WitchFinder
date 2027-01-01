// Per-version / per-world-type predicted terrain heightmap dump (B-002).
//
// Prints generation-time MOTION_BLOCKING_NO_LEAVES-equivalent heights
// (first non-air y + 1) for requested chunks, using the same production
// java263 terrain stack as search (versionId -> RTree / 26.4 upscale profile,
// worldType -> default/large/single/amplified terrain profile).
// Used to compare against real server terrain-only oracle heightmaps for
// every Java version group; not part of the default flow gate (run manually
// when terrain/version profiles change).
//
// Usage:
//   witchfinder_version_terrain_probe --version 6 --world-type 3 \
//       --seed -143551518615525778 --chunks "938,-174;-3326,-2235" \
//       --out path.json
// Output JSON: {"version":6,"worldType":3,"seed":...,"chunks":{"cx,cz":[256 ints]}}
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

extern "C" {
#include "core/worldgen/java263/gate263.h"
#include "core/worldgen/java263/height263.h"
#include "core/worldgen/java263/density263.h"
#include "core/worldgen/java263/aquifer263.h"
}
#include "core/worldgen/java263/java263_predictor.h"
#include "core/worldgen/java_legacy/legacy_density.h"
#include "core/worldgen/java263/biome_tree_export.h"
#include "core/worldgen/java263/biome_lookup_18.h"
#include "core/worldgen/java263/biome_lookup_192.h"
#include "core/worldgen/java263/biome_lookup_194.h"
#include "core/worldgen/java263/biome_lookup_120.h"
#include "core/worldgen/version_registry.h"
#include "core/gpu/java263_opencl.h"

using namespace witchfinder;

namespace {
bool parseI64(const std::string& s, std::int64_t& out) {
    char* end = nullptr;
    errno = 0;
    long long v = std::strtoll(s.c_str(), &end, 10);
    if (errno != 0 || end == s.c_str() || *end != '\0') return false;
    out = static_cast<std::int64_t>(v);
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    int versionId = 6;
    int worldType = 0;
    std::int64_t seed = -143551518615525778LL;
    std::string chunksArg;
    std::string outPath;
    std::string gpuColumnsArg;
    std::string densityAtArg;
    std::string legacyDensityAtArg;
    std::string stateAtArg;
    bool oldTreeCheck = false;
    bool noSpread = false;
    bool legacyMarks = false;
    bool legacyDensityOff = false;
    std::string pslChunkArg;
    std::string aqAtArg;
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--version") versionId = std::atoi(argv[++i]);
        else if (a == "--world-type") worldType = std::atoi(argv[++i]);
        else if (a == "--seed") {
            if (!parseI64(argv[++i], seed)) { std::fprintf(stderr, "bad seed\n"); return 2; }
        } else if (a == "--chunks") chunksArg = argv[++i];
        else if (a == "--out") outPath = argv[++i];
        else if (a == "--gpu-columns") gpuColumnsArg = argv[++i];
        else if (a == "--density-at") densityAtArg = argv[++i];
        else if (a == "--legacy-density-at") legacyDensityAtArg = argv[++i];
        else if (a == "--state-at") stateAtArg = argv[++i];
        else if (a == "--old-tree-check") oldTreeCheck = true;
        else if (a == "--no-spread") noSpread = true;
        else if (a == "--legacy-marks") legacyMarks = true;
        else if (a == "--no-legacy-density") legacyDensityOff = true;
        else if (a == "--psl-chunk") pslChunkArg = argv[++i];
        else if (a == "--aq-at") aqAtArg = argv[++i];
        else if (a == "--legacy-density-eps") java263_set_legacy_density_eps(std::atof(argv[++i]));
    }
    const VersionInfo* vi = findVersion(versionId);
    if (!vi || vi->platform != Platform::Java) {
        std::fprintf(stderr, "bad Java version id %d\n", versionId);
        return 2;
    }
    if (worldType < 0 || worldType > 3) { std::fprintf(stderr, "bad world type\n"); return 2; }
    if (oldTreeCheck) {
        struct TC { int tree; int (*validate)(); const char* name; };
        const TC trees[] = {
            {GATE263_TREE_18, biome18_validate_tree, "1.18-1.18.2"},
            {GATE263_TREE_192, biome192_validate_tree, "1.19-1.19.2"},
            {GATE263_TREE_194, biome194_validate_tree, "1.19.3-1.19.4"},
            {GATE263_TREE_120, biome120_validate_tree, "1.20-1.20.6"},
        };
        for (const TC& t : trees) {
            BiomeTreeExport ex{};
            const int ok = biome263_export_tree(t.tree, &ex);
            std::printf("tree %d (%s): validate_problems=%d export=%d nodes=%d params=%d steps=%d order=%d\n",
                        t.tree, t.name, t.validate(), ok, ex.nodeCount, ex.paramCount,
                        ex.stepCount, ex.order);
            gate263_set_tree_version(t.tree);
            gate263_set_world_type(0);
            gate263_init(static_cast<std::uint64_t>(seed));
            const int sy = gate263_start_y(15008, -2784);
            std::printf("  known hit chunk 938,-174 center: start_y=%d gate=%d precheck=%d\n",
                        sy, gate263_gate(sy, 3752, -696), gate263_precheck(3752, -696));
        }
        return 0;
    }
    std::vector<std::pair<int, int>> chunks;
    {
        std::stringstream ss(chunksArg);
        std::string tok;
        while (std::getline(ss, tok, ';')) {
            if (tok.empty()) continue;
            auto comma = tok.find(',');
            if (comma == std::string::npos) { std::fprintf(stderr, "bad chunk '%s'\n", tok.c_str()); return 2; }
            chunks.emplace_back(std::atoi(tok.substr(0, comma).c_str()),
                                std::atoi(tok.substr(comma + 1).c_str()));
        }
    }
    if (chunks.empty()) { std::fprintf(stderr, "--chunks required\n"); return 2; }

    const int tree = java263::gateTreeForVersion(versionId);
    if (tree < 0) { std::fprintf(stderr, "unsupported version tree\n"); return 2; }
    java263_set_spread_enabled(noSpread ? 0 : 1);
    java263_set_mark_surface_water(legacyMarks ? 0 : 1);
    if (legacyDensityOff) java263_set_legacy_density_eps(-1.0);
    gate263_set_tree_version(tree);
    gate263_set_world_type(worldType);
    java263_ctx* ctx = java263_ctx_create(static_cast<std::uint64_t>(seed));
    if (!ctx) { std::fprintf(stderr, "ctx creation failed\n"); return 2; }

    std::ostringstream os;
    os << "{\n  \"versionId\": " << versionId << ",\n  \"versionLabel\": \"" << vi->label
       << "\",\n  \"worldType\": " << worldType << ",\n  \"seed\": " << seed
       << ",\n  \"heightmapKind\": \"generation-time first non-air y+1\",\n  \"chunks\": {\n";
    for (std::size_t ci = 0; ci < chunks.size(); ++ci) {
        int h[256];
        java263_eval_chunk(ctx, chunks[ci].first, chunks[ci].second, 1, h);
        os << "    \"" << chunks[ci].first << "," << chunks[ci].second << "\": [";
        for (int k = 0; k < 256; ++k) {
            if (k) os << ",";
            os << h[k];
        }
        os << "]" << (ci + 1 == chunks.size() ? "\n" : ",\n");
    }
    std::fprintf(stderr, "legacy_density_calls=%ld eps=%.9g\n",
                 java263_legacy_density_calls(), java263_legacy_density_eps());
    os << "  }\n}\n";
    java263_ctx_destroy(ctx);

    // Diagnostic: final_density at block columns (y=-64..319).  Used to tell
    // ULP/floating boundary columns from genuine profile differences.
    if (!densityAtArg.empty()) {
        std::stringstream ss(densityAtArg);
        std::string tok;
        while (std::getline(ss, tok, ';')) {
            auto comma = tok.find(',');
            if (comma == std::string::npos) continue;
            const int bx = std::atoi(tok.substr(0, comma).c_str());
            const int bz = std::atoi(tok.substr(comma + 1).c_str());
            std::fprintf(stderr, "DENSITY %d %d:", bx, bz);
            for (int y = -64; y <= 319; ++y) {
                const float v = d263_final_get(bx, y, bz);
                if (v >= -0.01f && v <= 0.01f)
                    std::fprintf(stderr, " y%d=%.9g", y, v);
            }
            std::fprintf(stderr, "\n");
        }
    }
    if (!legacyDensityAtArg.empty()) {
        legacy_density_ctx* lc = legacy_density_create(
            static_cast<std::uint64_t>(seed),
            worldType == 1 ? 1 : (worldType == 3 ? 3 : 0));
        std::stringstream ss(legacyDensityAtArg);
        std::string tok;
        while (std::getline(ss, tok, ';')) {
            auto comma = tok.find(',');
            if (comma == std::string::npos) continue;
            const int bx = std::atoi(tok.substr(0, comma).c_str());
            const int bz = std::atoi(tok.substr(comma + 1).c_str());
            std::fprintf(stderr, "LEGACY_DENSITY %d %d:", bx, bz);
            for (int y = -64; y <= 319; ++y) {
                const double v = legacy_density_at(lc, bx, y, bz);
                if ((v >= -0.1 && v <= 0.1) || (y >= 55 && y <= 75))
                    std::fprintf(stderr, " y%d=%.17g", y, v);
            }
            std::fprintf(stderr, "\n");
        }
        legacy_density_destroy(lc);
    }
    if (!stateAtArg.empty()) {
        /* "cx,cz,lx,lz;..." */
        std::stringstream ss(stateAtArg);
        std::string tok;
        while (std::getline(ss, tok, ';')) {
            int cx = 0, cz = 0, lx = 0, lz = 0;
            if (std::sscanf(tok.c_str(), "%d,%d,%d,%d", &cx, &cz, &lx, &lz) == 4) {
                uint8_t col[384];
                java263_ctx* c2 = java263_ctx_create(static_cast<std::uint64_t>(seed));
                const int hh = java263_debug_state_column(c2, cx, cz, lx, lz, col);
                java263_ctx_destroy(c2);
                std::fprintf(stderr, "STATE %d,%d lx%d lz%d height=%d:", cx, cz, lx, lz, hh);
                for (int y = 0; y < 384; ++y)
                    if (col[y]) std::fprintf(stderr, " y%d=%d", y - 64, col[y]);
                std::fprintf(stderr, "\n");
            }
        }
    }
    if (!pslChunkArg.empty()) {
        int cx = 0, cz = 0;
        if (std::sscanf(pslChunkArg.c_str(), "%d,%d", &cx, &cz) == 2) {
            gate263_init(static_cast<std::uint64_t>(seed));
            int mx = -999, mn = 999;
            for (int lx = 0; lx < 16; ++lx)
                for (int lz = 0; lz < 16; ++lz) {
                    int v = static_cast<int>(std::floor(d263_psl_get(cx * 16 + lx, cz * 16 + lz)));
                    if (v > mx) mx = v;
                    if (v < mn) mn = v;
                }
            aq263_init(static_cast<std::uint64_t>(seed));
            aq263_begin_chunk(cx, cz);
            std::fprintf(stderr, "PSLCHUNK %d,%d max=%d min=%d skip=%d\n", cx, cz, mx, mn,
                         aq263_skip_sampling_above_y());
        }
    }
    if (!aqAtArg.empty()) {
        std::stringstream ss(aqAtArg);
        std::string tok;
        gate263_set_tree_version(tree);
        gate263_set_world_type(worldType);
        gate263_init(static_cast<std::uint64_t>(seed));
        while (std::getline(ss, tok, ';')) {
            int bx = 0, by = 0, bz = 0;
            if (std::sscanf(tok.c_str(), "%d,%d,%d", &bx, &by, &bz) != 3) continue;
            aq263_begin_column(bx, bz);
            const double dens = static_cast<double>(d263_final_get(bx, by, bz));
            const int s = aq263_compute_substance(bx, by, bz, dens);
            std::fprintf(stderr, "AQ %d %d %d dens=%.9g state=%d should=%d\n",
                         bx, by, bz, dens, s, aq263_last_should_schedule());
        }
    }

    // Optional GPU/CPU base-height check for selected block columns.  The GPU
    // baseheight API has no versionId (it currently models the 26.3
    // interpolation); this flag makes any 26.4 upscale gap measurable.
    if (!gpuColumnsArg.empty()) {
        std::vector<std::pair<int, int>> cols;
        std::stringstream ss(gpuColumnsArg);
        std::string tok;
        while (std::getline(ss, tok, ';')) {
            auto comma = tok.find(',');
            if (comma == std::string::npos) continue;
            cols.emplace_back(std::atoi(tok.substr(0, comma).c_str()),
                              std::atoi(tok.substr(comma + 1).c_str()));
        }
        gate263_set_tree_version(tree);
        gate263_set_world_type(worldType);
        gate263_init(static_cast<std::uint64_t>(seed));
        std::vector<int> cpu;
        for (const auto& c : cols) cpu.push_back(gate263_baseheight(c.first, c.second));
        const auto gr = java263::gpu::baseheightColumns(
            static_cast<std::uint64_t>(seed), cols, nullptr,
            static_cast<WorldGenType>(worldType));
        std::fprintf(stderr, "gpu_columns_ok=%d cpu:", gr.ok ? 1 : 0);
        for (int v : cpu) std::fprintf(stderr, " %d", v);
        std::fprintf(stderr, " gpu:");
        for (int v : gr.baseheights) std::fprintf(stderr, " %d", v);
        std::fprintf(stderr, "\n");
    }

    if (!outPath.empty()) {
        std::ofstream f(outPath, std::ios::binary | std::ios::trunc);
        if (!f) { std::fprintf(stderr, "cannot write %s\n", outPath.c_str()); return 2; }
        f << os.str();
    } else {
        std::fputs(os.str().c_str(), stdout);
    }
    return 0;
}
