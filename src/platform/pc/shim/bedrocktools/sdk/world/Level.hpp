#pragma once

// PC shadow of sdk::Level: typed ::Level accessors replace Android offsets.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/world/HitResult.hpp>

#include "mc/world/level/Level.h"

namespace bedrocktools::sdk {

class Level {
public:
    void* actorManager() const { return nullptr; }

    HitResult* storedHitResult() {
        auto* typed = reinterpret_cast<::Level*>(this);
        try {
            return reinterpret_cast<HitResult*>(&typed->getHitResult());
        } catch (...) {
            return nullptr;
        }
    }

    const HitResult* storedHitResult() const {
        auto* typed = reinterpret_cast<const ::Level*>(this);
        try {
            return reinterpret_cast<const HitResult*>(&typed->getHitResult());
        } catch (...) {
            return nullptr;
        }
    }
};

} // namespace bedrocktools::sdk
