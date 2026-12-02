// PC implementation of the launcher overlay bridge: Android-only (JNI overlay
// button for freelook/zoom). On PC those modules bind keys through the config
// system instead, so the bridge is a no-op.

#include "launcher/OverlayBridge.hpp"

namespace bedrocktools::launcher {

void initializeOverlayBridge(JavaVM* /*vm*/) {}

void setFreelookOverlayVisible(bool /*visible*/) {}

void resetFreelookOverlay() {}

void pollOverlayBridge() {}

} // namespace bedrocktools::launcher
