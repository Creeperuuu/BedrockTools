// PC implementation of bedrocktools::core::gamehooks.
//
// The Android build resolves every hook through ARM64 byte patterns; on the
// Windows client the same functions are hooked through LeviLamina's typed
// symbol hooks (mc headers expose them as MCAPI $-functions), which keeps the
// event stream the modules subscribe to byte-for-byte identical.

#include "core/GameHooks.hpp"

#include <bedrocktools/BedrockTools.hpp>
#include <bedrocktools/events/Events.hpp>
#include <bedrocktools/sdk/client/ClientInstance.hpp>
#include <bedrocktools/sdk/world/Actor.hpp>

#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/screens/controllers/ChatScreenController.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/InteractionResult.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"

#include <ll/api/memory/Hook.h>
#include <ll/api/memory/Symbol.h>

#include <atomic>
#include <mutex>
#include <string>

namespace bedrocktools::events {
enum class GameModeType : std::uint8_t;
}

namespace bedrocktools::core::gamehooks {

bedrocktools::events::GameModeType attackKindFor(void* gameMode);

namespace {

using namespace bedrocktools::events;
using ll::memory::HookPriority;

std::atomic<void*> currentClientInstance = nullptr;
std::atomic_bool installedFlag = false;
std::mutex installMutex;

bool isLocalPlayer(void* actor) {
    if (!actor) return false;
    auto* client = reinterpret_cast<sdk::ClientInstance*>(currentClientInstance.load(std::memory_order_acquire));
    if (!client) return false;
    return client->localPlayer() == reinterpret_cast<sdk::Player*>(actor);
}

// ---- version banner (cosmetic; skipped gracefully when the symbol is absent) ----
// The Android build rewrites the pause-screen version string; the PC client
// resolves that symbol differently, so the banner is simply not re-branded here.

// ---- player tick -------------------------------------------------------------------------------

LL_TYPE_INSTANCE_HOOK(BtNormalTickHook, HookPriority::Normal, ::Player, &::Player::$normalTick, void) {
    if (isLocalPlayer(this)) {
        LocalPlayerPreTickEvent preEvent{reinterpret_cast<sdk::Player*>(this)};
        bus().publish(preEvent);
        origin();
        LocalPlayerTickEvent event{reinterpret_cast<sdk::Player*>(this)};
        bus().publish(event);
    } else {
        origin();
    }
}

// ---- client instance update --------------------------------------------------------------------

LL_TYPE_INSTANCE_HOOK(BtClientUpdateHook, HookPriority::Normal, ::ClientInstance, &::ClientInstance::$update, bool, bool isInitFinished, bool allowGameUpdate) {
    if (this) currentClientInstance.store(this, std::memory_order_release);
    const bool result = origin(isInitFinished, allowGameUpdate);
    ClientInstanceUpdateEvent event{reinterpret_cast<sdk::ClientInstance*>(this)};
    bus().publish(event);
    return result;
}

// ---- game mode interactions --------------------------------------------------------------------

LL_TYPE_INSTANCE_HOOK(BtStartDestroyHook, HookPriority::Normal, ::GameMode, &::GameMode::$startDestroyBlock, bool, ::BlockPos const& pos, uchar face, bool& hasDestroyedBlock) {
    GameModeActionEvent event{GameModeType::GameMode, GameModeAction::StartDestroyBlock, this};
    bus().publish(event);
    return origin(pos, face, hasDestroyedBlock);
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalStartDestroyHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$startDestroyBlock, bool, ::BlockPos const& pos, uchar face, bool& hasDestroyedBlock) {
    GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::StartDestroyBlock, this};
    bus().publish(event);
    return origin(pos, face, hasDestroyedBlock);
}

LL_TYPE_INSTANCE_HOOK(BtStopDestroyHook, HookPriority::Normal, ::GameMode, &::GameMode::$stopDestroyBlock, void, ::BlockPos const& pos) {
    const auto modeKind = attackKindFor(this);
    origin(pos);
    GameModeActionEvent event{modeKind, GameModeAction::StopDestroyBlock, this};
    bus().publish(event);
}

LL_TYPE_INSTANCE_HOOK(BtStartBuildHook, HookPriority::Normal, ::GameMode, &::GameMode::$buildBlock, bool, ::BlockPos const& pos, uchar face, ::HandSlot handSlot, bool const isSimTick) {
    GameModeActionEvent event{GameModeType::GameMode, GameModeAction::StartBuildBlock, this};
    bus().publish(event);
    return origin(pos, face, handSlot, isSimTick);
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalStartBuildHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$startBuildBlock, bool, ::BlockPos const& pos, uchar face, ::HandSlot handSlot, bool const isSimTick) {
    GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::StartBuildBlock, this};
    bus().publish(event);
    return origin(pos, face, handSlot, isSimTick);
}

