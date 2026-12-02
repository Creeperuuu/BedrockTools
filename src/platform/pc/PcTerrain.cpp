// PC implementation of TerrainBuild: hooks RenderChunkBuilder::build through
// LeviLamina's symbol provider and exposes the active build to the colored
// lights feature, replacing the Android signature-based hook.

#include "core/TerrainBuild.hpp"

#include "mc/client/renderer/chunks/RenderChunkBuilder.h"
#include "mc/client/renderer/chunks/RenderChunkCoordinator.h"
#include "mc/client/renderer/game/LevelRenderer.h"

#include <ll/api/memory/Hook.h>

#include <atomic>
#include <mutex>

namespace bedrocktools::core::terrain {
namespace {

thread_local Build tlsBuild{nullptr, nullptr};
std::atomic_bool installed{false};

LL_TYPE_INSTANCE_HOOK(
    BtRenderChunkBuilderBuildHook,
    ll::memory::HookPriority::Normal,
    ::RenderChunkBuilder,
    &::RenderChunkBuilder::build,
    void,
    ::RenderChunkGeometry& renderChunkGeometry,
    bool transparentLeaves,
    ::BakedBlockLightType lightingType,
    bool forExport,
    ::mce::framebuilder::FrameLightingModelCapabilities const& lightingModelCapabilities
) {
    tlsBuild = {reinterpret_cast<sdk::RenderChunkBuilder*>(this), reinterpret_cast<const sdk::RenderChunkGeometry*>(&renderChunkGeometry)};
    origin(renderChunkGeometry, transparentLeaves, lightingType, forExport, lightingModelCapabilities);
    tlsBuild = {nullptr, nullptr};
}

} // namespace

bool install() {
    if (installed.load(std::memory_order_acquire)) return true;
    const bool ok = BtRenderChunkBuilderBuildHook::hook() == 0;
    installed.store(ok, std::memory_order_release);
    return ok;
}

const Build* current() { return tlsBuild.builder ? &tlsBuild : nullptr; }

bool invalidateAll(sdk::ClientInstance* client) {
    if (!client) return false;
    auto* renderer = client->levelRenderer();
    if (!renderer) return false;
    try {
        reinterpret_cast<::LevelRenderer*>(renderer)->_setAllDirty(true, false);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace bedrocktools::core::terrain
