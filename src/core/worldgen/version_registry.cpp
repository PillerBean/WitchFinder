#include "core/worldgen/version_registry.h"

#include <algorithm>

#include "cubiomes_port/biomes.h"

namespace witchfinder {
namespace {

// Java: 1.21 (24w20a witch redstone buff) was the original first supported
// release; B-003 adds the remaining older official releases 1.18–1.20.6 as
// four additional groups (ids 7..10) with their own real RTrees.
// Groups follow the cubiomes biome/noise branch points. Official release list
// was re-checked against Mojang's manifest on 2026-12-17:
//   btree20    1.21.0–1.21.3
//   btree21wd  1.21.4 (pale garden)
//   btree215   1.21.5–26.1.2 (1.21.6/7/8/9/10/11, 26.1, 26.1.1, 26.1.2)
//   btree262   26.2
//   btree263   26.3
//   btree264   26.4 (released 2026-12-08; ice caves + distance fix)
// Labels are newest first for the UI. 26.4–26.4.1 is the current latest group
// (26.4.1 released 2026-12-17: worldgen data byte-identical to 26.4; only
// bugfix/datafix changes, so both share this group / MC_26_4 / btree264).
// Older groups (B-003): 1.20–1.20.6 (btree20/MC_1_20_6), 1.19.3–1.19.4
// (btree19/MC_1_19_4), 1.19–1.19.2 (btree192/MC_1_19_2), 1.18–1.18.2
// (btree18/MC_1_18_2).
const VersionInfo kVersions[] = {
    // ---- Java (ids 0..6) ----
    {6, Platform::Java, "26.4–26.4.1", false, false, MC_26_4, -1},
    {0, Platform::Java, "26.3", false, false, MC_26_3, -1},
    {1, Platform::Java, "26.2", false, false, MC_26_2, -1},
    {2, Platform::Java, "1.21.6–26.1.2", false, false, MC_26_1, -1},
    {3, Platform::Java, "1.21.5", false, false, MC_1_21_5, -1},
    {4, Platform::Java, "1.21.4", false, false, MC_1_21_4, -1},
    {5, Platform::Java, "1.21–1.21.3", false, false, MC_1_21_3, -1},
    {7, Platform::Java, "1.20–1.20.6", false, false, MC_1_20_6, -1},
    {8, Platform::Java, "1.19.3–1.19.4", false, false, MC_1_19_4, -1},
    {9, Platform::Java, "1.19–1.19.2", false, false, MC_1_19_2, -1},
    {10, Platform::Java, "1.18–1.18.2", false, false, MC_1_18_2, -1},

    // ---- Bedrock (ids 100..116), newest first; index oldest→newest ----
    // Labels are the official release ranges re-checked on 2026-12-17.
    // 26.60–26.71 maps to upstream MC_26_60 (which already includes ice caves;
    // 26.70/26.71 made them default, 26.60–26.65 had them experimental).
    {100, Platform::Bedrock, "26.60–26.71", false, false, 0, 16},
    {101, Platform::Bedrock, "26.40–26.52", false, false, 0, 15},
    {102, Platform::Bedrock, "26.30–26.35", false, false, 0, 14},
    {103, Platform::Bedrock, "26.20–26.23", false, false, 0, 13},
    {104, Platform::Bedrock, "1.21.60–26.13", false, false, 0, 12},
    {105, Platform::Bedrock, "1.21.50–1.21.51", false, false, 0, 11},
    {106, Platform::Bedrock, "1.20–1.21.44", false, false, 0, 10},
    {107, Platform::Bedrock, "1.19", false, false, 0, 9},
    {108, Platform::Bedrock, "1.18", false, false, 0, 8},
    // 1.16.100.57 onward follows the simulation-distance model; earlier 1.16.x
    // was 44/54. The group uses the modern model with an explicit note.
    {109, Platform::Bedrock, "1.16–1.17.41", false, false, 0, 7},
    {110, Platform::Bedrock, "1.14", false, true, 0, 6},
    {111, Platform::Bedrock, "1.7–1.13", false, true, 0, 5},
    {112, Platform::Bedrock, "1.4–1.6", false, true, 0, 4},
    {113, Platform::Bedrock, "1.2", false, true, 0, 3},
    {114, Platform::Bedrock, "1.1", false, true, 0, 2},
    {115, Platform::Bedrock, "1.0", false, true, 0, 1},
    {116, Platform::Bedrock, "0.14–0.16", true, true, 0, 0},
};

}  // namespace

const std::vector<VersionInfo>& allVersions() {
    static const std::vector<VersionInfo> versions(std::begin(kVersions), std::end(kVersions));
    return versions;
}

const VersionInfo* findVersion(int id) {
    for (const VersionInfo& v : allVersions()) {
        if (v.id == id) return &v;
    }
    return nullptr;
}

int defaultVersionId(Platform platform) {
    return platform == Platform::Bedrock ? 100 : 6;  // newest group of each edition (26.4 / 26.60–26.71)
}

std::vector<const VersionInfo*> versionsForPlatform(Platform platform) {
    std::vector<const VersionInfo*> out;
    for (const VersionInfo& v : allVersions()) {
        if (v.platform == platform) out.push_back(&v);
    }
    return out;
}

const VersionInfo* versionForBedrockIndex(int index) {
    for (const VersionInfo& v : allVersions()) {
        if (v.platform == Platform::Bedrock && v.bedrockIndex == index) return &v;
    }
    return nullptr;
}

}  // namespace witchfinder
