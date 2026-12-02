#pragma once

// PC shadow of sdk::BlockSource: typed ::BlockSource accessors.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>

#include "mc/world/level/BlockSource.h"
#include "mc/world/level/LevelChunk.h"

namespace bedrocktools::sdk {

class LevelChunk;

class BlockSource {
public:
    int dimensionId() {
        auto* typed = reinterpret_cast<::BlockSource*>(this);
        return static_cast<int>(typed->getDimensionId());
    }

    int minHeight() const {
        auto* typed = reinterpret_cast<const ::BlockSource*>(this);
        return static_cast<int>(typed->getMinHeight());
    }

    int maxHeight() const {
        auto* typed = reinterpret_cast<const ::BlockSource*>(this);
        return static_cast<int>(typed->getMaxHeight());
    }

    LevelChunk* chunk(const ChunkPos& position) {
        auto* typed = reinterpret_cast<::BlockSource*>(this);
        return reinterpret_cast<LevelChunk*>(typed->getChunkAt(::BlockPos{position.x, 0, position.z}));
    }
};

} // namespace bedrocktools::sdk
