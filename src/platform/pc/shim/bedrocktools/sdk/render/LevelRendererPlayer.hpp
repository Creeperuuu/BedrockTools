#pragma once

// PC shadow of sdk::LevelRendererPlayer.
//
// The current client moved fog into the FogDefinition system, so the classic
// fog color/density fields the Android build patched no longer exist at fixed
// offsets. Fog modules degrade gracefully on PC until the typed fog API is
// wired in.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>

#include "mc/client/renderer/game/LevelRendererPlayer.h"

namespace bedrocktools::sdk {

class LevelRendererPlayer {
public:
    float& fogColorRed() { return invalidFogRef<0>(); }
    float& fogColorGreen() { return invalidFogRef<1>(); }
    float& fogColorBlue() { return invalidFogRef<2>(); }
    float& baseFogStart() { return invalidFogRef<3>(); }
    float& baseFogEnd() { return invalidFogRef<4>(); }
    float& currentFogDensityMax() { return invalidFogRef<5>(); }

    Vec3 cameraPosition() const {
        // The PC client keeps camera state in the camera system, not on this
        // renderer; world-space modules resolve camera positions elsewhere.
        return Vec3{};
    }

    void* selectionOverlayMaterial() const { return nullptr; }

private:
    // Fog fields are intentionally unreachable on PC; callers must null-check
    // the owning renderer instead of writing through these references.
    template <int>
    static float& invalidFogRef() {
        static float deadStorage = 0.0f;
        return deadStorage;
    }
};

} // namespace bedrocktools::sdk
