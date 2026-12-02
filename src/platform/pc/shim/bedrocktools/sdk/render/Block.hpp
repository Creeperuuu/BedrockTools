#pragma once

// PC shadow of sdk::Block: typed accessors.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>
#include <optional>
#include <string>

#include "mc/world/level/block/Block.h"

namespace bedrocktools::sdk {

struct ThinFenceConnections {
    bool north = false;
    bool east = false;
    bool south = false;
    bool west = false;
};

class Block {
public:
    std::uint8_t lightEmission() const {
        auto* typed = reinterpret_cast<const ::Block*>(this);
        try {
            return typed->getLightEmission();
        } catch (...) {
            return 0;
        }
    }

    void* blockType() const {
        auto* typed = reinterpret_cast<const ::Block*>(this);
        return const_cast<::BlockType*>(&typed->getBlockType());
    }

    std::optional<ThinFenceConnections> thinFenceConnections() const {
        // Connected glass uses per-platform tessellation internals; this
        // feature lands with the colored-lights pass.
        return std::nullopt;
    }

    std::string fullName() const {
        auto* typed = reinterpret_cast<const ::Block*>(this);
        try {
            return typed->getTypeName();
        } catch (...) {
            return {};
        }
    }
};

} // namespace bedrocktools::sdk
