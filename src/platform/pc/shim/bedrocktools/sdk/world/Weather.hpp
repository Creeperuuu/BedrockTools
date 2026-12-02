#pragma once

// PC shadow of sdk::Weather: direct member access through the typed header
// (TypedStorage members convert to float& implicitly).

#include <bedrocktools/sdk/Memory.hpp>

#include "mc/world/level/Weather.h"

namespace bedrocktools::sdk {

class Weather {
public:
    float oldRainLevel() const { return reinterpret_cast<const ::Weather*>(this)->mOldRainLevel; }
    float rainLevel() const { return reinterpret_cast<const ::Weather*>(this)->mRainLevel; }
    float targetRainLevel() const { return reinterpret_cast<const ::Weather*>(this)->mTargetRainLevel; }
    float oldLightningLevel() const { return reinterpret_cast<const ::Weather*>(this)->mOldLightningLevel; }
    float lightningLevel() const { return reinterpret_cast<const ::Weather*>(this)->mLightningLevel; }
    float targetLightningLevel() const { return reinterpret_cast<const ::Weather*>(this)->mTargetLightningLevel; }

    void setRainLevel(float value) {
        auto* typed = reinterpret_cast<::Weather*>(this);
        typed->mOldRainLevel    = value;
        typed->mRainLevel       = value;
        typed->mTargetRainLevel = value;
    }

    void setLightningLevel(float value) {
        auto* typed = reinterpret_cast<::Weather*>(this);
        typed->mOldLightningLevel    = value;
        typed->mLightningLevel       = value;
        typed->mTargetLightningLevel = value;
    }
};

} // namespace bedrocktools::sdk
