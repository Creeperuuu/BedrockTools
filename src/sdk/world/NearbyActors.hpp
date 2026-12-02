#pragma once

#include <bedrocktools/sdk/Types.hpp>
#include <span>
#include <vector>

namespace bedrocktools::sdk {

class Actor;

struct DistanceSortedActor {
    Actor* actor;
    float distanceSquared;
};

static_assert(sizeof(DistanceSortedActor) == 0x10);

class NearbyActors {
public:
    static void initialize();

    NearbyActors(Actor* origin, const Vec3& extent, int actorType);
    ~NearbyActors();
    NearbyActors(const NearbyActors&) = delete;
    NearbyActors& operator=(const NearbyActors&) = delete;

    std::span<const DistanceSortedActor> entries() const {
#ifdef _WIN32
        // PC port owns its results in a typed std::vector.
        return {mOwned.data(), mOwned.size()};
#else
        if (!result.begin) return {};
        return {result.begin, result.end};
#endif
    }

private:
#ifdef _WIN32
    std::vector<DistanceSortedActor> mOwned;
#else
    struct NativeVector {
        DistanceSortedActor* begin;
        DistanceSortedActor* end;
        DistanceSortedActor* capacityEnd;
    };

    static_assert(sizeof(NativeVector) == 0x18);
    NativeVector result{};
#endif
};

}
