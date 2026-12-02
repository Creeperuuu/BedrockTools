// PC implementation of Fullbright: hooks BlockSource::getBrightness through
// LeviLamina's symbol provider instead of patching an ARM64 stub.

#include "fullbright.hpp"

#include "mc/world/level/BlockSource.h"

#include <ll/api/memory/Hook.h>

#include <atomic>

namespace {

std::atomic_bool gFullbrightActive{false};

LL_TYPE_INSTANCE_HOOK(
    BtFullbrightHook,
    ll::memory::HookPriority::Normal,
    ::BlockSource,
    &::BlockSource::$getBrightness,
    float,
    ::BlockPos const& pos
) {
    if (gFullbrightActive.load(std::memory_order_acquire)) return 1.0f;
    return origin(pos);
}

} // namespace

FullbrightModule::FullbrightModule()
    : Module("Fullbright", "Removes darkness by setting the game's light level to maximum everywhere") {}

void FullbrightModule::onInit() {
    BtFullbrightHook::hook();
}

void FullbrightModule::onEnable() {
    gFullbrightActive.store(true, std::memory_order_release);
}

void FullbrightModule::onDisable() {
    gFullbrightActive.store(false, std::memory_order_release);
}
