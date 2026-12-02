#pragma once

// PC implementation of pl::memory hooks: forwards to LeviLamina's inline hook
// engine (Detours-based), which is what every client mod uses on Windows.

#include <ll/api/memory/Hook.h>

namespace pl::memory {

inline int hook(void* target, void* detour, void** original) {
    if (!target || !detour) return -1;
    return ll::memory::hook(
        reinterpret_cast<ll::memory::FuncPtr>(target),
        reinterpret_cast<ll::memory::FuncPtr>(detour),
        reinterpret_cast<ll::memory::FuncPtr*>(original),
        ll::memory::HookPriority::Normal
    );
}

inline int unhook(void* target, void* detour) {
    if (!target || !detour) return -1;
    return ll::memory::unhook(
        reinterpret_cast<ll::memory::FuncPtr>(target),
        reinterpret_cast<ll::memory::FuncPtr>(detour)
    ) ? 0 : -1;
}

} // namespace pl::memory
