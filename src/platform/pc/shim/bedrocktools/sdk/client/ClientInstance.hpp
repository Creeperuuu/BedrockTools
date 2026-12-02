#pragma once

// PC shadow of sdk::ClientInstance: delegates to the typed ::ClientInstance
// from the LeviLamina headers instead of Android virtual-call indices.

#include <bedrocktools/sdk/world/Actor.hpp>
#include <bedrocktools/sdk/render/LevelRenderer.hpp>

#include "core/GameHooks.hpp"

#include "mc/client/game/ClientInstance.h"

namespace bedrocktools::sdk {

class ClientInstance {
public:
    static ClientInstance* current() {
        return reinterpret_cast<ClientInstance*>(core::gamehooks::clientInstance());
    }

    BlockSource* region() {
        auto* typed = reinterpret_cast<::ClientInstance*>(this);
        return reinterpret_cast<BlockSource*>(typed->getRegion());
    }

    void* minecraftGame() {
        auto* typed = reinterpret_cast<::ClientInstance*>(this);
        return &typed->getMinecraftGame();
    }

    LevelRenderer* levelRenderer() {
        auto* typed = reinterpret_cast<::ClientInstance*>(this);
        return reinterpret_cast<LevelRenderer*>(typed->getLevelRenderer());
    }

    Player* localPlayer(const api::ApiV1* runtime = nullptr) {
        (void)runtime;
        auto* typed = reinterpret_cast<::ClientInstance*>(this);
        return reinterpret_cast<Player*>(typed->getLocalPlayer());
    }

    void* packetSender(const api::ApiV1* runtime = nullptr) {
        (void)runtime;
        auto* typed = reinterpret_cast<::ClientInstance*>(this);
        return &typed->getPacketSender();
    }
};

} // namespace bedrocktools::sdk
