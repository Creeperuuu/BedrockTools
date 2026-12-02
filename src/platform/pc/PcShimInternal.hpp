#pragma once

// Internal shared surface between the PC pl shim and the PC renderer/runtime.
// Not part of the public API.

#include <pl/ModMenu.hpp>

#include <string>
#include <vector>

namespace pl::modmenu {

// Moves (and clears) the draw commands buffered by submitDrawCommands.
std::vector<DrawCommand> takeDrawCommands(const std::string& moduleId);

struct RegisteredImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

RegisteredImage findImage(const std::string& key);

void setHudSurfaceSize(HudSurfaceSize size);

// Drops every buffered draw command (called when the HUD is not armed so
// stale commands never leak into the next frame).
void clearDrawCommands();

} // namespace pl::modmenu
