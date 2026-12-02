#pragma once

#ifdef _WIN32
// PC: no Android JNI; the freelook/zoom overlay buttons live in the config UI.
using JavaVM = void; // keep the signature compile-compatible
#else
#include <jni.h>
#endif

namespace bedrocktools::launcher {

void initializeOverlayBridge(JavaVM* vm);
void setFreelookOverlayVisible(bool visible);
void resetFreelookOverlay();
void pollOverlayBridge();

}
