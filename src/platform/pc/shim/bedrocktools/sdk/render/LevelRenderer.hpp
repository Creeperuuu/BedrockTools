#pragma once

// PC shadow of sdk::LevelRenderer: typed accessors.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/render/ChunkMesh.hpp>
#include <bedrocktools/sdk/render/LevelRendererPlayer.hpp>

#include "mc/client/renderer/game/LevelRenderer.h"

namespace bedrocktools::sdk {

class LevelRendererPlayer;

class LevelRenderer {
public:
    LevelRendererPlayer* playerRenderer() {
        auto* typed = reinterpret_cast<::LevelRenderer*>(this);
        try {
            return reinterpret_cast<LevelRendererPlayer*>(typed->mLevelRendererPlayer.get().get());
        } catch (...) {
            return nullptr;
        }
    }
};

} // namespace bedrocktools::sdk
