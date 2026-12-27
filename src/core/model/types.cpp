#include "core/model/types.h"

#include <algorithm>
#include <charconv>
#include <limits>

#include "core/worldgen/version_registry.h"

namespace witchfinder {
namespace {

int floorDiv64(std::int64_t value, int divisor) {
    std::int64_t q = value / divisor;
    std::int64_t r = value % divisor;
    if (r != 0 && ((r < 0) != (divisor < 0))) --q;
    return static_cast<int>(q);
}

bool parseInt64(const std::string& text, std::int64_t& out, bool allowPlus) {
    auto isSpace = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
    };
    const char* first = text.data();
    const char* last = first + text.size();
    while (first < last && isSpace(static_cast<unsigned char>(*first))) ++first;
    while (last > first && isSpace(static_cast<unsigned char>(*(last - 1)))) --last;
    if (first == last) return false;
    if (allowPlus && *first == '+') ++first;
    if (first == last) return false;
    std::int64_t value = 0;
    auto result = std::from_chars(first, last, value, 10);
    if (result.ec != std::errc() || result.ptr != last) return false;
    out = value;
    return true;
}

}  // namespace

SearchConfig defaultSearchConfig() {
    return SearchConfig{};
}

int radiusMaxForPlatform(Platform platform) {
    return platform == Platform::Bedrock ? kBedrockMaxRadius : kJavaMaxRadius;
}

int simDistanceForConfig(const SearchConfig& config) {
    return std::clamp(config.bedrockSimDistance, kMinBedrockSimDistance, kMaxBedrockSimDistance);
}

BlockBounds effectiveSearchBounds(const SearchConfig& config) {
    BlockBounds b;
    if (config.centerX < -kWorldBorder || config.centerX > kWorldBorder ||
        config.centerZ < -kWorldBorder || config.centerZ > kWorldBorder || config.radius < 0) {
        return b;
    }
    const std::int64_t loX = std::max<std::int64_t>(config.centerX - config.radius, -kWorldBorder);
    const std::int64_t hiX = std::min<std::int64_t>(config.centerX + config.radius, kWorldBorder);
    const std::int64_t loZ = std::max<std::int64_t>(config.centerZ - config.radius, -kWorldBorder);
    const std::int64_t hiZ = std::min<std::int64_t>(config.centerZ + config.radius, kWorldBorder);
    if (loX > hiX || loZ > hiZ) return b;
    b.minX = static_cast<int>(loX);
    b.maxX = static_cast<int>(hiX);
    b.minZ = static_cast<int>(loZ);
    b.maxZ = static_cast<int>(hiZ);
    return b;
}

void computeRegionBounds(const BlockBounds& bounds, int& minX, int& maxX, int& minZ, int& maxZ) {
    if (!bounds.valid()) {
        minX = 1;
        maxX = 0;
        minZ = 1;
        maxZ = 0;
        return;
    }
    minX = floorDiv64(bounds.minX, 512);
    maxX = floorDiv64(bounds.maxX, 512);
    minZ = floorDiv64(bounds.minZ, 512);
    maxZ = floorDiv64(bounds.maxZ, 512);
}

std::int64_t countRegions(const BlockBounds& bounds) {
    if (!bounds.valid()) return 0;
    int minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    computeRegionBounds(bounds, minX, maxX, minZ, maxZ);
    return (static_cast<std::int64_t>(maxX) - minX + 1) *
           (static_cast<std::int64_t>(maxZ) - minZ + 1);
}

std::int64_t regionCount(const SearchConfig& config) {
    return countRegions(effectiveSearchBounds(config));
}

bool validateSearchConfig(const SearchConfig& config, std::string* reason) {
    auto fail = [&](const char* message) {
        if (reason) *reason = message;
        return false;
    };
    if (config.platform != Platform::Java && config.platform != Platform::Bedrock) {
        return fail("unknown platform");
    }
    const VersionInfo* version = findVersion(config.versionId);
    if (!version || version->platform != config.platform) {
        return fail("version does not belong to platform");
    }
    // B-001b world types: Java supports Default/LargeBiomes/SingleSwamp;
    // Bedrock has no world-type selection (always Default).
    if (static_cast<int>(config.worldType) < 0 || static_cast<int>(config.worldType) > 2) {
        return fail("worldType must be 0, 1, or 2");
    }
    if (config.platform == Platform::Bedrock && config.worldType != WorldGenType::Default) {
        return fail("worldType is only supported for Java");
    }
    if (config.centerX < -kWorldBorder || config.centerX > kWorldBorder ||
        config.centerZ < -kWorldBorder || config.centerZ > kWorldBorder) {
        return fail("search center outside world border");
    }
    if (config.radius < 0) return fail("radius must be >= 0");
    if (config.radius > radiusMaxForPlatform(config.platform)) {
        return fail(config.platform == Platform::Bedrock ? "Bedrock radius exceeds 2,097,152"
                                                         : "Java radius exceeds 30,000,000");
    }
    if (!effectiveSearchBounds(config).valid()) return fail("empty search area");
    if (config.lowYThreshold < -64 || config.lowYThreshold > 320) {
        return fail("lowYThreshold out of range");
    }
    if (config.lowYMin < -64 || config.lowYMin > 320) {
        return fail("lowYMin out of range");
    }
    if (config.lowYMin > config.lowYThreshold) {
        return fail("lowYMin must be <= lowYThreshold");
    }
    if (config.maxResults < 0 || config.maxResults > 1000000) {
        return fail("maxResults out of range");
    }
    if (config.javaSearchMode != 0 && config.javaSearchMode != 1) {
        return fail("javaSearchMode must be 0 or 1");
    }
    if (config.gpuAccel && config.platform != Platform::Java) {
        return fail("GPU acceleration requires the Java platform");
    }
    // Exhaustive mode is CPU-only by design (warn in the UI); a retained GPU
    // preference is valid and simply is not used by the exhaustive run.
    if (config.threads < 0) return fail("threads must be >= 0 (0 means auto)");
    if (config.bedrockSimDistance < kMinBedrockSimDistance ||
        config.bedrockSimDistance > kMaxBedrockSimDistance) {
        return fail("simulation distance must be in 4..12");
    }
    return true;
}

std::string tpCommand(const SearchHit& hit) {
    return "/tp " + std::to_string(hit.x) + " " + std::to_string(hit.approxY) + " " +
           std::to_string(hit.z);
}

bool parseSeed(const std::string& text, std::int64_t& out) {
    return parseInt64(text, out, true);
}

bool parseBlockInt(const std::string& text, std::int64_t& out) {
    return parseInt64(text, out, true);
}

}  // namespace witchfinder
