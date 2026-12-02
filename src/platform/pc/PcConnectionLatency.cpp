// PC implementation of sdk::connectionLatency.
//
// The Android build samples RakNet/WebRTC peer ping fields through vtable
// hooks; the Windows client exposes those peers through different types, so
// the PC port reports "unknown" until a typed ping source is wired in. The
// Ping Counter module renders its "no data" state gracefully.

#include "sdk/network/ConnectionLatency.hpp"

#include <atomic>

namespace bedrocktools::sdk::connectionLatency {
namespace {
std::atomic_bool gSampling{false};
}

void initialize() {}

void setSampling(bool enabled) { gSampling.store(enabled, std::memory_order_release); }

int currentPing() { return -1; }

} // namespace bedrocktools::sdk::connectionLatency
