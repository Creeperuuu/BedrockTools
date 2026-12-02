#pragma once

// PC shadow of sdk::Actor / sdk::Player: delegates to the typed ::Actor and
// ::Player classes instead of Android field offsets.

#include <bedrocktools/sdk/Memory.hpp>
#include <bedrocktools/sdk/Types.hpp>
#include <bedrocktools/sdk/world/Dimension.hpp>
#include <bedrocktools/sdk/world/Level.hpp>

#include "mc/world/actor/Actor.h"
#include "mc/world/actor/player/Player.h"

#include <string>

namespace bedrocktools::sdk {

class Actor {
public:
    void* entityContext() {
        auto* typed = reinterpret_cast<::Actor*>(this);
        return &typed->getEntityContext();
    }

    void* stateVectorComponent() const {
        // State vector components moved into the entity registry on modern
        // clients; use the typed position accessors instead.
        return nullptr;
    }

    void* rotationComponent() const { return nullptr; }

    Level* level() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        return reinterpret_cast<Level*>(typed->getLevel());
    }

    Dimension* dimension() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        return reinterpret_cast<Dimension*>(typed->getDimension());
    }

    int hurtTime() const {
        // No typed accessor on the PC client; modules treat 0 as "not hurt".
        return 0;
    }

    std::uint32_t categories() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        return static_cast<std::uint32_t>(typed->getCategories());
    }

    Vec3 position() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        const auto& pos = typed->getPosition();
        return Vec3{pos.x, pos.y, pos.z};
    }

    Vec2 rotation() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        const auto rot = typed->getRotation();
        return Vec2{rot.x, rot.y};
    }

    AABB bounds() const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        const auto& box = typed->getAABB();
        return AABB{Vec3{box.min.x, box.min.y, box.min.z}, Vec3{box.max.x, box.max.y, box.max.z}};
    }

    bool hasCategory(std::uint32_t category) const {
        auto* typed = reinterpret_cast<const ::Actor*>(this);
        return typed->hasCategory(static_cast<::ActorCategory>(category));
    }
};

class Player : public Actor {
public:
    std::string& name() {
        auto* typed = reinterpret_cast<::Player*>(this);
        static thread_local std::string buffer;
        buffer = typed->getNameTag();
        return buffer;
    }

    const std::string& name() const {
        auto* typed = reinterpret_cast<const ::Player*>(this);
        static thread_local std::string buffer;
        buffer = typed->getNameTag();
        return buffer;
    }

    void* skin() const {
        // Serialized skins are not exposed through the PC headers; skin
        // stealing is handled natively by the skin stealer module instead.
        return nullptr;
    }
};

} // namespace bedrocktools::sdk
