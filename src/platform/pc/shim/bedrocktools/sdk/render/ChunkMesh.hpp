#pragma once

// PC shadow of the render sdk types: Tessellator/MeshData/RenderChunkBuilder/
// RenderChunkGeometry/RenderChunkCoordinator mapped onto the typed client
// headers (offsets computed by the compiler instead of hardcoded).

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>
#include <bedrocktools/sdk/world/BlockSource.hpp>

#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/chunks/RenderChunkBuilder.h"
#include "mc/client/renderer/chunks/RenderChunkCoordinator.h"

#include <span>
#include <vector>

namespace bedrocktools::sdk {

class MeshData {
public:
    std::span<const Vec3> positions() const {
        auto* typed = reinterpret_cast<const ::mce::MeshData*>(this);
        const auto& data = typed->mPositions;
        return {data.data(), data.size()};
    }

    std::span<Vec3> mutablePositions() {
        auto* typed = reinterpret_cast<::mce::MeshData*>(this);
        auto& data = typed->mPositions;
        return {data.data(), data.size()};
    }

    std::span<std::uint32_t> colors() {
        auto* typed = reinterpret_cast<::mce::MeshData*>(this);
        auto& data = typed->mColors;
        return {reinterpret_cast<std::uint32_t*>(data.data()), data.size()};
    }

    std::span<Vec2> textureUVs() {
        auto* typed = reinterpret_cast<::mce::MeshData*>(this);
        auto& data = typed->mTextureUVs[0];
        return {reinterpret_cast<Vec2*>(data.data()), data.size()};
    }
};

class Tessellator {
public:
    MeshData& meshData() {
        auto* typed = reinterpret_cast<::Tessellator*>(this);
        return reinterpret_cast<MeshData*>(&typed->mMeshData);
    }
};

class RenderChunkBuilder {
public:
    BlockSource* region() const {
        auto* typed = reinterpret_cast<const ::RenderChunkBuilder*>(this);
        try {
            auto* tessellator = typed->mBlockTessellator.get();
            if (!tessellator) return nullptr;
            return reinterpret_cast<BlockSource*>(&tessellator->mRegion);
        } catch (...) {
            return nullptr;
        }
    }

    Tessellator* tessellator() const {
        auto* typed = reinterpret_cast<const ::RenderChunkBuilder*>(this);
        try {
            return reinterpret_cast<Tessellator*>(&typed->mTessellator.get());
        } catch (...) {
            return nullptr;
        }
    }
};

class RenderChunkGeometry {
public:
    BlockPos position() const {
        auto* typed = reinterpret_cast<const ::RenderChunkGeometry*>(this);
        const auto& pos = typed->mPosition;
        return BlockPos{pos.x, pos.y, pos.z};
    }
};

class RenderChunkCoordinator {
public:
    int dimensionId() const {
        auto* typed = reinterpret_cast<const ::RenderChunkCoordinator*>(this);
        return static_cast<int>(typed->mDimensionId);
    }
};

} // namespace bedrocktools::sdk
