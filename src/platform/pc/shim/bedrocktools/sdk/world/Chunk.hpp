#pragma once

// PC shadow of sdk chunk types. The Android build reads subchunk palettes
// through raw vtable indices; the PC colored lights port instead queries
// BlockSource::getBlock (typed), so primaryStorage reports unavailable here.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>

#include "mc/world/level/chunk/LevelChunk.h"

namespace bedrocktools::sdk {

class SubChunkStorage {
public:
    std::span<const Block* const> palette() const { return {}; }
    std::span<const std::uint32_t> packedWords() const { return {}; }
    std::size_t bitsPerElement() const { return 0; }
};

class LevelChunk {
public:
    BlockPos min() const {
        auto* typed = reinterpret_cast<const ::LevelChunk*>(this);
        const auto& pos = typed->mPosition;
        return BlockPos{pos.x * 16, 0, pos.z * 16};
    }

    ChunkPos position() const {
        auto* typed = reinterpret_cast<const ::LevelChunk*>(this);
        const auto& pos = typed->mPosition;
        return ChunkPos{pos.x, pos.z};
    }

    const SubChunkStorage* primaryStorage(int relativeSection) const {
        (void)relativeSection;
        return nullptr;
    }
};

} // namespace bedrocktools::sdk
