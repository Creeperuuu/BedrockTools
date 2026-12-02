#pragma once

// PC shadow of sdk::HitResult: typed ::HitResult members.

#include <bedrocktools/sdk/Types.hpp>

#include "mc/world/phys/HitResult.h"

namespace bedrocktools::sdk {

class HitResult {
public:
    int type() const {
        auto* typed = reinterpret_cast<const ::HitResult*>(this);
        return static_cast<int>(typed->mType);
    }

    Vec3 startPosition() const {
        auto* typed = reinterpret_cast<const ::HitResult*>(this);
        return Vec3{typed->mStartPos.x, typed->mStartPos.y, typed->mStartPos.z};
    }

    Vec3 position() const {
        auto* typed = reinterpret_cast<const ::HitResult*>(this);
        return Vec3{typed->mPos.x, typed->mPos.y, typed->mPos.z};
    }
};

} // namespace bedrocktools::sdk
