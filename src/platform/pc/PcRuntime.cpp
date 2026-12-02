// PC implementation of bedrocktools::core::Runtime.
//
// The Android Runtime waits for libminecraftpe.so and hooks dlopen; on the PC
// client the game is already loaded when mods initialize, so the whole flow
// collapses to: resolve -> install -> wire -> config.

#include "core/Runtime.hpp"

#include "core/GameHooks.hpp"
#include "config/ConfigManager.hpp"
#include "launcher/ModuleMenu.hpp"
#include "launcher/OverlayBridge.hpp"
#include "modules/ModuleRegistry.hpp"
#include "modules/misc/nodisconnect.hpp"
#include "core/UiRenderPass.hpp"
#include "core/memory/Hooks.hpp"

#include <bedrocktools/events/EventBus.hpp>
#include <bedrocktools/memory/Signatures.hpp>

#include <atomic>
#include <mutex>

namespace bedrocktools::core {
namespace {

std::atomic_bool enabledState = false;
std::atomic_bool resolvedState = false;
std::atomic_bool installedState = false;
std::atomic_bool uirenderWired = false;
std::mutex installMutex;
int containerDepth = 0;
int chatDepth = 0;

void wireEvents() {
    using namespace bedrocktools::events;
    static bool wired = false;
    if (wired) return;
    wired = true;
    bus().subscribe<FrameEvent>([](auto&) { ModuleRegistry::get().onFrame(); });
    bus().subscribe<MouseInputEvent>([](auto& event) {
        if (ModuleRegistry::get().onMouseEvent(event.button, event.down)) event.cancel();
    });
    bus().subscribe<ScreenStateEvent>([](auto& event) {
        int& depth = event.screen == ScreenKind::Container ? containerDepth : chatDepth;
        if (event.phase == ScreenPhase::Opened) ++depth;
        else if (depth > 0) --depth;
        ModuleRegistry::get().setKeybindBlocked(containerDepth > 0 || chatDepth > 0);
    });
}

} // namespace

Runtime& Runtime::get() {
    static Runtime runtime;
    return runtime;
}

const std::filesystem::path& Runtime::resourceDirectory() const noexcept { return mResourceDirectory; }

const std::string& Runtime::modId() const noexcept { return mModId; }

bool Runtime::launcherContext() const { return true; } // PC client is always the target process

bool Runtime::resolveSignatures() {
    if (resolvedState.load(std::memory_order_acquire)) return true;
    const bool ok = bedrocktools::memory::resolveAll("Minecraft.Windows.exe");
    resolvedState.store(ok, std::memory_order_release);
    return ok;
}

bool Runtime::install() {
    std::lock_guard lock(installMutex);
    if (installedState.load(std::memory_order_acquire)) return true;
    if (!resolvedState.load(std::memory_order_acquire) && !resolveSignatures()) return false;
    if (!gamehooks::install()) return false;
    registerAllModules();
    wireEvents();
    ModuleRegistry::get().initialize();
    bedrocktools::config::ConfigManager::get().load();
    registerModulesWithLauncher();
    if (!uirenderWired.exchange(true)) uirender::startRenderPipeline();
    installedState.store(true, std::memory_order_release);
    return true;
}

void Runtime::minecraftLoaded() {
    if (!resolveSignatures()) return;
    if (enabledState.load(std::memory_order_acquire)) install();
}

bool Runtime::load(pl::mod::ModContext& context) {
    mModId = context.id();
    mResourceDirectory = context.resourceDir();
    launcher::initializeOverlayBridge(nullptr);
    bedrocktools::config::ConfigManager::get().setConfigPath((context.configDir() / "config.json").string());
    resolveSignatures();
    return true;
}

bool Runtime::enable(pl::mod::ModContext&) {
    NoDisconnectModule::setRuntimeActive(true);
    enabledState.store(true, std::memory_order_release);
    if (!resolvedState.load(std::memory_order_acquire)) resolveSignatures();
    install();
    return true;
}

bool Runtime::disable(pl::mod::ModContext&) {
    NoDisconnectModule::setRuntimeActive(false);
    enabledState.store(false, std::memory_order_release);
    bedrocktools::config::ConfigManager::get().flush();
    return true;
}

bool Runtime::unload(pl::mod::ModContext&) {
    NoDisconnectModule::setRuntimeActive(false);
    enabledState.store(false, std::memory_order_release);
    bedrocktools::config::ConfigManager::get().flush();
    return true;
}

} // namespace bedrocktools::core
