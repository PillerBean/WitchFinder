#include "core/worldgen/world_gen_adapter.h"

#include "core/worldgen/bedrock_adapter.h"
#include "core/worldgen/cubiomes_adapter.h"
#include "core/worldgen/version_registry.h"

namespace witchfinder {

std::unique_ptr<WorldGenAdapter> makeWorldGen(const WorldGenSettings& settings) {
    const VersionInfo* info = findVersion(settings.versionId);
    if (!info || info->platform != settings.platform) return nullptr;
    if (settings.platform == Platform::Java) {
        return makeCubiomesWorldGenForVersion(settings.seed, settings.versionId,
                                              settings.worldType);
    }
    // Bedrock has no world-type selection: ignore settings.worldType (always 0).
    return makeBedrockWorldGen(settings.seed, settings.versionId);
}

}  // namespace witchfinder
