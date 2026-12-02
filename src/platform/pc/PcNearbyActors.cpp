// PC implementation of sdk::NearbyActors using Actor::fetchNearbyActorsSorted
// through the typed headers (the Android build calls the same function through
// an ARM64 signature).

#include <bedrocktools/sdk/world/NearbyActors.hpp>

#include "mc/world/actor/Actor.h"
#include "mc/world/level/BlockSource.h"

#include "mc/world/actor/ActorType.h"

namespace bedrocktools::sdk {

void NearbyActors::initialize() {
    // Typed symbols resolve at load; nothing to pre-resolve.
}

NearbyActors::NearbyActors(Actor* origin, const Vec3& extent, int actorType) {
    if (!origin) return;
    try {
        auto* typed = reinterpret_cast<::Actor*>(origin);
        auto result = typed->fetchNearbyActorsSorted(
            ::Vec3{extent.x, extent.y, extent.z},
            static_cast<::ActorType>(actorType)
        );
        mOwned.reserve(result.size());
        for (auto& entry : result) {
            if (!entry.actor) continue;
            mOwned.push_back(DistanceSortedActor{reinterpret_cast<Actor*>(entry.actor), entry.distanceSquared});
        }
    } catch (...) {
    }
}

NearbyActors::~NearbyActors() = default;

} // namespace bedrocktools::sdk
