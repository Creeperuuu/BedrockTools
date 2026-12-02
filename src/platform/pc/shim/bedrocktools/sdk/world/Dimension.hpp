#pragma once

// PC shadow of sdk::Dimension: typed ::Dimension accessors.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/world/BlockSource.hpp>
#include <bedrocktools/sdk/world/Weather.hpp>

#include "mc/world/level/dimension/Dimension.h"

namespace bedrocktools::sdk {

class Dimension {
public:
    BlockSource* blockSource() {
        auto* typed = reinterpret_cast<::Dimension*>(this);
        return reinterpret_cast<BlockSource*>(&typed->getBlockSourceFromMainChunkSource());
    }

    Weather* weather() {
        // Weather lives behind the fog/weather subsystem on current clients;
        // the weather changer module publishes through typed hooks instead.
        return nullptr;
    }
};

} // namespace bedrocktools::sdk
