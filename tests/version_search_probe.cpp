// Per-version / per-world-type search hit probe (B-002).
//
// Runs the production Java search for one version + world type over a small
// rectangle and prints matching hits; used to validate version-specific gate /
// HPos / RTree profiles against real amplified/large server worlds.  Not part
// of the default flow gate (run manually when version profiles change).
//
// Usage:
//   witchfinder_version_search_probe --version 3 --world-type 3 \
//     --seed -143551518615525778 --center-x -784240 --center-z 854357 \
//     --radius 256 --y-max 200 [--mode 0|1] [--gpu]
// Output: one line per hit: "x z Y", then a summary line "HITS n ...".
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/model/types.h"
#include "core/search/search_engine.h"

using namespace witchfinder;

int main(int argc, char** argv) {
    int versionId = 6;
    int worldType = 0;
    int mode = 1;  // exhaustive (exact)
    bool gpu = false;
    bool details = false;
    std::int64_t seed = -143551518615525778LL;
    std::int64_t cx = 0, cz = 0, radius = 256;
    int ymax = 320;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : "0"; };
        if (a == "--version") versionId = std::atoi(next());
        else if (a == "--world-type") worldType = std::atoi(next());
        else if (a == "--seed") seed = std::atoll(next());
        else if (a == "--center-x") cx = std::atoll(next());
        else if (a == "--center-z") cz = std::atoll(next());
        else if (a == "--radius") radius = std::atoll(next());
        else if (a == "--y-max") ymax = std::atoi(next());
        else if (a == "--mode") mode = std::atoi(next());
        else if (a == "--gpu") gpu = true;
        else if (a == "--details") details = true;
    }
    SearchConfig cfg = defaultSearchConfig();
    cfg.seed = seed;
    cfg.versionId = versionId;
    cfg.worldType = static_cast<WorldGenType>(worldType);
    cfg.centerX = cx;
    cfg.centerZ = cz;
    cfg.radius = radius;
    cfg.lowYMin = -64;
    cfg.lowYThreshold = ymax;
    cfg.javaSearchMode = mode;
    cfg.gpuAccel = gpu;
    cfg.threads = 0;
    cfg.maxResults = 0;
    const SearchOutcome o = runSearch(cfg);
    for (const SearchHit& h : o.hits) {
        if (details)
            std::printf("%d %d %d flags=0x%x hposRisk=%d\n", h.x, h.z, h.approxY,
                        static_cast<unsigned>(h.earlyRiskFlags), h.hposRisk ? 1 : 0);
        else
            std::printf("%d %d %d\n", h.x, h.z, h.approxY);
    }
    std::printf("HITS %zu err=%d completed=%d usedGpu=%d detail=%s\n", o.hits.size(),
                static_cast<int>(o.error), o.progress.completed ? 1 : 0,
                o.usedGpu ? 1 : 0, o.errorDetail.c_str());
    return (o.error == SearchError::None && o.progress.completed) ? 0 : 1;
}
