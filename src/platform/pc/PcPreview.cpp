// PC implementation of core::preview — round 1 stub.
//
// The Android build resolves container slot selection through vtable slot 59
// of ContainerScreenController. The typed ContainerScreenController exposes
// mSelectedSlotData/_getItemStack on PC, but wiring the full selection flow
// needs a follow-up pass; until then shulker preview / map preview report
// "no selection" (both modules already handle that state).

#include "core/PreviewSelection.hpp"

namespace bedrocktools::core::preview {

bool initialize() { return true; }

Selection current(void* /*uiContext*/) { return Selection{}; }

} // namespace bedrocktools::core::preview
