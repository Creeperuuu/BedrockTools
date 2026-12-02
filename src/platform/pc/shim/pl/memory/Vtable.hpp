#pragma once

// PC implementation of pl::memory vtable resolution.
// On Android this scans for an Itanium RTTI typeinfo name; on Windows we ask
// LeviLamina's symbol provider for the class vftable symbol (??_7Name@@6B@)
// and index into it. Itanium style names ("24MinecraftUIRenderContext") are
// normalized by stripping the leading length digits.

#include <cstdint>
#include <cstring>
#include <string>

#include <ll/api/memory/Symbol.h>

namespace pl::memory {

inline std::uintptr_t resolveVtableFunction(const char* rttiName, std::size_t vtableSlot, const char* /*library*/) {
    if (!rttiName || rttiName[0] == '\0') return 0;
    // Strip Itanium leading length digits: "24MinecraftUIRenderContext" -> "MinecraftUIRenderContext"
    const char* start = rttiName;
    while (*start >= '0' && *start <= '9') ++start;
    if (*start == '\0') return 0;
    const std::string vftable = "??_7" + std::string(start) + "@@6B@";
    const void* base = ll::memory::SymbolView{std::string_view{vftable}}.resolve(true);
    if (!base) return 0;
    const auto entry = *reinterpret_cast<void* const*>(reinterpret_cast<std::uintptr_t>(base) + vtableSlot * sizeof(void*));
    return reinterpret_cast<std::uintptr_t>(entry);
}

} // namespace pl::memory
