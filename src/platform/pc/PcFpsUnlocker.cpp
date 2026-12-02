// PC implementation of the FPS Unlocker module: on Windows the client already
// runs uncapped through the normal present path, so the module only performs
// frame pacing for a configured cap (0 = uncapped).

#include "fpsunlocker.hpp"

#include <chrono>
#include <thread>

FPSUnlockerModule::FPSUnlockerModule()
    : Module("FPS Unlocker", "Removes the frame cap or applies a custom FPS limit") {}

void FPSUnlockerModule::onInit() {}

void FPSUnlockerModule::onEnable() {}

void FPSUnlockerModule::onDisable() {
    m_hasLastFrame = false;
}

void FPSUnlockerModule::onFrame() {
    if (targetFPS <= 0) {
        m_hasLastFrame = false;
        return;
    }
    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now().time_since_epoch().count();
    const long long frameNanos = 1000000000LL / targetFPS;
    if (m_hasLastFrame && now - m_lastFrameNanos < frameNanos) {
        // Sleep until the frame budget is spent; clock_nanosleep equivalent.
        const long long remaining = frameNanos - (now - m_lastFrameNanos);
        std::this_thread::sleep_for(std::chrono::nanoseconds(remaining));
        const auto after = Clock::now().time_since_epoch().count();
        m_lastFrameNanos  = after;
        return;
    }
    m_lastFrameNanos = now;
    m_hasLastFrame   = true;
}

void FPSUnlockerModule::loadConfig(const nlohmann::json& j) {
    if (j.contains("m_targetFPS")) targetFPS = j["m_targetFPS"].get<int>();
}

void FPSUnlockerModule::saveConfig(nlohmann::json& j) {
    j["m_targetFPS"] = targetFPS;
}
