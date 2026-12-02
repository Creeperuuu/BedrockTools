#pragma once

namespace bedrocktools::core::uirender {

using Callback = void (*)(void*, void*);
bool subscribe(Callback callback);

// PC: installs/removes the UI flush hook that drives FrameEvent + uirender.
void startRenderPipeline();
void stopRenderPipeline();

}