LL_TYPE_INSTANCE_HOOK(BtUseItemHook, HookPriority::Normal, ::GameMode, &::GameMode::$useItem, bool, ::ItemStack& item, ::HandSlot handSlot) {
    GameModeActionEvent event{GameModeType::GameMode, GameModeAction::UseItem, this, true, true};
    bus().publish(event);
    return origin(item, handSlot);
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalUseItemHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$useItem, bool, ::ItemStack& item, ::HandSlot handSlot) {
    GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::UseItem, this, true, true};
    bus().publish(event);
    return origin(item, handSlot);
}

LL_TYPE_INSTANCE_HOOK(BtUseItemAsAttackHook, HookPriority::Normal, ::GameMode, &::GameMode::$useItemAsAttack, bool, ::ItemStack& item, ::Vec3 const& aimDirection, ::HandSlot handSlot) {
    const bool result = origin(item, aimDirection, handSlot);
    if (result) {
        GameModeActionEvent event{GameModeType::GameMode, GameModeAction::UseItemAsAttack, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalUseItemAsAttackHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$useItemAsAttack, bool, ::ItemStack& item, ::Vec3 const& aimDirection, ::HandSlot handSlot) {
    const bool result = origin(item, aimDirection, handSlot);
    if (result) {
        GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::UseItemAsAttack, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtUseItemOnHook, HookPriority::Normal, ::GameMode, &::GameMode::$useItemOn, ::InteractionResult, ::ItemStack& item, ::BlockPos const& pos, uchar face, ::Vec3 const& hit, ::HandSlot handSlot, bool isFirstEvent) {
    const auto result = origin(item, pos, face, hit, handSlot, isFirstEvent);
    if (isFirstEvent && (result.mSuccess || result.mSwing)) {
        GameModeActionEvent event{GameModeType::GameMode, GameModeAction::UseItemOn, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalUseItemOnHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$useItemOn, ::InteractionResult, ::ItemStack& item, ::BlockPos const& pos, uchar face, ::Vec3 const& hit, ::HandSlot handSlot, bool isFirstEvent) {
    const auto result = origin(item, pos, face, hit, handSlot, isFirstEvent);
    if (isFirstEvent && (result.mSuccess || result.mSwing)) {
        GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::UseItemOn, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtInteractHook, HookPriority::Normal, ::GameMode, &::GameMode::$interact, bool, ::Actor& entity, ::Vec3 const& location, ::HandSlot handSlot) {
    const bool result = origin(entity, location, handSlot);
    if (result) {
        GameModeActionEvent event{GameModeType::GameMode, GameModeAction::Interact, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalInteractHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$interact, bool, ::Actor& entity, ::Vec3 const& location, ::HandSlot handSlot) {
    const bool result = origin(entity, location, handSlot);
    if (result) {
        GameModeActionEvent event{GameModeType::SurvivalMode, GameModeAction::Interact, this};
        bus().publish(event);
    }
    return result;
}

LL_TYPE_INSTANCE_HOOK(BtAttackHook, HookPriority::Normal, ::GameMode, &::GameMode::$attack, bool, ::Actor& entity, ::Vec3 const& hitPosition) {
    AttackEvent event{AttackKind::GameMode, this, reinterpret_cast<sdk::Actor*>(&entity), nullptr, nullptr};
    bus().publish(event);
    if (event.cancelled()) return false;
    return origin(entity, hitPosition);
}

LL_TYPE_INSTANCE_HOOK(BtSurvivalAttackHook, HookPriority::Normal, ::SurvivalMode, &::SurvivalMode::$attack, bool, ::Actor& entity, ::Vec3 const& hitPosition) {
    AttackEvent event{AttackKind::SurvivalMode, this, reinterpret_cast<sdk::Actor*>(&entity), nullptr, nullptr};
    bus().publish(event);
    if (event.cancelled()) return false;
    return origin(entity, hitPosition);
}

// ---- screens -----------------------------------------------------------------------------------

LL_TYPE_INSTANCE_HOOK(BtContainerOpenHook, HookPriority::Normal, ::ContainerScreenController, &::ContainerScreenController::$onOpen, void) {
    ScreenStateEvent event{ScreenKind::Container, ScreenPhase::Opened, this};
    bus().publish(event);
    origin();
}

LL_TYPE_INSTANCE_HOOK(BtContainerCloseHook, HookPriority::Normal, ::ContainerScreenController, &::ContainerScreenController::$dtor, void) {
    ScreenStateEvent event{ScreenKind::Container, ScreenPhase::Closed, this};
    bus().publish(event);
    origin();
}

LL_TYPE_INSTANCE_HOOK(BtChatOpenHook, HookPriority::Normal, ::ChatScreenController, &::ChatScreenController::$onOpen, void) {
    ScreenStateEvent event{ScreenKind::Chat, ScreenPhase::Opened, this};
    bus().publish(event);
    origin();
}

} // namespace

using namespace bedrocktools::events;

GameModeType attackKindFor(void* gameMode) {
    // Distinguish SurvivalMode instances by comparing the vtable pointer; the
    // survival hooks above already carry the right kind, this helper covers the
    // base-class paths (stopDestroyBlock is only implemented on GameMode).
    if (!gameMode) return GameModeType::GameMode;
    auto** vtable = *reinterpret_cast<void***>(gameMode);
    if (!vtable) return GameModeType::GameMode;
    const auto survivalVtable = ll::memory::SymbolView{std::string_view{"??_7SurvivalMode@@6B@"}}.resolve(true);
    return vtable == reinterpret_cast<void**>(survivalVtable) ? GameModeType::SurvivalMode : GameModeType::GameMode;
}

bool install() {
    std::lock_guard lock(installMutex);
    if (installedFlag.load(std::memory_order_acquire)) return true;
    bool ok = true;
    ok &= BtNormalTickHook::hook() == 0;
    ok &= BtClientUpdateHook::hook() == 0;
    ok &= BtStartDestroyHook::hook() == 0;
    ok &= BtSurvivalStartDestroyHook::hook() == 0;
    ok &= BtStopDestroyHook::hook() == 0;
    ok &= BtStartBuildHook::hook() == 0;
    ok &= BtSurvivalStartBuildHook::hook() == 0;
    ok &= BtUseItemHook::hook() == 0;
    ok &= BtSurvivalUseItemHook::hook() == 0;
    ok &= BtUseItemAsAttackHook::hook() == 0;
    ok &= BtSurvivalUseItemAsAttackHook::hook() == 0;
    ok &= BtUseItemOnHook::hook() == 0;
    ok &= BtSurvivalUseItemOnHook::hook() == 0;
    ok &= BtInteractHook::hook() == 0;
    ok &= BtSurvivalInteractHook::hook() == 0;
    ok &= BtAttackHook::hook() == 0;
    ok &= BtSurvivalAttackHook::hook() == 0;
    ok &= BtContainerOpenHook::hook() == 0;
    ok &= BtContainerCloseHook::hook() == 0;
    ok &= BtChatOpenHook::hook() == 0;
    // The tick stream is the backbone; everything else degrades gracefully.
    installedFlag.store(ok, std::memory_order_release);
    return ok;
}

void uninstall() {
    std::lock_guard lock(installMutex);
    try {
        BtNormalTickHook::unhook();
        BtClientUpdateHook::unhook();
        BtStartDestroyHook::unhook();
        BtSurvivalStartDestroyHook::unhook();
        BtStopDestroyHook::unhook();
        BtStartBuildHook::unhook();
        BtSurvivalStartBuildHook::unhook();
        BtUseItemHook::unhook();
        BtSurvivalUseItemHook::unhook();
        BtUseItemAsAttackHook::unhook();
        BtSurvivalUseItemAsAttackHook::unhook();
        BtUseItemOnHook::unhook();
        BtSurvivalUseItemOnHook::unhook();
        BtInteractHook::unhook();
        BtSurvivalInteractHook::unhook();
        BtAttackHook::unhook();
        BtSurvivalAttackHook::unhook();
        BtContainerOpenHook::unhook();
        BtContainerCloseHook::unhook();
        BtChatOpenHook::unhook();
    } catch (...) {
    }
    installedFlag.store(false, std::memory_order_release);
    currentClientInstance.store(nullptr, std::memory_order_release);
}

void* clientInstance() { return currentClientInstance.load(std::memory_order_acquire); }

} // namespace bedrocktools::core::gamehooks
