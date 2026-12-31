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
}
#include "core/worldgen/java263/java263_predictor.h"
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
    bool oldTreeCheck = false;
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--version") versionId = std::atoi(argv[++i]);
        else if (a == "--world-type") worldType = std::atoi(argv[++i]);
        else if (a == "--seed") {
            if (!parseI64(argv[++i], seed)) { std::fprintf(stderr, "bad seed\n"); return 2; }
        } else if (a == "--chunks") chunksArg = argv[++i];
        else if (a == "--out") outPath = argv[++i];
        else if (a == "--gpu-columns") gpuColumnsArg = argv[++i];
        else if (a == "--old-tree-check") oldTreeCheck = true;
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
    os << "  }\n}\n";
    java263_ctx_destroy(ctx);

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
